#!/usr/bin/env python3
# SwitchRecomp - Copyright 2026 MZ Labs
# Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
# Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen.
"""
SwitchRecomp: static recompiler for Switch games, AArch64 -> C -> native.

The game code is translated to C ahead of time (plus a fallback interpreter built from the same
instruction templates). The runtime provides HLE kernel/services and a GL renderer for the GPU.

Usage:
  python switchrecomp.py GAME_FOLDER                   (with exefs/ and romfs/ from hactool)
  python switchrecomp.py game.nro                      (homebrew)
  python switchrecomp.py FOLDER -o Game --cc gcc -O 2 --jobs 8

Output (next to the executable):
  Game.exe             runtime (Windows) or Game (Linux)
  Game_code.dll/.so    the game code already translated to native
  Game_data/           exefs + romfs + save data
  Game.ini             options

LEGAL: does not include or download games, keys or firmware. Use your own copy.
"""
import argparse, heapq, os, sys, shlex, shutil, subprocess, threading, time, hashlib, filecmp, re, struct, tempfile, functools
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from types import SimpleNamespace
from contextlib import contextmanager
from contextvars import ContextVar
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import nxloader, codegen, module_build

RT = os.path.join(HERE, 'runtime')
DEFAULT_CHUNK = 30000
DEFAULT_OPT = '2'
RUNTIME_SRC = ['plat', 'mem', 'kernel', 'ipc', 'svc_core', 'audio', 'svc_hid', 'svc_fs', 'svc_vi', 'nvdrv', 'svc_ns2', 'sm86', 'gpu', 'gpu_engines',
               'gpu_3d', 'loader', 'main', 'nvn_hook', 'nvn_glue', 'orbitals_settings', 'orbitals_input', 'orbitals_buttons', 'orbitals_prompts']
# portable compilers next to us: tcc\, the GCC package (gcc\), w64devkit
CC_DIRS = [os.path.join(HERE, *d) for d in (('tcc',), ('tools', 'tcc'), ('gcc', 'bin'), ('gcc', 'Library', 'bin'),
                                             ('w64devkit', 'bin'))]



def replace_retry(tmp, dst):
    """os.replace that waits out Windows locks: antivirus or the search indexer often hold a file
    that was just written for a moment, and a rename then fails with WinError 32"""
    import time
    for k in range(40):
        try:
            os.replace(tmp, dst); return
        except PermissionError:
            if k == 39: raise
            time.sleep(0.25 * (1 + k // 8))

def find_cc(pref=None, target_win=False):
    exe = '.exe' if sys.platform.startswith('win') else ''

    def look(c):
        p = shutil.which(c) or (c if os.path.isfile(c) else None)
        for d in CC_DIRS:
            if p: break
            q = os.path.join(d, c + exe)
            if os.path.isfile(q): p = q
        return p
    if pref:
        # an explicit --cc must not silently turn into another compiler
        return look(pref)
    if target_win:
        # windows: prefer the bundled tcc\, builds in seconds
        cands = (['tcc'] if exe else []) + ['x86_64-w64-mingw32-gcc', 'gcc', 'clang', 'tcc']
    else:
        cands = ['gcc', 'clang', 'cc', 'tcc']
    for c in cands:
        p = look(c)
        if p: return p
    return None


def is_tcc(cc): return 'tcc' in os.path.basename(cc).lower()


def tcc_b(cc):
    # bundled tcc keeps include\ and lib\ next to the exe
    d = os.path.dirname(os.path.abspath(cc))
    return ['-B', d] if os.path.isdir(os.path.join(d, 'include')) else []


def is_zig(cc): return os.path.basename(cc).lower() in ('zig', 'zig.exe')


# zig cc (Clang, optional: setup -Clang, Liftoff's Optimize compiled game): `zig cc -target <host> <args>` in place of `gcc <args>`. Its
# caches go to a folder of this run, removed when the run ends: they would otherwise keep a second copy of every object (2.7 GB for the game)
ZIG_TARGET = 'x86_64-windows-gnu' if os.name == 'nt' else 'x86_64-linux-gnu.2.34'
_zig_cache = None


def zig_cache():
    global _zig_cache
    if _zig_cache is None:
        import atexit
        _zig_cache = tempfile.mkdtemp(prefix='orbitals-zig-')
        atexit.register(shutil.rmtree, _zig_cache, True)
    return _zig_cache


def cc_cmd(cmd):
    if not is_zig(cmd[0]):
        return list(cmd)
    # zig names the processor levels x86_64_v3 and refuses GCC's -march=x86-64-v3 ("unknown CPU: 'x86'"). Translated here only,
    # so the module's recorded options (and the build recipe) stay the same.
    flags = [flag.replace('x86-64-v', 'x86_64_v') if flag.startswith('-march=x86-64-v') else flag for flag in cmd[1:]]
    return [cmd[0], 'cc', '-target', ZIG_TARGET, *flags]


def cc_env(cc):
    # a portable gcc runs cc1/as/ld from its own folder and needs its DLLs on PATH
    d = os.path.dirname(os.path.abspath(cc))
    env = dict(os.environ, PATH=d + os.pathsep + os.environ.get('PATH', ''))
    if is_zig(cc):
        env.update(ZIG_GLOBAL_CACHE_DIR=os.path.join(zig_cache(), 'global'), ZIG_LOCAL_CACHE_DIR=os.path.join(zig_cache(), 'local'))
    return env


def fast_clang(cc):
    """Beside zig on Windows: a Clang built with a profile of its own work (tools/linux-cross/fetch_clang.py). It compiles the units, zig
    links them. None without it, or with SWR_FAST_CLANG=0: zig then does both."""
    if os.name != 'nt' or not is_zig(cc) or os.environ.get('SWR_FAST_CLANG') == '0':
        return None
    path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(shutil.which(cc) or cc))), 'clang-23.1.8', 'bin', 'clang.exe')
    return path if os.path.isfile(path) and _clang_works(path) else None


@functools.lru_cache(maxsize=None)
def _clang_works(clang):
    """one that can't start here, or can't find its headers, must not stop the installation: zig compiles the units then"""
    try:
        return not subprocess.run([*fast_clang_driver(clang), '-fsyntax-only', '-x', 'c', '-'], input=b'#include <string.h>\n#include <math.h>\n',
                                  capture_output=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW).returncode
    except (OSError, subprocess.SubprocessError):
        return False


def fast_clang_driver(clang):
    # Its own headers: with a MinGW GCC on the PATH (the installer puts the kit's there) it would look for them in GCC's folder
    return [clang, '-target', 'x86_64-w64-mingw32', '--sysroot=' + os.path.dirname(os.path.dirname(clang))]


def fast_clang_command(cmd, cc):
    clang = fast_clang(cc) if '-c' in cmd else None
    return [*fast_clang_driver(clang), *cmd[1:]] if clang else None


# `zig cc -c` starts zig a second time as Clang (-cc1), writes the object to its own cache and copies it out. The commands of a build
# differ only in the file, so the first one asks for the inner command (-###) and the units run it directly: one process instead of two
# (each start is a 170 MB program an antivirus may check), byte for byte the same object. Whatever fails goes through zig cc as before.
_cc1 = {}
_cc1_lock = threading.Lock()


def cc1_command(cmd, cc):
    """The -cc1 command line of `zig ... -c SOURCE -o OBJECT`, or None."""
    if os.environ.get('SWR_ZIG_DIRECT') == '0' or not is_zig(cc) or len(cmd) < 5 or cmd[-4] != '-c' or cmd[-2] != '-o':
        return None
    source, obj, key = cmd[-3], cmd[-1], tuple(cmd[:-4])
    name = os.path.basename(source)
    if not re.fullmatch(r'code_[0-9A-F]+\.c', name):
        return None
    with _cc1_lock:
        if key not in _cc1:
            _cc1[key] = None
            r = subprocess.run([*cc_cmd(cmd), '-###'], capture_output=True, text=True, errors='replace', env=cc_env(cc))
            lines = [line for line in r.stderr.splitlines() if '"-cc1"' in line]
            try:
                args = shlex.split(lines[0]) if len(lines) == 1 and not r.returncode else []
            except ValueError:
                args = []
            # exactly the shape zig 0.15.2 prints: ... -main-file-name NAME ... -o TEMPORARY -x c SOURCE
            if (len(args) > 9 and args[-3:-1] == ['-x', 'c'] and args[-5] == '-o' and os.path.basename(args[-1]) == name
                    and args.count('-main-file-name') == 1 and '-dependency-file' not in args):
                _cc1[key] = args
        args = _cc1[key]
    if args is None:
        return None
    args = list(args)
    args[args.index('-main-file-name') + 1] = name
    args[-1], args[-4] = source, obj
    return [arg for arg in args if not arg.startswith('-object-file-name=')]


def run_cc(cmd, cc, **kw):
    # compilers print in the console code page: never let a decode error hide the real message
    direct = fast_clang_command(cmd, cc) or cc1_command(cmd, cc)
    if direct:
        r = subprocess.run(direct, capture_output=True, text=True, errors='replace', env=cc_env(cc), **kw)
        if not r.returncode:
            return None
        MemoryGate.failed()
    r = subprocess.run(cc_cmd(cmd), capture_output=True, text=True, errors='replace', env=cc_env(cc), **kw)
    return (r.stderr or r.stdout or 'exit code %d' % r.returncode) if r.returncode else None


# ======================================================================= codegen
# The generation and module recipes remain independent of scheduling. Only
# notify the current build, after the file has been completely written.
_unit_ready = ContextVar('unit_ready', default=None)


def write_if_changed(p, text):
    changed = _write_source(p, text)
    notify = _unit_ready.get()
    if notify and re.fullmatch(r'code_[0-9A-F]+\.c', os.path.basename(p)):
        notify(p)
    return changed


def _write_source(p, text):
    # don't touch unchanged files so make-style reuse of the .o works
    try:
        with open(p, 'r', encoding='utf-8') as fi:
            if fi.read() == text: return False
    except (OSError, UnicodeDecodeError):
        pass
    with open(p, 'w', encoding='utf-8') as fo: fo.write(text)
    return True


def split_units(funcs, order, chunk_instrs):
    """Cut the functions into compilation units whose boundaries depend on the functions around them, not on how many
    instructions came before. A unit ends after a function chosen by its address (about one in four, once the unit holds
    the target size) or when it holds twice the target. Adding or removing a function then changes the unit it
    belongs to and the next boundary stays where it was, so the object cache keeps every other unit."""
    chunks = []; cur = []; n = 0
    for a in order:
        f = funcs[a]; cur.append(f); n += len(f.addrs)
        anchor = n >= chunk_instrs and ((a >> 2) * 0x9E3779B1 & 0xFFFFFFFF) >> 20 & 3 == 0
        if anchor or n >= chunk_instrs * 2:
            chunks.append(cur); cur = []; n = 0
    if cur: chunks.append(cur)
    return chunks


def emission_workers(jobs, units, available):
    # Reserve room for the parent, dispatch tables and other applications.
    # A worker has its own instruction words, function names and decoder cache.
    if available is None or units < 32 or jobs < 2:
        return 1
    return max(1, min(6, jobs, (available - 3 * 2**30) // (768 * 2**20)))


def _init_emitter(modules, order, dynamic, host):
    global _worker_program
    prog = object.__new__(codegen.Program)
    prog.mods = modules
    prog._lastm = None
    prog.dyn_calls = dynamic
    prog.host_routines = host
    prog.funcs = {addr: SimpleNamespace(name='F_%X' % addr) for addr in order}
    _worker_program = prog


def _unit_source(prog, chunk):
    text = '\n'.join(codegen.emit_function(prog, f, prog.funcs) for f in chunk)
    refs = set(re.findall(r'\bF_[0-9A-F]+\b', text))
    protos = ''.join('void %s(CPU* RESTRICT c, u64 e);\n' % r for r in sorted(refs))
    return '#include "cpu.h"\n' + protos + text + '\n'


def _worker_source(records):
    chunk = []
    for start, addrs, leaders, has_br in records:
        f = codegen.Func(start, addrs, None)
        f.leaders, f.has_br = leaders, has_br
        chunk.append(f)
    return _unit_source(_worker_program, chunk)


def unit_sources(prog, chunks, order, jobs, say):
    workers = emission_workers(jobs, len(chunks), available_memory())
    done = 0
    if workers > 1:
        import multiprocessing
        from concurrent.futures.process import BrokenProcessPool
        from collections import deque
        # Avoid serializing the multi-GiB analysis graph with each task.
        modules = [SimpleNamespace(_t0=m._t0, _t1=m._t1, _words=m._words) for m in prog.mods]
        args = modules, order, prog.dyn_calls, prog.host_routines
        say('C generation: %d processes' % workers)
        try:
            with ProcessPoolExecutor(workers, mp_context=multiprocessing.get_context('spawn'),
                                     initializer=_init_emitter, initargs=args) as pool:
                pending = deque()
                while done < len(chunks):
                    while len(pending) < 2 * workers and done + len(pending) < len(chunks):
                        ch = chunks[done + len(pending)]
                        pending.append(pool.submit(_worker_source, [
                            (f.start, f.addrs, f.leaders, f.has_br) for f in ch]))
                    source = pending.popleft().result()
                    done += 1
                    yield source
        except (BrokenProcessPool, OSError, MemoryError) as error:
            say('Continuing C generation in one process: %s' % error)
    for ch in chunks[done:]:
        yield _unit_source(prog, ch)


def gen_module(prog, mods, npdm, outdir, title, chunk_instrs, say, jobs=1):
    funcs = prog.funcs
    order = sorted(funcs)
    # split by instruction count
    chunks = split_units(funcs, order, chunk_instrs)
    files = []
    t0 = time.time()
    for ci, source in enumerate(unit_sources(prog, chunks, order, jobs, say)):
        ch = chunks[ci]
        p = os.path.join(outdir, 'code_%08X.c' % ch[0].start)   # named by its first function: a unit keeps its name, and its cached object, when others come and go
        write_if_changed(p, source)
        files.append(p)
        if ci % 20 == 0 or ci == len(chunks) - 1:
            say('  C generated: %d/%d chunks (%.0fs)' % (ci + 1, len(chunks), time.time() - t0))
    for stale in Path(outdir).glob('code_*.c'):   # units of an earlier generation that no longer exist
        if str(stale) not in files and os.path.join(outdir, stale.name) not in files:
            stale.unlink()
    # main module: tables + interpreter
    ents = []
    for a in order:
        f = funcs[a]
        for l in sorted(f.leaders): ents.append((l, f.name))
    names = sorted({f.name for f in funcs.values()})
    idx = {n: i for i, n in enumerate(names)}
    L = ['#include "module_abi.h"', '#include "cpu_helpers.c"']
    L += ['void %s(CPU* RESTRICT c, u64 e);' % n for n in names]
    L.append(codegen.gen_interp(step_mode=False))
    L.append('GuestFn swr_interp_entry;')
    L.append('static const GuestFn FNS[%d]={%s};' % (max(1, len(names)), ','.join(names) or '0'))
    L.append('static const u32 ENT_OFF[%d]={%s};' % (max(1, len(ents)), ','.join('%d' % (a - nxloader.CODE_BASE) for a, _ in ents) or '0'))
    L.append('static const u32 ENT_FN[%d]={%s};' % (max(1, len(ents)), ','.join(str(idx[n]) for _, n in ents) or '0'))
    L.append('static u64 ENT_ADDR[%d]; static GuestFn ENT_PTR[%d];' % (max(1, len(ents)), max(1, len(ents))))
    mi = []
    for m in mods:
        bid = (m.build_id + b'\0' * 32)[:32]
        mi.append('{"%s",0x%XULL,0x%XULL,{%s},%d,%d,%d,%d,%d,%d,%d,%d}' % (
            m.name, m.base, m.size, ','.join(str(b) for b in bid), m.text[0], m.text[1], m.ro[0], m.ro[1], m.data[0], m.data[1],
            m.bss, 2 if getattr(m, 'deferred', False) else 1 if getattr(m, 'nro', False) else 0))
    L.append('static const SwrModInfo MODS[%d]={%s};' % (len(mods), ','.join(mi)))
    lo = min(m.base + m.text[0] for m in mods); hi = max(m.base + m.text[0] + m.text[1] for m in mods)
    np_ = nxloader.parse_npdm(npdm)
    dyn = sorted(getattr(prog, 'dyn_calls', ()))
    L.append('SWR_EXPORT const u64 swr_dynamic_calls[%d]={%s};' % (len(dyn) + 1, ','.join('0x%XULL' % a for a in dyn + [0])))
    L.append('static const RtAPI* g_rt;')
    L.append('static void mod_init(const RtAPI* rt){ g_rt=rt; }')
    L.append('static SwrModule MOD;')
    L.append('SWR_EXPORT const SwrModule* swr_module(void){')
    L.append(' for(u32 i=0;i<%d;i++){ ENT_ADDR[i]=0x%XULL+ENT_OFF[i]; ENT_PTR[i]=FNS[ENT_FN[i]]; }' % (len(ents), nxloader.CODE_BASE))
    L.append(' swr_interp_entry=swr_interp;')
    L.append(' MOD.abi=SWR_MODULE_ABI; MOD.nmods=%d; MOD.mods=MODS; MOD.nentries=%d; MOD.entry_addr=ENT_ADDR; MOD.entry_fn=ENT_PTR; MOD.interp=swr_interp;' % (len(mods), len(ents)))
    L.append(' MOD.code_lo=0x%XULL; MOD.code_hi=0x%XULL; MOD.title="%s"; MOD.title_id=0x%XULL;' % (lo, hi, title.replace('"', ''), np_['title_id']))
    L.append(' MOD.main_stack=%d; MOD.main_prio=%d; MOD.main_core=%d; MOD.init=mod_init; return &MOD; }' % (np_['stack'], np_['prio'], np_['core']))
    p = os.path.join(outdir, 'module.c')
    write_if_changed(p, '\n'.join(L) + '\n')
    files.insert(0, p)
    say('C code: %d files, %.1f MB, %d entries' % (len(files), sum(os.path.getsize(x) for x in files) / 1e6, len(ents)))
    return files


def module_cflags(cc, opt, target_win, extra_flags=()):
    if is_tcc(cc):
        return ['-w', '-I', RT] + tcc_b(cc)
    # -ffp-contract=off: a guest FMUL then FADD rounds twice on the console. With FMA in the instruction set (-march=x86-64-v3, -mfma,
    # -march=native) GCC would otherwise fuse them into one rounding; the fused guest instructions use fma() explicitly (cpu.h)
    flags = ['-O' + opt, '-fno-strict-aliasing', '-fwrapv', '-ffp-contract=off', '-w', '-I', RT, '-foptimize-sibling-calls',
             '-fno-semantic-interposition']
    # GCC at -O2: five passes that cost a quarter of the compile time on the generated code and gave no measurable speed (#62:
    # full build 34 -> 26 min with 6 jobs; route on 2 cores 43.1 FPS either way, same pictures)
    if opt == '2' and 'gcc' in os.path.basename(cc).lower() and not is_zig(cc):
        flags += ['-fno-gcse', '-fno-tree-pre', '-fno-tree-vrp', '-fno-thread-jumps', '-fno-schedule-insns2']
    # Clang through the kit's zig: caps on LLVM's time in very large functions, the same code out (Longshot's ir_unit_flags, #62).
    # -6 % compile time on the generated code; FPS on the scripted route unchanged
    if is_zig(cc):
        flags.append('-g0')  # omit debug records from the generated game objects
        # The SLP vectorizer took a quarter of the optimizer's time on the generated code, whose vector code is already explicit
        flags.append('-fno-slp-vectorize')
        flags += ['-mllvm', '-rotation-max-header-size=0', '-mllvm', '-cgpp-huge-func=1000', '-mllvm', '-grow-region-complexity-budget=1000']
    if not target_win:
        flags += ['-fPIC', '-fvisibility=hidden']
    return flags + list(extra_flags)


def module_ldflags(cc, target_win):
    if is_tcc(cc):
        return tcc_b(cc)
    return ['-static-libgcc'] if target_win else ['-lm']


def extra_cflags(cc, native=False):
    if is_tcc(cc):
        return []
    return (['-march=native'] if native else []) + os.environ.get('SWR_CFLAGS', '').split()


def compiler_output(cc, *args, **options):
    cmd = cc_cmd([cc, *args])
    if is_zig(cc) and '.' in ZIG_TARGET:   # a query (--version, -dumpmachine) takes the target without the glibc version: clang refuses 'x86_64-linux-gnu.2.34' there
        cmd[cmd.index('-target') + 1] = ZIG_TARGET.split('.')[0]
    return subprocess.check_output(cmd, env=cc_env(cc), stderr=subprocess.STDOUT, timeout=30,
                                   creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0,
                                   **options)


def compiler_identity(cc):
    commands = [('version', '-v' if is_tcc(cc) else '--version')]
    if not is_tcc(cc):
        commands.append(('target', '-dumpmachine'))
    identity = {name: compiler_output(cc, flag).decode(errors='replace').splitlines()[0] for name, flag in commands}
    identity['driver_sha256'] = module_build.file_hash(shutil.which(cc) or cc)
    if is_zig(cc):
        identity['driver'] = 'zig-cc'   # module_compiler_environment: the driver's fingerprint covers its built-in linker
        clang = fast_clang(cc)
        if clang:
            identity['units'] = module_build.digest([module_build.file_hash(Path(clang).with_name(name)) for name in
                                                     ('clang-23.exe', 'libLLVM-23.dll', 'libclang-cpp.dll')])
    return identity


def module_options(cc, opt, target_win, extra_flags):
    return {
        'target': 'win64' if target_win else 'linux',
        'compile': ['<runtime>' if flag == RT else flag for flag in module_cflags(cc, opt, target_win, extra_flags)],
        'link': module_ldflags(cc, target_win),
        'environment': {key: os.environ[key] for key in ('CPATH', 'C_INCLUDE_PATH', 'GCC_EXEC_PREFIX', 'COMPILER_PATH',
                                                         'LIBRARY_PATH', 'SOURCE_DATE_EPOCH') if key in os.environ},
        'recipe': module_build.functions_hash({'module_cflags', 'module_ldflags', 'extra_cflags', 'compile_all',
                                                'link_module', 'gen_module'}),
        'windows_toolchain': module_build.source_hash(('tool/get_deps.py',)) if target_win else None,
    }


def read_hints(path):
    if not os.path.isfile(path):
        return []
    hints = set()
    with open(path) as stream:
        for line in stream:
            try: hints.add(int(line.strip(), 16))
            except ValueError: pass
    return sorted(hints)


# ---- Function discovery from the player's own executable (not in the build recipe: a module's identity records its hints) ----
# The static analysis (codegen.Program.analyze) starts from .eh_frame, symbols, relocations and BL targets. Game update 1.0.5 still
# left ~28,000 functions to the interpreter every session (indirect calls only: vtables filled at run time, delegates); 99.9 % of
# those lie in code no known function covers. Two marks find 93.6 % of them in the player's own main executable without playing:
# the return-address signing / branch-target instructions that open a function (PACIASP, PACIBSP, BTI c / jc) and the first
# instruction after a known function's end and its padding. They are added as hints (explored, so anything that does not decode
# as code is dropped) and kept next to the build as <title>.discovered for this exact executable. Nothing of it is distributed.
DISCOVER_MARKS = (0xd503233f, 0xd503237f, 0xd503245f, 0xd50324df)
DISCOVER_PADDING = (0x00000000, 0xd503201f)   # zero words, NOP


# ---- Functions shipped with the kit: the entries the interpreter reached while the game was played, for one exact main build ----
# data/hints/main-<build id>.hints holds guest code addresses only (numbers; no instruction, name or other content of the game), so
# that a first compilation already has what an installation would otherwise learn by playing and recompiling.
BUNDLED_HINTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'data', 'hints')


def bundled_hints_path(main_build_id_hex):
    return os.path.join(BUNDLED_HINTS, 'main-%s.hints' % main_build_id_hex)


# ---- The high layout (#85): some PCs (Windows 11 26H2) give a program nothing below 2 GB, where the game is usually compiled to run ----
# SWR_CODE_LAYOUT=high compiles it for 0x80000000. Everything kept in files (hints, discovered functions, a module's inputs) holds the
# addresses of the usual layout, so that they serve both. nxloader.py itself is part of the module contract and stays as it is.
LOW_CODE, HIGH_CODE = nxloader.CODE_BASE, 0x80000000


def code_shift():
    return nxloader.CODE_BASE - LOW_CODE


def shifted(entries):
    return [entry + code_shift() for entry in entries]


def bundled_hints(mods):
    """The kit's list for the executable in mods (nothing when the kit has none for that build)."""
    for m in mods:
        if m.name == 'main':
            return read_hints(bundled_hints_path(bytes(m.build_id).hex()))
    return []


def discovery_key(mods):
    return ' '.join('%s:%s' % (m.name, bytes(m.build_id).hex()) for m in mods)


def discover_entries(prog, mods):
    """Function starts the analysis did not reach: marks and the starts of uncovered code after padding, outside every known function."""
    # Walk the sorted spans once. Like bisect_right, use the *last* start <= pc,
    # even if a nested function ends sooner than the outer one.
    spans = iter(sorted((f.start, f.addrs[-1]) for f in prog.funcs.values()))
    upcoming = next(spans, None)
    end = -1
    found = set()
    for m in sorted(mods, key=lambda mod: mod.base + mod.text[0]):
        offset, size = m.text
        start = m.base + offset
        words = getattr(m, '_words', None)
        if words is None:  # standalone callers without Program's decoded word array
            words = (v for v, in struct.iter_unpack('<I', memoryview(m.image)[offset:offset + size // 4 * 4]))
        prev_covered = True
        for pc, word in zip(range(start, start + size, 4), words):
            if word in DISCOVER_PADDING:
                continue
            while upcoming is not None and upcoming[0] <= pc:
                end = upcoming[1]
                upcoming = next(spans, None)
            covered = pc <= end
            if not covered and (word in DISCOVER_MARKS or prev_covered) and word >> 16:
                found.add(pc)
            prev_covered = covered
    return sorted(found)


class DiscoveryProgram(codegen.Program):
    """Reuse only instruction decoding. The final function boundaries depend on the new hints."""
    discovering = True

    def compute_leaders(self):
        if not self.discovering:  # discover_entries needs only the spans
            super().compute_leaders()

    def restart(self, hints):
        self.funcs.clear()
        self.extra_entries.clear()
        self._lastm = None
        # The exploration worklist depends on set iteration order. Construct the set
        # from scratch, exactly like Program.__init__, never update it in place.
        self.hints = set(hints)
        self.discovering = False


def prepare_analysis(recorded, mods, cache_path, say):
    """Return canonical hints and, on a cold discovery, the reusable decode cache."""
    prog = None
    recorded = sorted(set(recorded) | set(bundled_hints(mods)))
    key = discovery_key(mods)
    found = read_discovered(cache_path, key)
    if found is None:
        t0 = time.time()
        say('Looking for functions the analysis misses...')
        prog = DiscoveryProgram(mods, shifted(recorded))
        prog.analyze(say)
        found = [entry - code_shift() for entry in discover_entries(prog, mods)]
        write_discovered(cache_path, key, found)
        say('Discovered functions: %d (%.0fs)' % (len(found), time.time() - t0))
    else:
        say('Discovered functions: %d (cached)' % len(found))
    hints = sorted(set(recorded) | set(found))
    if prog is not None:
        prog.restart(shifted(hints))
    return hints, prog


def build_hints(recorded, mods, cache_path, say=lambda s: None):
    return prepare_analysis(recorded, mods, cache_path, say)[0]


def release_analysis_tables(prog):
    """After the final analysis, emission uses addrs, leaders and _words only.
    Drop the membership sets and decoded branches before constructing the entry table.
    """
    for f in prog.funcs.values():
        f.aset = None
    prog.cf.clear()
    for mod in prog.mods:
        del mod._st


def read_discovered(path, key):
    try:
        with open(path) as stream:
            if stream.readline().strip() != '# ' + key:
                return None
            return [int(line, 16) for line in stream if line.strip()]
    except (OSError, ValueError):
        return None


def write_discovered(path, key, entries):
    write_if_changed(path, '# %s\n%s' % (key, ''.join('%x\n' % e for e in entries)))


def generation_environment():
    flags = [name for name in ('SWR_A64_NO_INLINE_SIMD', 'SWR_NO_BUILTIN_PATCHES', 'SWR_NO_HOST_ROUTINES', 'SWR_NO_FUSED_FLAGS') if os.environ.get(name)]
    return ({'generation_flags': flags} if flags else {}) | ({'code_base': nxloader.CODE_BASE} if code_shift() else {})


def generation_inputs(source, title, chunk, interp_only, hints, romfs=None):
    if os.path.isfile(source) and source.lower().endswith('.nro'):
        game = {'nro': module_build.file_hash(source)}
    else:
        game = module_build.game_inputs(Path(nxloader.find_exefs(source)), Path(romfs) if romfs else None)
    return {'contract': module_build.runtime_contract(), 'game': game, 'title': title,
            'chunk': chunk, 'interp_only': interp_only, 'hints': hints} | generation_environment()


def module_identity_file(build, inputs):
    path = os.path.join(build, 'module_identity.c')
    write_if_changed(path, '#include "cpu.h"\n'
                     'SWR_EXPORT const char swr_module_contract[] = "%s%s";\n'
                     'SWR_EXPORT const char swr_code_fingerprint[] = "%s%s";\n' %
                     (module_build.MODULE_MARKER, inputs['contract'],
                      module_build.FINGERPRINT_MARKER, module_build.digest(inputs)))
    return path


def orbitals_inputs(exefs, romfs, hints, target_win, compiler, extra_flags=(), *, compiler_environment=None, cc=None):
    # cc: the compiler the options are for. The flags module_cflags records depend on it (zig's Clang gets LLVM caps, GCC loses five
    # passes), so what is compared with a module's saved inputs has to name the compiler that built it
    cc = cc or ('x86_64-w64-mingw32-gcc' if target_win else 'gcc')
    return {'contract': module_build.runtime_contract(), 'game': module_build.game_inputs(exefs, romfs),
            'title': 'Orbitals', 'chunk': DEFAULT_CHUNK, 'interp_only': False, 'hints': hints,
            'options': module_options(cc, DEFAULT_OPT, target_win, extra_flags), 'compiler': compiler,
            'compiler_environment': compiler_environment} | generation_environment()


_contexts = {}


def object_cache_context(cc, flags, compiler):
    """_object_cache_context, once per compiler and flags: units compiled one by one during the generation share it."""
    key = repr((cc, list(flags), sorted(compiler.items())))
    if key not in _contexts:
        _contexts[key] = _object_cache_context(cc, flags, compiler)
    return _contexts[key]


def _object_cache_context(cc, flags, compiler):
    # All generated units include only these project headers. Hash the effective
    # preprocessing environment, including libc and compiler headers.
    source = b'#include "module_abi.h"\n#include "cpu_helpers.c"\n'
    query = [*flags, '-E', '-P', '-x', 'c', '-']
    if compiler.get('units'):
        headers = subprocess.check_output([*fast_clang_driver(fast_clang(cc)), *query], stderr=subprocess.STDOUT, timeout=30,
                                          creationflags=subprocess.CREATE_NO_WINDOW, input=source)
    else:
        headers = compiler_output(cc, *query, input=source)
    tools = {}
    for name in (() if compiler.get('driver') == 'zig-cc' else ('cc1', 'as')):
        path = os.fsdecode(compiler_output(cc, '-print-prog-name=' + name).strip())
        path = shutil.which(path, path=cc_env(cc)['PATH']) or path
        if os.path.isfile(path):
            tools[name] = module_build.file_hash(path)
    return module_build.digest([compiler, tools, ['<runtime>' if flag == RT else flag for flag in flags],
                                hashlib.sha256(headers).hexdigest()])


def module_compiler_environment(cc, opt, target_win, flags, compiler):
    if is_tcc(cc) or flags:
        return None
    objects = object_cache_context(cc, module_cflags(cc, opt, target_win), compiler)
    if compiler.get('driver') == 'zig-cc':
        return objects  # the driver fingerprint already covers Zig's built-in linker
    inputs = []
    for query in ('-print-prog-name=ld', '-print-libgcc-file-name'):
        path = os.fsdecode(compiler_output(cc, query).strip())
        path = shutil.which(path, path=cc_env(cc)['PATH']) or path
        inputs.append(module_build.file_hash(path) if os.path.isfile(path) else None)
    return module_build.digest([objects, inputs])


def compatible_inputs(saved, expected):
    """Whether a module built from `saved` still serves where `expected` would be built now: equal inputs, or the same ones with or without
    the faster Clang (fast_clang), whose key can't be made again once it is absent or changed. The module was verified with it."""
    if 'code_base' not in expected:   # a module of the high layout runs on every PC, the usual one only where Windows gives its addresses
        saved = {name: value for name, value in saved.items() if name != 'code_base'}
    if saved == expected:
        return True
    was, now = saved.get('compiler'), expected['compiler']
    if not isinstance(was, dict) or not isinstance(now, dict) or now.get('driver') != 'zig-cc' or was.get('units') == now.get('units'):
        return False
    return saved == expected | {'compiler': {k: v for k, v in now.items() if k != 'units'} | ({'units': was['units']} if 'units' in was else {}),
                                'compiler_environment': saved.get('compiler_environment')}


# Modules whose objects still serve in the module built now, by contract: the hash of the headers they were compiled with and their build
# recipe. v0.2.0: since then only the C of the functions with a wait loop changed (codegen.wait_heads, #83), and how the units are compiled.
REUSABLE_OBJECTS = {'0a685050a0cb6c5b65cbc37833636496fd60e224dd9b2901ed0f3f43c06a42cb': (
    '6fb1f4f13ef003cd9c7d3638b730eb8ba2946ec04103d0a09981375262f8c6c5', '4a892e95c919ef60454e6536271579c3e915bbc6e336f87a523b6b82550ec6cf')}
OBJECT_HEADERS = ('runtime/cpu.h', 'runtime/cpu_helpers.c', 'runtime/cpu_fpinl.h', 'runtime/module_abi.h')


def reusable_objects(saved, cache):
    """The object cache key of an installed module of an older contract whose objects can be linked into the new one, None otherwise.
    An object is still taken by the hash of its C file only: a unit that changed is compiled."""
    try:
        inputs = saved['inputs']
        headers, recipe = REUSABLE_OBJECTS[inputs['contract']]
        if (inputs['options']['recipe'] == recipe and inputs['compiler']['driver'] == 'zig-cc' and inputs['chunk'] == DEFAULT_CHUNK
                and inputs['contract'] != module_build.runtime_contract() and module_build.source_hash(OBJECT_HEADERS) == headers
                and sum(1 for _ in Path(cache).glob('*.o')) >= 500):
            return inputs['compiler_environment']
    except (KeyError, TypeError, OSError):
        pass
    return None


def installed_objects(cache, target_win, game, compiler):
    """(key, entry points) of the installed module next to `cache` (<install>/Orbitals_build/objects-v1) when its objects can be reused
    for this game and compiler. Its own entry points: other ones move the units' limits and change nearly all of them."""
    if not cache:
        return None, None
    saved = module_build.read_manifest(Path(cache).parent.parent / ('Orbitals_code.dll' if target_win else 'Orbitals_code.so'))
    key = reusable_objects(saved, cache) if saved else None
    if (not key or saved['inputs'].get('code_base', LOW_CODE) != nxloader.CODE_BASE
            or saved['inputs'].get('game') != game or saved['inputs']['options'].get('target') != ('win64' if target_win else 'linux')
            or saved['inputs']['compiler'].get('driver_sha256') != compiler.get('driver_sha256')):
        return None, None
    return key, saved['inputs']['hints']


def available_memory():
    """bytes of RAM the system can give without paging (Windows: ullAvailPhys, Linux: MemAvailable), None when unknown"""
    try:
        if os.name == 'nt':
            import ctypes

            class MemoryStatus(ctypes.Structure):
                _fields_ = [('length', ctypes.c_uint32), ('load', ctypes.c_uint32)] + [(n, ctypes.c_uint64) for n in
                            ('total', 'available', 'pt', 'pa', 'vt', 'va', 'ex')]
            m = MemoryStatus(); m.length = ctypes.sizeof(m)
            return m.available if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)) else None
        with open('/proc/meminfo', encoding='ascii') as f:
            for line in f:
                if line.startswith('MemAvailable:'):
                    return int(line.split()[1]) * 1024
    except (OSError, ValueError, AttributeError):
        pass
    return None


class MemoryGate:
    """How many compilers run at once: as many as there are jobs while the system keeps `floor` bytes of RAM available, one at least (so
    the build always moves on). Read again before every start, so the count follows the RAM both ways: a browser closed during a long
    build gives its room to more compilers (#84: the count used to be fixed from the RAM free when the installation started).
    A Clang job holds about 0.4-0.5 GB resident (i7-14650HX, 16 jobs, game 1.0.5) and takes a few seconds to get there: a job that
    just started counts for JOB bytes it has not taken yet. The state is shared by every gate of the process.
    SWR_COMPILE_MEM_FLOOR_MB=0 turns it off."""
    JOB = 512 * 2**20
    RAMP = 3.0
    cond = threading.Condition()
    running = 0
    limit = None        # after a compiler failed and its unit was compiled again: half as many as were running
    starts = []
    told = 0.0

    def __init__(self, say, floor=None):
        mb = os.environ.get('SWR_COMPILE_MEM_FLOOR_MB', '')
        self.floor = (int(mb) if mb.isdigit() else 2048) * 2**20 if floor is None else floor
        self.waits = 0; self.say = say

    @classmethod
    def failed(cls):
        """A compiler ended badly where the same command through zig may pass: most likely out of memory."""
        with cls.cond:
            cls.limit = max(1, min(cls.limit or cls.running, cls.running) // 2)

    def __enter__(self):
        cls = MemoryGate
        with cls.cond:
            while self.floor and cls.running:
                now = time.monotonic()
                cls.starts[:] = [t for t in cls.starts if now - t < self.RAMP]
                avail = available_memory()
                if (avail is None or avail - len(cls.starts) * self.JOB >= self.floor) and (cls.limit is None or cls.running < cls.limit):
                    break
                # Starts that wait only for the last ones to take their memory are not worth a word
                if avail is not None and avail < self.floor + self.JOB and now - cls.told > 15:
                    cls.told = now
                    self.say('  low memory (%.1f GB available): %d compilers at once' % (avail / 2**30, cls.running))
                self.waits += 1
                cls.cond.wait(timeout=0.5)
            cls.running += 1
            cls.starts.append(time.monotonic())

    def __exit__(self, *exc):
        cls = MemoryGate
        with cls.cond:
            cls.running -= 1; cls.cond.notify_all()


def compile_jobs(jobs):
    """--jobs, or the launcher's SWR_COMPILE_JOBS: the processor's count, for the game's units alone (MemoryGate follows the RAM)."""
    value = os.environ.get('SWR_COMPILE_JOBS', '')
    return max(jobs, min(64, int(value))) if value.isdigit() else jobs


def overlap_jobs(jobs, available):
    """Compilers to run while the C is generated: the processors the generator's own processes leave. 0: too few or too little RAM."""
    if available is None or jobs < 4 or available < 6 * 2**30:
        return 0
    return max(1, jobs - emission_workers(jobs, 1000, available))


@contextmanager
def overlap_codegen(cc, opt, build, target_win, jobs, say, object_cache, enabled, installed=None):
    """Compile each unit as soon as it is written, the largest waiting first, into the content-addressed object cache. compile_all then
    checks every key again and determines the exact link order; a unit that failed here is compiled, and reported, by it."""
    count = overlap_jobs(jobs, available_memory()) if enabled else 0
    if not count:
        yield
        return
    compiler = compiler_identity(cc)
    cond = threading.Condition()
    waiting = []
    state = SimpleNamespace(allowed=count, active=0, done=0, seen=0, closed=False)
    started = time.time()

    def ready(path):
        with cond:
            heapq.heappush(waiting, (-os.path.getsize(path), str(path)))
            state.seen += 1
            cond.notify()

    def work():
        while True:
            with cond:
                while not (waiting and state.active < state.allowed):
                    if state.closed and not waiting:
                        return
                    cond.wait()
                path = heapq.heappop(waiting)[1]
                state.active += 1
            try:
                compile_all([path], cc, opt, build, target_win, 1, lambda text: say(text) if 'low memory' in text else None,
                            object_cache=object_cache, compiler=compiler, installed=installed)
            except (SystemExit, OSError, subprocess.SubprocessError):
                pass
            with cond:
                state.active -= 1
                state.done += 1
                if state.closed and state.done % 10 == 0:
                    say('  compiled %d/%d (%.0fs, 0 reused)' % (state.done, state.seen, time.time() - started))
                cond.notify_all()

    threads = [threading.Thread(target=work, daemon=True) for _ in range(jobs)]
    for thread in threads:
        thread.start()
    token = _unit_ready.set(ready)
    try:
        yield
    except BaseException:
        waiting.clear()
        raise
    finally:
        _unit_ready.reset(token)
        with cond:
            state.closed = True
            state.allowed = jobs     # the generator's processes are gone
            early = state.done
            cond.notify_all()
        for thread in threads:
            thread.join()
    say('Early object cache: %d units compiled during C generation, %d in all (%.0fs)' % (early, state.done, time.time() - started))


def compile_all(files, cc, opt, outdir, target_win, jobs, say, extra_flags=(), *, object_cache=None, compiler=None,
                installed=None):
    # installed: the key of an installed module whose objects also serve (reusable_objects)
    flags = module_cflags(cc, opt, target_win, extra_flags)
    # Custom switches can inject inputs outside the standard header set (e.g.
    # response files or plugins), and -march=native depends on the current CPU.
    cacheable = not is_tcc(cc) and not extra_flags and compiler is not None
    cache = Path(object_cache or Path(outdir) / 'objects-v1') if cacheable else None
    if cache:
        cache.mkdir(parents=True, exist_ok=True)
    context = object_cache_context(cc, flags, compiler) if cache else None
    t0 = time.time()
    gate = MemoryGate(say)

    def one(src):
        path = Path(src).resolve()
        if cache:
            source = module_build.file_hash(path)
            for known in (installed, context):
                if known:
                    obj = cache / (module_build.digest([known, path.name, source]) + '.o')
                    if obj.is_file() and obj.stat().st_size:
                        return obj, None, True
        else:
            obj = path.with_suffix('.o')
        fd, tmp = tempfile.mkstemp(suffix='.o', dir=obj.parent)
        os.close(fd)
        try:
            stable_path = [] if is_tcc(cc) else ['-ffile-prefix-map=%s=.' % path.parent]
            with gate:
                err = run_cc([cc, *flags, *stable_path, '-c', str(path), '-o', tmp], cc)
            if err is None:
                replace_retry(tmp, obj)
            return obj, err, False
        finally:
            Path(tmp).unlink(missing_ok=True)

    # The largest files first (#62): one that starts late runs alone at the end while the other jobs sit idle. Measured on
    # Orbitals' 1043 files, 0.4 % less wall time with 6 jobs, 1.8 % with 16, 2.8 % with 32 (file size predicts the compile time
    # as well as a per-function estimate did). Only the order of the work changes: the objects keep the files' order for the link.
    order = sorted(range(len(files)), key=lambda i: -os.path.getsize(files[i]))
    objs, hits = [None] * len(files), 0
    with ThreadPoolExecutor(max_workers=jobs) as ex:
        for n, (i, (obj, err, reused)) in enumerate(zip(order, ex.map(lambda i: one(files[i]), order)), 1):
            if err:
                ex.shutdown(cancel_futures=True)
                raise SystemExit('Compilation failed:\n' + err[-4000:])
            objs[i] = obj
            hits += reused
            if n % 10 == 0 or n == len(files):
                say('  compiled %d/%d (%.0fs, %d reused)' % (n, len(files), time.time() - t0, hits))
    if gate.waits:
        say('  waited for memory %d times' % gate.waits)
    say('Object cache: %d reused, %d compiled (%.2fs)' % (hits, len(files) - hits, time.time() - t0))
    return objs


def link_module(objs, cc, out, target_win, say):
    # big games have hundreds of objects and windows caps command lines at ~32K, so use an @rsp file
    # (gcc and tcc both take it) with short relative names
    out = os.path.abspath(out)
    if os.path.isfile(cc): cc = os.path.abspath(cc)
    with tempfile.TemporaryDirectory(dir=os.path.dirname(out), prefix='.link-') as work:
        rsp = Path(work) / 'objects.rsp'
        names = []
        for obj in objs:
            try:
                name = os.path.relpath(obj, work)
            except ValueError:  # an explicitly configured cache on a different Windows drive
                name = os.path.abspath(obj)
            names.append('"%s"\n' % Path(name).as_posix().replace('"', '\\"'))
        rsp.write_text(''.join(names), encoding='utf-8')
        cmd = [cc, '-shared', '-o', out, '@objects.rsp', *module_ldflags(cc, target_win)]
        err = run_cc(cmd, cc, cwd=work)
    if err: raise SystemExit('Linking failed:\n' + err[-4000:])
    if is_tcc(cc):
        # tcc also writes an export list next to the dll that nothing uses
        d = os.path.splitext(out)[0] + '.def'
        if os.path.isfile(d): os.remove(d)
        if not target_win: elf_stack_not_exec(out)


def elf_stack_not_exec(path):
    """tcc 0.9.27 writes no PT_GNU_STACK, so the loader thinks the library needs an executable stack
    and glibc 2.41+ refuses to dlopen it. we append a copy of the program headers plus a
    read/write PT_GNU_STACK at the end of the file and point the ELF header there, glibc copies
    program headers that no segment maps"""
    with open(path, 'r+b') as f:
        h = f.read(64)
        if h[:4] != b'\x7fELF' or h[4] != 2: return
        phoff, = struct.unpack_from('<Q', h, 32)
        phentsize, phnum = struct.unpack_from('<HH', h, 54)
        f.seek(phoff)
        ph = f.read(phentsize * phnum)
        types = [struct.unpack_from('<I', ph, i * phentsize)[0] for i in range(phnum)]
        # already there, or a PT_PHDR that would point at the old copy
        if 0x6474e551 in types or 6 in types: return
        end = f.seek(0, 2)
        pad = -end % 8
        f.write(bytes(1) * pad + ph + struct.pack('<IIQQQQQQ', 0x6474e551, 6, 0, 0, 0, 0, 0, 16))
        f.seek(32)
        f.write(struct.pack('<Q', end + pad))
        f.seek(56)
        f.write(struct.pack('<H', phnum + 1))


def runtime_path(target_win, backend):
    return os.path.join(HERE, 'bin', 'runtime_%s_%s%s' % ('win64' if target_win else 'linux', backend,
                                                           '.exe' if target_win else ''))


def release_id():
    """'<VERSION> <commit>': VERSION beside this script, the commit from git, else from a COMMIT file (source archives), else 'unknown'."""
    import re as _re, subprocess as _sp
    def read(name):
        try:
            with open(os.path.join(HERE, name), encoding='utf-8') as f:
                return f.read().strip()
        except OSError:
            return ''
    if os.environ.get('SWR_RELEASE'):   # set by whoever builds a release binary from another checkout of the same tree
        return _re.sub(r'[^\w.\- ]', '', os.environ['SWR_RELEASE'])[:80]
    commit = ''
    try:
        r = _sp.run(['git', '-C', HERE, 'rev-parse', '--short=12', 'HEAD'], stdout=_sp.PIPE, stderr=_sp.DEVNULL, timeout=10)
        if r.returncode == 0:
            commit = r.stdout.decode('ascii', 'replace').strip()
            d = _sp.run(['git', '-C', HERE, 'status', '--porcelain', '--untracked-files=no'], stdout=_sp.PIPE, stderr=_sp.DEVNULL, timeout=20)
            if d.returncode == 0 and d.stdout.strip():
                commit += '-modified'
    except (OSError, _sp.SubprocessError):
        pass
    commit = commit or read('COMMIT') or 'unknown'
    rid = '%s %s' % (read('VERSION') or 'dev', commit)
    return _re.sub(r'[^\w.\- ]', '', rid)[:80]


def app_icon(cc, out):
    """the icon as an object to link, with the windres beside the compiler; without one Windows shows its default icon"""
    cc = os.path.abspath(shutil.which(cc) or cc)   # windres runs in runtime/ and hands the compiler's path to cmd.exe
    head, name = os.path.split(cc)
    windres = shutil.which(os.path.join(head, re.sub(r'(?i)(gcc|g\+\+|cc)(\.exe)?$', 'windres', name))) or shutil.which('windres')
    if not windres or not os.path.isfile(os.path.join(HERE, 'launcher', 'assets', 'orbitals.ico')): return False
    return not subprocess.run([windres, '--preprocessor=' + cc, '--preprocessor-arg=-E', '--preprocessor-arg=-xc-header', 'app_icon.rc', os.path.abspath(out)], cwd=RT).returncode


def build_runtime(cc, out, target_win, backend, say, opt='2'):
    if is_tcc(cc):
        # bcn, SPIRV-Cross and OpenH264 are C++
        raise SystemExit('TCC cannot build the runtime: build it once with GCC (--build-runtime --cc gcc), '
                         'or use the prebuilt one from the release (%s).' % os.path.relpath(runtime_path(target_win, backend), HERE))
    gl = backend != 'headless'
    extra = ['gpu_gl', 'gl_load', 'shader', 'shader_proc', 'astc', 'glq', 'glq_gen'] if gl else ['gpu_nogl', 'shader_proc']
    srcs = [os.path.join(RT, s + '.c') for s in RUNTIME_SRC + extra] + [os.path.join(RT, 'backend_%s.c' % backend), os.path.join(RT, 'entry.c')]
    if gl: srcs += [os.path.join(RT, 'bcn', 'bcn.cpp'), os.path.join(RT, 'bcn', 'bcdec.cpp')]
    # LSFG (uses the user's Lossless.dll), desktop GL only
    spvc = None
    if gl and backend in ('win32', 'x11'):
        spvc = os.path.join(RT, 'spvc', 'win' if target_win else 'lin', 'libspvc.a')
        if os.path.isfile(spvc): srcs += [os.path.join(RT, 'lsfg.c'), os.path.join(RT, 'lsfg_spvc.cpp')]
        else: spvc = None
    if gl and not spvc: srcs += [os.path.join(RT, 'lsfg_stub.c')]
    # renderer=vulkan: Eden's video_core (GPL-3.0) when runtime/edenvk/<os>/libedenvk.a is built (runtime/edenvk/build_lib.py)
    evk = os.path.join(RT, 'edenvk', 'win' if target_win else 'lin')
    evk_libs = [os.path.join(evk, 'libedenvk.a'), os.path.join(evk, 'libsirit.a')]
    edenvk = gl and backend in ('win32', 'x11') and all(os.path.isfile(x) for x in evk_libs) and not os.environ.get('SWR_NO_EDENVK')
    if not edenvk: srcs += [os.path.join(RT, 'edenvk_stub.c')]
    if target_win and backend == 'win32':
        srcs += [os.path.join(RT, name) for name in ('rec_win32.c', 'gamepad_win32.c')]
    # NVDEC/VIC video: link OpenH264 (BSD) statically if we have it for this target
    oh = os.path.join(RT, 'oh264', 'win' if target_win else 'lin')
    h264_libs = [os.path.join(oh, 'libdecoder.a'), os.path.join(oh, 'libcommon.a')]
    if not all(os.path.isfile(lib) for lib in h264_libs):
        h264_libs = [os.path.join(oh, 'libopenh264.a')]
    h264 = all(os.path.isfile(lib) for lib in h264_libs) and backend in ('win32', 'x11', 'headless')
    srcs += [os.path.join(RT, 'host1x.c')]
    if not target_win: srcs += [os.path.join(RT, 'glibc_compat.c')]   # runs on glibc 2.34+ (Ubuntu 22.04, Debian 12)
    # hwopus: libopus (BSD), same rule as OpenH264
    op = os.path.join(RT, 'opus', 'win' if target_win else 'lin')
    opus_libs = []
    if backend in ('win32', 'x11', 'headless'):
        archived_opus = os.path.join(op, 'libopus.a')
        if os.path.isfile(archived_opus):
            opus_libs = [archived_opus]
        elif not target_win and shutil.which('pkg-config'):
            result = subprocess.run(['pkg-config', '--libs', 'opus'], capture_output=True, text=True)
            if result.returncode == 0:
                opus_libs = shlex.split(result.stdout)
    # VP9 WebM movies: indexed from RomFS and decoded with libvpx (BSD), linked when runtime/vp9/<os>/libvpx.a exists
    vp = os.path.join(RT, 'vp9', 'win' if target_win else 'lin')
    vp9 = os.path.isfile(os.path.join(vp, 'libvpx.a')) and backend in ('win32', 'x11', 'headless')
    cmd = [cc] + ([] if target_win else ['-std=gnu17']) + ([] if is_tcc(cc) else ['-ffile-prefix-map=' + HERE + '=.']) + ['-O' + opt, '-w', '-fno-strict-aliasing', '-Wl,-S', '-I', RT, '-I', os.path.join(RT, 'bcn'), '-I', os.path.join(RT, 'spvc'), '-I', os.path.join(RT, 'oh264', 'include'), '-I', os.path.join(RT, 'opus', 'include')] + srcs + ['-o', out]
    cmd += os.environ.get('RT_EXTRA', '').split()
    cmd += os.environ.get('RT_LINK_EXTRA', '').split()
    cmd += ['-DSWR_RELEASE="%s"' % release_id()]   # the log's first line (bug reports): the release and the commit it was built from
    cmd += ['-DSWR_CODE_CONTRACT="%s"' % module_build.runtime_contract()]
    if target_win and backend == 'win32': cmd += ['-DSWR_RECORD_AUDIO']
    if not h264: cmd += ['-DSWR_NO_H264']
    if not opus_libs: cmd += ['-DSWR_NO_OPUS']
    if vp9: cmd += ['-DSWR_HAVE_VP9', '-I', os.path.join(RT, 'vp9', 'include')]
    if spvc: cmd += [spvc]
    # renderer=vulkan: the NVN layer (runtime/nvn, built by tools/build_nvn.py)
    nvn_lib = os.path.join(HERE, 'build', 'nvn', 'libnvn.a')
    if target_win and backend == 'win32' and os.path.isfile(nvn_lib) and not os.environ.get('SWR_NO_NVN'): cmd += ['-DSWR_HAVE_NVN', nvn_lib, '-lbcrypt', '-luuid']
    nvn_lin = os.path.join(HERE, 'build', 'nvn_lin', 'libnvn.a')   # tools/build_nvn.py --linux
    if not target_win and backend == 'x11' and os.path.isfile(nvn_lin) and not os.environ.get('SWR_NO_NVN'): cmd += ['-DSWR_HAVE_NVN', nvn_lin, '-ldl', '-lpthread']
    if h264: cmd += h264_libs
    cmd += opus_libs
    if vp9: cmd += [os.path.join(vp, 'libvpx.a')]
    if edenvk: cmd += evk_libs + (['-luuid', '-lole32', '-lshell32', '-lntdll'] if target_win else [])
    if gl or h264 or edenvk:
        # static on Linux too, so the runtime doesn't depend on the libstdc++ version of the distro
        cmd += ['-lstdc++'] if target_win else ['-Wl,-Bstatic', '-lstdc++', '-Wl,-Bdynamic', '-static-libgcc']
    cmd += [os.path.join(RT, 'native_lan.c'), os.path.join(RT, 'lan_link.c')]
    if target_win:
        cmd += ['-lws2_32', '-lbcrypt']
        cmd += ['-static', '-lgdi32', '-lwinmm', '-luser32', '-lopengl32', '-lcomdlg32', '-lshell32', '-mwindows' if backend == 'win32' else '-mconsole']
        if backend == 'win32': cmd += ['-lmfplat', '-lmfreadwrite', '-lmfuuid', '-lole32']
    else:
        cmd += ['-lpthread', '-ldl', '-lm', '-rdynamic']
        if backend == 'x11': cmd += ['-lX11', '-lGL']
    icon = out + '.icon.o'
    if target_win and backend == 'win32' and app_icon(cc, icon): cmd += [icon]
    err = run_cc(cmd, cc)
    if os.path.isfile(icon): os.remove(icon)
    if err: raise SystemExit('Runtime build failed:\n' + err[-4000:])


def sync_tree(src, dst):
    """copy the files that are new or changed (size or time); copy2 keeps the time for the next check"""
    # ROMFS trees can contain many large files. On Linux, let rsync compare and
    # transfer only changed files instead of opening and copying each one here.
    rsync = shutil.which('rsync') if sys.platform.startswith('linux') else None
    if rsync:
        os.makedirs(dst, exist_ok=True)
        cmd = [rsync, '-rlt', '--modify-window=2', '--itemize-changes',
               '--out-format=%i', '--', os.path.join(os.path.abspath(src), ''),
               os.path.join(os.path.abspath(dst), '')]
        result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                text=True, errors='replace')
        if result.returncode:
            detail = result.stderr.strip() or 'no error details'
            raise RuntimeError('rsync failed while copying ROMFS: ' + detail)
        # Itemized regular files and symlinks count as copied entries; directory
        # creation lines do not.
        return sum(line.startswith(('>f', '<f', '>L', '<L', 'cL'))
                   for line in result.stdout.splitlines())

    # Keep the portable path for Windows and Linux installs without rsync.
    copied = 0
    for root, dirs, names in os.walk(src):
        droot = os.path.join(dst, os.path.relpath(root, src))
        os.makedirs(droot, exist_ok=True)
        for n in names:
            s = os.path.join(root, n); d = os.path.join(droot, n)
            ss = os.stat(s)
            try:
                ds = os.stat(d)
                if ds.st_size == ss.st_size and abs(ds.st_mtime - ss.st_mtime) < 2: continue
            except OSError:
                pass
            shutil.copy2(s, d); copied += 1
    return copied


def copy_data(mods, npdm, romfs, entry, datadir, say):
    ex = os.path.join(datadir, 'exefs'); os.makedirs(ex, exist_ok=True)
    if os.path.isfile(entry) and entry.lower().endswith('.nro'):
        shutil.copyfile(entry, os.path.join(ex, 'main.nro'))
        if isinstance(romfs, (bytes, bytearray)):
            with open(os.path.join(datadir, 'romfs.bin'), 'wb') as fo: fo.write(romfs)
        # icon and title for the tool
        for which, name in ((0, 'icon.jpg'), (1, 'control.nacp')):
            blob = nxloader.nro_asset(mods[0], which)
            if blob: open(os.path.join(datadir, name), 'wb').write(blob)
        return
    # compare contents, not sizes: after a game update main.npdm (and sometimes an NSO) keeps its
    # size, and the runtime refuses an NSO whose build id differs from the recompiled one
    src = nxloader.find_exefs(entry)
    if os.path.normcase(os.path.realpath(src)) != os.path.normcase(os.path.realpath(ex)):
        for n in os.listdir(src):
            s = os.path.join(src, n); d = os.path.join(ex, n)
            if os.path.isfile(s) and not (os.path.isfile(d) and filecmp.cmp(s, d, shallow=False)):
                shutil.copyfile(s, d)
    # icon and title for the tool, if the dump has the control data (control/ or next to exefs/)
    root = os.path.dirname(os.path.normpath(src))
    for d in (root, os.path.join(root, 'control')):
        for name in ('control.nacp', 'icon_AmericanEnglish.dat', 'icon.jpg', 'icon.png'):
            s = os.path.join(d, name)
            if os.path.isfile(s): shutil.copyfile(s, os.path.join(datadir, name))
    if isinstance(romfs, str):
        dst = os.path.join(datadir, 'romfs')
        if os.path.normcase(os.path.realpath(romfs)) != os.path.normcase(os.path.realpath(dst)):
            first = not os.path.exists(dst)
            if first: say('Copying romfs (may take a while)...')
            if sys.platform.startswith('linux') and not shutil.which('rsync'):
                say('rsync is unavailable; using the built-in ROMFS copy fallback')
            n = sync_tree(romfs, dst)
            if n and not first: say('romfs: %d changed files copied' % n)


def check_writable(*paths):
    # a running game locks its exe and dll: say so before spending minutes compiling
    for p in paths:
        if os.path.exists(p):
            try:
                with open(p, 'ab'): pass
            except OSError:
                raise SystemExit('%s is in use. Close the game and try again.' % p)


INI = """; %(title)s - SwitchRecomp settings
; This file is rewritten (organized, with every option explained) the first time the game starts.
[Display]
language=1
"""


def main():
    ap = argparse.ArgumentParser(description='Recompiles a Switch game into a native executable.')
    ap.add_argument('input', nargs='?', help='game folder (exefs/ + romfs/) or .nro file')
    ap.add_argument('-o', '--out', help='output name (no extension)')
    ap.add_argument('--outdir', help='output folder')
    ap.add_argument('--cc', help='C compiler (gcc, clang, tcc, x86_64-w64-mingw32-gcc)')
    ap.add_argument('-O', default=DEFAULT_OPT, help='optimization level (0-3)')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 4)
    ap.add_argument('--chunk', type=int, default=DEFAULT_CHUNK, help='instructions per C file')
    ap.add_argument('--target', choices=['auto', 'win64', 'linux'], default='auto')
    ap.add_argument('--backend', choices=['auto', 'win32', 'x11', 'headless'], default='auto')
    ap.add_argument('--native', action='store_true', help='optimize for THIS processor (-march=native)')
    ap.add_argument('--no-discover', action='store_true', help="don't add the functions found from the executable's own marks (discover_entries)")
    ap.add_argument('--no-build', action='store_true', help='only generate the C code and copy the game data')
    ap.add_argument('--keep-c', action='store_true', help=argparse.SUPPRESS)   # the C is always kept, for rebuilds
    ap.add_argument('--interp-only', action='store_true', help='(diagnostics) no recompilation, everything interpreted')
    ap.add_argument('--runtime', help='use an already built runtime (.exe) instead of building it')
    ap.add_argument('--build-runtime', action='store_true', help='build bin/runtime_<target>_<backend> with GCC and exit')
    ap.add_argument('--check-runtime', metavar='FILE', help='check that a prebuilt runtime matches this generator')
    ap.add_argument('--check-module', action='store_true', help='check a standard Orbitals build against the current inputs')
    ap.add_argument('--object-cache', help='folder for reusable compiled objects')
    ap.add_argument('--no-copy-data', action='store_true', help='leave the installation data and INI untouched')
    ap.add_argument('-q', '--quiet', action='store_true')
    a = ap.parse_args()
    a.jobs = compile_jobs(a.jobs)
    if os.environ.get('SWR_CODE_LAYOUT') == 'high':
        nxloader.CODE_BASE = HIGH_CODE
    say = (lambda m: None) if a.quiet else (lambda m: print(m, flush=True))
    target_win = a.target == 'win64' or (a.target == 'auto' and sys.platform.startswith('win'))
    backend = a.backend if a.backend != 'auto' else ('win32' if target_win else 'x11')
    if a.check_runtime:
        return 0 if module_build.marker_value(a.check_runtime, module_build.RUNTIME_MARKER) == module_build.runtime_contract() else 1
    if a.build_runtime:
        cc = find_cc(a.cc, target_win)
        if not cc: raise SystemExit('C compiler not found: %s' % (a.cc or 'gcc'))
        out = runtime_path(target_win, backend)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        check_writable(out)
        say('Compiling the runtime (%s) with %s...' % (backend, os.path.basename(cc)))
        build_runtime(cc, out, target_win, backend, say, a.O)
        say('Done: %s' % out)
        return
    if not a.input: ap.error('the game folder or .nro file is required')
    # check the compiler first, not after minutes of translation
    cc = None
    if not a.no_build:
        cc = find_cc(a.cc, target_win)
        if not cc: raise SystemExit('C compiler not found: %s' % a.cc if a.cc else 'No C compiler found (gcc, clang or tcc).')
    prebuilt = a.runtime or runtime_path(target_win, backend)
    if not a.no_build and (a.runtime or os.path.isfile(prebuilt)):
        if module_build.marker_value(prebuilt, module_build.RUNTIME_MARKER) != module_build.runtime_contract():
            raise SystemExit('The prebuilt runtime expects different recompiled code. Build the runtime for this kit first.')
    if a.check_module:
        source = Path(a.input)
        outdir = Path(a.outdir or os.getcwd())
        module = outdir / ('Orbitals_code.dll' if target_win else 'Orbitals_code.so')
        saved = module_build.read_manifest(module)
        if not saved:
            return 1
        compiler = compiler_identity(cc)
        flags = extra_cflags(cc, a.native)
        hints = read_hints(outdir / 'Orbitals.hints')
        if not a.no_discover:
            try:
                hints = build_hints(hints, nxloader.load_program(a.input)[0], str(outdir / 'Orbitals.discovered'), say)
            except (ValueError, OSError):
                return 1
        inputs = orbitals_inputs(source / 'exefs', source / 'romfs', hints,
                                 target_win, compiler, flags,
                                 compiler_environment=module_compiler_environment(cc, a.O, target_win, flags, compiler), cc=cc)
        return 0 if compatible_inputs(saved['inputs'], inputs) and module_build.verified_module(module, saved, inputs['contract']) else 1
    say('SwitchRecomp - use your own copy of the game. No games or keys included.')
    try:
        mods, npdm, romfs = nxloader.load_program(a.input)
    except (ValueError, OSError) as e:
        raise SystemExit('Cannot load the game: %s' % e)
    for m in mods:
        say('  %-8s %010X  code %.1f MB  .eh_frame functions %d' % (m.name, m.base, m.text[1] / 1048576.0, len(m.fde)))
    info = nxloader.parse_npdm(npdm)
    # a folder name is used as is ("Game v1.0" must not lose ".0"), a file loses its extension
    src_name = os.path.basename(os.path.normpath(a.input))
    if os.path.isfile(a.input): src_name = os.path.splitext(src_name)[0]
    title = a.out or (info['name'] if info['name'] not in ('Application', '') else None) or src_name
    title = ''.join(ch for ch in title if ch.isalnum() or ch in '-_ ').strip() or 'Game'
    outdir = os.path.abspath(a.outdir or os.getcwd())
    os.makedirs(outdir, exist_ok=True)
    base = os.path.join(outdir, title)
    exe = base + ('.exe' if target_win else '')
    modout = base + ('_code.dll' if target_win else '_code.so')

    if not a.no_build: check_writable(exe, modout)
    hints = read_hints(base + '.hints')
    if hints:
        say('Previous execution hints: %d' % len(hints))
    prog = installed = None
    # SWR_REUSE_INSTALLED=0: Tools > Optimize compiled game, which is there to compile the new entry points
    if (os.environ.get('SWR_REUSE_INSTALLED') != '0' and cc and is_zig(cc) and title == 'Orbitals' and a.chunk == DEFAULT_CHUNK
            and not a.interp_only and not extra_cflags(cc, a.native)):
        installed, entries = installed_objects(a.object_cache, target_win, module_build.game_inputs(
            Path(nxloader.find_exefs(a.input)), Path(romfs) if romfs else None), compiler_identity(cc))
    if installed:
        hints = entries
        say('Reusing the installed game code: only what changed is compiled')
    elif not a.no_discover and not a.interp_only:
        hints, prog = prepare_analysis(hints, mods, base + '.discovered', say)
    inputs = generation_inputs(a.input, title, a.chunk, a.interp_only, hints, romfs)
    if prog is None:
        prog = codegen.Program(mods, shifted(hints))
    if a.interp_only:
        prog.funcs = {}; prog.extra_entries = set()
    else:
        say('Analyzing the code...')
        prog.analyze(say)
        release_analysis_tables(prog)
    build = base + '_build'
    os.makedirs(build, exist_ok=True)
    say('Translating ARM64 to C...')
    overlap = (os.environ.get('SWR_PIPELINE_COMPILE') != '0' and not a.no_build
               and is_zig(cc) and not extra_cflags(cc, a.native))
    with overlap_codegen(cc, a.O, build, target_win, a.jobs, say, a.object_cache, overlap, installed):
        files = gen_module(prog, mods, npdm, build, title, a.chunk, say, a.jobs)
    module_build.write_json(Path(build) / 'generation.json', inputs | {'units': [Path(file).name for file in files]})
    datadir = base + '_data'
    if not a.no_copy_data:
        copy_data(mods, npdm, romfs, a.input, datadir, say)
        if not os.path.exists(base + '.ini'):
            with open(base + '.ini', 'w', encoding='utf-8') as fo: fo.write(INI % {'title': title})
    if a.no_build:
        return
    # The compiler workers only need the generated C files. Release the decoded game first.
    del prog, mods
    say('Compiling with %s (-O%s, %d at a time)...' % (os.path.basename(cc), a.O, a.jobs))
    extra = extra_cflags(cc, a.native)
    compiler = compiler_identity(cc)
    inputs.update(options=module_options(cc, a.O, target_win, extra), compiler=compiler,
                  compiler_environment=module_compiler_environment(cc, a.O, target_win, extra, compiler))
    files.append(module_identity_file(build, inputs))
    objs = compile_all(files, cc, a.O, build, target_win, a.jobs, say, extra,
                       object_cache=a.object_cache, compiler=compiler, installed=installed)
    say('Linking %s ...' % os.path.basename(modout))
    with module_build.staging_directory(outdir, '.recompile-') as work:
        pending_module = Path(work) / Path(modout).name
        pending_exe = Path(work) / Path(exe).name
        link_module(objs, cc, str(pending_module), target_win, say)
        if os.path.isfile(prebuilt):
            shutil.copyfile(prebuilt, pending_exe)
        else:
            say('Compiling the runtime (%s)...' % backend)
            build_runtime(cc, str(pending_exe), target_win, backend, say)
        if not target_win:
            pending_exe.chmod(0o755)
        manifest = {'schema': 1, 'fingerprint': module_build.digest(inputs), 'inputs': inputs,
                    'module_sha256': module_build.file_hash(pending_module)}
        if not module_build.verified_module(pending_module, manifest, inputs['contract']):
            raise SystemExit('The new module is missing its build identity.')
        replace_retry(pending_module, modout)
        if not target_win:
            replace_retry(pending_exe, exe)
        module_build.write_json(module_build.manifest_path(modout), manifest)
        if target_win:
            # Setup can reuse this verified module if Windows blocks publication of the executable.
            replace_retry(pending_exe, exe)
    say('Done: %s' % exe)


if __name__ == '__main__':
    sys.exit(main())
