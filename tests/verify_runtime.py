"""End-to-end acceptance test for the screen magnifier.

It launches the real executable and checks it against the design document's
acceptance gates: the idle and running resource budgets, that the magnifier
window really appears and really renders, that each hotkey reaches the right
subsystem, that settings persist, and that it shuts down cleanly.

A note on how input is driven. On this machine SendInput/keybd_event do **not**
trigger RegisterHotKey -- a bare Python self-test registering its own hotkey and
injecting the matching chord receives nothing -- so injecting keystrokes would
test the harness, not the product. Instead:

  * OS-level registration is verified independently by trying to register the
    same chords from this process while the app runs: failure with
    ERROR_HOTKEY_ALREADY_REGISTERED (1409) proves the app owns them.
  * Everything downstream of WM_HOTKEY (the input thread's translation, the
    event bus, the control pump, the state machine, capture and the renderer) is
    driven by posting WM_HOTKEY to the app's input thread, which is the same
    message the OS would deliver.

Run from the project root:  python tests/verify_runtime.py
Exit code is the number of failed checks.
"""

from __future__ import annotations

import _test_profile  # isolate APPDATA before resolving config paths

import ctypes
import ctypes.wintypes as wt
import json
import os
import re
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "magnifier.exe"
CONFIG = Path(os.environ.get("APPDATA", "")) / "Magnifier" / "config.json"

u = ctypes.WinDLL("user32", use_last_error=True)
k = ctypes.WinDLL("kernel32")
psapi = ctypes.WinDLL("psapi")

WM_HOTKEY = 0x0312
BASE = 0x4000
MOD_ALT, MOD_CONTROL, MOD_SHIFT, MOD_NOREPEAT = 0x1, 0x2, 0x4, 0x4000
ERROR_HOTKEY_ALREADY_REGISTERED = 1409

# Indices into mag::HotkeyAction (core/events.h). A harness that posts a stale
# index does not fail quietly -- it drives the wrong action -- so this table has
# to move whenever the enum does.
ACTION = {"ToggleMagnifier": 0, "TogglePassThrough": 1, "CycleShape": 2, "ZoomIn": 3,
          "ZoomOut": 4, "Preset1": 5, "Preset2": 6, "Preset3": 7, "Preset4": 8,
          "GrowWidth": 9, "ShrinkWidth": 10, "GrowHeight": 11, "ShrinkHeight": 12,
          "ResetSelection": 13, "CenterOutput": 14, "Quit": 15}

WS_EX_TOPMOST = 0x00000008


class PMC(ctypes.Structure):
    _fields_ = [("cb", wt.DWORD), ("PageFaultCount", wt.DWORD),
                ("PeakWorkingSetSize", ctypes.c_size_t), ("WorkingSetSize", ctypes.c_size_t),
                ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                ("PagefileUsage", ctypes.c_size_t), ("PeakPagefileUsage", ctypes.c_size_t)]


class TE(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ThreadID", wt.DWORD),
                ("th32OwnerProcessID", wt.DWORD), ("tpBasePri", ctypes.c_long),
                ("tpDeltaPri", ctypes.c_long), ("dwFlags", wt.DWORD)]


@dataclass
class Report:
    checks: list[tuple[str, bool, str]] = field(default_factory=list)

    def add(self, name: str, passed: bool, detail: str = "") -> None:
        self.checks.append((name, passed, detail))
        print(f"  [{'PASS' if passed else 'FAIL'}] {name}" + (f"  --  {detail}" if detail else ""))

    @property
    def failures(self) -> int:
        return sum(1 for _, ok, _ in self.checks if not ok)


# --- helpers -----------------------------------------------------------------

def thread_ids(pid: int) -> list[int]:
    snap = k.CreateToolhelp32Snapshot(0x4, 0)
    out: list[int] = []
    te = TE()
    te.dwSize = ctypes.sizeof(te)
    if k.Thread32First(snap, ctypes.byref(te)):
        while True:
            if te.th32OwnerProcessID == pid:
                out.append(te.th32ThreadID)
            te.dwSize = ctypes.sizeof(te)
            if not k.Thread32Next(snap, ctypes.byref(te)):
                break
    k.CloseHandle(snap)
    return out


def find(pid: int, cls: str | None = None) -> list[tuple[int, bool, tuple, int]]:
    res: list[tuple[int, bool, tuple, int]] = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        o = wt.DWORD()
        u.GetWindowThreadProcessId(h, ctypes.byref(o))
        if o.value == pid:
            name = ctypes.create_unicode_buffer(256)
            u.GetClassNameW(h, name, 256)
            if cls is None or name.value == cls:
                r = wt.RECT()
                u.GetWindowRect(h, ctypes.byref(r))
                res.append((h, bool(u.IsWindowVisible(h)),
                            (r.left, r.top, r.right, r.bottom), u.GetWindowLongW(h, -20) & 0xFFFFFFFF))
        return True

    u.EnumWindows(cb, 0)
    return res


def status(pid: int) -> str:
    """The complete multiline status, identified by stable control ID 1400."""
    out: list[str] = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        b = ctypes.create_unicode_buffer(4096)
        u.GetWindowTextW(h, b, 4096)
        if u.GetDlgCtrlID(h) == 1400:
            out.append(b.value)  # status is multiline; keep counters and notices
        return True

    for h, _, _, _ in find(pid, "MagControlWindow"):
        u.EnumChildWindows(h, cb, 0)
    return out[0] if out else ""


def find_child(pid: int, ctrl_id: int):
    """The settings window's child with this control id, whatever its class."""
    found: list[int] = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        if u.GetDlgCtrlID(h) == ctrl_id:
            found.append(h)
        return True

    for h, _, _, _ in find(pid, "MagControlWindow"):
        u.EnumChildWindows(h, cb, 0)
    return found[0] if found else None


def state_of(st: str) -> str:
    """The interaction state, whichever language the interface is in."""
    if "鼠标穿透" in st or "click-through" in st:
        return "PassThrough"
    if "已关闭" in st or st.lstrip().startswith("off"):
        return "Off"
    if "边缘唤回" in st or "armed" in st:
        return "EdgeArmed"
    if "已暂停" in st or "suspended" in st:
        return "Suspended"
    if "可操作" in st or "interactive" in st:
        return "Interactive"
    return "?"


def saved(key: str, default=None):
    """A field from the configuration the app last wrote."""
    try:
        return json.loads(CONFIG.read_text(encoding="utf-8")).get(key, default)
    except Exception:  # noqa: BLE001
        return default


def field(st: str, key: str, default: str = "") -> str:
    """Read a `key=value` token out of the status line."""
    for part in st.split():
        if part.startswith(key + "="):
            return part.split("=", 1)[1]
    return default


def fps_of(st: str) -> float:
    """The status line renders the rate as `56 fps`, not `fps=56`."""
    m = re.search(r"([0-9]+(?:\.[0-9]+)?)\s+fps", st)
    return float(m.group(1)) if m else 0.0


def press(pid: int, name: str) -> None:
    for tid in thread_ids(pid):
        u.PostThreadMessageW(tid, WM_HOTKEY, BASE + ACTION[name], 0)
    time.sleep(1.3)


def mem(handle) -> tuple[float, float]:
    c = PMC()
    c.cb = ctypes.sizeof(c)
    psapi.GetProcessMemoryInfo(handle, ctypes.byref(c), c.cb)
    return c.WorkingSetSize / 1048576.0, c.PagefileUsage / 1048576.0


def cpu_sample(handle, seconds: float) -> float:
    def used() -> float:
        cr, ex, ke, us = (wt.FILETIME() for _ in range(4))
        k.GetProcessTimes(handle, ctypes.byref(cr), ctypes.byref(ex),
                          ctypes.byref(ke), ctypes.byref(us))
        f = lambda ft: (ft.dwHighDateTime << 32 | ft.dwLowDateTime) / 1e7  # noqa: E731
        return f(ke) + f(us)
    a = used()
    t0 = time.perf_counter()
    time.sleep(seconds)
    b = used()
    return (b - a) / max(time.perf_counter() - t0, 1e-6) * 100.0


def owns_hotkey(mods: int, vk: int) -> bool:
    """True when another process (the app) already owns this chord."""
    ctypes.set_last_error(0)
    if u.RegisterHotKey(None, 0x7F00, mods, vk):
        u.UnregisterHotKey(None, 0x7F00)
        return False
    return ctypes.get_last_error() == ERROR_HOTKEY_ALREADY_REGISTERED


def launch():
    p = subprocess.Popen([str(EXE)], cwd=str(ROOT))
    for _ in range(80):
        time.sleep(0.25)
        if p.poll() is not None:
            raise SystemExit(f"the process exited during startup (code {p.returncode})")
        if find(p.pid, "MagControlWindow"):
            time.sleep(0.8)
            return p
    raise SystemExit("the app never created its settings window")


def main() -> int:
    os.environ["MAG_DIAG"] = "1"
    print("=" * 74)
    print("Screen Magnifier - runtime acceptance")
    print("=" * 74)
    rep = Report()

    if not EXE.exists():
        print(f"error: {EXE} not found; run ./build.sh first")
        return 1
    if CONFIG.exists():
        CONFIG.unlink()

    from _desktop_fixture import create_desktop_fixture
    fixture, _, _, _, _ = create_desktop_fixture()
    try:
        p = launch()
    except BaseException:
        fixture.destroy()
        raise
    print(f"\nlaunched pid={p.pid}")
    h = k.OpenProcess(0x0400 | 0x1000, False, p.pid)

    try:
        # --- OS-level hotkey registration -----------------------------------
        time.sleep(0.5)
        owned = all(owns_hotkey(MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, vk)
                    for vk in (0x4D, 0x51, 0x53))  # M, Q, S
        free = not owns_hotkey(MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 0x5A)  # never bound
        rep.add("app registers its global hotkeys with the OS", owned and free,
                "Ctrl+Alt+M/Q/S owned, unbound Ctrl+Alt+Z still free")

        # --- idle budget -----------------------------------------------------
        time.sleep(3)
        idle_ws, idle_private = mem(h)
        idle_cpu = cpu_sample(h, 3.0)
        rep.add("idle working set < 50 MB", 0 < idle_ws < 50.0,
                f"{idle_ws:.1f} MB (private {idle_private:.1f} MB)")
        rep.add("idle CPU < 10% of one core", idle_cpu < 10.0, f"{idle_cpu:.2f}%")

        # --- switch it on ----------------------------------------------------
        press(p.pid, "ToggleMagnifier")
        st = status(p.pid)
        ov = find(p.pid, "MagOverlayWindow")
        visible = bool(ov and ov[0][1])
        topmost = bool(ov and (ov[0][3] & WS_EX_TOPMOST))
        rep.add("Ctrl+Alt+M shows the magnifier window", visible,
                f"state={state_of(st)} rect={ov[0][2] if ov else None}")
        rep.add("magnifier window is topmost", topmost,
                f"exstyle={ov[0][3]:#010x}" if ov else "window missing")

        if ov:
            w = ov[0][2][2] - ov[0][2][0]
            hh = ov[0][2][3] - ov[0][2][1]
            rep.add("window honours the 120x120 minimum", w >= 120 and hh >= 120, f"{w}x{hh}")

        # --- is it actually rendering? ---------------------------------------
        time.sleep(3)
        st = status(p.pid)
        measured = fps_of(st)
        stage = re.search(r"stage=(\d+)", st)
        frames = re.search(r"frames=(\d+)", st)
        rep.add("renderer has presented content (static scene may idle)",
                bool(stage and frames and int(stage.group(1)) >= 5 and int(frames.group(1)) > 0),
                f"{measured:.1f} fps; {stage.group(0) if stage else 'no stage'}")

        # --- magnification ---------------------------------------------------
        # The factor lives in the saved configuration, which is what the app is
        # actually driving the renderer with.
        before = saved("factor_q16", 0) / 65536.0
        press(p.pid, "ZoomIn")
        after = saved("factor_q16", 0) / 65536.0
        rep.add("Ctrl+Alt+Plus raises the magnification", after > before,
                f"{before:.2f}x -> {after:.2f}x")

        press(p.pid, "Preset1")
        at_preset = saved("factor_q16", 0) / 65536.0
        rep.add("preset hotkey selects a configured factor", abs(at_preset - 2.0) < 0.01,
                f"preset 1 -> {at_preset:.2f}x")

        # --- shape -----------------------------------------------------------
        shape0 = saved("selection_shape")
        size0 = saved("selection_bounds_px")
        press(p.pid, "CycleShape")
        shape1 = saved("selection_shape")
        size1 = saved("selection_bounds_px")
        rep.add("Ctrl+Alt+S cycles the selection shape",
                shape1 not in (None, shape0), f"{shape0} -> {shape1} (bounds {size0} -> {size1})")

        # --- output window resize --------------------------------------------
        w0 = find(p.pid, "MagOverlayWindow")
        press(p.pid, "GrowWidth")
        w1 = find(p.pid, "MagOverlayWindow")
        grew = bool(w0 and w1 and (w1[0][2][2] - w1[0][2][0]) > (w0[0][2][2] - w0[0][2][0]))
        rep.add("Ctrl+Alt+Right widens the output window", grew,
                f"width {(w0[0][2][2]-w0[0][2][0]) if w0 else 0} -> "
                f"{(w1[0][2][2]-w1[0][2][0]) if w1 else 0}")

        # --- running budget ---------------------------------------------------
        run_ws, run_private = mem(h)
        run_cpu = cpu_sample(h, 5.0)
        rep.add("running CPU < 10% of one core", run_cpu < 10.0,
                f"{run_cpu:.2f}% (working set {run_ws:.1f} MB, private {run_private:.1f} MB)")

        # --- pass-through -----------------------------------------------------
        press(p.pid, "TogglePassThrough")
        st_pass = status(p.pid)
        alive = bool(find(p.pid, "MagOverlayWindow"))
        rep.add("Ctrl+Alt+P switches to pass-through and keeps the window",
                alive and state_of(st_pass) == "PassThrough",
                f"state={state_of(st_pass)}")
        press(p.pid, "TogglePassThrough")
        st_back = status(p.pid)
        rep.add("the same hotkey restores interactive mode",
                state_of(st_back) == "Interactive", f"state={state_of(st_back)}")

        # --- settings persistence ---------------------------------------------
        time.sleep(1.5)
        if CONFIG.exists():
            try:
                data = json.loads(CONFIG.read_text(encoding="utf-8"))
                ok = isinstance(data, dict) and "hotkeys" in data
                rep.add("settings persist to JSON with the hotkey table", ok,
                        f"{sorted(data)[:6]}... at {CONFIG.name}")
            except Exception as exc:  # noqa: BLE001
                rep.add("settings persist to JSON with the hotkey table", False, str(exc))
        else:
            rep.add("settings persist to JSON with the hotkey table", False,
                    f"{CONFIG} was never written")

        # --- switch off --------------------------------------------------------
        press(p.pid, "ToggleMagnifier")
        off_state = state_of(status(p.pid))
        time.sleep(2.5)
        off_ws, _ = mem(h)
        rep.add("switching off hides the window and releases memory",
                off_state == "Off" and off_ws < 50.0, f"state={off_state}, {off_ws:.1f} MB")

        # --- shutdown ----------------------------------------------------------
        press(p.pid, "Quit")
        try:
            code = p.wait(timeout=10)
            rep.add("Ctrl+Alt+Q exits cleanly", code == 0, f"exit code {code}")
        except subprocess.TimeoutExpired:
            rep.add("Ctrl+Alt+Q exits cleanly", False, "still running after 10 s")

    finally:
        if p.poll() is None:
            p.terminate()
            try:
                p.wait(timeout=5)
            except subprocess.TimeoutExpired:
                p.kill()
        if h:
            k.CloseHandle(h)
        # The controlled backdrop belongs only to the resource-budget phase.
        # Remove it before later real input/recording tests hit other windows.
        fixture.destroy()

    # --- a chord another application owns is taken over, not lost ------------
    #
    # The likeliest reason to conclude the program does not work at all is a
    # hotkey that silently does nothing because something else got there first.
    # This takes the chord before the app can have it and then types it: the
    # magnifier has to come up anyway, driven by the low-level fallback.
    HOTKEY_ID = 0xBEEF
    VK_M = 0x4D

    class KEYBDINPUT(ctypes.Structure):
        _fields_ = [("wVk", wt.WORD), ("wScan", wt.WORD), ("dwFlags", wt.DWORD),
                    ("time", wt.DWORD), ("dwExtraInfo", ctypes.POINTER(ctypes.c_ulong))]

    class MOUSEINPUT(ctypes.Structure):
        _fields_ = [("dx", ctypes.c_long), ("dy", ctypes.c_long), ("mouseData", wt.DWORD),
                    ("dwFlags", wt.DWORD), ("time", wt.DWORD),
                    ("dwExtraInfo", ctypes.POINTER(ctypes.c_ulong))]

    class INPUT(ctypes.Structure):
        class _U(ctypes.Union):
            _fields_ = [("ki", KEYBDINPUT), ("mi", MOUSEINPUT)]
        _anonymous_ = ("u",)
        _fields_ = [("type", wt.DWORD), ("u", _U)]

    def tap(vk, up=False):
        one = INPUT()
        one.type = 1
        one.ki.wVk = vk
        one.ki.wScan = u.MapVirtualKeyW(vk, 0)
        one.ki.dwFlags = 2 if up else 0
        u.SendInput(1, ctypes.byref(one), ctypes.sizeof(INPUT))
        time.sleep(0.06)

    def overlay_visible(pid):
        ov = find(pid, "MagOverlayWindow")
        return ov[0][2] if ov and ov[0][1] else None

    if not u.RegisterHotKey(None, HOTKEY_ID, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_M):
        rep.add("a chord owned by another app still works", False,
                "the harness could not take the chord first, so nothing was tested")
    else:
        p2 = subprocess.Popen([str(EXE)], cwd=str(ROOT))
        try:
            for _ in range(80):
                time.sleep(0.25)
                if find(p2.pid, "MagControlWindow"):
                    break
            time.sleep(2.5)
            st = status(p2.pid)
            took_over = "接管" in st or "taken over" in st
            before = overlay_visible(p2.pid)

            ctl = find(p2.pid, "MagControlWindow")
            if ctl:
                u.SetForegroundWindow(ctl[0][0])
            time.sleep(0.4)
            tap(0xA2)                 # LCtrl
            tap(0xA4)                 # LAlt
            tap(VK_M)
            tap(VK_M, up=True)
            tap(0xA4, up=True)
            tap(0xA2, up=True)
            time.sleep(3.0)
            after = overlay_visible(p2.pid)

            rep.add("a chord owned by another app still works",
                    took_over and before is None and after is not None,
                    f"notice={took_over}, hidden before={before is None}, "
                    f"shown after={after is not None}")
            press(p2.pid, "Quit")
            try:
                p2.wait(timeout=8)
            except subprocess.TimeoutExpired:
                p2.terminate()
        finally:
            if p2.poll() is None:
                p2.terminate()
            u.UnregisterHotKey(None, HOTKEY_ID)

    # --- a chord the program already owns can be rebound ---------------------
    #
    # Two separate faults made rebinding look broken, and neither was visible in
    # the field: pressing Ctrl committed a chord of its own (the keystroke for
    # Ctrl arrives with Ctrl already down, so the capture ended on "Ctrl+VK_11"
    # before the letter was ever reached), and a chord the program holds is
    # consumed by RegisterHotKey, so it never reached the field -- the action it
    # already belonged to fired instead. Both are checked here by typing a chord
    # the app owns into a field and requiring the new binding to come out, the
    # old registration to be released while the field is armed, and everything
    # to be back in force afterwards.
    def click_to_foreground(hwnd) -> bool:
        from verify_v121 import activate_settings
        ok = activate_settings(hwnd)
        u.GetForegroundWindow.restype = wt.HWND
        u.WindowFromPoint.argtypes = [wt.POINT]
        u.WindowFromPoint.restype = wt.HWND
        rect = wt.RECT()
        u.GetWindowRect(hwnd, ctypes.byref(rect))
        point = wt.POINT(rect.left+40, rect.top+8)
        hit = u.WindowFromPoint(point)
        hit_class = ctypes.create_unicode_buffer(80)
        u.GetClassNameW(hit, hit_class, 80)
        print(f"  activation: target={hwnd} foreground={u.GetForegroundWindow()} "
              f"helper={ok} title_hit={hit}/{hit_class.value} rect="
              f"{(rect.left,rect.top,rect.right,rect.bottom)}", flush=True)
        return ok

    def field_text(hwnd) -> str:
        buf = ctypes.create_unicode_buffer(256)
        u.SendMessageW.restype = ctypes.c_ssize_t
        u.SendMessageW.argtypes = [wt.HWND, wt.UINT, ctypes.c_size_t, ctypes.c_void_p]
        u.SendMessageW(hwnd, 0x000D, 256, buf)      # WM_GETTEXT
        return buf.value

    def click_control(hwnd) -> None:
        from _settings_ui import reveal_control
        reveal_control(hwnd)
        u.SendMessageW.restype = ctypes.c_ssize_t
        u.SendMessageW.argtypes = [wt.HWND, wt.UINT, ctypes.c_size_t, ctypes.c_void_p]
        u.SendMessageW(hwnd, 0x0201, 1, None)       # WM_LBUTTONDOWN
        u.SendMessageW(hwnd, 0x0202, 0, None)       # WM_LBUTTONUP

    if CONFIG.exists():
        CONFIG.unlink()
    p3 = subprocess.Popen([str(EXE)], cwd=str(ROOT))
    try:
        for _ in range(80):
            time.sleep(0.25)
            if find(p3.pid, "MagControlWindow"):
                break
        time.sleep(2.0)

        settings = find(p3.pid, "MagControlWindow")[0][0]
        foreground = click_to_foreground(settings)
        owns_m = lambda: owns_hotkey(MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_M)  # noqa: E731
        owned_before = owns_m()
        was_hidden = overlay_visible(p3.pid) is None

        # ShrinkWidth is the "narrower" action; give it the chord Ctrl+Alt+M that
        # Show/hide currently owns.
        field_hwnd = find_child(p3.pid, 1100 + ACTION["ShrinkWidth"])
        clicked = field_hwnd is not None
        released = False
        duplicate_confirmed = False
        unchanged_before_confirmation = False
        if clicked:
            click_control(field_hwnd)
            time.sleep(0.6)
            released = not owns_m()
            tap(0xA2)                       # LCtrl
            tap(0xA4)                       # LAlt
            tap(VK_M)
            tap(VK_M, up=True)
            tap(0xA4, up=True)
            tap(0xA2, up=True)
            time.sleep(1.8)

            # Rebinding another action's chord now requires an explicit native
            # duplicate confirmation. Do not leave it open for later cases.
            dialogs = find(p3.pid, "#32770")
            dialog = next((item[0] for item in dialogs if item[1]), None)
            if dialog:
                title = ctypes.create_unicode_buffer(256)
                u.GetWindowTextW(dialog, title, len(title))
                duplicate_confirmed = title.value in ("快捷键冲突", "Hotkey conflict")
                old_field = find_child(p3.pid, 1100 + ACTION["ToggleMagnifier"])
                unchanged_before_confirmation = (
                    saved("hotkeys", {}).get("ShrinkWidth") != [MOD_CONTROL | MOD_ALT, VK_M]
                    and old_field is not None and field_text(old_field) == "Ctrl+Alt+M")
                u.SendMessageW(dialog, 0x0111, 6, None)  # WM_COMMAND / IDYES
                deadline = time.monotonic() + 3
                while time.monotonic() < deadline:
                    if saved("hotkeys", {}).get("ShrinkWidth") == [MOD_CONTROL | MOD_ALT, VK_M]:
                        break
                    time.sleep(0.05)

        stored = None
        try:
            stored = json.loads(CONFIG.read_text(encoding="utf-8"))["hotkeys"]["ShrinkWidth"]
        except Exception:  # noqa: BLE001
            pass
        rebound = stored == [MOD_CONTROL | MOD_ALT, VK_M]
        owns_after = owns_m()
        still_hidden = overlay_visible(p3.pid) is None
        previous_unbound = saved("hotkeys", {}).get("ToggleMagnifier") == [0, 0]

        rep.add("a chord the program already owns can be rebound",
                foreground and owned_before and clicked and released and rebound
                and owns_after and was_hidden and still_hidden and duplicate_confirmed
                and unchanged_before_confirmation and previous_unbound,
                f"foreground={foreground} owned={owned_before} field={clicked} "
                f"released while armed={released} rebound={stored} "
                f"re-registered={owns_after}, recording did not toggle={still_hidden}, "
                f"duplicate confirmed={duplicate_confirmed}, unchanged before confirmation="
                f"{unchanged_before_confirmation}, previous action unbound={previous_unbound}")

        # --- and the next field, clicked straight after this one -------------
        #
        # SetFocus() delivers WM_KILLFOCUS synchronously to the field being left,
        # and its handler cancels the capture -- so arming the new field before
        # the focus move left it showing "press a key" with nothing armed, and
        # every key after that was ignored. Changing one hotkey and then clicking
        # the next one made the second field dead, which reads as the program
        # refusing the key rather than as the click not taking.
        field_a = find_child(p3.pid, 1100 + ACTION["GrowHeight"])
        field_b = find_child(p3.pid, 1100 + ACTION["GrowWidth"])
        chained = False
        if field_a is not None and field_b is not None:
            click_control(field_a)
            time.sleep(0.5)
            click_control(field_b)          # no click on the window in between
            time.sleep(0.5)
            tap(0xA2)                       # LCtrl
            tap(0xA4)                       # LAlt
            tap(0x4E)                       # 'N'
            tap(0x4E, up=True)
            tap(0xA4, up=True)
            tap(0xA2, up=True)
            time.sleep(1.8)
            chained = saved("hotkeys", {}).get("GrowWidth") == [MOD_CONTROL | MOD_ALT, 0x4E]
        rep.add("a second chord field works when it is clicked straight after another",
                chained,
                f"GrowWidth = {saved('hotkeys', {}).get('GrowWidth')} "
                f"(Ctrl+Alt+N is [{MOD_CONTROL | MOD_ALT}, {0x4E}])")

        # Bare keys are allowed after an explicit conflict warning. Handle the
        # modal confirmation before any further app interaction, then require
        # the new binding to be persisted only after confirmation.
        warning_title = ""
        warning_visible = False
        saved_before_confirmation = None
        single_key_saved = False
        if field_hwnd is not None:
            click_control(field_hwnd)
            time.sleep(0.4)
            tap(0x4A)                       # 'J'
            tap(0x4A, up=True)
            deadline = time.monotonic() + 2
            dialog = None
            while time.monotonic() < deadline:
                dialogs = find(p3.pid, "#32770")
                dialog = next((item[0] for item in dialogs if item[1]), None)
                if dialog:
                    break
                time.sleep(0.03)
            if dialog:
                title_buffer = ctypes.create_unicode_buffer(256)
                u.GetWindowTextW(dialog, title_buffer, len(title_buffer))
                warning_title = title_buffer.value
                warning_visible = ("single-key" in warning_title.lower() or
                                   "单键" in warning_title)
                saved_before_confirmation = saved("hotkeys", {}).get("ShrinkWidth")
                u.SendMessageW(dialog, 0x0111, 6, 0)  # WM_COMMAND / IDYES
                deadline = time.monotonic() + 3
                while time.monotonic() < deadline:
                    single_key_saved = saved("hotkeys", {}).get("ShrinkWidth") == [0, 0x4A]
                    if single_key_saved:
                        break
                    time.sleep(0.05)
        rep.add("a bare key warns before binding and saves after confirmation",
                warning_visible and saved_before_confirmation != [0, 0x4A] and single_key_saved,
                f"title={warning_title!r} before={saved_before_confirmation} saved={single_key_saved}")

        press(p3.pid, "Quit")
        try:
            p3.wait(timeout=8)
        except subprocess.TimeoutExpired:
            p3.terminate()
    finally:
        if p3.poll() is None:
            p3.terminate()

    # --- a mouse button can be bound, and it fires ---------------------------
    #
    # RegisterHotKey has no mouse chords at all, and it does not say so: it
    # *accepts* a mouse virtual key and reports success, and the system then
    # never delivers one. A binding on a mouse button therefore lives on the
    # low-level mouse hook -- also the only thing that can see a side button
    # outside the window under the cursor -- and this check types one into a
    # field, then presses it, and requires the action to happen.
    if CONFIG.exists():
        CONFIG.unlink()
    p4 = subprocess.Popen([str(EXE)], cwd=str(ROOT))
    try:
        for _ in range(80):
            time.sleep(0.25)
            if find(p4.pid, "MagControlWindow"):
                break
        time.sleep(2.0)

        settings4 = find(p4.pid, "MagControlWindow")[0][0]
        click_to_foreground(settings4)
        field4 = find_child(p4.pid, 1100 + ACTION["ZoomIn"])
        if field4:
            from _settings_ui import reveal_control
            reveal_control(field4)
        if field4 is None:
            rep.add("a mouse button can be bound as a hotkey, and it fires", False,
                    "the chord field was not found")
        else:
            # The button is delivered to the window under the cursor, so put it
            # over the field before pressing it there.
            r = wt.RECT()
            u.GetWindowRect(field4, ctypes.byref(r))
            u.SetCursorPos((r.left + r.right) // 2, (r.top + r.bottom) // 2)
            time.sleep(0.2)
            click_control(field4)
            time.sleep(0.6)

            def xbutton(data: int) -> None:
                for flags in (0x0080, 0x0100):          # XDOWN, XUP
                    one = INPUT()
                    one.type = 0                        # INPUT_MOUSE
                    one.mi.mouseData = data
                    one.mi.dwFlags = flags
                    u.SendInput(1, ctypes.byref(one), ctypes.sizeof(INPUT))
                    time.sleep(0.1)
                time.sleep(0.5)

            VK_XBUTTON1, XBUTTON1 = 0x05, 0x0001
            xbutton(XBUTTON1)
            time.sleep(1.2)
            bound = saved("hotkeys", {}).get("ZoomIn") == [0, VK_XBUTTON1]
            mouse_notice = "鼠标按键" in status(p4.pid) or "mouse-button" in status(p4.pid)

            press(p4.pid, "ToggleMagnifier")
            time.sleep(2.0)

            def output_size():
                m = re.search(r"输出\s+(\d+)x(\d+)", status(p4.pid))
                if m:
                    return (int(m.group(1)), int(m.group(2)))
                m = re.search(r"Output\s+(\d+)x(\d+)", status(p4.pid))
                return (int(m.group(1)), int(m.group(2))) if m else None

            before = output_size()
            xbutton(XBUTTON1)                # the chord it now holds
            time.sleep(1.5)
            after = output_size()
            rep.add("a mouse button can be bound as a hotkey, and it fires",
                    bound and mouse_notice and before is not None and after != before,
                    f"bound={saved('hotkeys', {}).get('ZoomIn')} notice={mouse_notice} "
                    f"output {before} -> {after}")

        press(p4.pid, "Quit")
        try:
            p4.wait(timeout=8)
        except subprocess.TimeoutExpired:
            p4.terminate()
    finally:
        if p4.poll() is None:
            p4.terminate()

    print("\n" + "=" * 74)
    total = len(rep.checks)
    print(f"{total - rep.failures}/{total} checks passed")
    if rep.failures:
        print("\nfailed:")
        for name, ok, detail in rep.checks:
            if not ok:
                print(f"  - {name}: {detail}")
    print("=" * 74)
    return rep.failures

if __name__ == "__main__":
    sys.exit(main())
