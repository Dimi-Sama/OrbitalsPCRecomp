# SwitchRecomp - Copyright 2026 MZ Labs
# Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
# Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen.
"""
codegen: analysis -> C.
  - function discovery (.eh_frame, symbols, reloc targets, BL targets, hints)
  - one C function per guest function, gotos between blocks, switch on entry
  - fallback interpreter from the same a64.py templates
  - output split into chunks so they compile in parallel
"""
import array, bisect, re, sys
from pathlib import Path
import a64
from a64 import lit, TABLE

UNCOND = ('b', 'br', 'ret', 'brk')

# The TV resolution option wraps this parser through the runtime dispatch table
# (runtime/orbitals_settings.c). Calls to this entry must reach that table.
# The NSO loader trims the trailing zero padding from build IDs.
ORBITALS_MAIN_BUILD_ID = bytes.fromhex('0f8ef52cf4eee37628f366a539d5d6ad')
ORBITALS_UPDATE_MAIN_BUILD_ID = bytes.fromhex('d6efcc0a51c1c792e1a83d986077ce97')
_ABI_HEADER = (Path(__file__).with_name('runtime') / 'module_abi.h').read_text(encoding='ascii')
_HOOK = {name: int(value, 16) for directive, name, value in
         (line.split() for line in _ABI_HEADER.splitlines() if line.startswith('#define SWR_ORBITALS_'))}
ORBITALS_RES_PARSER = _HOOK['SWR_ORBITALS_PARSE_RES']


# Direct branches to these hooks must use the runtime dispatch table.
DYNAMIC_CALLS = {
    ORBITALS_MAIN_BUILD_ID.hex(): (ORBITALS_RES_PARSER, 0x40c5020, 0x40c5ce0),
    ORBITALS_UPDATE_MAIN_BUILD_ID.hex(): (_HOOK['SWR_ORBITALS_ICON_PROMPT'], _HOOK['SWR_ORBITALS_ICON_LOOKUP']),
}


# C library routines of the SDK that the host runs itself: called at their entry, the whole routine becomes one
# host call. Each is found by its symbol, then must match its size and the sha256 of its instructions, so any other
# build of the routine keeps the plain translation. The guest ABI lets a callee change x3-x17 and the flags, which
# the translated routine does and the host call doesn't. Arm's __memcpy_aarch64(_simd) handle overlap (memmove).
# tests/a64/host_routines_diff.py checks each one against the translated routine. SWR_NO_HOST_ROUTINES=1 turns them off.
HOST_ROUTINES = {
    ('__memcpy_aarch64', 556, 'e38cea22ce887d16'): 'memmove',
    ('__memcpy_aarch64_simd', 432, '944157e042e92152'): 'memmove',
    ('memset', 220, 'f6bf62892b0232b0'): 'memset',
}
HOST_ROUTINE_C = {
    'memmove': '__builtin_memmove(MP(c->x[0]),MP(c->x[1]),c->x[2]);',
    'memset': '__builtin_memset(MP(c->x[0]),(int)(u8)c->x[1],c->x[2]);',
}


def host_routines(mods):
    import hashlib, os
    if os.environ.get('SWR_NO_HOST_ROUTINES'): return {}
    found = {}
    for mod in mods:
        for name, info, shn, val, size in getattr(mod, 'symlist', ()):
            if not shn or (info & 15) != 2 or not mod.in_text(val): continue
            digest = hashlib.sha256(bytes(mod.image[val:val + size])).hexdigest()[:16]
            kind = HOST_ROUTINES.get((name, size, digest))
            if kind: found[mod.base + val] = kind
    return found


def dynamic_call_targets(mods):
    targets = set()
    for mod in mods:
        if getattr(mod, 'name', None) != 'main':
            continue
        for entry in DYNAMIC_CALLS.get(bytes(mod.build_id).rstrip(b'\0').hex(), ()):
            offset, size = mod.text
            if not offset <= entry or entry + 4 > offset + size:
                continue
            if entry == ORBITALS_RES_PARSER and (entry + 8 > offset + size or (
                    mod.word(entry), mod.word(entry + 4)) != (
                        _HOOK['SWR_ORBITALS_PARSE_RES_INSN1'], _HOOK['SWR_ORBITALS_PARSE_RES_INSN2'])):
                continue
            targets.add(mod.base + entry)
    return targets


# ======================================================================= analysis
class Func:
    __slots__ = ('start', 'addrs', 'leaders', 'mod', 'has_br', 'name', 'aset')

    def __init__(self, start, addrs, mod):
        self.start = start; self.addrs = addrs; self.mod = mod
        self.leaders = set(); self.has_br = False; self.name = 'F_%X' % start
        # .eh_frame functions as ranges, a set of every address gets huge on big games
        self.aset = addrs if isinstance(addrs, range) else set(addrs)


_PLAIN = (1, 'x')


class Program:
    def __init__(self, mods, hints=()):
        self.mods = mods
        self.hints = set(hints)
        self.dyn_calls = dynamic_call_targets(mods)
        self.host_routines = host_routines(mods)
        self._lastm = None
        for m in mods:
            m._t0 = m.base + m.text[0]; m._t1 = m._t0 + m.text[1]
            # unpack all of .text in one go
            o = m.text[0]; n = m.text[1] // 4
            m._words = array.array('I', bytes(m.image[o:o + n * 4]))
            if sys.byteorder != 'little': m._words.byteswap()
        # keep only control flow per instruction (1 byte state each); storing the C for everything
        # doesn't fit in RAM for ~100 MB of code
        self.cf = {}              # addr -> (w, branch tuple or None)
        for m in mods: m._st = bytearray(m.text[1] // 4 + 1)   # 0 unseen, 1 plain, 2 in cf

    def mod_of(self, a):
        m = self._lastm   # usually the same module as last call
        if m is not None and m._t0 <= a < m._t1: return m
        for m in self.mods:
            if m._t0 <= a < m._t1:
                self._lastm = m; return m
        return None

    def word(self, a):
        m = self.mod_of(a)
        if not m: return None
        return m._words[(a - m._t0) >> 2]

    def decode(self, a):
        """instruction + its C, only needed at emit time (a64 caches C per encoding)"""
        m = self._lastm
        if m is None or not (m._t0 <= a < m._t1):
            m = self.mod_of(a)
            if not m: return (None, None)
        w = m._words[(a - m._t0) >> 2]
        try:
            res = a64.emit_static(w, a)
        except Exception as e:
            raise RuntimeError('error translating %08X at %X: %s' % (w, a, e))
        return (w, res)

    def decode_cf(self, a):
        """analysis view: (w, branch tuple | None | 'x' for a plain instruction)"""
        m = self._lastm
        if m is None or not (m._t0 <= a < m._t1):
            m = self.mod_of(a)
            if not m: return (None, None)
        i = (a - m._t0) >> 2
        st = m._st; k = st[i]
        if k == 1: return _PLAIN
        if k == 2: return self.cf[a]
        w = m._words[i]
        try:
            res = a64.emit_static(w, a)
        except Exception as e:
            raise RuntimeError('error translating %08X at %X: %s' % (w, a, e))
        if isinstance(res, tuple) or res is None:
            r = (w, res); self.cf[a] = r; st[i] = 2; return r
        st[i] = 1
        return _PLAIN

    # --------------------------------------------------------------------------
    def analyze(self, say=print):
        starts = {}      # addr -> end, None = needs exploring
        for m in self.mods:
            t0 = m.base + m.text[0]; t1 = t0 + m.text[1]
            for s, n in m.fde:
                a = m.base + s
                if t0 <= a < t1 and n > 0 and not a & 3:
                    starts[a] = min(a + n, t1)
            for f in m.funcs:
                starts.setdefault(m.base + f, None)
            for f in m.relptrs:
                starts.setdefault(m.base + f, None)
            starts.setdefault(t0, None)           # entry point
        for h in self.hints:
            if self.mod_of(h): starts.setdefault(h, None)
        # overlapping FDEs: keep the outermost as one function
        funcs = {}
        fde_sorted = sorted((a, e) for a, e in starts.items() if e)
        covered = []          # (start, end) of FDE ranges
        last_end = 0
        for a, e in fde_sorted:
            if a < last_end: continue
            covered.append((a, e)); last_end = e
        cstarts = [x[0] for x in covered]

        def inside_fde(a):
            i = bisect.bisect_right(cstarts, a) - 1
            return i >= 0 and covered[i][0] <= a < covered[i][1], (covered[i] if i >= 0 else None)

        for a, e in covered:
            funcs[a] = Func(a, range(a, e, 4), self.mod_of(a))
        known = set(cstarts) | set(funcs)   # build once, not per explored function
        # seeds with no FDE get explored recursively
        work = [a for a, e in starts.items() if not e]
        extra_entries = set()
        seen_seed = set()
        while work:
            a = work.pop()
            if a in seen_seed or a & 3: continue
            seen_seed.add(a)
            ok, rng = inside_fde(a)
            if ok:
                if a != rng[0]: extra_entries.add(a)
                continue
            if a in funcs or not self.mod_of(a): continue
            addrs = self.explore(a, known, work)
            if addrs: funcs[a] = Func(a, addrs, self.mod_of(a)); known.add(a)
        # BL to unknown targets -> more seeds
        changed = True
        rounds = 0
        pending = list(funcs.values())
        while changed and rounds < 8:
            changed = False; rounds += 1
            new = []; added = []
            for f in pending:
                for x in f.addrs:
                    w, r = self.decode_cf(x)
                    if isinstance(r, tuple) and r[0] in ('bl', 'b', 'bc'):
                        t = r[-1]
                        if isinstance(t, int) and t not in funcs and self.mod_of(t) and t not in seen_seed:
                            if r[0] != 'bl' and t in f.aset: continue
                            ok, rng = inside_fde(t)
                            if ok:
                                if r[0] == 'bl' and t != rng[0]: extra_entries.add(t)
                                continue
                            if r[0] == 'bl': new.append(t)
                            elif t < f.start or t > f.addrs[-1]: new.append(t)
            for a in new:
                if a in funcs or a in seen_seed: continue
                seen_seed.add(a)
                addrs = self.explore(a, known, None)
                if addrs:
                    nf = Func(a, addrs, self.mod_of(a)); funcs[a] = nf; known.add(a); added.append(nf); changed = True
            pending = added
        self.funcs = funcs
        self.extra_entries = extra_entries
        self.compute_leaders()
        ni = sum(len(f.addrs) for f in funcs.values())
        say('Functions: %d  instructions: %d' % (len(funcs), ni))
        return funcs

    def explore(self, a, stops, work):
        """walk from a, stopping at other known functions"""
        seen = set(); todo = [a]
        while todo and len(seen) <= 200000:     # runaway walk into data: stop for good, not per branch
            x = todo.pop()
            while True:
                if x in seen or (x != a and x in stops): break
                w, r = self.decode_cf(x)
                if w is None: break
                seen.add(x)
                if r is None: break
                if isinstance(r, tuple):
                    k = r[0]
                    if k == 'bc':
                        t = r[2]
                        if self.mod_of(t): todo.append(t)
                    elif k == 'b':
                        t = r[1]
                        if self.mod_of(t) and t not in stops and abs(t - a) < 0x100000: todo.append(t)
                        break
                    elif k in ('br', 'ret', 'brk'):
                        break
                    elif k == 'bl':
                        if work is not None and self.mod_of(r[1]): work.append(r[1])
                x += 4
                if len(seen) > 200000: break
        return sorted(seen)

    def compute_leaders(self):
        entry_points = sorted(self.extra_entries | self.hints)
        for f in self.funcs.values():
            s = f.aset
            L = {f.start}
            prev_term = False
            for x in f.addrs:
                if prev_term: L.add(x)
                w, r = self.decode_cf(x)
                prev_term = False
                if isinstance(r, tuple):
                    k = r[0]
                    if k in ('b', 'bc'):
                        t = r[-1]
                        if t in s: L.add(t)
                    if k in ('bl', 'blr'): L.add(x + 4)
                    if k in UNCOND: prev_term = True
                    if k == 'br': f.has_br = True
                elif r is None:
                    prev_term = True
            first = bisect.bisect_left(entry_points, f.addrs[0])
            end = bisect.bisect_right(entry_points, f.addrs[-1], first)
            L.update(e for e in entry_points[first:end] if e in s)
            f.leaders = {x for x in L if x in s}


# ======================================================================= emit
def fix_undef(code, pc, w):
    if 'UNDEF()' not in code: return code
    return code.replace('UNDEF()', 'c->rt->undef(c,%s,%s)' % (lit(pc), lit(w)))


# Flags in local variables: from a compare (SUBS / ADDS / ANDS and their aliases CMP / CMN / TST, FCMP, MSR NZCV) on, the
# straight-line instructions after it keep the flags in SwrFlags on the stack (registers, once compiled) instead of
# c->n / z / cf / vf, and store them back only where control leaves while they may still be read.
# "Can read" is decided on the C of each instruction: one naming a flag, or handing the CPU to any helper but the flag setters
# and the neutral helpers below, reads them; so do calls, returns, indirect branches and anything outside the function. Only
# when every path from an exit meets a flag setter first, within FLAG_SCAN instructions, are the flags dead there.
# SWR_NO_FUSED_FLAGS=1 turns it off.
_FLAG_FIELDS = ('c->n', 'c->z', 'c->cf', 'c->vf')
_FLAG_SETTER = re.compile(r'\b(subs64|subs32|adds64|adds32|logic64|logic32|fcmp_|set_nzcv)\(c,')
_FLAG_NEUTRAL = re.compile(r'\b(v_fmla32|v_qdmulh16)\(c,')   # runtime/cpu.h helpers that take the CPU but never touch n/z/cf/vf
_CPU_ARG = re.compile(r'[(,]\s*c\s*[,)]')
FLAG_SCAN = 64
_lru = __import__('functools').lru_cache


# flag_use, local_flags and flags_dead run for every instruction (fused_flags): memoized, byte-identical C (game 1.0.5,
# i7-14650HX: "Translating ARM64 to C" 594 -> 435 s with register and flag locals, the 1,029 units unchanged)
@_lru(maxsize=1 << 18)
def flag_use(code):
    """'set' (sets all four flags, reads none), 'none' (leaves them alone) or 'read' (may read them)"""
    if any(name in code for name in _FLAG_FIELDS): return 'read'
    setters = _FLAG_SETTER.findall(code)
    if _CPU_ARG.search(_FLAG_SETTER.sub('', _FLAG_NEUTRAL.sub('', code))) or len(setters) > 1: return 'read'
    return 'set' if setters else 'none'


def flags_dead(prog, start, sset, memo=None):
    """whether the flags at start are written before anything could read them, on every path (memo: one dict per function)"""
    if memo is not None:
        hit = memo.get(start)
        if hit is None: hit = memo[start] = flags_dead(prog, start, sset)
        return hit
    todo = [start]; seen = set()
    while todo:
        a = todo.pop()
        if a in seen: continue
        seen.add(a)
        if len(seen) > FLAG_SCAN or a not in sset: return False
        w, r = prog.decode(a)
        if w is None or r is None: return False
        if isinstance(r, str):
            use = flag_use(r)
            if use == 'read': return False
            if use == 'none': todo.append(a + 4)
            continue
        if r[0] == 'b': todo.append(r[1])
        elif r[0] == 'bc':
            if any(name in r[1] for name in _FLAG_FIELDS): return False
            todo.append(r[2])
            if r[1] != '1': todo.append(a + 4)
        else: return False   # calls, returns, indirect branches, supervisor calls, breakpoints
    return True


FLAG_REGION = 16
_FLAG_STORE = 'c->n=f_.n; c->z=f_.z; c->cf=f_.cf; c->vf=f_.vf;'


_FLAG_NAME = re.compile(r'c->(n|z|cf|vf)\b')


@_lru(maxsize=1 << 18)
def local_flags(code):
    """the C of one instruction with the flags in f_: setters write it (subs32_f, fcmp_f, ...), names read it"""
    code = _FLAG_SETTER.sub(lambda m: m.group(1) + '_f(&f_,', code)
    return _FLAG_NAME.sub(lambda m: 'f_.' + m.group(1), code)


def fused_flags(prog, s, i, L, sset, memo=None):
    """(C, instructions taken) for the setter at s[i] and what follows it in straight line, with no label between them, with
    the flags in f_ throughout: readers (CSEL, CCMP, B.cond, ...) read it, later setters write it. Where control leaves (a
    conditional branch's target, the instruction after the last one taken) f_ goes back to c->n/z/cf/vf unless the flags are
    dead there, so c holds the same flags as the plain translation wherever they can be read. Taken only when at least one
    exit drops that store; None otherwise"""
    if _FUSE_OFF or i + 1 >= len(s): return None
    w, r = prog.decode(s[i])
    if not isinstance(r, str) or flag_use(r) != 'set': return None
    parts = [local_flags(r)]
    last = None   # index in s of the last instruction that touches the flags, parts up to it, dead exits up to it
    dead = 0
    j = i + 1
    while j < len(s) and j - i <= FLAG_REGION and s[j] == s[j - 1] + 4 and s[j] not in L:
        w, r = prog.decode(s[j])
        if w is None or r is None: break
        if isinstance(r, str):
            if 'UNDEF' in r: break
            code = local_flags(r)
            if _CPU_ARG.search(_FLAG_NEUTRAL.sub('', code)): break   # a helper that may see the flags in c
            parts.append(code)
            if code == r: j += 1; continue   # leaves the flags alone
        elif r[0] == 'bc' and r[1] != '1' and r[2] in sset and not _CPU_ARG.search(r[1]):
            if flags_dead(prog, r[2], sset, memo):
                parts.append('if(%s) goto L_%X;' % (local_flags(r[1]), r[2])); dead += 1
            else:
                parts.append('if(%s){ %s goto L_%X; }' % (local_flags(r[1]), _FLAG_STORE, r[2]))
        else: break
        last = (j, len(parts), dead); j += 1
    if last is None: return None
    j, n, dead = last
    if s[j] + 4 not in sset: return None
    parts = parts[:n]
    if flags_dead(prog, s[j] + 4, sset, memo): dead += 1
    else: parts.append(_FLAG_STORE)
    if not dead: return None
    return ' { SwrFlags f_; %s }' % ' '.join(parts), j - i + 1


_FUSE_OFF = bool(__import__('os').environ.get('SWR_NO_FUSED_FLAGS'))


# ======================================================================= register locals
# Guest registers in C locals (idea from LAS Recomp / TotK / MKW recomp `recomp/regs.py`, MIT, written again for our C):
# a function copies the REG_LOCALS registers it names most into locals at entry and works on those; it syncs with the
# CPU only where something else may read or write them. Before a call, a supervisor call, an opaque helper (one that is
# handed the CPU and may read or write x[n], such as swr_simd) and every exit it stores the registers changed since the
# last sync (dirty, forward data flow); after a call it reloads X0-X18 and X30 (AAPCS64: the callee keeps X19-X29 and SP),
# after a supervisor call or opaque helper all of them. A call that comes back elsewhere (c->pc != the return address:
# longjmp, exceptions, fibers) makes the caller return at once without storing, so c stays the truth there.
# Our C writes registers only as `c->x[N]=...` (no address taken, no compound assignment), so the rewrite is textual.
# SWR_REG_LOCALS=<n> sets how many (default 10, 0 turns it off), SWR_REG_LOCALS_TRUST=0 reloads every register after a call.
_OS = __import__('os')
REG_LOCALS = int(_OS.environ.get('SWR_REG_LOCALS', '10'))   # measured: 10 with flag locals (extreme-performance research, 2026-12)
_REG_TRUST = _OS.environ.get('SWR_REG_LOCALS_TRUST', '1') != '0'
_RL_REF = re.compile(r'c->x\[(\d+)\]')
_RL_WRITE = re.compile(r'c->x\[(\d+)\]\s*=(?!=)')
_RL_CALLEE = frozenset(range(19, 30)) | {31}
# helpers that take the CPU but never touch x[n] (runtime/cpu.h, cpu_helpers.c: checked by hand)
_RL_SAFE = frozenset('subs64 subs32 adds64 adds32 sbcs64 sbcs32 logic64 logic32 fcmp_ set_nzcv get_nzcv cond_ok v_fmla32 '
                     'v_qdmulh16 ldx stx ldxp stxp fp_cmp32 fp_cmp64 v_tbl v_sha1 v_sha256 swr_mrs swr_msr'.split())
_RL_HELPER = re.compile(r'\b([A-Za-z_]\w*)\s*\(\s*c\s*[,)]')
_RL_GOTO = re.compile(r'goto L_([0-9A-F]+);')
SPILL, RELOAD, RELOAD_CALL = '\x00S', '\x00R', '\x00C'


def rl_opaque(text):
    """whether the C hands the CPU to something that may read or write x[n] (so the CPU must be current around it)"""
    if 'c->rt->' in text: return True
    return any(name not in _RL_SAFE for name in _RL_HELPER.findall(text))


# Flags too (SWR_FLAG_LOCALS=1, the default; 0 turns it off): N, Z, C and V live in a local SwrFlags F_ for the whole function, the setters write it
# (subs32_f(&F_, ...), as fused_flags does over a few instructions), so the compiler drops every flag no one reads.
# AAPCS64 passes no flags to a callee and keeps none for the caller, so they go back to c only before tail exits,
# indirect branches, supervisor calls and helpers that read or write them in c (FLAG_OPAQUE), not before calls or returns;
# after a call they are reloaded (a reader there sees the callee's flags, as in the plain translation).
FLAG_LOCALS = _OS.environ.get('SWR_FLAG_LOCALS', '1') == '1'
_FL = 64   # the flags' pseudo register in the dirty sets
_FL_NAMES = re.compile(r'c->(n|z|cf|vf)\b')
_FL_WRITE = re.compile(r'c->(?:n|z|cf|vf)\s*=(?!=)')
_FL_OPAQUE = re.compile(r'\b(sbcs64|sbcs32|get_nzcv|cond_ok|fp_cmp32|fp_cmp64|swr_mrs|swr_msr)\(c\b')
FSPILL, FRELOAD = '\x00f', '\x00g'
_FL_STORE = 'c->n=F_.n; c->z=F_.z; c->cf=F_.cf; c->vf=F_.vf; '
_FL_LOAD = ' F_.n=c->n; F_.z=c->z; F_.cf=c->cf; F_.vf=c->vf;'


@_lru(maxsize=1 << 18)
def _rl_scan(text):
    """what rl_apply reads in the C of one item, once per distinct text: registers named (in order), registers written,
    whether it writes the flags (setter or name), whether it hands the flags in c to a helper, goto targets"""
    return (tuple(int(m.group(1)) for m in _RL_REF.finditer(text)) if 'c->x[' in text else (),
            frozenset(int(m.group(1)) for m in _RL_WRITE.finditer(text)) if 'c->x[' in text else frozenset(),
            bool(_FLAG_SETTER.search(text) or _FL_WRITE.search(text)),
            bool(_FL_OPAQUE.search(text)),
            tuple(int(t, 16) for t in _RL_GOTO.findall(text)) if 'goto L_' in text else ())


def rl_apply(items, header, pre, footer_d, leaders, n_locals, start, flags=False):
    """items: [text, kind, falls]; kind 'plain', 'label', 'sync' (spill before, reload caller-saved after: calls),
    'svc' (spill, reload all), 'opaque' (spill, reload all, the text keeps c->x), 'exit' (spill, does not continue),
    'ret' (an exit by return). Returns the function lines, or None when the function is better left alone."""
    n = len(items)
    uses = {}
    for text, kind, falls in items:
        if kind == 'opaque': continue
        for r in _rl_scan(text)[0]:
            uses[r] = uses.get(r, 0) + 1
    if not uses and not flags: return None
    regs = sorted(r for r, _ in sorted(uses.items(), key=lambda kv: (-kv[1], kv[0]))[:n_locals])
    local = set(regs)
    items = list(items)
    if flags:   # instructions that hand the flags in c to a helper: flags stored before, loaded after, names left alone
        items = [(FSPILL + t + FRELOAD, 'flagop', f) if k not in ('opaque', 'label') and _rl_scan(t)[3] else (t, k, f)
                 for t, k, f in items]
    label_at = {}
    for i, (text, kind, falls) in enumerate(items):
        if kind == 'label': label_at[int(text[2:-1], 16)] = i
    lead_idx = [label_at[a] for a in leaders if a in label_at]
    writes = []
    for text, kind, falls in items:
        scan = _rl_scan(text)
        w = set() if kind == 'opaque' else set(scan[1] & local)
        if flags and kind not in ('opaque', 'flagop') and scan[2]: w.add(_FL)
        writes.append(w)
    succ = []
    for i, (text, kind, falls) in enumerate(items):
        s = [label_at[t] for t in _rl_scan(text)[4] if t in label_at]
        if 'goto D_;' in text: s += lead_idx
        if falls and i + 1 < n: s.append(i + 1)
        succ.append(s)
    everything = set(regs) | ({_FL} if flags else set())
    cleans = [everything if k in ('sync', 'svc', 'opaque') else {_FL} if k == 'flagop' else set() for t, k, f in items]
    dirty = [set() for _ in range(n)]
    seen = [False] * n
    work = []
    for e in [0] + lead_idx + ([label_at[start]] if start in label_at else []):
        if e < n and not seen[e]: seen[e] = True; work.append(e)
    while work:
        i = work.pop()
        out = (dirty[i] | writes[i]) - cleans[i]
        for s in succ[i]:
            if not seen[s] or not out <= dirty[s]:
                seen[s] = True; dirty[s] |= out; work.append(s)
    every = set().union(*writes) if writes else set()
    for i in range(n):
        if not seen[i]: dirty[i] = set(every)
    name = lambda r: 'x%d_' % r
    fl_load = _FL_LOAD if flags else ''
    reload_all = ''.join(' %s=c->x[%d];' % (name(r), r) for r in regs) + fl_load
    keep = _RL_CALLEE if _REG_TRUST else frozenset()
    reload_call = ''.join(' %s=c->x[%d];' % (name(r), r) for r in regs if r not in keep) + fl_load

    def spill_of(rs, kind):
        out = ''.join('c->x[%d]=%s; ' % (r, name(r)) for r in sorted(rs) if r != _FL)
        if _FL in rs and kind not in ('sync', 'ret'): out += _FL_STORE
        return out

    sub = lambda m: name(int(m.group(1))) if int(m.group(1)) in local else m.group(0)
    body = []
    for i, (text, kind, falls) in enumerate(items):
        if kind != 'opaque':
            if 'c->x[' in text: text = _RL_REF.sub(sub, text)
            if flags and kind != 'flagop':
                if '(c,' in text: text = _FLAG_SETTER.sub(lambda m: m.group(1) + '_f(&F_,', text)
                if 'c->' in text: text = _FL_NAMES.sub(r'F_.\1', text)
        if '\x00' in text:
            d = dirty[i] | writes[i]
            text = text.replace(SPILL, spill_of(d, kind)).replace(RELOAD, reload_all).replace(RELOAD_CALL, reload_call)
            text = text.replace(FSPILL, _FL_STORE if _FL in dirty[i] else '').replace(FRELOAD, fl_load)
        body.append(text)
    spill_every = spill_of(every, 'exit')
    decl = []
    if regs: decl.append(' u64 ' + ', '.join('%s=c->x[%d]' % (name(r), r) for r in regs) + ';')
    if flags: decl.append(' SwrFlags F_={c->n,c->z,c->cf,c->vf};')
    return header + decl + pre + body + [l.replace(SPILL, spill_every) for l in footer_d]


# A wait loop: the guest reads a word again and again until another thread changes it (a spin lock's `ldrb; tbnz`). In C that is a plain
# load in a loop that changes nothing, so the compiler may read the word once and spin for ever on that value: the picture froze while
# the sound went on (#83, F_83D5B20: `jmp` to itself). A barrier at the loop's head makes every turn read memory again.
_WAIT_STOP = re.compile(r'c->rt|swr_lse|swr_cas|stx|STLR|LDAR|FENCE|CBAR|DMB|UNDEF|excl|\bWR[QF\d]')
_WAIT_LOAD = re.compile(r'\bRD[SFQ\d]')
_WAIT_WRITE = re.compile(r'c->x\[(\d+)\]=(?!=)')
_WAIT_READ = re.compile(r'c->x\[(\d+)\]')
_WAIT_SPAN = 64 * 4


def _wait_step(prog, a):
    """(registers written, registers read, loads, next addresses) of a guest instruction, None for one the compiler can't move a load
    across (a call, an atomic, a store) or that leaves the function."""
    r = prog.decode(a)[1]
    if isinstance(r, tuple):
        if r[0] == 'b': return (), (), False, (r[1],)
        if r[0] == 'bc': return (), {int(x) for x in _WAIT_READ.findall(r[1])}, False, (r[2],) if r[1] == '1' else (r[2], a + 4)
        return None
    if r is None or _WAIT_STOP.search(r): return None
    written = {int(x) for x in _WAIT_WRITE.findall(r)}
    read = {int(x) for x in _WAIT_READ.findall(_WAIT_WRITE.sub('=', r))}
    return written, read, bool(_WAIT_LOAD.search(r)), (a + 4,)


def _waits(step, head, tail):
    """Whether head..tail, closed by the branch at tail, holds a loop that only waits: it loads from an address that stays the same, and
    no register carries anything of its own from one turn to the next (a loop over a list or a count advances, and ends by itself)."""
    nodes, work, before = {}, [head], {}
    while work:
        a = work.pop()
        if a in nodes: continue
        nodes[a] = step(a)
        if nodes[a]:
            for n in nodes[a][3]:
                if head <= n <= tail: before.setdefault(n, []).append(a); work.append(n)
    if not nodes.get(tail): return False
    body, work = {tail}, [tail]
    while work:
        for a in before.get(work.pop(), ()):
            if a not in body: body.add(a); work.append(a)
    if head not in body: return False
    written = set().union(*(nodes[a][0] for a in body))
    if not any(nodes[a][2] and not nodes[a][1] & written for a in body): return False
    live, changed = {a: set() for a in body}, True
    while changed:
        changed = False
        for a in sorted(body, reverse=True):
            after = set().union(*(live[n] for n in nodes[a][3] if n in body))
            now = (after - set(nodes[a][0])) | set(nodes[a][1])
            if now != live[a]: live[a] = now; changed = True
    sources = {}
    for a in body:
        for r in nodes[a][0]: sources.setdefault(r, set()).update(nodes[a][1] & written)
    for r in live[head] & written:
        seen, work = set(), [r]
        while work:
            for q in sources.get(work.pop(), ()):
                if q not in seen: seen.add(q); work.append(q)
        if r in seen: return False
    return True


def wait_heads(prog, s, sset):
    """first addresses of the loops of a function that wait for another thread to change memory"""
    heads, steps = set(), {}

    def step(a):
        if a not in steps: steps[a] = _wait_step(prog, a) if a in sset else None
        return steps[a]

    for x in s:
        w = prog.word(x)
        if (w & 0xff000010) == 0x54000000 or (w & 0x7e000000) == 0x34000000: d = ((w >> 5 & 0x7ffff) ^ 0x40000) - 0x40000
        elif (w & 0x7e000000) == 0x36000000: d = ((w >> 5 & 0x3fff) ^ 0x2000) - 0x2000
        elif (w & 0xfc000000) == 0x14000000: d = ((w & 0x3ffffff) ^ 0x2000000) - 0x2000000
        else: continue
        t = x + 4 * d
        if d <= 0 and 4 * -d <= _WAIT_SPAN and t in sset and t not in heads and _waits(step, t, x): heads.add(t)
    return heads


def emit_function(prog, f, funcs):
    s = f.addrs; sset = set(s)
    L = f.leaders
    dead_memo = {}   # flags_dead per address, for this function
    S, R, C = SPILL, RELOAD, RELOAD_CALL
    header = ['void %s(CPU* RESTRICT c, u64 e){' % f.name, ' u8* const M=c->mem;']
    pre = []
    need_d = len(L) > 1
    if need_d:
        pre.append(' if(UNLIKELY(e!=%s)){ c->pc=e; goto D_; }' % lit(f.start))
    else:
        pre.append(' if(UNLIKELY(e!=%s)){ CALLDYN(e); return; }' % lit(f.start))
    host = getattr(prog, 'host_routines', {}).get(f.start)
    if host:
        pre.append(' %s c->pc=c->x[30]; return;' % HOST_ROUTINE_C[host])
    if s and s[0] != f.start:
        pre.append(' goto L_%X;' % f.start)

    dyn = getattr(prog, 'dyn_calls', ())

    def tail(t):
        if t in funcs and t not in dyn: return '{ %s%s(c,%s); return; }' % (S, funcs[t].name, lit(t))
        return '{ %sCALLDYN(%s); return; }' % (S, lit(t))

    def call(t):
        if t in funcs and t not in dyn: return '%s(c,%s);' % (funcs[t].name, lit(t))
        return 'CALLDYN(%s);' % lit(t)

    waits = wait_heads(prog, s, sset)
    items = []   # [C, kind, falls through] (rl_apply)
    add = lambda text, kind='plain', falls=True: items.append((text, kind, falls))
    skip = 0
    for i, x in enumerate(s):
        if i < skip: continue
        if x in L: add('L_%X:' % x, 'label')
        if x in waits: add(' CBAR();')
        fused = fused_flags(prog, s, i, L, sset, dead_memo)
        if fused:   # its instructions are contiguous and the one after them follows in s (flags_dead found it there)
            add(fused[0]); skip = i + fused[1]; continue
        w, r = prog.decode(x)
        nxt = x + 4
        if w is None or r is None:
            add(' c->pc=%s; %sc->rt->undef(c,%s,%s); return;' % (lit(x), S, lit(x), lit(w or 0)), 'exit', False)
            continue
        if isinstance(r, str):
            if r:
                code = ' ' + fix_undef(r, x, w)
                if rl_opaque(code): add(S + code + R, 'opaque')
                else: add(code)
        else:
            k = r[0]
            if k == 'b':
                t = r[1]
                add(' goto L_%X;' % t if t in sset else ' ' + tail(t), 'plain' if t in sset else 'exit', False)
                continue
            if k == 'bc':
                cnd, t = r[1], r[2]
                if cnd == '1':
                    add(' goto L_%X;' % t if t in sset else ' ' + tail(t), 'plain' if t in sset else 'exit', False); continue
                add(' if(%s) %s' % (cnd, 'goto L_%X;' % t if t in sset else tail(t)))
            elif k == 'bl':
                t = r[1]
                add(' c->x[30]=%s; %s%s if(UNLIKELY(c->pc!=%s)) return;%s' % (lit(nxt), S, call(t), lit(nxt), C), 'sync')
            elif k == 'blr':
                add(' { u64 t_=%s; c->x[30]=%s; %sCALLDYN(t_); if(UNLIKELY(c->pc!=%s)) return;%s }' % (r[1], lit(nxt), S, lit(nxt), C), 'sync')
            elif k == 'br':
                if need_d: add(' c->pc=%s; goto D_;' % r[1], 'plain', False)
                else: add(' { u64 t_=%s; %sCALLDYN(t_); return; }' % (r[1], S), 'exit', False)
                continue
            elif k == 'ret':
                add(' c->pc=%s; %sreturn;' % (r[1], S), 'ret', False); continue
            elif k == 'svc':
                add(' c->pc=%s; %sc->rt->svc(c,%s);%s' % (lit(nxt), S, r[1], R), 'svc')
            elif k == 'brk':
                add(' c->pc=%s; %sc->rt->brk(c,%s,%s); return;' % (lit(x), S, lit(x), r[1]), 'exit', False); continue
        # fell off the end
        if nxt not in sset or (i + 1 < len(s) and s[i + 1] != nxt):
            add(' ' + tail(nxt), 'exit', False)
    footer = []
    if need_d:
        footer.append('D_: switch(c->pc){')
        for x in sorted(L):
            footer.append('  case %s: goto L_%X;' % (lit(x), x))
        footer.append('  default: %sCALLDYN(c->pc); return; }' % S)
    lines = None
    if (REG_LOCALS or FLAG_LOCALS) and not host and not any(k == 'opaque' and 'goto' in t for t, k, _ in items):
        lines = rl_apply(items, header, pre, footer, L, REG_LOCALS, f.start, FLAG_LOCALS)
    if lines is None:
        lines = header + pre + [t for t, _, _ in items] + footer
    lines.append('}')
    return '\n'.join(lines).replace(S, '').replace(R, '').replace(C, '').replace(FSPILL, '').replace(FRELOAD, '')


# ======================================================================= interpreter
def gen_interp(step_mode=False):
    """step_mode: execute a single instruction and return the next pc (tests)"""
    bodies = a64.gen_interp_cases()
    L = []
    fname = 'u64 swr_step(CPU* RESTRICT c, u32 w, u64 pc)' if step_mode else 'static void swr_interp(CPU* RESTRICT c, u64 e)'
    L.append(fname + '{')
    L.append(' u8* const M=c->mem;')
    if not step_mode:
        L.append(' u64 pc=e; u32 w; if(c->rt->note_hint) c->rt->note_hint(e);')
        L.append(' for(;;){')
        L.append('  w=RD32(pc);')
    L.append('  switch(w>>21){')
    buckets = a64.build_buckets()
    for top in range(1 << 11):
        lst = buckets[top]
        if not lst: continue
        L.append('  case %d:' % top)
        for i in lst:
            name, m, v, spec, fn = TABLE[i]
            L.append('   if((w&%su)==%su) goto E_%d;' % (hex(m), hex(v), i))
        L.append('   goto U_;')
    L.append('  default: goto U_; }')
    for i, (name, m, v, spec, fn) in enumerate(TABLE):
        L.append(' E_%d: /* %s */' % (i, name))
        cases = bodies[i]
        if spec:
            L.append('  switch(%s){' % a64.spec_index_expr(spec))
        for idx, (combo, decl, r) in enumerate(cases):
            body = interp_body(r, step_mode)
            if spec:
                L.append('  case %d: { %s%s }' % (idx, decl, body))
            else:
                L.append('  { %s%s }' % (decl, body))
        if spec:
            L.append('  default: goto U_; }')
    if step_mode:
        L.append(' U_: c->rt->undef(c,pc,w); return pc;')
        L.append(' N_: return pc+4;')
        L.append('}')
    else:
        L.append(' U_: c->pc=pc; c->rt->undef(c,pc,w); return;')
        L.append(' N_: pc+=4; continue;')
        L.append(' J_: { GuestFn f_=swr_lookup(c,pc); if(f_!=swr_interp_entry){ f_(c,pc); return; } continue; }')
        L.append(' }')
        L.append('}')
    return '\n'.join(L)


def interp_body(r, step):
    if r is None: return 'goto U_;'
    if isinstance(r, str):
        return (r + ' goto N_;').replace('UNDEF()', 'goto U_')
    k = r[0]
    if step:
        if k == 'b': return 'return %s;' % r[1]
        if k == 'bc': return 'if(%s) return %s; goto N_;' % (r[1], r[2])
        if k == 'bl': return '{ u64 t_=%s; c->x[30]=pc+4; return t_; }' % r[1]
        if k == 'blr': return '{ u64 t_=%s; c->x[30]=pc+4; return t_; }' % r[1]
        if k in ('br', 'ret'): return 'return %s;' % r[1]
        if k == 'svc': return 'c->pc=pc+4; c->rt->svc(c,%s); goto N_;' % r[1]
        if k == 'brk': return 'c->rt->brk(c,pc,%s); return pc;' % r[1]
    if k == 'b': return 'pc=%s; goto J_;' % r[1]
    if k == 'bc': return 'if(%s){ pc=%s; goto J_; } goto N_;' % (r[1], r[2])
    if k == 'bl': return '{ u64 t_=%s; c->x[30]=pc+4; CALLDYN(t_); if(c->pc!=pc+4) return; goto N_; }' % r[1]
    if k == 'blr': return '{ u64 t_=%s; c->x[30]=pc+4; CALLDYN(t_); if(c->pc!=pc+4) return; goto N_; }' % r[1]
    if k == 'br': return 'pc=%s; goto J_;' % r[1]
    if k == 'ret': return 'c->pc=%s; return;' % r[1]
    if k == 'svc': return 'c->pc=pc+4; c->rt->svc(c,%s); goto N_;' % r[1]
    if k == 'brk': return 'c->pc=pc; c->rt->brk(c,pc,%s); return;' % r[1]
    raise ValueError(k)

