#!/usr/bin/env python3
"""Compare Liftoff installs (for example 0.1.7.5 and 0.2) on the same heavy two-player scene.

Each --install is a folder of one version: the one that holds Orbitals(.exe), Orbitals_code.dll/.so and Orbitals_data
(Liftoff's games/Orbitals). Nothing in it is changed: every round runs in a scratch folder that links to the install's
files and has its own copy of the route's save, an Orbitals.ini with the frame rate unlocked, and the scripted route
(two players, the co-op scene at --height). The first run of a version (--warmup, default 1) is thrown away: it
fills the shader and pipeline caches.

  python compare_versions.py --install v0.1.7.5=C:/Liftoff-0.1.7.5/games/Orbitals --install v0.2=C:/Liftoff-0.2/games/Orbitals
  python compare_versions.py --install old=~/liftoff-0.1.7.5/games/Orbitals --install new=~/liftoff-0.2/games/Orbitals --rounds 5

Needs a display and a GPU; about 3.5 minutes a run. Close other heavy programs. Results: bench-results/results.json and .csv
(and the table on screen). Send the two files if you want them compared elsewhere.

Optional: --height 540|720|1080 (internal 3D resolution), --start 172 --seconds 200 (stop measuring 2 s before exit),
--start 270 --seconds 322 for the Steam Deck window. Results include the worst interval and share over 1000/35 ms,
--set NXRT_VK_UPSCALE=fsr (an environment variable for every run; repeat), --ini key=value (Orbitals.ini, repeat),
--rotate (change which install goes first each round), --label-set NAME:ENV=VAL (override for a single install),
--only-new-set NAME (apply --set/--ini to one install only), --common-set ENV=VAL for shared cache paths.
"""
import argparse, base64, csv, io, json, os, platform, re, shutil, statistics, subprocess, sys, tempfile, time, zipfile
from pathlib import Path

SAVE_ZIP = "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"
WINDOWS = os.name == "nt"
EXE = "Orbitals.exe" if WINDOWS else "Orbitals"
MODULE = "Orbitals_code.dll" if WINDOWS else "Orbitals_code.so"
SKIP_NAMES = {"Orbitals.ini", "frames.csv", "Orbitals.log", "console.log", "Orbitals_data", EXE}
START, END_MARGIN = 172, 2


def link_dir(dst, src):
    if WINDOWS:
        subprocess.run(["cmd.exe", "/d", "/c", "mklink", "/j", str(dst), str(src)], check=True, stdout=subprocess.DEVNULL)
    else:
        os.symlink(src, dst, target_is_directory=True)


def link_file(dst, src):
    try:
        os.link(src, dst)
    except OSError:
        if WINDOWS:
            shutil.copy2(src, dst)
        else:
            os.symlink(src, dst)


def safe_rmtree(path):
    """Remove a run folder without ever following its links into the install"""
    if not path.exists():
        return
    for root, dirs, files in os.walk(path):
        for d in list(dirs):
            p = Path(root) / d
            if p.is_symlink() or (WINDOWS and getattr(p, "is_junction", lambda: False)()):
                os.rmdir(p) if WINDOWS else os.unlink(p)
                dirs.remove(d)
    shutil.rmtree(path, ignore_errors=True)


def prepare(run, install, height, ini_extra, runtime=None):
    run.mkdir(parents=True)
    for item in install.iterdir():
        if item.name in SKIP_NAMES:
            continue
        (link_dir if item.is_dir() else link_file)(run / item.name, item.resolve())
    shutil.copy2(runtime or install / EXE, run / EXE)
    if not WINDOWS:
        os.chmod(run / EXE, 0o755)
    data = run / "Orbitals_data"
    data.mkdir()
    for item in (install / "Orbitals_data").iterdir():
        if item.name != "save":
            (link_dir if item.is_dir() else link_file)(data / item.name, item.resolve())
    save = data / "save"
    save.mkdir()
    with zipfile.ZipFile(io.BytesIO(base64.b64decode(SAVE_ZIP))) as z:
        z.extractall(save)
    ini = install / "Orbitals.ini"
    text = ini.read_text(encoding="utf-8-sig") if ini.is_file() else ""
    settings = {"docked": 0, "fullscreen": 0, "scene_resolution": height, "ue_fps": 60, "language": 1, "resolution": 1,
                "fps_unlocked": 1, "dynamic_resolution": 0, "lsfg": 0, "button_layout": "nintendo",
                "button_accept_bottom": 0, "keyboard_player": 1, "display_resolution": 0}
    settings.update(ini_extra)
    for key, value in settings.items():
        text, n = re.subn(rf"(?m)^{re.escape(key)}=.*$", f"{key}={value}", text)
        if not n:
            text += f"\n{key}={value}\n"
    (run / "Orbitals.ini").write_text(text, encoding="utf-8")
    overlay = data / "romfs_overlay" / "Orbitals/Saved/Config/Switch2"
    overlay.mkdir(parents=True, exist_ok=True)
    (overlay / "Engine.ini").write_text("[/Script/Engine.Engine]\nbSmoothFrameRate=False\nbUseFixedFrameRate=False\n"
                                        "[SystemSettings]\nt.MaxFPS=0\n", encoding="utf-8")
    (overlay / "GameUserSettings.ini").write_text("[/Script/Engine.GameUserSettings]\nFrameRateLimit=0.000000\n", encoding="utf-8")


def run_game(run, seconds, env_extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("NXRT_", "SWR_"))}
    env.update(SWR_GPU="nvn", NXRT_GFX="vulkan", NXRT_VK_PRESENT="immediate", SWR_AUDIO_MUTE="1",
               SWR_WINDOW_SIZE="1920x1080", SWR_ASYNC_SUBMIT="1", SWR_PRESENT_INTERVAL="1", SWR_PYTHON=sys.executable)
    env.update(env_extra)
    skips = ",".join(f"{143000 + i * 7000}:2/6000" for i in range(7))
    p1 = "51000:1/650,74000:1/650,82500:1/650,87500:1/650,93000:1/650,99500:10000000000/1400,107000:1/650," + skips
    p2 = "78200:1/650,100500:40000000000/1400,109000:1/650," + skips
    cmd = [str(run / EXE), "--renderer=vulkan", "--fullscreen=0", "--docked=0", f"--seconds={seconds}",
           "--script=" + p1, "--script2=" + p2]
    with (run / "console.log").open("wb") as out:
        with subprocess.Popen(cmd, env=env, cwd=run, stdout=out, stderr=subprocess.STDOUT) as proc:
            t0 = time.monotonic()
            try:
                while proc.poll() is None:
                    if time.monotonic() - t0 > seconds + 60:
                        raise TimeoutError("the game did not exit in time")
                    time.sleep(.5)
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=10)
                    except subprocess.TimeoutExpired:
                        proc.kill()


def metrics(run, start, end):
    log = (run / "Orbitals.log").read_text(encoding="utf-8", errors="replace")
    with (run / "frames.csv").open(newline="") as f:
        frames = {int(r["n"]): float(r["ms"]) / 1000 for r in csv.DictReader(f)}
    pres = re.findall(r"(?m)^\[\s*([\d.]+)\] \[vk\] present: (\d+) shown", log)
    offsets = [float(t) - frames[int(n)] for t, n in pres if int(n) in frames]
    if not offsets:
        raise RuntimeError("the renderer never presented a frame (see console.log)")
    origin = statistics.median(offsets)
    plot = [t for t in frames.values() if start <= t + origin <= end]
    iv = [(b - a) * 1000 for a, b in zip(plot, plot[1:])]
    if len(iv) < 100:
        last = max(frames.values()) + origin if frames else 0
        raise RuntimeError(f"too few frames in the measured window: the game stopped drawing at {last:.0f} s. "
                           "Play this version once through the launcher first so its shaders are prepared "
                           "(an install whose shader cache is empty stalls here), or pass the cache folders with "
                           "--set NXRT_SHADER_CACHE=<dir> --set NXRT_VK_CACHE_DIR=<dir>")

    def samples(pattern):
        return [float(v) for t, v in re.findall(pattern, log, flags=re.M) if start <= float(t) <= end]

    draws = samples(r"^\[\s*([\d.]+)\] \[vk\] replay up to frame \d+, per frame: ([\d.]+) draws")
    gpu = samples(r"^\[\s*([\d.]+)\] \[vk\] GPU time up to frame \d+: ([\d.]+) ms per frame")
    tr = samples(r"^\[\s*([\d.]+)\] \[nvn\] translation thread up to frame \d+: [\d.]+ ms a frame translating \(CPU ([\d.]+) ms\)")
    captured = samples(r"^\[\s*([\d.]+)\] \[vk\] set_capture: ([\d.]+) sampled bindings")
    deferred = samples(r"^\[\s*([\d.]+)\] \[vk\] write-back per frame: ([\d.]+) host barriers deferred")
    batched = samples(r"^\[\s*([\d.]+)\] \[vk\] write-back per frame: [\d.]+ host barriers deferred, ([\d.]+) copy commands saved")
    calls = r"^\[\s*([\d.]+)\] \[vk\] replay calls per frame: .*?memory uses "
    uses = samples(calls + r"(\d+) ")
    synced = samples(calls + r"\d+ \(fast \d+, synced (\d+)\)")
    memo = samples(r"^\[\s*([\d.]+)\] \[vk\] memory uses per frame .*? \(page_memo\): ([\d.]+)")
    passes = samples(r"^\[\s*([\d.]+)\] \[vk\] replay up to frame \d+, per frame: .*? ([\d.]+) passes,")
    submissions = samples(r"^\[\s*([\d.]+)\] \[vk\] GPU time up to frame \d+: .*?, ([\d.]+) submissions per frame")
    pc = statistics.quantiles(iv, n=100, method="inclusive")
    med = lambda v: round(statistics.median(v), 2) if v else None
    slow = sorted(iv, reverse=True)
    low = lambda frac: round(1000 / statistics.mean(slow[:max(1, int(len(slow) * frac))]), 2)   # FPS of the mean of the slowest share of intervals
    late = sum(x > 1000 / 35 for x in iv)
    return {"intervals": len(iv), "over_35fps_budget": late,
            "over_35fps_budget_pct": round(100 * late / len(iv), 2), "max_interval_ms": round(max(iv), 3),
            "fps": round(1000 / statistics.mean(iv), 2), "low1_fps": low(.01), "low01_fps": low(.001),
            "p95_ms": round(pc[94], 2), "p99_ms": round(pc[98], 2),
            "over_20ms_pct": round(100 * sum(x > 20 for x in iv) / len(iv), 2), "gpu_ms": med(gpu),
            "translation_cpu_ms": med(tr), "draws": med(draws),
            "captured_bindings": med(captured), "deferred_host_barriers": med(deferred),
            "saved_copy_commands": med(batched),
            "memory_uses": med(uses), "memory_synced": med(synced), "page_memo_hits": med(memo),
            "passes": med(passes), "submissions": med(submissions)}


def label_settings(installs, entries):
    result = {label: {} for label, _ in installs}
    if len(result) != len(installs):
        raise ValueError("use a distinct label for each --install")
    for entry in entries:
        label, _, spec = entry.partition(":")
        name, sep, value = spec.partition("=")
        if label not in result or not name or not sep:
            raise ValueError("--label-set needs a known LABEL:ENV=VAL")
        result[label][name] = value
    return result


def run_plan(installs, warmup, rounds, rotate):
    plan = [(l, p, True, i) for i in range(warmup) for l, p in installs]
    for i in range(rounds):
        first = i % len(installs) if rotate else 0
        plan.extend((l, p, False, i) for l, p in installs[first:] + installs[:first])
    return plan


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--install", action="append", required=True, metavar="LABEL=PATH")
    ap.add_argument("--runtime", action="append", default=[], metavar="LABEL=FILE",
                    help="the runtime executable of a version when the install's own %s is not it (the release package's bin/ folder)" % EXE)
    ap.add_argument("--rounds", type=int, default=3)
    ap.add_argument("--warmup", type=int, default=1, help="runs thrown away for each version first")
    ap.add_argument("--height", type=int, default=540)
    ap.add_argument("--seconds", type=int, default=200)
    ap.add_argument("--start", type=float, default=START, help="first second included in the measured window")
    ap.add_argument("--common-set", action="append", default=[], metavar="ENV=VAL",
                    help="environment variables applied to all versions, including with --only-new-set")
    ap.add_argument("--set", action="append", default=[], metavar="ENV=VAL")
    ap.add_argument("--ini", action="append", default=[], metavar="key=value")
    ap.add_argument("--only-new-set", default=None, metavar="LABEL", help="apply --set/--ini to this install only")
    ap.add_argument("--label-set", action="append", default=[], metavar="LABEL:ENV=VAL",
                    help="per-install overrides, applied last")
    ap.add_argument("--rotate", action="store_true", help="rotate the first install between measured rounds")
    ap.add_argument("--out", type=Path, default=Path("bench-results"))
    ap.add_argument("--scratch", type=Path, default=None, help="where the run folders go (default: a temp folder)")
    a = ap.parse_args()
    if any("=" not in entry or entry.startswith("=") for entry in a.common_set + a.set):
        ap.error("environment variables must be ENV=VAL")
    common = dict(s.split("=", 1) for s in a.common_set)
    installs = []
    for spec in a.install:
        label, _, path = spec.partition("=")
        p = Path(path).expanduser()
        for need in (MODULE, "Orbitals_data"):
            if not (p / need).exists():
                sys.exit(f"{label}: {p / need} not found (--install takes the folder with {MODULE} and Orbitals_data)")
        installs.append((label, p))
    try:
        by_label = label_settings(installs, a.label_set)
    except ValueError as exc:
        ap.error(str(exc))
    rt = {}
    for spec in a.runtime:
        label, _, f = spec.partition("=")
        rt[label] = Path(f).expanduser()
    for label, p in installs:
        exe = rt.get(label, p / EXE)
        if not exe.is_file() or exe.stat().st_size < 1_000_000:
            sys.exit(f"{label}: {exe} is not the runtime (too small or missing). Give it with --runtime {label}=<file>")
    start, end = a.start, float(a.seconds - END_MARGIN)
    if not 0 <= start < end:
        ap.error("choose --start between 0 and --seconds minus 2")
    scratch = a.scratch or Path(tempfile.mkdtemp(prefix="liftoff-bench-"))
    a.out.mkdir(exist_ok=True)
    rows = []
    plan = run_plan(installs, a.warmup, a.rounds, a.rotate)
    print(f"{platform.platform()}; {len(plan)} runs of about {a.seconds // 60 + 1} minutes", flush=True)
    for label, path, warm, i in plan:
        mine = a.only_new_set in (None, label)
        env = common.copy()
        if mine:
            env.update(s.split("=", 1) for s in a.set)
        env.update(by_label[label])
        ini = dict(s.split("=", 1) for s in a.ini) if mine else {}
        run = scratch / f"{label}-{'warm' if warm else 'r'}{i + 1}"
        safe_rmtree(run)
        print(f"{'warm-up' if warm else 'run'} {label} {i + 1} ...", flush=True)
        try:
            prepare(run, path, a.height, ini, rt.get(label))
            run_game(run, a.seconds, env)
            m = metrics(run, start, end)
        except Exception as e:
            print(f"  failed: {e}", flush=True)
            continue
        print(f"  {m['fps']} FPS (1% low {m['low1_fps']}), p99 {m['p99_ms']} ms, GPU {m['gpu_ms']} ms, translation {m['translation_cpu_ms']} ms, draws {m['draws']}", flush=True)
        if not warm:
            rows.append({"version": label, "round": i + 1, **m})
        safe_rmtree(run)
    if not rows:
        sys.exit("no run completed")
    (a.out / "results.json").write_text(json.dumps({"platform": platform.platform(), "height": a.height, "window_s": [start, end], "runs": rows}, indent=1))
    with (a.out / "results.csv").open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0]))
        w.writeheader(); w.writerows(rows)
    base = None
    print("\nversion              FPS  1% low 0.1% low  p95 ms  p99 ms  >20ms % >28.57ms %  GPU ms  translate ms")
    for label, _ in installs:
        r = [x for x in rows if x["version"] == label]
        if not r:
            continue
        mm = lambda k: statistics.median(x[k] for x in r if x[k] is not None) if any(x[k] is not None for x in r) else float("nan")
        fps = mm("fps"); base = base or fps
        print(f"{label:<20} {fps:6.1f} {mm('low1_fps'):7.1f} {mm('low01_fps'):8.1f} {mm('p95_ms'):7.1f} {mm('p99_ms'):7.1f} {mm('over_20ms_pct'):8.1f} {mm('over_35fps_budget_pct'):10.1f} {mm('gpu_ms'):7.1f} {mm('translation_cpu_ms'):10.1f}   x{fps / base:.2f}  ({len(r)} runs)")
    print(f"\nresults in {a.out.resolve()}")


if __name__ == "__main__":
    main()
