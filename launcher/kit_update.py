# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""Replace this kit's own files by a newer version's, in the same folder (#77).

Every release kit lists its files with their SHA-256 (kit-files.json, tools/release/package.py). Only files of these lists are
touched: the game, the portable data, the downloaded tools and anything else in the folder stay as they are. A file the player
changed is copied to kept-files/ before it is replaced.

The new kit waits in .liftoff-update/new. apply() first saves the files it will change, then writes plan.json, then replaces them
one at a time: each path always holds its old or its new file. When something fails, or at the next start after a power cut
(recover(), called before the rest of the launcher is loaded), the saved files come back. Standard library only, for that reason."""
import hashlib
import json
import os
import shutil
import stat
import subprocess
import sys
import time
from contextlib import contextmanager
from pathlib import Path, PurePosixPath

WORK = ".liftoff-update"
LIST = "kit-files.json"
KEPT = "kept-files"
CHECKING = "LIFTOFF_UPDATE_CHECK"
PRIVATE = {"games", "portable-data", "python", "gcc", ".git", WORK, KEPT}   # never a kit's files
PLAYERS = {"portable.txt"}   # the player removes it to leave portable mode: putting it back would hide their saves
WINDOWS = os.name == "nt"


class KitUpdateError(RuntimeError):
    pass


def digest(path):
    with open(path, "rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def listed(root):
    """{path: sha256} of a release kit, None without a valid list (a source checkout, a kit older than v0.2.2)."""
    try:
        files = json.loads((Path(root) / LIST).read_text(encoding="utf-8"))["files"]
        for name, value in files.items():
            path = PurePosixPath(name)
            if (not name or path.is_absolute() or str(path) != name or ".." in path.parts or "\\" in name or ":" in name
                    or path.parts[0].casefold() in PRIVATE or name == LIST or len(value) != 64):
                return None
        return files if "VERSION" in files and "launcher/__main__.py" in files else None
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        return None


def version(root):
    try:
        return (Path(root) / "VERSION").read_text(encoding="utf-8").strip()
    except (OSError, UnicodeError):
        return ""


def supported(root):
    root = Path(root)
    return not (root / ".git").exists() and os.access(root, os.W_OK) and listed(root) is not None


def ready(root, wanted):
    """Is the complete kit of this version waiting to be installed?"""
    new = Path(root) / WORK / "new"
    return version(new) == wanted and listed(new) is not None and not problems(new)


def problems(new):
    """Listed files that are missing or different: an antivirus can take one away after the archive was checked."""
    bad = []
    for name, value in listed(new).items():
        try:
            if digest(new / name) != value:
                bad.append(name)
        except OSError:
            bad.append(name)
    return bad


def is_link(path):
    return path.is_symlink() or path.is_junction() if hasattr(path, "is_junction") else path.is_symlink()


def inside(root, name):
    """root/name, refused when a folder on the way is a link to somewhere else."""
    path = root
    parts = PurePosixPath(name).parts
    for part in parts[:-1]:
        path = path / part
        if is_link(path) or path.exists() and not path.is_dir():
            raise KitUpdateError(f"{path} is a link or a file, not a folder of this kit.")
    path = path / parts[-1]
    if is_link(path) or path.is_dir():
        raise KitUpdateError(f"{path} is a link or a folder, not a file of this kit.")
    return path


def save(source, target, link=True):
    target.parent.mkdir(parents=True, exist_ok=True)
    if link:
        try:
            os.link(source, target)
            return
        except OSError:
            pass
    shutil.copy2(source, target)


def put(source, target, aside):
    """source becomes target. A program or DLL in use cannot be replaced on Windows, but it can be renamed."""
    target.parent.mkdir(parents=True, exist_ok=True)
    for attempt in range(8):
        try:
            os.replace(source, target)
            return
        except PermissionError:
            if target.exists() and not os.access(target, os.W_OK):
                os.chmod(target, stat.S_IWRITE | stat.S_IREAD)
            time.sleep(0.05 * 2 ** min(attempt, 4))
    aside.mkdir(parents=True, exist_ok=True)
    moved = aside / f"{time.time_ns()}-{target.name}"
    os.rename(target, moved)
    try:
        os.replace(source, target)
    except OSError:
        os.rename(moved, target)
        raise


def write_plan(work, plan):
    part = work / "plan.part"
    with part.open("w", encoding="utf-8") as file:
        json.dump(plan, file)
        file.flush()
        os.fsync(file.fileno())
    os.replace(part, work / "plan.json")


def read_plan(work):
    try:
        return json.loads((work / "plan.json").read_text(encoding="utf-8"))
    except FileNotFoundError:
        return None


@contextmanager
def locked(root, wait=0.0):
    """One update at a time; the lock goes away with its process."""
    with (root / (WORK + ".lock")).open("a+b") as lock:
        end = time.monotonic() + wait
        while True:
            try:
                lock.seek(0)
                if WINDOWS:
                    import msvcrt
                    msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
                else:
                    import fcntl
                    fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except OSError as error:
                if time.monotonic() >= end:
                    raise KitUpdateError("Another Liftoff window is updating this folder. Wait a moment, then start Liftoff again.") from error
                time.sleep(0.2)
        yield


def forget(root):
    """Remove the work folder; what is still in use goes at a later start."""
    work = root / WORK
    if work.is_dir() and not is_link(work):
        shutil.rmtree(work, ignore_errors=True)


def clear_bytecode(root, names):
    # An archive can give an old and a new .py the same time and size: Python would then run the old compiled one.
    for folder in {(root / name).parent for name in names if name.endswith(".py")}:
        cache = folder / "__pycache__"
        if cache.is_dir() and not is_link(cache):
            shutil.rmtree(cache, ignore_errors=True)


def roll_back(root, plan):
    work = root / WORK
    failed = []
    for name in [*plan["replace"], *plan["remove"]]:
        backup, target = work / "old" / name, inside(root, name)
        try:
            if target.exists() and digest(target) == digest(backup):
                continue
            again = work / "again" / name      # the backup stays until every file is back
            again.unlink(missing_ok=True)
            save(backup, again, link=False)
            put(again, target, work / "aside")
        except OSError as error:
            failed.append(f"{name}: {error}")
    for name, value in plan["add"].items():
        target = inside(root, name)
        try:
            if target.exists() and digest(target) == value:
                target.unlink()
        except OSError:
            pass   # a new file nobody uses
    clear_bytecode(root, [*plan["replace"], *plan["remove"]])
    if failed:
        raise KitUpdateError("The previous version could not be put back completely. Close the programs that use this folder and start "
                             "Liftoff again.\n\n" + "\n".join(failed[:5]))
    write_plan(work, plan | {"state": "restored"})


def starts(root):
    """Does the new launcher load? Its own --help imports everything and opens no window."""
    env = dict(os.environ, **{CHECKING: "1"})
    try:
        done = subprocess.run([sys.executable, "-B", "-m", "launcher", "--help"], cwd=root, env=env, stdin=subprocess.DEVNULL,
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=120,
                              creationflags=subprocess.CREATE_NO_WINDOW if WINDOWS else 0)
    except (OSError, subprocess.SubprocessError) as error:
        return str(error)
    return "" if done.returncode == 0 else done.stderr.decode("utf-8", "replace").strip()[-600:] or f"exit code {done.returncode}"


def apply(root):
    """Install the waiting kit; the launcher must be closed and nothing of it imported later. Raises KitUpdateError with the old
    version back in place."""
    root = Path(root).resolve()
    with locked(root):
        work = root / WORK
        new = work / "new"
        before, after = listed(root), listed(new)
        if before is None or after is None:
            raise KitUpdateError("The update is not complete. Download it again.")
        bad = problems(new)
        if bad:
            raise KitUpdateError(f"The downloaded update is damaged ({bad[0]}). Nothing was changed. Download it again.")
        plan = {"state": "applying", "from": version(root), "to": version(new), "replace": [], "add": {}, "remove": []}
        try:
            for name, value in [*after.items(), (LIST, digest(new / LIST))]:
                if name in PLAYERS:
                    continue
                target = inside(root, name)
                if not target.exists():
                    plan["add"][name] = value
                    continue
                current = digest(target)
                if current == value:
                    continue
                if name != LIST and current != before.get(name):
                    kept = root / KEPT / (plan["from"] or "before") / name
                    if not kept.exists():
                        save(target, kept, link=False)
                plan["replace"].append(name)
            for name, value in before.items():
                if name not in after and name not in PLAYERS:
                    target = inside(root, name)
                    if target.exists() and digest(target) == value:   # a changed one is the player's
                        plan["remove"].append(name)
            for folder in ("old", "again", "aside"):
                if (work / folder).exists():
                    shutil.rmtree(work / folder)
            for name in [*plan["replace"], *plan["remove"]]:
                save(root / name, work / "old" / name)
            write_plan(work, plan)
        except OSError as error:
            raise KitUpdateError(f"The update could not be prepared. Nothing was changed.\n\n{error}") from error
        try:
            # The launcher last: until then the old one still starts, and puts everything back
            for name in sorted([*plan["replace"], *plan["add"]], key=lambda name: (name == LIST, name.startswith("launcher/"), name)):
                put(new / name, root / name, work / "aside")
            for name in plan["remove"]:
                (root / name).unlink()
            clear_bytecode(root, [*plan["replace"], *plan["add"], *plan["remove"]])
            error = starts(root)
            if error:
                raise KitUpdateError(f"The new version does not start on this PC.\n\n{error}")
            write_plan(work, plan | {"state": "done"})
        except (OSError, KitUpdateError) as error:
            roll_back(root, plan)
            raise KitUpdateError(f"The update was not installed, and version {plan['from']} was put back.\n\n{error}") from error
        for name in plan["remove"]:
            for folder in (root / name).parents:
                if folder == root:
                    break
                try:
                    folder.rmdir()
                except OSError:
                    break
        forget(root)
    return plan["to"]


def recover(root):
    """At every start, before the launcher's other modules: undo an update that was cut short. Returns True when it did."""
    root = Path(root).resolve()
    if os.environ.get(CHECKING) == "1" or not (root / WORK).is_dir():
        return False
    with locked(root, wait=60.0):
        try:
            plan = read_plan(root / WORK)
        except (OSError, ValueError) as error:
            raise KitUpdateError(f"{root / WORK / 'plan.json'} cannot be read.") from error
        if plan is None:
            for folder in ("old", "aside"):     # a finished update left a program that was still in use
                shutil.rmtree(root / WORK / folder, ignore_errors=True)
            try:
                (root / WORK).rmdir()
            except OSError:
                pass                            # downloaded, not installed yet
            return False
        undo = plan.get("state") == "applying"
        if undo:
            roll_back(root, plan)
        forget(root)
        return undo
