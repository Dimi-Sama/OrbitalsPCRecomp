#!/usr/bin/env python3
"""Measure a single checkout per process, or compare the outputs from two runs.
See docs/PREPARATION_021.md. Use fresh output directories outside installed games.
"""
import argparse
import hashlib
import json
import os
import shutil
import sys
import tempfile
import time
from pathlib import Path


def analysis(args):
    sys.path.insert(0, str(args.checkout.resolve()))
    import switchrecomp as sw
    mods = sw.nxloader.load_program(str(args.game))[0]
    with tempfile.TemporaryDirectory() as work:
        path = str(Path(work) / 'Orbitals.discovered')
        start = time.monotonic()
        if hasattr(sw, 'prepare_analysis'):
            hints, prog = sw.prepare_analysis([], mods, path, print)
        else:
            hints = sw.build_hints([], mods, path, print)
            prog = sw.codegen.Program(mods, hints)
        middle = time.monotonic()
        prog.analyze(print)
        end = time.monotonic()
        print(json.dumps(dict(discovery_and_init=middle-start, analysis=end-middle,
                              total=end-start, hints=len(hints), functions=len(prog.funcs))))


def shaders(args):
    src = args.checkout.resolve() / 'tools' / 'nxshader'
    sys.path.insert(0, str(src))
    import nxs_prepare as prepare
    inputs = sorted(args.pairs.glob('*.ctl'))[::15][:args.count]
    if len(inputs) != args.count:
        raise ValueError('expected a full folder of decoded Orbitals pairs')
    args.output.mkdir()
    xlate = str(src / 'xlate_bin')
    cache = str(args.output / 'cache')
    # Prepare the identical subset before starting the timer.
    with tempfile.TemporaryDirectory(dir=args.output) as pairs:
        for ctl in inputs:
            for path in (ctl, ctl.with_suffix('.code')):
                shutil.copyfile(path, Path(pairs) / path.name)
        start = time.monotonic()
        chain = prepare.N.chain_id(prepare.N.F.Translator(xlate, args.dotnet))
        counts, shards, keys = prepare.translate([pairs], cache, str(args.output), chain,
                                                  args.workers, xlate, args.dotnet)
        translated = time.monotonic()
        prepare.publish(cache, chain, shards)
        published = time.monotonic()
        ok, bad = prepare.summary(cache, chain, keys)
        end = time.monotonic()
        print(json.dumps(dict(counts, validated=ok, invalid=bad, translate=translated-start,
                              publish=published-translated, summary=end-published, total=end-start)))
        if counts['failed'] or bad or ok != len(inputs):
            raise SystemExit('sample did not validate completely')


def units(args):
    """Time twelve complete C units sampled by file size, excluding the entry table and link."""
    sys.path.insert(0, str(args.checkout.resolve()))
    import switchrecomp as sw
    build = args.build.resolve()
    names = json.loads((build / 'generation.json').read_text(encoding='utf-8'))['units']
    paths = [build / name for name in names if name.startswith('code_') and Path(name).name == name]
    paths.sort(key=lambda p: (p.stat().st_size, p.name))
    if len(paths) < 12:
        raise ValueError('expected generated Orbitals units')
    selected = [str(paths[(2 * n + 1) * len(paths) // 24]) for n in range(12)]
    cc = str(args.zig.resolve(strict=True))
    with tempfile.TemporaryDirectory() as work:
        identity = sw.compiler_identity(cc)
        start = time.monotonic()
        objects = sw.compile_all(selected, cc, '2', work, os.name == 'nt', args.jobs, print,
                                 object_cache=Path(work) / 'objects', compiler=identity)
        print(json.dumps(dict(units=len(objects), jobs=args.jobs, seconds=time.monotonic()-start)))


def compare(args):
    def files(root):
        if args.kind == 'cpu':
            return {p.name for p in root.glob('*.c') if p.name != 'module_identity.c'} | {'generation.json'}
        return {p.relative_to(root).as_posix() for folder in ('vk', 'xlate')
                for p in (root / folder).rglob('*') if p.is_file()}

    paths = files(args.left)
    if len(paths) < 2 or paths != files(args.right):
        raise SystemExit('empty or differing file lists')
    if args.kind == 'cpu':
        for root in (args.left, args.right):
            units = json.loads((root / 'generation.json').read_text(encoding='utf-8'))['units']
            if not set(units).issubset(paths):
                raise SystemExit('missing generated units')
    for name in sorted(paths):
        if hashlib.sha256((args.left / name).read_bytes()).digest() != hashlib.sha256(
                (args.right / name).read_bytes()).digest():
            raise SystemExit('different file: ' + name)
    print(f'{len(paths)} identical files')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True)
    for command in (analysis, shaders, units, compare):
        sub = commands.add_parser(command.__name__)
        sub.set_defaults(run=command)
        if command is not compare:
            sub.add_argument('checkout', type=Path)
        if command is analysis:
            sub.add_argument('game', type=Path)
        elif command is units:
            sub.add_argument('build', type=Path)
            sub.add_argument('zig', type=Path)
            sub.add_argument('--jobs', type=int, default=2, choices=range(1, 17))
        elif command is shaders:
            sub.add_argument('pairs', type=Path)
            sub.add_argument('output', type=Path)
            sub.add_argument('--dotnet', default='dotnet')
            sub.add_argument('--count', type=int, default=1536, choices=(192, 384, 768, 1536))
            sub.add_argument('--workers', type=int, default=4, choices=range(1, 9))
        else:
            sub.add_argument('kind', choices=['cpu', 'shaders'])
            sub.add_argument('left', type=Path)
            sub.add_argument('right', type=Path)
    options = parser.parse_args()
    options.run(options)
