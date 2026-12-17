"""Patch day: the whole database update after a game patch, in one command (`cdal patch-day`).

tools/patch-day.ps1 is a thin wrapper that runs this with a Python that has capstone and numpy. The steps are in
docs/maintainers/MAINTAINING.md ("After a game patch"); in short:

Wave 1 (the build pull request)
  1. Put back the mod files an interrupted run set aside (bin64/CDAL-clean-launch.json), make a worktree of
     origin/main in %TEMP%, stop when the database already has the exe or build/<build> is on GitHub.
  2. Resolve the exe on disk (`cdal resolve --no-hooked --match-meta`, about 15 s with cdal-resolve). Its
     build file, summary, report and match data are kept in the worktree's `disk/` folder.
  3. Unless -NoVerify or -Dump: set the mod loaders aside (with the journal), start the game through Steam,
     run `cdal-dump --verify-disk <exe> --canary <RVAs> --dump-if-diff <dump>` while watching the game's
     window (a hang after a patch is the game rebuilding its shaders: reported, and after 10 minutes the game
     is closed and patch day stops), close the game and put the mod files back in a `finally`. The dump is
     resolved only when the header or a .pdata page differed.
  4. `cdal patch-analyze --apply-safe --quarantine` in one process (auto-repair, audit twice, quarantine what
     is still broken or flagged), then `cdal gen`, `cdal validate --check-generated`, `cdal lua-bytes` and the
     registered site packs.
  5. The report goes to dumps/report-<build>.md; the branch build/<build> is pushed and a pull request with a
     compact, tiered body (under GitHub's 65,536 characters) opened, closing the game-update issue.
  6. -AutoMerge: quarantined IDs (no value, no signature in the build's .cdal file) don't block. Only a global
     risk does (wave1_blockers): a changed security flag, an audit or second opinion that didn't run or
     couldn't compare, a failed in-memory check, fewer than 75 % of the previous build's values, an enrolled
     mod that worked (ok or partly) on the previous build and is broken on this one (enrolled_breaks), or CI.
Wave 2 (the repairs)
  7. When IDs stay quarantined or broken: dumps/repair-queue-<build>.json, the branch repair/<build> and a
     draft pull request with the prioritized table. -AutoRepairAI starts a hook of the maintainer's on the
     queue (default off; it never merges).

One run per PC: %LOCALAPPDATA%\\CDAL\\patch-day.lock is held for the whole run (exit 4 when another run holds
it). Every full run writes %LOCALAPPDATA%\\CDAL\\patch-day-result.json (state, build, counts, pull requests,
detail, exit code), which tools/patch-watch.ps1 reads. The progress window (tools/patch-progress.pyw) reads
patch-day-plan.json, patch-day-step.json and patch-day-progress.json next to it.
"""

from __future__ import annotations

import json
import mmap
import os
import re
import shutil
import struct
import subprocess
import tempfile
import sys
import time
import uuid
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack, contextmanager
from dataclasses import dataclass, field
from datetime import datetime
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
APP_ID = 3321460
EXE_NAME = "CrimsonDesert.exe"
PROCESS = "CrimsonDesert.exe"
# Files in bin64 that load code into the game: ASI loaders and ReShade. Microsoft-signed copies are never moved.
PROXY_DLLS = ("dinput8.dll", "winmm.dll", "version.dll", "winhttp.dll", "wininet.dll", "dsound.dll",
              "xinput1_3.dll", "xinput1_4.dll", "dxgi.dll", "d3d11.dll", "d3d12.dll", "opengl32.dll")
JOURNAL = "CDAL-clean-launch.json"
ASIDE = "_cdal_clean_launch"
EXIT_NEW = 3        # -Check: the installed exe is new
EXIT_BUSY = 4       # another patch day holds the lock
MIN_RESOLVED = 0.75  # -AutoMerge: share of the previous build's values the new build must keep
BODY_MAX = 60000    # GitHub refuses a description over 65,536 characters
HANG_REPORT_S = 60
HANG_LIMIT_S = 600
PLAN_STEPS = ("Read the new exe", "Resolve the exe on disk", "Check the running game (and dump it)",
              "Analyze, repair and quarantine", "Generate and validate", "Commit and push build branch",
              "Pull request", "Merge", "Repair queue (wave 2)")


class Stop(Exception):
    """A run that ends early on purpose: the message is the result, `code` the exit code."""

    def __init__(self, msg: str, code: int = 0, state: str = "nothing"):
        super().__init__(msg)
        self.code, self.state = code, state


class Failure(Exception):
    """A run that failed: the message says why and what to do."""


@dataclass
class Options:
    game_dir: str | None = None
    game_version: str | None = None
    menu_delay: int = 120
    keep_mods: bool = False
    no_pull_request: bool = False
    resume: bool = False
    run_id: str | None = None
    force: bool = False
    check: bool = False
    rehearse: bool = False
    dump: str | None = None
    always_dump: bool = False
    no_verify: bool = False
    verify: bool = False
    ghidra: bool = False  # start the background Ghidra import (off by default since 1.0.0.3999's patch day)
    no_ghidra: bool = False  # kept so older callers still work; wins over `ghidra`
    no_progress_window: bool = False
    auto_merge: bool = False
    check_timeout: int = 45
    no_auto_repair: bool = False
    auto_repair_ai: bool = False
    defer_suggestions: bool = False
    research_during_ci: bool = False
    repo: Path = REPO
    state_dir: Path | None = None   # default: %LOCALAPPDATA%\CDAL
    temp: Path | None = None        # default: %TEMP%


def _state_dir(o: Options) -> Path:
    return Path(o.state_dir or Path(os.environ.get("LOCALAPPDATA", Path.home())) / "CDAL")


def _temp(o: Options) -> Path:
    import tempfile

    return Path(o.temp or os.environ.get("TEMP") or tempfile.gettempdir())


# --- One run per PC -----------------------------------------------------------------------------------------

_LOCK_AT = 1 << 30  # the byte that is locked; the owner line at the start of the file stays readable


class Lock:
    """%LOCALAPPDATA%\\CDAL\\patch-day.lock, held with an OS lock for the whole run. Windows and the kernel
    release it when the process ends, however it ends, so there is nothing to clean up. A run of the old
    PowerShell patch day (which held the file without write sharing) counts as holding it too."""

    def __init__(self, path: Path):
        self.path, self.f, self.owner = path, None, ""

    def acquire(self, owner: str) -> bool:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        try:
            f = open(self.path, "a+b")
        except OSError:
            self.owner = self._read_owner()
            return False
        try:
            if os.name == "nt":
                import msvcrt

                f.seek(_LOCK_AT)
                msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl

                fcntl.flock(f.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            f.close()
            self.owner = self._read_owner()
            return False
        f.seek(0)
        f.truncate()
        f.write(owner.encode("utf-8"))
        f.flush()
        self.f = f
        return True

    def _read_owner(self) -> str:
        try:
            with open(self.path, "rb") as f:
                return f.read(4096).decode("utf-8", "replace").strip()
        except OSError:
            return ""

    def release(self) -> None:
        if self.f is None:
            return
        try:
            if os.name == "nt":
                import msvcrt

                self.f.seek(_LOCK_AT)
                msvcrt.locking(self.f.fileno(), msvcrt.LK_UNLCK, 1)
        except OSError:
            pass
        self.f.close()
        self.f = None


def game_slot_file(repo: Path) -> Path:
    if override := os.environ.get("CDAL_GAME_SLOT_FILE"):
        return Path(override)
    # Match the app updater's [game] slot_file override, also on Python 3.10 without tomllib.
    if appdata := os.environ.get("APPDATA"):
        cfg = Path(appdata) / "CDAL Command Center" / "agent.toml"
        if cfg.is_file():
            game = False
            for line in cfg.read_text(encoding="utf-8-sig").splitlines():
                line = line.strip()
                if line.startswith("["):
                    game = line.partition("]")[0].strip("[ ") == "game"
                if game and re.match(r"^slot_file\s*=", line):
                    value = line.split("=", 1)[1].strip()
                    path = value.split("'")[1] if value.startswith("'") else json.JSONDecoder().raw_decode(value)[0]
                    if path:
                        return Path(path)
    return repo / ".work" / "GAME-SLOT.txt"


@contextmanager
def game_slot(repo: Path):
    """Share the Command Center game reservation with scheduled checks and manual launches."""
    slot = game_slot_file(repo)
    lock = Lock(Path(str(slot) + ".lock"))
    suffix = " [CDAL lease]"
    owner = f"CDAL patch day (process {os.getpid()}){suffix}"
    have_lock = lock.acquire(owner)
    claimed = False
    try:
        text = slot.read_text(encoding="utf-8-sig") if slot.exists() else ""
        line = next((s.strip() for s in text.splitlines() if s.strip()), "")
        job = os.environ.get("CDAL_COMMAND_CENTER_JOB")
        inherited = job and line.startswith("CDAL Command Center:") and f"(job {job}), since " in line
        if not have_lock:
            if not inherited:
                raise Stop(f"Game slot busy ({line or slot}). Try again later.", EXIT_BUSY)
        elif not inherited:
            if line and not line.lower().startswith("free") and not line.endswith(suffix):
                raise Stop(f"Game slot busy ({line}). Try again later.", EXIT_BUSY)
            # A lease marker without its OS lock belongs to an interrupted job.
            slot.write_text(owner, encoding="utf-8")
            claimed = True
        yield
    finally:
        try:
            if claimed and slot.exists() and slot.read_text(encoding="utf-8-sig") == owner:
                slot.unlink()
        finally:
            lock.release()


# --- What the progress window and the patch watch read ------------------------------------------------------

def _write_json(path: Path, doc: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(json.dumps(doc, ensure_ascii=False, indent=1), encoding="utf-8")
    os.replace(tmp, path)


class Status:
    """The step (patch-day-step.json), the checklist (patch-day-plan.json, the format tools/patch-progress.pyw
    reads and `patch-progress.pyw --plan` writes) and the console window's title. Never stops patch day."""

    def __init__(self, state_dir: Path, enabled: bool = True):
        self.step_file = state_dir / "patch-day-step.json"
        self.plan_file = state_dir / "patch-day-plan.json"
        self.progress_file = state_dir / "patch-day-progress.json"
        self.enabled = enabled
        self.build = ""
        self.last = ""
        self.running: str | None = None

    def say(self, msg: str) -> None:
        self.last = msg
        print(f"[patch-day] {msg}", flush=True)
        if os.name == "nt":
            try:
                import ctypes

                title = f"CDAL patch day{' ' + self.build if self.build else ''}: {msg}"
                ctypes.windll.kernel32.SetConsoleTitleW(title[:200])
            except Exception:
                pass
        self.step(msg)

    def step(self, msg: str, state: str = "running") -> None:
        if not self.enabled:
            return
        try:
            _write_json(self.step_file, {"step": msg, "build": self.build, "state": state, "at": int(time.time()),
                                         "pid": os.getpid(), "wave": 1})
        except OSError:
            pass

    def reset(self) -> None:
        if not self.enabled:
            return
        try:
            _write_json(self.plan_file, {"build": self.build,
                                         "items": [{"title": t, "state": "todo", "detail": ""} for t in PLAN_STEPS]})
        except OSError:
            pass

    def plan(self, title: str, state: str, detail: str = "", log: Path | None = None) -> None:
        if state == "running":
            self.running = title
        elif self.running == title:
            self.running = None
        if not self.enabled:
            return
        try:
            doc = json.loads(self.plan_file.read_text(encoding="utf-8")) if self.plan_file.exists() else {}
        except (OSError, ValueError):
            doc = {}
        if self.build and not doc.get("build"):
            doc["build"] = self.build
        items = doc.setdefault("items", [])
        hit = next((i for i in items if i.get("title") == title), None)
        if hit is None:
            hit = {"title": title}
            items.append(hit)
        if state == "running" and hit.get("state") != "running":
            hit["since"] = int(time.time())
        hit["state"], hit["detail"] = state, detail
        if log is not None:
            hit["log"] = str(log)
        try:
            _write_json(self.plan_file, doc)
        except OSError:
            pass


def write_result(path: Path, **fields) -> dict:
    """%LOCALAPPDATA%\\CDAL\\patch-day-result.json: how the last full run ended, for tools/patch-watch.ps1, the
    Command Center and a maintainer. `state` is running, nothing, rehearsed, committed, pr-open, merged or
    failed."""
    doc = {"state": None, "build": None, "previous_build": None, "steam_build": None, "resolved": None,
           "quarantined": None, "repaired": None, "pr_url": None, "repair_pr_url": None, "detail": "",
           "exit_code": None, "at": datetime.now().astimezone().isoformat(timespec="seconds")}
    doc.update(fields)
    try:
        _write_json(path, doc)
    except OSError:
        pass
    return doc


# --- The game on this PC ------------------------------------------------------------------------------------

def find_game_dir() -> Path:
    """The Crimson Desert folder in any Steam library of this user."""
    try:
        import winreg

        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as k:
            steam = Path(winreg.QueryValueEx(k, "SteamPath")[0])
    except (ImportError, OSError):
        raise Failure("Steam not found; pass -GameDir.")
    libs = [steam] + library_folders(steam / "steamapps" / "libraryfolders.vdf")
    for lib in libs:
        d = install_dir(lib / "steamapps" / f"appmanifest_{APP_ID}.acf")
        if d:
            return lib / "steamapps" / "common" / d
    raise Failure("Crimson Desert not found in any Steam library; pass -GameDir.")


def library_folders(vdf: Path) -> list[Path]:
    try:
        text = vdf.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return []
    return [Path(m.group(1).replace("\\\\", "\\")) for m in re.finditer(r'"path"\s+"([^"]+)"', text)]


def _acf_field(acf: Path, key: str) -> str | None:
    try:
        m = re.search(rf'"{key}"\s+"([^"]+)"', acf.read_text(encoding="utf-8", errors="replace"))
    except OSError:
        return None
    return m.group(1) if m else None


def install_dir(acf: Path) -> str | None:
    return _acf_field(acf, "installdir")


def steam_build_id(game_dir: Path) -> str | None:
    return _acf_field(game_dir.parent.parent / f"appmanifest_{APP_ID}.acf", "buildid")


def exe_version(path: Path) -> str | None:
    """The file version (VS_FIXEDFILEINFO after the "VS_VERSION_INFO" key) of an exe, "1.0.0.3840", or None
    (no version resource, or 0.0.0.0)."""
    key = "VS_VERSION_INFO".encode("utf-16-le")
    with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        at = m.rfind(key)
        while at >= 0:
            sig = m.find(b"\xbd\x04\xef\xfe", at, at + len(key) + 16)
            if sig >= 0 and sig + 16 <= len(m):
                ms, ls = struct.unpack_from("<II", m, sig + 8)
                v = f"{ms >> 16}.{ms & 0xFFFF}.{ls >> 16}.{ls & 0xFFFF}"
                return None if v == "0.0.0.0" else v
            at = m.rfind(key, 0, at)
    return None


def header_fingerprint(b: bytes) -> str | None:
    """"0x<TimeDateStamp>/0x<SizeOfImage>" from the first bytes of a PE, as patch day reports it."""
    if len(b) < 0x40 or b[:2] != b"MZ":
        return None
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    if pe + 24 + 60 > len(b) or b[pe:pe + 4] != b"PE\0\0":
        return None
    return f"0x{struct.unpack_from('<I', b, pe + 8)[0]:08X}/0x{struct.unpack_from('<I', b, pe + 24 + 56)[0]:X}"


def file_fingerprint(path: Path) -> str | None:
    with open(path, "rb") as f:
        return header_fingerprint(f.read(4096))


def known_image(image: Path, fingerprints: set[tuple[int, int]]) -> bool:
    from . import pe
    fp = pe.fingerprint(image)
    return (int(fp["pe_timestamp"], 0), int(fp["size_of_image"], 0)) in fingerprints


def pick_canaries(sections, rvas, n: int = 10) -> list[int]:
    """Up to `n` of `rvas` (function values the exe on disk resolved), spread over the image, that lie in an
    executable section the protector writes (.text1, .tls$ and so on: any executable one). cdal-dump
    --verify-disk waits until each reads the same as on disk, or stops changing, before it compares pages."""
    ex = [(s.rva, s.rva + s.size) for s in sections if s.executable]
    ok = sorted({r for r in rvas if any(a <= r < b - 16 for a, b in ex)})
    if len(ok) <= n:
        return ok
    return [ok[(len(ok) - 1) * i // (n - 1)] for i in range(n)]


# --- Moving the mod loaders aside, with a journal so an interrupted run can put them back -------------------

def _is_microsoft(path: Path) -> bool:
    """Authenticode-signed by Microsoft (a system copy of dxgi.dll and the like): never moved."""
    if os.name != "nt":
        return False
    ps = ("$s = Get-AuthenticodeSignature -LiteralPath $env:CDAL_FILE; "
          "if ($s.Status -eq 'Valid' -and $s.SignerCertificate.Subject -match 'O=Microsoft Corporation') { 'yes' }")
    r = subprocess.run(["powershell.exe", "-NoProfile", "-Command", ps], capture_output=True, text=True,
                       env={**os.environ, "CDAL_FILE": str(path)})
    return r.stdout.strip() == "yes"


def restore_mods(bin64: Path, say=print) -> int:
    """Puts back what a run set aside (the journal's `to` -> `from`). Stops when both files exist."""
    journal = bin64 / JOURNAL
    if not journal.exists():
        return 0
    moved = json.loads(journal.read_text(encoding="utf-8-sig"))
    if isinstance(moved, dict):
        moved = [moved]
    for m in moved:
        src, dst = Path(m["to"]), Path(m["from"])
        if src.exists():
            if dst.exists():
                raise Failure(f"Both {dst} and {src} exist; sort it out by hand, then delete {journal}.")
            shutil.move(str(src), str(dst))
    journal.unlink()
    aside = bin64 / ASIDE
    if aside.is_dir() and not any(aside.iterdir()):
        aside.rmdir()
    say(f"Mod loaders put back ({len(moved)} files).")
    return len(moved)


def disable_mods(bin64: Path, say=print, is_microsoft=_is_microsoft) -> list[dict]:
    """Moves every non-Microsoft proxy DLL in bin64 to bin64/_cdal_clean_launch, writing the journal first."""
    aside = bin64 / ASIDE
    moved = [{"from": str(bin64 / n), "to": str(aside / n)} for n in PROXY_DLLS
             if (bin64 / n).exists() and not is_microsoft(bin64 / n)]
    if not moved:
        say("No mod loaders in bin64; the game starts clean as it is.")
        return []
    aside.mkdir(exist_ok=True)
    (bin64 / JOURNAL).write_text(json.dumps(moved, indent=1), encoding="utf-8")
    for m in moved:
        shutil.move(m["from"], m["to"])
    say("Set aside for the check: " + ", ".join(Path(m["from"]).name for m in moved))
    return moved


# --- The running game (Windows) -----------------------------------------------------------------------------

class Game:
    """The game's process, through the Win32 API. Only used on Windows."""

    def __init__(self, pid: int):
        self.pid = pid

    @staticmethod
    def find(name: str = PROCESS) -> "Game | None":
        if os.name != "nt":
            return None
        import ctypes
        from ctypes import wintypes

        k32 = ctypes.windll.kernel32
        snap = k32.CreateToolhelp32Snapshot(0x2, 0)

        class PE32(ctypes.Structure):
            _fields_ = [("dwSize", wintypes.DWORD), ("cntUsage", wintypes.DWORD), ("th32ProcessID", wintypes.DWORD),
                        ("th32DefaultHeapID", ctypes.c_void_p), ("th32ModuleID", wintypes.DWORD),
                        ("cntThreads", wintypes.DWORD), ("th32ParentProcessID", wintypes.DWORD),
                        ("pcPriClassBase", ctypes.c_long), ("dwFlags", wintypes.DWORD),
                        ("szExeFile", ctypes.c_wchar * 260)]
        e = PE32()
        e.dwSize = ctypes.sizeof(PE32)
        try:
            ok = k32.Process32FirstW(snap, ctypes.byref(e))
            while ok:
                if e.szExeFile.lower() == name.lower():
                    return Game(e.th32ProcessID)
                ok = k32.Process32NextW(snap, ctypes.byref(e))
        finally:
            k32.CloseHandle(snap)
        return None

    @staticmethod
    def require_stopped() -> None:
        if Game.find():
            raise Stop("The game is running. Close it and retry when the game slot is free.", EXIT_BUSY)

    def alive(self) -> bool:
        import ctypes

        k32 = ctypes.windll.kernel32
        h = k32.OpenProcess(0x1000 | 0x00100000, False, self.pid)  # QUERY_LIMITED_INFORMATION | SYNCHRONIZE
        if not h:
            return False
        try:
            return k32.WaitForSingleObject(h, 0) == 0x102  # WAIT_TIMEOUT: still running
        finally:
            k32.CloseHandle(h)

    def _windows(self) -> list[int]:
        import ctypes
        from ctypes import wintypes

        u32 = ctypes.windll.user32
        out: list[int] = []
        proto = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

        def cb(hwnd, _):
            pid = wintypes.DWORD()
            u32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
            if pid.value == self.pid and u32.IsWindowVisible(hwnd):
                out.append(hwnd)
            return True
        u32.EnumWindows(proto(cb), 0)
        return out

    def responding(self) -> bool:
        """False when the game's window has stopped answering messages (Windows' "Not responding")."""
        import ctypes

        wins = self._windows()
        return not wins or not any(ctypes.windll.user32.IsHungAppWindow(w) for w in wins)

    def header(self) -> str | None:
        """The PE header fingerprint of the game's exe in memory, or None while it can't be read."""
        import ctypes
        from ctypes import wintypes

        k32, psapi = ctypes.windll.kernel32, ctypes.windll.psapi
        h = k32.OpenProcess(0x1000 | 0x0010, False, self.pid)
        if not h:
            return None
        try:
            mods = (ctypes.c_void_p * 1)()
            need = wintypes.DWORD()
            if not psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 2) or not mods[0]:
                return None
            buf = (ctypes.c_ubyte * 0x1000)()
            got = ctypes.c_size_t()
            if not k32.ReadProcessMemory(h, ctypes.c_void_p(mods[0]), buf, 0x1000, ctypes.byref(got)):
                return None
            return header_fingerprint(bytes(buf))
        finally:
            k32.CloseHandle(h)

    def close(self) -> None:
        """Asks the game to close (WM_CLOSE), then ends it after 30 s; waits a few seconds for Steam."""
        import ctypes

        if not self.alive():
            return
        for w in self._windows():
            ctypes.windll.user32.PostMessageW(w, 0x0010, 0, 0)
        for _ in range(30):
            if not self.alive():
                break
            time.sleep(1)
        else:
            self.kill()
        time.sleep(3)  # let Steam see the game exit before files move back

    def kill(self) -> None:
        import ctypes

        k32 = ctypes.windll.kernel32
        h = k32.OpenProcess(0x0001 | 0x00100000, False, self.pid)
        if h:
            k32.TerminateProcess(h, 1)
            k32.WaitForSingleObject(h, 15000)
            k32.CloseHandle(h)


def watch_game(game, done, say, hang_report: int = HANG_REPORT_S, hang_limit: int = HANG_LIMIT_S,
               clock=time.monotonic, sleep=time.sleep, every: float = 5) -> None:
    """Waits until `done()` while watching the game (#548). On the first start after a patch the game rebuilds
    its shaders and its window stops responding for minutes (1.0.0.3840): that is reported after `hang_report`
    seconds. After `hang_limit` seconds without a response the game is ended and patch day stops, so a rerun
    starts fresh. A game that exits stops patch day too."""
    hung_since = None
    told = False
    while not done():
        if not game.alive():
            raise Failure("The game exited while patch day was checking it.")
        if game.responding():
            if told:
                say("The game responds again.")
            hung_since, told = None, False
        else:
            now = clock()
            hung_since = hung_since if hung_since is not None else now
            hung = int(now - hung_since)
            if hung >= hang_report and not told:
                say(f"The game hasn't responded for {hung} s. On the first start after a patch it rebuilds its "
                    f"shaders and looks frozen for a while; patch day waits up to {hang_limit} s.")
                told = True
            if hung >= hang_limit:
                game.kill()
                raise Failure(f"The game didn't respond for {hung} s and was closed. Run patch day again; the "
                              "second start is usually quicker.")
        sleep(every)


# --- Wave 1: what may merge by itself -----------------------------------------------------------------------

def is_enrolled_queue_item(q: dict) -> bool:
    """True when a repair queue entry is used by at least one enrolled mod."""
    if q.get("enrolled_mods"):
        return True
    return any(isinstance(u, str) and u.startswith("enrolled:") for u in (q.get("users") or ()))


def enrolled_missing(db_root: Path, build: str, previous: str | None = None) -> tuple[list[dict], int]:
    """Enrolled mods (`db/mods`) missing at least one ID on `build`, ordered broken-first then by name.
    Returns `(hits, total_enrolled)` where each hit has `name`, `status`, `before`, `off`, and `missing`
    (unique missing IDs, core-feature IDs first then by numeric ID)."""
    from . import mods, sourcedb

    if not (Path(db_root) / "mods").is_dir():
        return [], 0
    db = sourcedb.load(db_root)
    if db.root is None:
        return [], 0
    enrolled = mods.load(db)
    builds = {b.build: b for b in db.builds}
    new, old = builds.get(build), builds.get(previous) if previous else None
    if new is None:
        return [], len(enrolled)
    symbols = db.by_name()
    hits = []
    statuses = mods.build_statuses(db, enrolled, builds=[new, old] if old else [new])
    for m in enrolled:
        st = statuses[m.key][build]
        if not st["off"]:
            continue
        before = statuses[m.key][previous]["status"] if old is not None else None
        core_ids = {n for f in m.features if f.core for n in f.ids}
        miss_names = list(dict.fromkeys(n for o in st["off"] for n in o["missing"]))
        missing = sorted(
            [{"id": symbols[n].id, "name": n, "core": n in core_ids} for n in miss_names if n in symbols],
            key=lambda x: (0 if x["core"] else 1, x["id"]),
        )
        hits.append({"name": m.name, "status": st["status"], "before": before, "off": st["off"],
                     "missing": missing})
    hits.sort(key=lambda h: (0 if h["status"] == "broken" else 1, h["name"].casefold()))
    return hits, len(enrolled)


def format_enrolled_quick_scan(hits: list[dict], enrolled_total: int) -> list[str]:
    """Console summary lines for `enrolled_missing()`, right after the initial disk/dump resolve."""
    if enrolled_total == 0:
        return []
    if not hits:
        return ["Quick scan: all enrolled mods resolved cleanly."]
    lines = ["Quick scan: enrolled mods missing IDs before auto-repair (provisional until adapters are audited):"]
    for h in hits:
        prev = f", was {h['before']}" if h["before"] else ""
        ids = ", ".join(f"{x['id']} {x['name']}" + (" [core]" if x["core"] else "") for x in h["missing"])
        lines.append(f"  - {h['name']} ({h['status']}{prev}): {ids}")
    return lines


def enrolled_transitions(db_root: Path, previous: str | None, build: str) -> list[tuple[str, str, str]]:
    """Compare final catalog states, including replacement groups and audited adapters."""
    from . import mods, sourcedb

    db = sourcedb.load(db_root)
    builds = {b.build: b for b in db.builds}
    if previous not in builds or build not in builds:
        return []
    enrolled = mods.load(db)
    states = mods.build_statuses(db, enrolled, builds=[builds[previous], builds[build]])
    return sorted((m.name, states[m.key][previous]["status"], states[m.key][build]["status"])
                  for m in enrolled)


def wave1_progress(db_root: Path, build: str, stage: str) -> dict:
    """Public Wave 1 progress snapshot for patch-day.json: resolved/total/quarantined counts and enrolled mod
    statuses (ok/partly/broken). Contains no errors, file paths, ID names, or non-enrolled mods."""
    if stage not in ("initial", "analyzed"):
        return {}
    from . import mods, sourcedb

    db = sourcedb.load(db_root)
    counts = {b.build: ids for b, ids in mods.id_counts(db)}
    builds = {b.build: b for b in db.builds}
    if build not in builds or build not in counts:
        return {}
    ids = counts[build]
    enrolled = mods.load(db)
    states = mods.build_statuses(db, enrolled, builds=[builds[build]])
    mod_states = {m.key: st for m in sorted(enrolled, key=lambda x: x.key)
                  if (st := states[m.key][build]["status"]) in ("ok", "partly", "broken")}
    return {
        "stage": stage,
        "resolved": int(ids["found"]),
        "total": int(ids["total"]),
        "quarantined": int(ids["lost_why"].get("quarantined", 0)),
        "mods": mod_states,
    }


def newly_broken(transitions) -> list[str]:
    return [name for name, old, new in transitions if old in ("ok", "partly") and new == "broken"]


def enrolled_breaks(db_root: Path, previous: str | None, build: str) -> list[str]:
    return newly_broken(enrolled_transitions(db_root, previous, build))


def transition_lines(transitions) -> list[str]:
    if not transitions:
        return []
    return ["### Enrolled mods after quarantine", ""] + [
        f"- {name}: {old} -> {new}" for name, old, new in transitions
    ] + [""]


def wave1_blockers(analysis: dict | None, previous_resolved: int, resolved: int, verified: bool | None,
                   verify_failed: str | None, has_gh: bool, enrolled_broken: list[str] | None = None) -> list[str]:
    """Why -AutoMerge must not merge the build pull request. An ID that is broken or flagged is quarantined
    (no value, no signature in the build's .cdal file, BSX's events for it stay off) and doesn't block: only
    what puts the whole build in doubt does. Broken enrolled mods (`enrolled_broken`) are reported in the PR
    and prioritized first in Wave 2, without holding back Wave 1 for working mods.
    CI is checked after this, on the pull request."""
    out = []
    if analysis is None:
        return ["the patch analysis (audit and repairs) didn't run"]
    last = analysis.get("second_audit") or analysis.get("first_audit")
    first = analysis.get("first_audit")
    if not first or not last:
        out.append("the value audit didn't run")
    else:
        if not first.get("compared"):
            out.append(f"the value audit couldn't compare with {analysis.get('previous_build')} (no copy in dumps)")
        sec = sorted(set(first.get("security_changes") or []) | set(last.get("security_changes") or []))
        if sec:
            out.append("the exe's security flags changed: " + "; ".join(sec))
        inc = list(dict.fromkeys((first.get("incomplete") or []) + (last.get("incomplete") or [])))
        if inc:
            out.append("the audit is incomplete: " + "; ".join(inc))
        for check in (first, last):
            coverage = check.get("signature_coverage")
            if coverage is not None and any(coverage.get(k) is None for k in ("lost_backup", "lost_proof")):
                out.append("the previous image's match data is incomplete")
                break
        if first.get("second_opinion") is None:
            out.append("the second opinion (function matcher) didn't run")
    if verify_failed:
        out.append(f"the in-memory check failed: {verify_failed}")
    elif not verified:
        out.append("the running game wasn't checked against the exe on disk")
    if previous_resolved and resolved < MIN_RESOLVED * previous_resolved:
        out.append(f"only {resolved} of the previous build's {previous_resolved} values resolved after the "
                   f"repairs (under {int(MIN_RESOLVED * 100)} %)")
    if not has_gh:
        out.append("the GitHub CLI (gh) isn't installed")
    return out


def require_complete_analysis(analysis, build, prev):
    if (analysis.get("build") != build or analysis.get("previous_build") != prev
            or not analysis.get("wrote_build") or not analysis.get("first_audit")):
        raise Failure("Missing or mismatched patch analysis. No build will be submitted.")
    for audit in (analysis["first_audit"], analysis.get("second_audit") or analysis["first_audit"]):
        coverage = audit.get("signature_coverage") or {}
        if (not audit.get("compared") or audit.get("incomplete") or audit.get("second_opinion") is not True
                or any(coverage.get(k) is None for k in ("lost_backup", "lost_proof"))):
            raise Failure("Incomplete patch analysis. Review logs/analyze.log before submitting a build.")


def finished_detail(merged: bool, auto_merge: bool, blockers: list[str], url: str, stored: int,
                    previous_resolved: int, queue: list[dict], repair_url: str | None) -> str:
    """patch-day.json's and patch-day-result.json's `detail` when a run ends with a pull request: Wave 1 (stored of
    the previous build's values) and, when IDs are left, Wave 2 with its tier 0 and tier 1 counts. The Discord bot
    shows it as it is."""
    n = f"{stored:,} / {previous_resolved:,}" if previous_resolved else f"{stored:,} values"
    if merged:
        out = f"Wave 1 merged ({n}). Check the CDAL Hub for verified downloads."
    elif auto_merge:
        out = f"Wave 1 open ({n}), not merged by itself: {'; '.join(blockers)}. Look at {url}."
    else:
        out = f"Wave 1 open ({n}): {url}. Merge it when you're happy with it."
    if repair_url:
        t = tier_counts(queue)
        out += (f" Wave 2 repairs pending for {len(queue):,} IDs (Tier 0: {t[0]:,}, Tier 1: {t[1]:,}): "
                f"{repair_url}.")
    return out


def tier_counts(queue: list[dict]) -> list[int]:
    return [sum(1 for q in queue if q.get("tier") == t) for t in range(3)]


def repairs_fields(quarantined: int, queue: list[dict], repair_url: str | None) -> dict:
    """The optional fields patch-day.json gets when a run ends with Wave 2 repairs open (IDs quarantined and a
    repair/<build> pull request): repairs_open, quarantined, tier0 and tier1. Empty otherwise, so a status without
    repairs looks as it always did."""
    if not quarantined or not repair_url:
        return {}
    t = tier_counts(queue)
    return {"repairs_open": True, "quarantined": int(quarantined), "tier0": t[0], "tier1": t[1]}


def limit_body(text: str, footer: str, full_name: str, limit: int = BODY_MAX) -> str:
    """`text` cut at a line end so that it fits with `footer` in a pull request description."""
    if len(text) + len(footer) <= limit:
        return text
    note = (f"\n\n---\n\nThe report is {len(text)} characters, more than GitHub allows in a description, so it is "
            f"cut here. The whole report is in `dumps\\{full_name}` on the PC that ran patch day.\n")
    room = max(0, limit - len(footer) - len(note))
    cut = text.rfind("\n", 0, min(room, len(text)))
    return text[:cut if cut >= 0 else room] + note


def _queue_rows(queue: list[dict], limit: int) -> list[str]:
    rows = ["| Tier | ID | Name | Users | Nexus mods | Why | Suggestion |", "|---:|---:|---|---|---:|---|---|"]
    for q in queue[:limit]:
        s = q.get("suggestion")
        sug = f"`{s['value']}` {s.get('confidence') or s.get('status')}" if s else ""
        why = "; ".join(q.get("why", [])).replace("|", "/")
        if len(why) > 160:
            why = why[:157] + "..."
        rows.append(f"| {q['tier']} | {q['id']} | `{q['name']}` | {', '.join(q.get('users', []))} | "
                    f"{q.get('nexus_mods', 0)} | {why} | {sug} |")
    if len(queue) > limit:
        rows.append(f"\n{len(queue) - limit} more in the repair queue file.")
    return rows


def wave1_body(build: str, analysis: dict | None, resolved: int, previous_resolved: int, source: str,
               check_line: str, lua_note: str, blockers: list[str], auto_merge: bool, issue: int | None,
               report_name: str, transitions=(), enrolled_pitfalls=(), steam_build: str | None = None) -> str:
    """The build pull request's description: what the build keeps, what is quarantined by tier, and whether it
    may merge by itself. The whole report stays in dumps\\report-<build>.md."""
    from . import pitfalls

    a = analysis or {}
    queue = a.get("queue") or []
    t = tier_counts(queue)
    prev = a.get("previous_build") or "the previous build"
    steam_note = f" Steam build `{steam_build}`." if steam_build else ""
    out = [f"Game build {build}, from {source}, against {prev}.{steam_note}", "",
           f"- **{resolved}** values stored ({previous_resolved} on {prev})",
           f"- **{len(a.get('applied') or [])}** repaired by `cdal patch-analyze --apply-safe` and kept, "
           f"{len(a.get('reverted') or {})} reverted",
           f"- **{len(a.get('quarantined') or {})}** quarantined: no value and no signature in this build's "
           f"`.cdal` file, so CDAL answers \"no value\" at once and BSX keeps their events off",
           f"- **{len(a.get('carried_unavailable') or {})}** still unavailable as on {prev}: changed meaning or "
           "removed there, no value here, carried into this build's `unavailable` (no signature either)",
           f"- repair queue: **{t[0]}** for BSX and enrolled mods (tier 0), **{t[1]}** used by scanned Nexus mods "
           f"(tier 1), **{t[2]}** research only (tier 2)", "", check_line, "", lua_note, ""]
    out += transition_lines(transitions)
    out += pitfalls.summary_lines(list(enrolled_pitfalls))
    if blockers:
        out += [("**Not merging by itself:** " if auto_merge else "**`-AutoMerge` would not merge this:** ")
                + "; ".join(blockers) + ".", ""]
    elif auto_merge:
        out += ["`-AutoMerge`: no global risk found, so this merges itself once CI passes. Quarantined IDs are "
                "repaired in the wave 2 pull request.", ""]
    tier0 = [q for q in queue if q.get("tier") == 0]
    if tier0:
        enrolled_t0 = [q for q in tier0 if is_enrolled_queue_item(q)]
        out += ["### Tier 0: BSX and enrolled mods", ""]
        if enrolled_t0:
            out += [f"Enrolled mods come first ({len(enrolled_t0)} IDs, core features first), before BSX-only IDs "
                    f"({len(tier0) - len(enrolled_t0)} IDs).", ""]
        out += _queue_rows(tier0, 200) + [""]
    tier1 = [q for q in queue if q.get("tier") == 1]
    if tier1:
        out += ["### Tier 1: used by scanned Nexus mods (most used first)", ""] + _queue_rows(tier1, 60) + [""]
    if t[2]:
        out += [f"Tier 2 (research only): {t[2]} IDs, listed in the repair queue.", ""]
    footer = (f"\nMade by `cdal patch-day` (`tools/patch-day.ps1`) from {source}. The whole report is in "
              f"`dumps\\{report_name}` on the PC that ran it. Merging this publishes a data release with the new "
              "`.cdal` files.\n\nBefore merging: add this patch to `docs/pitfalls/README.md` (what broke, why, "
              "what was fixed, what stays open), review every enrolled-mod pitfall listed above (including "
              "hardcoded build gates, site packs, rigid witnesses, and stale packages), and check open register "
              "entries against this build.\n")
    if issue:
        footer += f"\nCloses #{issue}.\n"
    return limit_body("\n".join(out), footer, report_name) + footer


def wave2_title(build: str, queue: list[dict]) -> str:
    t = tier_counts(queue)
    return f"Repair quarantined/missing IDs for {build} (Tier 0: {t[0]}, Tier 1: {t[1]}, Tier 2: {t[2]})"


def wave2_body(build: str, queue: list[dict], wave1_url: str | None, queue_name: str,
               enrolled_pitfalls=()) -> str:
    from . import pitfalls

    out = [f"Wave 2 of patch day for {build}: the IDs the build pull request "
           f"{'(' + wave1_url + ') ' if wave1_url else ''}quarantined or left without a value, most needed first. "
           f"Repair them on this branch (`git switch repair/{build}`; docs/agents/ID_FINDING.md), take each one "
           "out of the build's `quarantined` list when it has a value, and mark this ready when the tiers you "
           "need are done.", "",
           f"The whole queue, with each ID's old value and repair suggestion, is in `dumps\\{queue_name}` on the "
           "PC that ran patch day. `python -m cdal_tools diff-query` keeps both builds loaded for checking a "
           "candidate signature in milliseconds (docs/maintainers/MAINTAINING.md).", ""]
    out += pitfalls.summary_lines(list(enrolled_pitfalls))
    tier0 = [q for q in queue if q.get("tier") == 0]
    enrolled_t0 = [q for q in tier0 if is_enrolled_queue_item(q)]
    if enrolled_t0:
        out += [f"Tier 0 starts with {len(enrolled_t0)} enrolled-mod IDs (core features first), before "
                f"{len(tier0) - len(enrolled_t0)} BSX-only IDs.", ""]
    out += _queue_rows(queue, 300)
    return limit_body("\n".join(out), "", queue_name)


# --- The run ------------------------------------------------------------------------------------------------

class Run:
    def __init__(self, o: Options):
        self.o = o
        o.run_id = o.run_id or uuid.uuid4().hex
        self.repo = Path(o.repo)
        self.state = _state_dir(o)
        self.status = Status(self.state, enabled=not o.check or o.rehearse)
        self.game_reservation = ExitStack()
        self.py = sys.executable
        self.dumps = self.repo / "dumps"
        self.wt: Path | None = None
        self.build: str | None = None
        self.steam_build: str | None = None
        self.result: dict = {"run_id": o.run_id}
        self.logs: Path | None = None

    # -- running tools

    def say(self, msg: str) -> None:
        self.status.say(msg)

    def run(self, cmd: list[str], cwd: Path | None = None, check: bool = False, quiet: bool = False,
            log: Path | None = None, env: dict | None = None) -> subprocess.CompletedProcess:
        """Runs a command; its output goes to the console (a resolver progress line rewrites itself) and to
        `log` (which the progress window shows live). Returns it with `.stdout` holding everything printed."""
        e = {**os.environ, "PYTHONUNBUFFERED": "1", **(env or {})}
        p = subprocess.Popen(cmd, cwd=str(cwd) if cwd else None, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             env=e, text=True, encoding="utf-8", errors="replace", bufsize=1)
        lines = []
        lf = open(log, "a", encoding="utf-8") if log else None
        try:
            for line in p.stdout:
                lines.append(line)
                if lf:
                    lf.write(line)
                    lf.flush()
                if quiet:
                    continue
                if re.match(r"^\s+\.\.\.\s+\d+% \(", line) and "100%" not in line:
                    print("\r" + line.rstrip()[:150], end="", flush=True)
                else:
                    print(line, end="", flush=True)
        finally:
            p.wait()
            if lf:
                lf.close()
        r = subprocess.CompletedProcess(cmd, p.returncode, "".join(lines), "")
        if check and r.returncode:
            raise Failure(f"{' '.join(map(str, cmd[:4]))} failed (exit {r.returncode}): {r.stdout.strip()[-400:]}")
        return r

    def cdal(self, *args, log: str | None = None, quiet: bool = False) -> int:
        """`python -m cdal_tools --db <worktree>/db ...` with this checkout's tools (the version this script was
        written against) on the worktree's database."""
        env = {"PYTHONPATH": str(self.repo / "python")}
        lp = self.logs / f"{log}.log" if log and self.logs else None
        start = time.monotonic()
        result = self.run([self.py, "-u", "-m", "cdal_tools", "--db", str(self.wt / "db"), *map(str, args)],
                          log=lp, quiet=quiet, env=env)
        if log:
            self.result.setdefault("timings", []).append({"phase": log, "command": args[0],
                                                         "finished_at": datetime.now().astimezone().isoformat(),
                                                         "seconds": round(time.monotonic() - start, 2)})
            if quiet:
                for line in result.stdout.splitlines():
                    if "using the Python scanner" in line or "rejected recipe ops" in line:
                        print(line, flush=True)
        return result.returncode

    @staticmethod
    def remote_call(cmd, *, retry_read=False, timeout=90, env=None):
        """Retry reads only. A timeout on a write must be reconciled with GitHub first."""
        for attempt in range(2 if retry_read else 1):
            try:
                # A child of git or gh can keep an inherited pipe open after the deadline on Windows.
                with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
                    result = subprocess.run(cmd, stdout=out, stderr=err, timeout=timeout,
                                            env={**os.environ, "GIT_TERMINAL_PROMPT": "0",
                                                 "GH_PROMPT_DISABLED": "1", **(env or {})})
                    out.seek(0)
                    err.seek(0)
                    result.stdout = out.read().decode("utf-8", "replace")
                    result.stderr = err.read().decode("utf-8", "replace")
            except subprocess.TimeoutExpired:
                result = subprocess.CompletedProcess(cmd, 124, "", f"timed out after {timeout} seconds")
            if result.returncode == 0 or not retry_read or attempt or (
                    "ls-remote" in cmd and result.returncode == 2):
                return result
            time.sleep(2)

    def git(self, *args, cwd: Path | None = None, check: bool = False) -> subprocess.CompletedProcess:
        r = self.remote_call(["git", "-C", str(cwd or self.repo), *args],
                             retry_read=args[0] in ("fetch", "ls-remote"), timeout=180)
        if check and r.returncode:
            raise Failure(f"git {' '.join(args[:2])} failed: {(r.stdout + r.stderr).strip()}")
        return r

    def gh(self, *args, timeout=None) -> subprocess.CompletedProcess:
        return self.remote_call(["gh", *args], retry_read=args[:2] in (("pr", "list"), ("issue", "list")),
                                timeout=timeout or (20 if args[:2] == ("pr", "view") else 90))

    # -- small steps

    def known(self, image: Path) -> bool:
        code = self.cdal("lookup", image, quiet=True)
        if code in (0, 3):
            return code == 0
        raise Failure(f"cdal lookup failed (exit {code})")

    def preflight(self, previous: Path | None, verify: bool) -> None:
        from . import native

        self.say(f"Python: {self.py}. Previous image: {previous or 'unavailable'}.")
        if not self.fake_prev:
            if previous is None:
                raise Failure("Missing previous image in dumps. Restore it from backup before patch day.")
            try:
                import capstone, numpy  # noqa: F401
                if not self.o.rehearse and not self.o.no_pull_request:
                    import pytest  # noqa: F401
            except ImportError as exc:
                raise Failure(f"{self.py}: {exc}. Install the patch-day dependencies before retrying.") from exc
        if not self.o.no_pull_request:
            if not shutil.which("gh") or self.gh("auth", "status", "--hostname", "github.com").returncode:
                raise Failure("GitHub CLI is not ready. Check gh auth status before retrying.")
            self.say("GitHub CLI: signed in.")
        try:
            resolver = None if native.python_only() else native.find_resolver()
        except SystemExit as exc:
            raise Failure(str(exc)) from exc
        self.say(f"Resolver: {resolver}" if resolver else "Resolver: slower Python fallback (no native resolver selected).")
        if verify:
            self.say(f"Verification tool: {self.dumper()}")

    def previous_matches(self, image: Path, db) -> Path:
        """Read-only scan. Retry once, never reuse evidence from an earlier run or different recipes."""
        from . import audit

        path = self.wt / "previous-match-meta.json"
        expected = {str(s.id): audit.signature_digest(s) for s in db.symbols if s.signatures and not s.retired}
        for attempt in (1, 2):
            path.unlink(missing_ok=True)
            code = self.cdal("resolve", image, "--no-hooked", "--match-meta", path, log="previous", quiet=True)
            if code == 0 and path.is_file():
                try:
                    doc = json.loads(path.read_text(encoding="utf-8"))
                    if (doc.get("image") == str(image) and doc.get("hooked_search") is False
                            and all(doc["ids"][k]["recipes"] == v and isinstance(doc["ids"][k]["values"], dict)
                                    for k, v in expected.items())):
                        return path
                except (KeyError, TypeError, ValueError, AttributeError):
                    pass
            print(f"[patch-day] Previous scan {attempt} failed or returned incomplete evidence.", flush=True)
        raise Failure("Previous scan failed twice. See logs/previous.log in the retained worktree.")

    def candidate_tests(self) -> None:
        """Run the same critical contracts as Wave 2 against the actual candidate, before any push."""
        self.run([self.py, "-m", "pytest", "-q", "-p", "no:cacheprovider", "tests/test_signature_guards.py",
                  "tests/test_build_gates.py", "tests/test_pitfalls.py"], cwd=self.wt / "python",
                 env={"PYTHONPATH": str(self.wt / "python")}, log=self.logs / "candidate-tests.log", check=True)

    def save_exe_copy(self, exe: Path) -> None:
        if not self.build:
            return
        copy = self.dumps / f"{self.build}.exe"
        if copy.exists():
            return
        self.dumps.mkdir(parents=True, exist_ok=True)
        self.say(f"Keeping a copy of this exe as {copy}, for repair suggestions after the next patch.")
        shutil.copy2(exe, copy)

    def previous_image(self, prev: str | None, fingerprints: set[tuple[int, int]]) -> Path | None:
        if not prev:
            return None
        if self.o.rehearse and prev == getattr(self, "fake_prev", None):
            return None  # the stand-in previous build is this exe: there is nothing to compare it with
        originals = [self.dumps / f"{prev}.exe", self.dumps / f"{prev}.cddump",
                     self.dumps / f"{prev.split('.')[-1]}.cddump"]
        if (self.dumps / f"{prev}.prefer-dump").is_file():
            originals = originals[1:] + originals[:1]
        for candidate in originals:
            if candidate.is_file():
                try:
                    if known_image(candidate, fingerprints):
                        return candidate
                except (ValueError, OSError, struct.error) as exc:
                    self.say(f"Cannot read {candidate}: {exc}")
                self.say(f"Skipping previous image {candidate} that does not match {prev}.")
        return None

    def update_packs(self, image: Path) -> None:
        lst = self.state / "packs.txt"
        if not lst.exists():
            return
        for p in [x.strip() for x in lst.read_text(encoding="utf-8-sig").splitlines() if x.strip()]:
            if not (Path(p) / "pack.json").exists():
                self.say(f"Site pack {p} is gone; remove it from {lst}.")
                continue
            self.say(f"Updating site pack {p}...")
            a = ["pack", "update", p, "--image", image] + (["--build", self.build] if self.build else [])
            if self.cdal(*a, log="packs"):
                self.say(f"  Site pack {p} had problems (above). Its report is in {p}\\reports; CDAL's own "
                         "update goes on.")

    def issue(self, slug: str) -> int | None:
        if not self.steam_build or not shutil.which("gh"):
            return None
        r = self.gh("issue", "list", "--repo", slug, "--state", "open", "--label", "game-update", "--search",
                    f"{self.steam_build} in:title", "--json", "number", "--jq", ".[0].number")
        return int(r.stdout.strip()) if r.returncode == 0 and r.stdout.strip().isdigit() else None

    def close_issue(self, slug: str) -> None:
        n = self.issue(slug)
        if n:
            self.gh("issue", "close", str(n), "--repo", slug, "--comment",
                    f"Steam build {self.steam_build} keeps an executable the database already has (checked by "
                    "`cdal patch-day`). Nothing to update.")
            self.say(f"Closed issue #{n}.")

    def publish_status(self, state: str, detail: str = "", extra: dict | None = None,
                       progress: dict | None = None) -> None:
        """tools/patch-status.ps1 (work repository only): the status page and the Discord bot's patch post. `extra`
        (repairs_fields) adds repairs_open, quarantined, tier0 and tier1 to patch-day.json; `progress`
        (wave1_progress) carries public Wave 1 resolved/quarantined counts and enrolled mod preview states."""
        tool = self.repo / "tools" / "patch-status.ps1"
        if os.name != "nt" or not tool.exists() or not self.build:
            return
        prog = progress if progress is not None else getattr(self, "_progress", None)
        ps = (". $env:CDAL_TOOL; $w = Publish-PatchDayStatus -RepoDir $env:CDAL_REPO -Version $env:CDAL_VERSION "
              "-SteamBuild $env:CDAL_STEAM -State $env:CDAL_STATE -Detail $env:CDAL_DETAIL "
              "-Repairs $env:CDAL_REPAIRS -Progress $env:CDAL_PROGRESS; if ($w) { $w }")
        r = self.remote_call(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps],
                             env={"CDAL_TOOL": str(tool), "CDAL_REPO": str(self.repo),
                                "CDAL_VERSION": self.build, "CDAL_STEAM": self.steam_build or "",
                                "CDAL_STATE": state, "CDAL_DETAIL": detail[:500],
                                "CDAL_REPAIRS": json.dumps(extra or {}),
                                "CDAL_PROGRESS": json.dumps(prog or {})})
        why = r.stdout.strip() or (r.stderr.strip() or f"exit {r.returncode}" if r.returncode else "")
        if why:
            # Not say(), and not "[patch-day]": that is patch day's own line.
            print(f"[patch-status] Status page and Discord bot: {why}.", flush=True)

    def publish_progress(self, db_root: Path, build: str, stage: str) -> None:
        """Best-effort Wave 1 progress publication to patch-day-status so the Hub updates right away."""
        if not self.result.get("published"):
            return
        try:
            prog = wave1_progress(db_root, build, stage)
        except Exception:
            return
        if not prog:
            return
        self._progress = prog
        self.publish_status("running", progress=prog)

    def start_progress_window(self) -> None:
        launch_progress_window(self.repo, self.py, say=self.say)

    def start_ghidra(self, prev: str | None) -> None:
        """The background Ghidra import of the new build (tools\\ghidra\\import-build.ps1), only with --ghidra.
        Ghidra is the last step for what the AI repair can't solve, so patch day doesn't start it by default.
        Never blocks or fails: the launcher is started detached with no pipes, because its hidden child process
        inherits them and would keep patch day waiting until the import ends (hours; PF-100)."""
        if not self.o.ghidra or self.o.no_ghidra:
            return
        script = self.repo / "tools" / "ghidra" / "import-build.ps1"
        image = self.dumps / f"{self.build}.exe"
        if os.name != "nt" or not script.exists() or not image.exists():
            return
        a = ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), "-Image",
             str(image), "-Build", self.build, "-Background", "-IfInstalled"]
        if prev:
            a += ["-VersionTrackFrom", prev]
        try:
            flags = getattr(subprocess, "DETACHED_PROCESS", 0) | getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
            subprocess.Popen(a, creationflags=flags, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL, close_fds=True)
            self.say(f"Ghidra import of {self.build} started in the background (skipped when WSL or Ghidra isn't "
                     f"set up); log: {self.state / 'ghidra' / f'import-{self.build}.log'}")
        except OSError as e:
            self.say(f"Ghidra import not started: {e}")

    def dumper(self) -> Path:
        for d in (self.repo / "build" / "Release" / "cdal-dump.exe", self.repo / "tools" / "cdal-dump.exe"):
            if d.exists():
                return d
        self.say("Building cdal-dump.exe...")
        b = self.repo / "build"
        self.run(["cmake", "-S", str(self.repo), "-B", str(b), "-A", "x64"], check=True)
        self.run(["cmake", "--build", str(b), "--config", "Release", "--target", "cdal-dump"], check=True)
        d = b / "Release" / "cdal-dump.exe"
        if not d.exists():
            raise Failure("Could not build cdal-dump.exe (needs CMake and Visual Studio).")
        return d

    def wait_checks(self, url: str, head: str) -> bool:
        self.say(f"Waiting for CI on the pull request (up to {self.o.check_timeout} minutes)...")
        tests = {"Windows (maintainer's PC)", "Database and tooling"}
        deadline = time.monotonic() + self.o.check_timeout * 60
        while time.monotonic() < deadline:
            time.sleep(max(0, min(30, deadline - time.monotonic())))
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
            r = self.gh("pr", "view", url, "--json", "headRefOid,statusCheckRollup", timeout=min(20, remaining))
            if r.returncode or not r.stdout.strip():
                continue
            pr = json.loads(r.stdout)
            if pr.get("headRefOid") != head:
                self.say(f"The pull request has another commit now ({pr.get('headRefOid')}); look at it yourself.")
                return False
            checks = pr.get("statusCheckRollup") or []
            if not checks:
                continue
            if not any(c.get("name") in tests and c.get("conclusion") == "SUCCESS" for c in checks):
                if any(c.get("name") in tests and c.get("conclusion") and c["conclusion"] not in ("SUCCESS", "SKIPPED")
                       for c in checks):
                    self.say("CI failed: the database tests didn't pass.")
                    return False
                continue
            if any((c.get("status") and c["status"] != "COMPLETED") or c.get("state") in ("PENDING", "EXPECTED")
                   for c in checks):
                continue
            bad = [c.get("name") or c.get("context") for c in checks
                   if (c.get("conclusion") and c["conclusion"] not in ("SUCCESS", "SKIPPED", "NEUTRAL"))
                   or c.get("state") in ("FAILURE", "ERROR")]
            if bad:
                self.say("CI failed: " + ", ".join(map(str, bad)))
                return False
            return True
        self.say(f"CI didn't finish within {self.o.check_timeout} minutes (is a CDAL CI runner online?).")
        return False

    # -- the worktree

    def make_worktree(self) -> None:
        self.say("Fetching origin/main...")
        self.git("fetch", "--quiet", "origin", "main", check=True)
        # -Check (what the patch watch runs on a changed exe) has its own worktree: on 1.0.0.3840 it reused patch day's and
        # removed the build file, report and audit a stopped run had kept (PF-073).
        name = "cdal-patch-check" if self.o.check and not self.o.rehearse else "cdal-patch-day"
        self.wt = _temp(self.o) / name
        if self.wt.exists():
            self.git("worktree", "remove", "--force", str(self.wt))
            shutil.rmtree(self.wt, ignore_errors=True)
        self.git("worktree", "prune")
        self.git("worktree", "add", "--quiet", "--detach", str(self.wt), "origin/main", check=True)
        self.logs = self.wt / "logs"
        self.logs.mkdir(exist_ok=True)

    def archive_worktree(self) -> Path | None:
        """A failed run's worktree (build file, reports, logs) moves to
        %TEMP%\\cdal-patch-day-failed-<build>-<YYYYMMDD-HHMMSS>, so the next run can't remove it."""
        if self.wt is None or not self.wt.exists():
            return None
        dest = _temp(self.o) / f"cdal-patch-day-failed-{self.build or 'unknown'}-{datetime.now():%Y%m%d-%H%M%S}"
        r = self.git("worktree", "move", str(self.wt), str(dest))
        if r.returncode:
            return self.wt
        self.say(f"The failed run's worktree (build file, reports, logs) is kept in {dest}.")
        return dest

    def remove_worktree(self) -> None:
        if self.wt is not None and self.wt.exists():
            self.git("worktree", "remove", "--force", str(self.wt))

    # -- the main line

    def main(self) -> int:
        o = self.o
        if o.resume and (o.check or o.no_pull_request or o.rehearse):
            self.say("-Resume cannot be combined with -Check, -NoPullRequest or -Rehearse.")
            return 2
        if o.rehearse:
            o.no_pull_request = True
        lock = Lock(self.state / "patch-day.lock")
        mode = "-Check" if o.check else "-Rehearse" if o.rehearse else "patch day"
        if not lock.acquire(f"{mode} (process {os.getpid()}, started {datetime.now():%Y-%m-%d %H:%M:%S})"):
            who = f": {lock.owner}" if lock.owner else ""
            self.say(f"Another patch day is already running on this PC{who}. Nothing was changed; let it finish, "
                     "then run this again if it is still needed.")
            return EXIT_BUSY
        full = not o.check or o.rehearse
        result_file = self.state / "patch-day-result.json"
        failed = False
        try:
            try:
                with self.game_reservation:
                    code = self._main(result_file if full else None)
            except Stop as s:
                self.say(str(s))
                # The player can still launch the game during the disk scan.
                # End an announced run while keeping the watch's retry budget.
                if s.code == EXIT_BUSY and self.result.get("published"):
                    self.publish_status("failed", str(s))
                if full:
                    write_result(result_file, **{**self.result, "state": s.state, "detail": str(s),
                                                 "exit_code": s.code})
                return s.code
            if full:
                write_result(result_file, **{**self.result, "exit_code": code})
                if code == 0 and self.result.get("repair_hook") != "started":
                    self.status.step(self.status.last or "Patch day finished.", "done")
            return code
        except (Failure, Exception) as e:
            failed = True
            msg = str(e) if isinstance(e, Failure) else f"{type(e).__name__}: {e}"
            if self.status.running:
                self.status.plan(self.status.running, "failed", msg[:300])
            self.status.step(f"Stopped: {msg}", "failed")
            print(f"[patch-day] Failed: {msg}", flush=True)
            merged = self.result.get("wave1") == "merged"
            if merged:
                msg = f"Wave 1 merged. Repair delivery needs attention: {msg}"
            if self.result.get("published"):
                self.publish_status("finished" if merged else "failed", msg)
            kept = self.archive_worktree()
            if full:
                write_result(result_file, **{**self.result, "state": "merged" if merged else "failed",
                                             "detail": msg + (f" The worktree is in {kept}." if kept else ""),
                                             "exit_code": 1})
            if not isinstance(e, Failure):
                import traceback

                traceback.print_exc()
            return 1
        finally:
            if not failed:
                self.remove_worktree()
            lock.release()

    def _main(self, result_file: Path | None) -> int:
        o = self.o
        game_dir = Path(o.game_dir) if o.game_dir else find_game_dir()
        bin64 = game_dir / "bin64"
        exe = bin64 / EXE_NAME
        if not exe.exists():
            raise Failure(f"{exe} not found.")
        if (bin64 / JOURNAL).exists():
            with game_slot(self.repo):
                restore_mods(bin64, self.say)   # a run that was interrupted
        self.build = exe_version(exe)
        self.status.build = self.build or ""
        self.steam_build = steam_build_id(game_dir)
        self.result = {"build": self.build, "steam_build": self.steam_build, "run_id": o.run_id,
                       "detected_at": datetime.now().astimezone().isoformat()}
        self.say(f"Installed: {exe}, version {self.build}, Steam build {self.steam_build}")
        if result_file:
            write_result(result_file, **self.result, state="running", detail="started")
        from . import patch_delivery as delivery
        slug = re.sub(r"\.git$", "", re.sub(r"^.*github\.com[:/]", "",
                                            self.git("remote", "get-url", "origin").stdout.strip()))
        build = self.build
        if o.resume or (build and not o.check and not o.rehearse and not o.no_pull_request and delivery.ticket(self).exists()):
            return delivery.deliver(self, slug)
        self.make_worktree()

        # A rehearsal of a build the database has: its entry becomes a fake previous build (same values, a
        # fingerprint one second older), so the exe looks new. A build it hasn't got is rehearsed as the real
        # patch it is, against the newest build the database has. Nothing is pushed either way.
        self.fake_prev = None
        if o.rehearse:
            if not build:
                raise Failure("Cannot read the exe's file version.")
            real = self.wt / "db" / "builds" / f"{build}.json"
            if real.exists():
                parts = build.split(".")
                self.fake_prev = ".".join(parts[:3] + [str(int(parts[3]) - 1)])
                doc = json.loads(real.read_text(encoding="utf-8"))
                doc["build"] = self.fake_prev
                doc["pe_timestamp"] = f"0x{int(doc['pe_timestamp'], 0) - 1:08X}"
                (self.wt / "db" / "builds" / f"{self.fake_prev}.json").write_text(
                    json.dumps(doc, indent=2) + "\n", encoding="utf-8")
                real.unlink()
                self.say(f"Rehearsal: {build} is treated as a new exe, with the database's {build} values standing "
                         f"in as the previous build {self.fake_prev}. Nothing is pushed.")
            else:
                self.say(f"Rehearsal: the database has no {build} yet, so this is the real patch, run to the end "
                         "without committing or pushing anything.")

        known = self.known(exe)
        if o.check and not o.rehearse:
            if known:
                self.save_exe_copy(exe)
                raise Stop("The database already has this exe.")
            raise Stop("This exe is new.", EXIT_NEW, "new")
        if known and not o.force:
            self.save_exe_copy(exe)
            self.update_packs(exe)
            if not o.no_pull_request:
                self.close_issue(slug)
            raise Stop("The database already has this exe. Nothing to do.")
        if not build:
            raise Failure("Cannot read the exe's file version; pass -Force after checking the exe.")
        branch = f"build/{build}"
        if not o.rehearse and delivery.remote_head(self, branch):
            self.result.update(pending=True, manual_review=True)
            raise Stop(f"Branch {branch} exists without a local delivery record. Check its PR on the originating PC.",
                       state="manual")
        # Freeze the base before resolve writes the proposed build. Lookup in the mutable db would
        # mistake our own disk result for an already released dump with an identical header.
        from . import sourcedb
        base = sourcedb.load(self.wt / "db")
        fingerprints = {(b.pe_timestamp, b.size_of_image) for b in base.builds}
        before = max((b for b in base.builds if b.build != build), key=lambda b: b.pe_timestamp, default=None)
        prev = before.build if before else None
        prev_image = self.previous_image(prev, {(before.pe_timestamp, before.size_of_image)}) if before else None
        check_game = not o.dump and not o.no_verify and (not o.rehearse or o.verify or o.always_dump)
        self.result.update(base_commit=self.git("rev-parse", "HEAD", cwd=self.wt, check=True).stdout.strip(),
                           tool_commit=self.git("rev-parse", "HEAD", check=True).stdout.strip())
        self.preflight(prev_image, check_game)
        if check_game:
            # Defer before publishing or starting either scan. Hold the same
            # reservation through verification so another job cannot race us.
            self.game_reservation.enter_context(game_slot(self.repo))
            Game.require_stopped()
        if not o.rehearse and not o.no_pull_request:
            self.result["published"] = True
            self.publish_status("running")

        # --- Resolve the exe on disk; keep its result in disk/ ---
        self.status.progress_file.unlink(missing_ok=True)
        self.status.reset()
        self.status.plan("Read the new exe", "done", f"{build}, Steam build {self.steam_build}")
        if not o.no_progress_window:
            self.start_progress_window()
        wt, db = self.wt, self.wt / "db"
        bf = db / "builds" / f"{build}.json"
        had_build = bf.exists()
        summary, report, meta = wt / "resolve-summary.json", wt / "resolve-report.md", wt / "match-meta.json"
        rargs = ["--build", build, "--report", report, "--json-summary", summary, "--match-meta", meta,
                 "--progress-file", self.status.progress_file]
        if not o.keep_mods:
            # The exe on disk and a dump without mods carry no other mod's hook jumps: a match past one could only
            # be the wrong place.
            rargs.append("--no-hooked")
        if self.steam_build:
            rargs += ["--steam-build-id", self.steam_build]
        rargs += ["--exe", exe]
        self.dumps.mkdir(parents=True, exist_ok=True)

        if o.auto_repair_ai and not o.no_pull_request:
            prev_image = delivery.snapshot(self.dumps / "patch-inputs", prev_image)
            exe = delivery.snapshot(self.dumps / "patch-inputs", exe)

        def resolve(image: Path, what: str) -> dict:
            if not had_build:
                bf.unlink(missing_ok=True)   # a dump after the exe on disk is looked up as the database was
            self.status.plan(what, "running", str(image.name), log=self.logs / "resolve.log")
            if self.cdal("resolve", image, *rargs, log="resolve"):
                raise Failure(f"cdal resolve of {image} failed; see {self.logs / 'resolve.log'}")
            s = json.loads(summary.read_text(encoding="utf-8"))
            hits, total_enrolled = enrolled_missing(db, build, s.get("previous_build"))
            detail = f"{s['resolved']} resolved, {s['failed']} failed, {s['lost']} lost against {s['previous_build']}"
            if hits:
                n_ids = len({x["id"] for h in hits for x in h["missing"]})
                detail += f"; {len(hits)} enrolled mod(s) missing {n_ids} ID(s)"
            self.status.plan(what, "done", detail)
            for line in format_enrolled_quick_scan(hits, total_enrolled):
                self.say(line)
            self.publish_progress(db, build, "initial")
            return s

        disk = wt / "disk"
        source, image, dump = "the exe on disk", exe, None
        s = None
        if o.dump:
            dump = Path(o.dump).resolve()
            if not dump.exists():
                raise Failure(f"{dump} not found.")
            self.say(f"Resolving {dump}; the game is not started.")
            s = resolve(dump, "Resolve the exe on disk")
            source, image = "a dump of the game", dump
        elif not o.always_dump:
            self.say("Resolving the exe on disk; the game is not started.")
            s = resolve(exe, "Resolve the exe on disk")
            disk.mkdir(exist_ok=True)
            for f in (bf, summary, report, meta):
                if f.exists():
                    shutil.copy2(f, disk / f.name)
        else:
            self.status.plan("Resolve the exe on disk", "skipped", "-AlwaysDump")

        # --- The running game against the exe on disk ---
        verified, verify_failed, check_line = False, None, None
        # No writes to db while the independent previous scan reads it. Join before a dump resolve.
        with ThreadPoolExecutor(max_workers=1) as pool:
            scan = pool.submit(self.previous_matches, prev_image, base) if prev_image else None
            if check_game:
                with self.game_reservation.pop_all():  # release before waiting for the previous scan or CI
                    started = time.monotonic()
                    try:
                        got = self.check_game(exe, bin64)
                    finally:
                        self.result["verification_seconds"] = round(time.monotonic() - started, 2)
        if check_game:
            verified, verify_failed, check_line, dump = got["verified"], got["failed"], got["line"], got["dump"]
            if dump is not None:
                if known_image(dump, fingerprints) and not o.force and not o.rehearse:
                    if self.result.get("published"):
                        self.publish_status("finished", "Already known by in-memory fingerprint.")
                    self.update_packs(dump)
                    if not o.no_pull_request:
                        self.close_issue(slug)
                    raise Stop("The database already has this exe (by its in-memory fingerprint). Nothing to do.")
                ds = self.resolve_dump(dump, resolve)
                header_same = got["header_match"]
                if s is not None and header_same and s["resolved"] > ds["resolved"]:
                    self.say(f"The exe on disk resolved more ({s['resolved']}) than the dump ({ds['resolved']}) and "
                             "the running game shows its header; using the exe on disk's result (kept, not "
                             "resolved again).")
                    check_line = (check_line or "").replace("The values come from a dump of the running game.",
                                                             "The disk result was kept after comparing both resolves.")
                    for f in (bf, summary, report, meta):
                        if (disk / f.name).exists():
                            shutil.copy2(disk / f.name, f)
                else:
                    s, source, image = ds, "a clean dump of the game at the main menu", dump
        else:
            self.status.plan("Check the running game (and dump it)", "skipped",
                             "-NoVerify" if o.no_verify else "-Dump" if o.dump else "rehearsal")
        if s is None:
            raise Failure("Nothing was resolved (-AlwaysDump without a dump).")
        check_line = check_line or ("In-game check: not run (-NoVerify). Start the game once with BSX and check "
                                    "BSX\\bsx.log (docs/maintainers/MAINTAINING.md)." if o.no_verify else
                                    "Resolved from a dump, so the database carries the header the game shows in "
                                    "memory." if source != "the exe on disk" else "In-game check: not run.")
        if s.get("previous_build") != prev:
            raise Failure("Previous build changed during resolve. Check the retained worktree.")
        if o.auto_repair_ai and not o.no_pull_request and image != exe:
            image = delivery.snapshot(self.dumps / "patch-inputs", image)
        self.result.update({"previous_build": prev, "resolved": s["resolved"]})

        # --- One process: audit, safe repairs, audit again, quarantine ---
        analysis = None
        aj, amd, queue_file = wt / "patch-analysis.json", wt / "patch-analysis.md", wt / "repair-queue.json"
        notes = []
        if scan is None and o.rehearse and self.fake_prev:
            notes.append(f"No patch analysis: stand-in build {prev} is this exe itself. Use a two-build replay.")
        else:
            if scan is None:
                raise Failure("No previous scan. Analysis cannot start.")
            prev_meta = scan.result()
            self.say(f"Analyzing {build} against {prev}: audit, safe repairs, audit again, quarantine...")
            self.status.plan("Analyze, repair and quarantine", "running", log=self.logs / "analyze.log")
            a = ["patch-analyze", image, "--previous-image", prev_image, "--build", build, "--previous", prev,
                 "--quarantine", "--write-bsx-checks", "--queue-out", queue_file, "--report-out", amd, "--json", aj,
                 "--match-meta", meta]
            if o.defer_suggestions:
                a.append("--defer-suggestions")
            if not o.no_auto_repair:
                a.append("--apply-safe")
            if not o.keep_mods:
                a.append("--no-hooked")
            a += ["--previous-match-meta", prev_meta]
            if self.cdal(*a, log="analyze") == 0 and aj.exists():
                analysis = json.loads(aj.read_text(encoding="utf-8"))
                require_complete_analysis(analysis, build, prev)
                self.result.setdefault("timings", []).extend(analysis.get("timings", []))
                self.status.plan("Analyze, repair and quarantine", "done",
                                 f"{len(analysis['applied'])} repaired, {len(analysis['quarantined'])} quarantined")
            else:
                raise Failure("Patch analysis failed. See logs/analyze.log in the retained worktree.")
        for n in notes:
            self.say(n)
        if analysis is None:
            self.status.plan("Analyze, repair and quarantine", "failed", notes[-1] if notes else "")
        stored = len(json.loads(bf.read_text(encoding="utf-8")).get("values", {}))
        queue = (analysis or {}).get("queue") or []
        self.result.update({"resolved": stored, "quarantined": len((analysis or {}).get("quarantined") or {}),
                            "repaired": len((analysis or {}).get("applied") or [])})
        if analysis is not None:
            self.publish_progress(db, build, "analyzed")

        # --- Generate, validate, BSX Lua bytes, site packs ---
        self.status.plan("Generate and validate", "running", log=self.logs / "validate.log")
        if self.cdal("gen", "--include", wt / "include" / "cdal", log="validate"):
            raise Failure("cdal gen failed")
        if self.cdal("validate", "--check-generated", "--include", wt / "include" / "cdal", log="validate"):
            raise Failure(f"validate failed; the build file is in {db / 'builds'}")
        self.status.plan("Generate and validate", "done")
        if not o.no_pull_request:
            self.candidate_tests()
        examples = sorted(path.parent for path in (wt / "bsx/lua/examples").glob("*/script.json"))
        if not examples:
            raise Failure("Missing BSX Lua examples in the candidate worktree.")
        la = ["lua-bytes", image, *examples, "--build", build] + (["--previous-image", prev_image] if prev_image else [])
        before = (self.logs / "lua-bytes.log").read_text(encoding="utf-8") if (self.logs / "lua-bytes.log").exists() else ""
        code = self.cdal(*la, log="lua-bytes")
        out = (self.logs / "lua-bytes.log").read_text(encoding="utf-8")[len(before):]
        broke = [l.split()[1].rstrip(":") for l in out.splitlines() if l.startswith("FAIL ") and len(l.split()) > 1]
        lua_note = (f"The BSX Lua byte check failed (exit {code})." if code and not broke else
                    f"{len(broke)} BSX Lua examples no longer match the game code: {', '.join(broke)}." if broke else
                    "Every BSX Lua example's byte strings still match (or wait only on IDs without a value).")
        self.say(lua_note)
        if not o.rehearse:
            self.update_packs(image)

        # --- The report ---
        from . import pitfalls

        transitions = enrolled_transitions(db, prev, build) if analysis is not None else []
        ep = pitfalls.enrolled_pitfalls(db, wt / "docs" / "pitfalls" / "README.md")
        if ep:
            codes = ", ".join(item.entry.code for item in ep)
            self.say(f"Enrolled-mod pitfalls to review on {build}: {len(ep)} active ({codes}).")
        # The disk report describes raw values before adapters, repairs and quarantine.
        parts = [report.read_text(encoding="utf-8").partition("### Enrolled mods")[0]]
        if transitions:
            parts.append("\n".join(transition_lines(transitions)))
        if ep:
            parts.append("\n".join(pitfalls.summary_lines(ep)))
        if amd.exists():
            parts.append(amd.read_text(encoding="utf-8"))
        parts += [n for n in notes]
        build_meta = {}
        try:
            build_meta = json.loads((db / "builds" / f"{build}.json").read_text(encoding="utf-8"))
        except (OSError, ValueError):
            pass
        if build_meta.get("bsx_checked"):
            bsx_line = f"BSX is enabled on {build} (`bsx_checked`: {build_meta['bsx_checked']})."
        else:
            why_off = ""
            blockers_bsx = (analysis or {}).get("bsx_checked_blockers") or []
            if blockers_bsx:
                why_off = " Offline check held it off: " + "; ".join(blockers_bsx) + "."
            bsx_line = (f"BSX keeps its game events off on {build} until an in-game check or clean Wave 2 audit sets "
                        f"`bsx_checked` in db/builds/{build}.json (bsx/STATUS.md, docs/maintainers/MAINTAINING.md#bsx-on-"
                        f"a-new-build). Quarantined IDs have no value there, so their events stay off.{why_off}")
        parts.append(f"### BSX\n\n{bsx_line}\n\n" + lua_note)
        parts.append(check_line)
        full_text = "\n\n".join(p.strip() for p in parts if p) + "\n"
        prev_resolved = int(s.get("previous_resolved") or 0)
        broken_mods = newly_broken(transitions)
        if broken_mods:
            self.say(f"Enrolled mods that worked on {prev} and are broken on {build}: {', '.join(broken_mods)}.")
        blockers = wave1_blockers(analysis, prev_resolved, stored, verified, verify_failed, bool(shutil.which("gh")),
                                  enrolled_broken=broken_mods)
        title = f"Add game build {build}" + (f" (game {o.game_version})" if o.game_version else "")
        if self.result["quarantined"]:
            title += f": {self.result['quarantined']} quarantined"
        report_name = f"report-{build}.md"
        issue = None if o.no_pull_request else self.issue(slug)
        body = wave1_body(build, analysis, stored, prev_resolved, source, check_line, lua_note, blockers,
                          o.auto_merge, issue, report_name, transitions, ep, steam_build=self.steam_build)
        if o.rehearse:
            copy = self.dumps / f"rehearsal-{build}.md"
            copy.write_text(full_text, encoding="utf-8")
            (self.dumps / f"rehearsal-{build}-pr-body.md").write_text(body, encoding="utf-8")
            if queue:
                q = self.dumps / f"rehearsal-repair-queue-{build}.json"
                shutil.copy2(queue_file, q)
                (self.dumps / f"rehearsal-{build}-repair-pr-body.md").write_text(
                    wave2_body(build, queue, None, q.name, ep), encoding="utf-8")
            for t in ("Commit and push build branch", "Pull request", "Merge", "Repair queue (wave 2)"):
                self.status.plan(t, "skipped", "rehearsal")
            gate = "would merge by itself" if not blockers else "would not merge by itself: " + "; ".join(blockers)
            self.result.update({"state": "rehearsed",
                                "detail": f"Rehearsal done: {stored} values stored ({prev_resolved} on {prev}), "
                                          f"{self.result['repaired']} repaired, {self.result['quarantined']} "
                                          f"quarantined; -AutoMerge {gate}. Report: {copy}. Nothing was committed "
                                          "or pushed."})
            self.say(self.result["detail"])
            return 0

        # --- Commit on build/<build> ---
        self.save_exe_copy(exe)
        preference = self.dumps / f"{build}.prefer-dump"
        if image != exe:
            preference.touch()
        else:
            preference.unlink(missing_ok=True)
        self.start_ghidra(prev)
        (self.dumps / report_name).write_text(full_text, encoding="utf-8")
        if meta.exists():
            shutil.copy2(meta, self.dumps / f"match-meta-{build}.json")
        r = self.git("rev-parse", "--verify", "--quiet", f"refs/heads/{branch}")
        if r.returncode == 0:
            if self.git("merge-base", "--is-ancestor", f"refs/heads/{branch}", "origin/main").returncode:
                raise Failure(f"The local branch {branch} already has commits that aren't on origin/main (an earlier "
                              f"run). Push it with git push -u origin {branch}, or delete it with git branch -D "
                              f"{branch}, then run this again. Nothing was committed or pushed.")
            if f"branch refs/heads/{branch}" in self.git("worktree", "list", "--porcelain").stdout:
                raise Failure(f"The local branch {branch} is checked out in another worktree (git worktree list). "
                              "Remove that worktree or switch it to another branch, then run this again.")
            self.say(f"Starting the local branch {branch} again: an earlier run left it without commits of its own.")
            self.git("switch", "--quiet", "-C", branch, cwd=wt, check=True)
        else:
            self.git("switch", "--quiet", "-c", branch, cwd=wt, check=True)
        self.git("add", "-A", "--", "db", "docs", "include", "bsx/lua/ids.lua", cwd=wt, check=True)
        msg = (f"{title}\n\n{stored} values from {source} by cdal patch-day"
               + (f" (Steam build {self.steam_build})." if self.steam_build else "."))
        self.status.plan("Commit and push build branch", "running", branch)
        if o.no_pull_request:
            self.git("commit", "--quiet", "-m", msg, cwd=wt, check=True)
            self.status.plan("Commit and push build branch", "done", branch)
            self.result.update({"state": "committed", "detail": f"Committed on the local branch {branch}. Push it "
                                                                f"with: git push -u origin {branch}"})
            self.say(self.result["detail"])
            return 0

        # Durable boundary. Retries after this point never resolve the game again.
        return delivery.begin(self, slug, title, body, prev_resolved, blockers, queue, image, prev_image, msg)

    def resolve_dump(self, dump: Path, resolve) -> dict:
        """Resolves the dump. One that resolves under half the previous build's values was taken before the
        protector had unpacked everything: said here, and the -AutoMerge gate's 75 % rule stops the merge."""
        ds = resolve(dump, "Resolve the dump")
        if ds["resolved"] < ds.get("previous_resolved", 0) // 2:
            self.say(f"Only {ds['resolved']} of the previous build's {ds['previous_resolved']} values resolved from "
                     "the dump: the game may not have finished unpacking. Run patch day again with -AlwaysDump "
                     "and a longer -MenuDelay if the exe on disk resolved more.")
        return ds

    def check_game(self, exe: Path, bin64: Path) -> dict:
        """Starts the game clean, compares it with the exe on disk (cdal-dump --verify-disk), dumps it only when
        they differ (or with -AlwaysDump), and closes it. The mod files go back in a finally."""
        o = self.o
        out = {"verified": False, "failed": None, "line": None, "dump": None, "header_match": False}
        if os.name != "nt":
            out["failed"] = "the in-game check needs Windows"
            return out
        Game.require_stopped()
        dump = self.dumps / (f"{self.build}-rehearsal.cddump" if o.rehearse else f"{self.build}.cddump")
        vjson = self.wt / "verify.json"
        values = {}
        try:
            values = {int(v["value"], 0) for v in json.loads((self.wt / "db" / "builds" / f"{self.build}.json")
                                                              .read_text(encoding="utf-8"))["values"].values()}
        except (OSError, ValueError, KeyError):
            pass
        from . import pe

        canaries = pick_canaries(pe.load_image(str(exe)).sections, values) if values else []
        dumper = self.dumper()
        game = None
        self.status.plan("Check the running game (and dump it)", "running", log=self.logs / "verify.log")
        try:
            if not o.keep_mods:
                disable_mods(bin64, self.say)
            self.say("Starting the game through Steam...")
            os.startfile(f"steam://rungameid/{APP_ID}")
            deadline = time.monotonic() + 600
            while game is None and time.monotonic() < deadline:
                time.sleep(2)
                game = Game.find()
            if game is None:
                raise Failure("The game did not start within 10 minutes (a Steam dialog may be waiting).")
            self.say(f"Game started (pid {game.pid}). Comparing it with the exe on disk...")
            for _ in range(60):  # the header as soon as it can be read, about when mods start
                if game.header() or not game.alive():
                    break
                time.sleep(1)
            cmd = [str(dumper), "--pid", str(game.pid), "--verify-disk", str(exe),
                   "--timeout", str(max(o.menu_delay, 120)), "--json", str(vjson),
                   "--dump-if-diff", str(dump)]
            if canaries:
                cmd += ["--canary"] + [f"{c:X}" for c in canaries]
            vlog = open(self.logs / "verify.log", "a", encoding="utf-8")
            proc = subprocess.Popen(cmd, stdout=vlog, stderr=subprocess.STDOUT)
            try:
                watch_game(game, lambda: proc.poll() is not None, self.say)
            finally:
                if proc.poll() is None:
                    proc.kill()
                vlog.close()
            v = json.loads(vjson.read_text(encoding="utf-8")) if vjson.exists() else None
            if proc.returncode or v is None:
                saved_log = self.logs / "verify.log"
                tail_line = ""
                try:
                    raw = saved_log.read_text(encoding="utf-8", errors="replace").splitlines()
                    non_empty = [ln.strip() for ln in raw if ln.strip()]
                    if non_empty:
                        tail_line = non_empty[-1][:200]
                except OSError:
                    pass
                if self.build and saved_log.is_file():
                    kept = self.state / f"verify-{self.build}.log"
                    try:
                        self.state.mkdir(parents=True, exist_ok=True)
                        shutil.copy2(saved_log, kept)
                        saved_log = kept
                    except OSError:
                        pass
                out["failed"] = (f"cdal-dump --verify-disk exited {proc.returncode}"
                                 + (f" ({v.get('unreadable_pages')} unreadable pages)" if v else "")
                                 + (f": {tail_line}" if tail_line else "")
                                 + f"; see {saved_log}")
                self.say(out["failed"])
            else:
                out["header_match"] = bool(v.get("header_match"))
                fp = lambda f: f"0x{int(f['pe_timestamp'], 0):08X}/0x{int(f['size_of_image'], 0):X}" if f else "?"
                desc = (f"the running game showed {fp(v.get('early_fp'))} when it started and "
                        f"{fp(v.get('late_fp'))} after its canaries settled; the exe on disk is {fp(v.get('disk_fp'))}; "
                        f"{v.get('pdata_pages_diff')} of {v.get('pdata_pages_total')} .pdata pages differ")
                if v.get("header_match") and not v.get("pdata_pages_diff"):
                    out["verified"] = True
                    out["line"] = ("In-game check: the running game showed the same PE header and code as the exe "
                                   f"on disk ({desc}), so CDAL recognises it.")
                else:
                    out["line"] = f"In-game check: {desc}. The values come from a dump of the running game."
                    out["verified"] = bool(v.get("dumped"))
                if v.get("dumped"):
                    out["dump"] = dump
                elif o.always_dump:
                    self.say("-AlwaysDump: dumping the running game...")
                    if self.run([str(dumper), "--pid", str(game.pid), "-o", str(dump), "--delay", "0"],
                                log=self.logs / "verify.log").returncode == 0:
                        out["dump"] = dump
                self.say(out["line"])
        finally:
            try:
                if game is not None:
                    self.say("Closing the game...")
                    game.close()
            finally:
                restore_mods(bin64, self.say)
        self.status.plan("Check the running game (and dump it)", "failed" if out["failed"] else "done",
                         out["failed"] or ("matches the exe on disk" if out["verified"] and not out["dump"]
                                           else "dumped"))
        return out


def auto_repair_hook(state_dir: Path, repo: Path | None = None) -> Path | None:
    """The -AutoRepairAI hook, first found of: CDAL_AUTO_REPAIR_AI; auto-repair-ai.ps1 / .cmd / .py in
    %LOCALAPPDATA%\\CDAL (a local override); the work repository's own tools/auto-repair-ai.ps1 when `repo` has it.
    None when there is none (the clean repository has no runner)."""
    env = os.environ.get("CDAL_AUTO_REPAIR_AI")
    if env:
        return Path(env)
    for n in ("auto-repair-ai.ps1", "auto-repair-ai.cmd", "auto-repair-ai.py"):
        if (state_dir / n).exists():
            return state_dir / n
    if repo is not None and (Path(repo) / "tools" / "auto-repair-ai.ps1").exists():
        return Path(repo) / "tools" / "auto-repair-ai.ps1"
    return None


def hook_env(queue: Path, build: str, prev: str | None, branch: str, pr: str | None, image: Path,
             prev_image: Path | None, repo: Path) -> dict:
    """What the hook gets, as environment variables: the queue, the builds and images, the repair branch and
    pull request, and the command that starts `cdal diff-query` on both images."""
    dq = (f'"{sys.executable}" -m cdal_tools diff-query "{prev_image}" "{image}" --old-build {prev} --new-build {build}'
          if prev_image else "")
    return {"CDAL_REPAIR_QUEUE": str(queue), "CDAL_BUILD": build, "CDAL_PREVIOUS_BUILD": prev or "",
            "CDAL_REPAIR_BRANCH": branch, "CDAL_REPAIR_PR": pr or "", "CDAL_NEW_IMAGE": str(image),
            "CDAL_PREVIOUS_IMAGE": str(prev_image or ""), "CDAL_REPO": str(repo), "CDAL_DIFF_QUERY": dq,
            "PYTHONPATH": str(repo / "python")}


def _ps_quote(value: str) -> str:
    return "'" + str(value).replace("'", "''") + "'"


def _launch_progress_via_wmi(exe: Path, app: Path, repo: Path) -> bool:
    """Spawn tools/patch-progress.pyw via WMI Win32_Process.Create so Windows Task Scheduler's Job Object
    cannot close the progress window when Wave 1 exits (PF-165)."""
    cmdline = f'"{exe}" "{app}"'
    ps = ("$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ "
          f"CommandLine = {_ps_quote(cmdline)}; CurrentDirectory = {_ps_quote(str(repo))} }}; "
          "if ($r.ReturnValue -ne 0) { exit 1 }")
    try:
        r = subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps],
                           capture_output=True, text=True, timeout=30)
        return r.returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False


def launch_progress_window(repo: Path, python_exe: str | Path | None = None, say=print) -> bool:
    """Open tools/patch-progress.pyw detached from the caller and from Windows Task Scheduler Job Objects, so
    Wave 1's window stays open into Wave 2. patch-progress.pyw holds a single-instance lock, so calling this
    again from Wave 2 is a no-op when a window is already open."""
    app = Path(repo) / "tools" / "patch-progress.pyw"
    if not app.exists():
        return False
    py = Path(python_exe or sys.executable)
    pyw = py.with_name("pythonw.exe")
    exe = pyw if pyw.exists() else py
    if os.name == "nt" and _launch_progress_via_wmi(exe, app, Path(repo)):
        return True
    base_flags = getattr(subprocess, "DETACHED_PROCESS", 0) | getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
    breakaway = getattr(subprocess, "CREATE_BREAKAWAY_FROM_JOB", 0x01000000) if os.name == "nt" else 0
    try:
        try:
            subprocess.Popen([str(exe), str(app)], creationflags=base_flags | breakaway,
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                             close_fds=True, cwd=str(repo))
        except PermissionError:
            subprocess.Popen([str(exe), str(app)], creationflags=base_flags,
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                             close_fds=True, cwd=str(repo))
        return True
    except OSError as e:
        say(f"No progress window: {e}")
        return False


def _launch_hook_via_wmi(cmd: list[str], hook_vars: dict[str, str], log: Path, repo: Path,
                         state_dir: Path, build: str) -> bool:
    """Spawn the Wave 2 hook via WMI Win32_Process.Create so Windows Task Scheduler's Job Object cannot kill it
    when `CDAL patch watch` exits (PF-165). Redirects the wrapper's output to a separate launcher log so
    PowerShell's `*>>` exclusive write lock never collides with `auto-repair-ai.py` opening `log`."""
    launcher = state_dir / f"auto-repair-launch-{build}.ps1"
    launch_log = state_dir / f"auto-repair-launch-{build}.log"
    lines = ["$ErrorActionPreference = 'Continue'"]
    for key in ("CDAL_PREVIEW_DIR", "CDAL_REPAIR_AUTO_MERGE", "CDAL_REPAIR_ALL_TIERS"):
        if key not in hook_vars:
            lines.append(f"Remove-Item Env:{key} -ErrorAction SilentlyContinue")
    for k, v in sorted(hook_vars.items()):
        lines.append(f"$env:{k} = {_ps_quote(v)}")
    lines.append(f"Set-Location -LiteralPath {_ps_quote(str(repo))}")
    call = "& " + " ".join(_ps_quote(c) for c in cmd) + f" *>> {_ps_quote(str(launch_log))}"
    lines.append(call)
    launcher.write_text("\n".join(lines) + "\n", encoding="utf-8")
    cmdline = f'powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "{launcher}"'
    ps = ("$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ "
          f"CommandLine = {_ps_quote(cmdline)}; CurrentDirectory = {_ps_quote(str(repo))} }}; "
          "if ($r.ReturnValue -ne 0) { exit 1 }")
    try:
        r = subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps],
                           capture_output=True, text=True, timeout=30)
        return r.returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False


def start_auto_repair_hook(state_dir: Path, queue: Path, build: str, prev: str | None, branch: str, pr: str | None,
                           image: Path, prev_image: Path | None, repo: Path, say=print, *,
                           preview_dir: str | None = None, auto_merge: bool = False,
                           all_tiers: bool = False) -> bool:
    """Starts the hook in the background (patch day doesn't wait for it). On Windows, spawns via WMI
    Win32_Process.Create first so Task Scheduler's nested Job Object never terminates the Wave 2 worker when
    `CDAL patch watch` exits (PF-165). When `auto_merge` / `all_tiers` are set, passes CDAL_REPAIR_AUTO_MERGE=1
    and CDAL_REPAIR_ALL_TIERS=1 so Wave 2 runs enrolled-first phases and merges verified PRs automatically."""
    hook = auto_repair_hook(state_dir, repo=repo)
    if hook is None or not hook.exists():
        say("-AutoRepairAI: no hook (set CDAL_AUTO_REPAIR_AI, add auto-repair-ai.ps1 to %LOCALAPPDATA%\\CDAL, or run "
            "from the work repository, which has tools\\auto-repair-ai.ps1); "
            "the queue waits for the maintainer.")
        return False
    if hook.suffix.lower() == ".ps1":
        cmd = ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(hook)]
    elif hook.suffix.lower() == ".py":
        cmd = [sys.executable, str(hook)]
    else:
        cmd = [str(hook)]
    log = state_dir / f"auto-repair-ai-{build}.log"
    base_flags = getattr(subprocess, "DETACHED_PROCESS", 0) | getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
    breakaway = getattr(subprocess, "CREATE_BREAKAWAY_FROM_JOB", 0x01000000) if os.name == "nt" else 0
    hook_vars = hook_env(queue, build, prev, branch, pr, image, prev_image, repo)
    env = {**os.environ, **hook_vars}
    for key in ("CDAL_PREVIEW_DIR", "CDAL_REPAIR_AUTO_MERGE", "CDAL_REPAIR_ALL_TIERS"):
        env.pop(key, None)
    if preview_dir:
        if hook != repo / "tools" / "auto-repair-ai.ps1":
            say("The repair hook changed during CI. Check the preview before restarting manually.")
            return False
        env["CDAL_PREVIEW_DIR"] = preview_dir
        hook_vars["CDAL_PREVIEW_DIR"] = preview_dir
    if auto_merge:
        env["CDAL_REPAIR_AUTO_MERGE"] = "1"
        hook_vars["CDAL_REPAIR_AUTO_MERGE"] = "1"
    if all_tiers:
        env["CDAL_REPAIR_ALL_TIERS"] = "1"
        hook_vars["CDAL_REPAIR_ALL_TIERS"] = "1"
    if os.name == "nt" and _launch_hook_via_wmi(cmd, hook_vars, log, repo, state_dir, build):
        say(f"-AutoRepairAI: started {hook} on the repair queue via WMI (log: {log}).")
        return True
    try:
        with open(log, "a", encoding="utf-8") as lf:
            subprocess.Popen(cmd, env=env, stdin=subprocess.DEVNULL,
                             stdout=lf, stderr=subprocess.STDOUT,
                             creationflags=base_flags | breakaway, close_fds=True, cwd=str(repo))
    except PermissionError:
        with open(log, "a", encoding="utf-8") as lf:
            subprocess.Popen(cmd, env=env, stdin=subprocess.DEVNULL,
                             stdout=lf, stderr=subprocess.STDOUT,
                             creationflags=base_flags, close_fds=True, cwd=str(repo))
    say(f"-AutoRepairAI: started {hook} on the repair queue (log: {log}).")
    return True


def command(args) -> int:
    """`cdal patch-day`: see the module docstring."""
    o = Options(game_dir=args.game_dir, game_version=args.game_version, menu_delay=args.menu_delay,
                resume=args.resume, run_id=args.run_id, keep_mods=args.keep_mods, no_pull_request=args.no_pull_request,
                force=args.force, check=args.check,
                rehearse=args.rehearse, dump=args.dump, always_dump=args.always_dump, no_verify=args.no_verify,
                verify=args.verify, ghidra=args.ghidra, no_ghidra=args.no_ghidra,
                no_progress_window=args.no_progress_window,
                auto_merge=args.auto_merge, check_timeout=args.check_timeout, no_auto_repair=args.no_auto_repair,
                auto_repair_ai=args.auto_repair_ai, defer_suggestions=args.defer_suggestions,
                research_during_ci=args.research_during_ci)
    return Run(o).main()


def add_parser(sub) -> None:
    p = sub.add_parser("patch-day", help="the whole database update after a game patch (tools/patch-day.ps1 runs "
                                         "this; docs/maintainers/MAINTAINING.md)")
    p.add_argument("--game-dir", help="folder that holds bin64\\CrimsonDesert.exe (default: found through Steam)")
    p.add_argument("--game-version", help="the patch's name, e.g. 2.04.0, for the pull request title")
    p.add_argument("--menu-delay", type=int, default=120, help="seconds the in-memory check waits at most for the "
                   "protector to settle (at least 120)")
    p.add_argument("--keep-mods", action="store_true", help="start the game with the ASI loader and ReShade in place")
    p.add_argument("--no-pull-request", action="store_true", help="stop after the commit on build/<build>")
    p.add_argument("--resume", action="store_true", help="retry pending PR delivery for the installed build")
    p.add_argument("--run-id", help="identifier used by patch watch to correlate its result")
    p.add_argument("--force", action="store_true", help="run even if the database already has this exe")
    p.add_argument("--check", action="store_true", help="only say whether the installed exe is new (exit 3 if so)")
    p.add_argument("--rehearse", action="store_true", help="the whole run on the installed exe, pushing nothing")
    p.add_argument("--dump", help="resolve this dump instead of the exe on disk; the game isn't started")
    p.add_argument("--always-dump", action="store_true", help="skip the exe on disk and always start and dump the game")
    p.add_argument("--no-verify", action="store_true", help="don't start the game to compare it with the exe on disk")
    p.add_argument("--verify", action="store_true", help="in a rehearsal, start the game for that check too")
    p.add_argument("--ghidra", action="store_true", help="start the background Ghidra import of the new build "
                   "(off by default: Ghidra is for what the AI repair leaves)")
    p.add_argument("--no-ghidra", action="store_true", help="don't start the Ghidra import (the default now; wins "
                   "over --ghidra)")
    p.add_argument("--no-progress-window", action="store_true", help="don't open tools/patch-progress.pyw")
    p.add_argument("--auto-merge", action="store_true", help="merge the build pull request when no global risk "
                   "was found and CI passed (quarantined IDs don't block)")
    p.add_argument("--check-timeout", type=int, default=45, help="minutes --auto-merge waits for CI")
    p.add_argument("--no-auto-repair", action="store_true", help="don't add patch-analyze's safe repairs "
                   "(broken and flagged IDs are still quarantined)")
    p.add_argument("--defer-suggestions", action="store_true", help="defer tier 1 and 2 suggestions to Wave 2")
    p.add_argument("--research-during-ci", action="store_true", help="with --auto-merge and --auto-repair-ai, "
                   "research the first tier 0 batch read-only during CI (uses AI quota)")
    p.add_argument("--auto-repair-ai", action="store_true", help="start the maintainer's repair hook on the repair "
                   "queue (CDAL_AUTO_REPAIR_AI, %%LOCALAPPDATA%%\\CDAL\\auto-repair-ai.ps1, else the work repository's "
                   "tools\\auto-repair-ai.ps1); off by default")
    p.set_defaults(fn=command)
