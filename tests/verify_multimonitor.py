"""Multi-monitor acceptance harness for Screen Magnifier (P0-1 / P0-2 / P0-3).

Exercises real multi-monitor scenarios against build/magnifier.exe:
  [1] P0-1: Region picker on a secondary (negative-coordinate / different-DPI)
            monitor places the hint bar inside that monitor's work area and
            commits when clicking the on-screen Confirm button.
  [2] P0-2: First-run output size uses the primary monitor (not virtual_desktop),
            ResetSelection centres a 1/5 region on primary work_rect_px, and
            configs parked inside a non-rectangular dead zone snap back onto
            real monitors on startup.
  [3] P0-3: Pixel-exact 2x magnification of a secondary monitor (covering
            negative coordinates and monitor rotation, e.g. 270 deg) into an
            output window on the primary monitor.
  [4] P0-3: Seam-free cross-monitor stitching across the shared boundary of two
            monitors (e.g. DISPLAY2 rot=270 + DISPLAY1 rot=0 across x=0).

Run from the project root:  python tests/verify_multimonitor.py
Exit code: 0 when all executed checks pass (pixel checks require an active
interactive desktop where DWM/ImageGrab is permitted; if unavailable they are
explicitly reported as SKIP and --require-pixels turns SKIP into exit code 2).
"""

from __future__ import annotations

import _test_profile  # isolate APPDATA before resolving config paths

import ctypes
import ctypes.wintypes as wt
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "magnifier.exe"
CONFIG = Path(os.environ.get("APPDATA", "")) / "Magnifier" / "config.json"
OUT = Path(os.environ.get("MAG_VALIDATION_DIR", ROOT / "build")) / "multimonitor"

u = ctypes.WinDLL("user32", use_last_error=True)
u.SendMessageTimeoutW.argtypes = [
    wt.HWND, wt.UINT, ctypes.c_size_t, ctypes.c_void_p, wt.UINT, wt.UINT, ctypes.POINTER(ctypes.c_size_t)
]
u.SendMessageTimeoutW.restype = ctypes.c_ssize_t
k = ctypes.WinDLL("kernel32")
gdi = ctypes.WinDLL("gdi32")
shcore = ctypes.WinDLL("shcore")

u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))

BM_CLICK = 0x00F5
PICK_ID = 1300
WM_LBUTTONDOWN, WM_LBUTTONUP, WM_MOUSEMOVE = 0x0201, 0x0202, 0x0200
WM_HOTKEY = 0x0312
WM_GETTEXT = 0x000D
SMTO_ABORTIFHUNG = 0x0002
MK_LBUTTON = 0x0001
BASE = 0x4000
STATUS_ID = 1400

TOGGLE_MAGNIFIER = 0
ZOOM_IN = 3
RESET_SELECTION = 13
QUIT_ACTION = 15

SM_XVIRTUALSCREEN = 76
SM_YVIRTUALSCREEN = 77
SM_CXVIRTUALSCREEN = 78
SM_CYVIRTUALSCREEN = 79


class MONITORINFOEXW(ctypes.Structure):
    _fields_ = [
        ("cbSize", wt.DWORD),
        ("rcMonitor", wt.RECT),
        ("rcWork", wt.RECT),
        ("dwFlags", wt.DWORD),
        ("szDevice", wt.WCHAR * 32),
    ]


class DEVMODEW(ctypes.Structure):
    _fields_ = [
        ("dmDeviceName", wt.WCHAR * 32),
        ("dmSpecVersion", wt.WORD),
        ("dmDriverVersion", wt.WORD),
        ("dmSize", wt.WORD),
        ("dmDriverExtra", wt.WORD),
        ("dmFields", wt.DWORD),
        ("dmPositionX", wt.LONG),
        ("dmPositionY", wt.LONG),
        ("dmDisplayOrientation", wt.DWORD),
        ("dmDisplayFixedOutput", wt.DWORD),
        ("dmColor", wt.SHORT),
        ("dmDuplex", wt.SHORT),
        ("dmYResolution", wt.SHORT),
        ("dmTTOption", wt.SHORT),
        ("dmCollate", wt.SHORT),
        ("dmFormName", wt.WCHAR * 32),
        ("dmLogPixels", wt.WORD),
        ("dmBitsPerPel", wt.DWORD),
        ("dmPelsWidth", wt.DWORD),
        ("dmPelsHeight", wt.DWORD),
        ("dmDisplayFlags", wt.DWORD),
        ("dmDisplayFrequency", wt.DWORD),
        ("dmICMMethod", wt.DWORD),
        ("dmICMIntent", wt.DWORD),
        ("dmMediaType", wt.DWORD),
        ("dmDitherType", wt.DWORD),
        ("dmReserved1", wt.DWORD),
        ("dmReserved2", wt.DWORD),
        ("dmPanningWidth", wt.DWORD),
        ("dmPanningHeight", wt.DWORD),
    ]


def enum_monitors() -> list[dict]:
    mons: list[dict] = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HMONITOR, wt.HDC, ctypes.POINTER(wt.RECT), wt.LPARAM)
    def cb(hmon, _hdc, _lprect, _lparam):
        mi = MONITORINFOEXW()
        mi.cbSize = ctypes.sizeof(mi)
        u.GetMonitorInfoW(hmon, ctypes.byref(mi))
        dx, dy = wt.UINT(96), wt.UINT(96)
        shcore.GetDpiForMonitor(hmon, 0, ctypes.byref(dx), ctypes.byref(dy))
        dm = DEVMODEW()
        dm.dmSize = ctypes.sizeof(dm)
        u.EnumDisplaySettingsW(mi.szDevice, -1, ctypes.byref(dm))
        mons.append(
            {
                "device": mi.szDevice,
                "primary": bool(mi.dwFlags & 1),
                "rect": (mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right, mi.rcMonitor.bottom),
                "work": (mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom),
                "dpi": int(dx.value or 96),
                "rot": int(dm.dmDisplayOrientation * 90),
            }
        )
        return True

    u.EnumDisplayMonitors(None, None, cb, 0)
    return mons


def virtual_desktop() -> tuple[int, int, int, int]:
    vx = u.GetSystemMetrics(SM_XVIRTUALSCREEN)
    vy = u.GetSystemMetrics(SM_YVIRTUALSCREEN)
    vw = u.GetSystemMetrics(SM_CXVIRTUALSCREEN)
    vh = u.GetSystemMetrics(SM_CYVIRTUALSCREEN)
    return (vx, vy, vx + vw, vy + vh)


def rect_intersects(a: tuple[int, int, int, int], b: tuple[int, int, int, int]) -> bool:
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def rect_contains_pt(r: tuple[int, int, int, int], x: int, y: int) -> bool:
    return r[0] <= x < r[2] and r[1] <= y < r[3]


def find_dead_zone_rect(
    vd: tuple[int, int, int, int], mons: list[dict], w: int = 320, h: int = 240
) -> tuple[int, int, int, int] | None:
    """Locate a rectangle of size (w, h) inside virtual_desktop that misses every monitor."""
    for mon in mons:
        r = mon["rect"]
        candidates = [
            (r[0] + 200, r[3] + 100, r[0] + 200 + w, r[3] + 100 + h),  # below monitor
            (r[0] + 200, r[1] - 100 - h, r[0] + 200 + w, r[1] - 100),  # above monitor
            (r[2] + 100, r[1] + 200, r[2] + 100 + w, r[1] + 200 + h),  # right of monitor
            (r[0] - 100 - w, r[1] + 200, r[0] - 100, r[1] + 200 + h),  # left of monitor
        ]
        for cand in candidates:
            if (
                cand[0] >= vd[0]
                and cand[1] >= vd[1]
                and cand[2] <= vd[2]
                and cand[3] <= vd[3]
                and not any(rect_intersects(cand, m["rect"]) for m in mons)
            ):
                return cand
    return None


def kill_leftovers() -> None:
    subprocess.run(
        ["taskkill", "/F", "/IM", "magnifier.exe"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=False,
    )
    time.sleep(0.3)


def thread_ids(pid: int) -> list[int]:
    class TE(ctypes.Structure):
        _fields_ = [
            ("dwSize", wt.DWORD),
            ("cntUsage", wt.DWORD),
            ("th32ThreadID", wt.DWORD),
            ("th32OwnerProcessID", wt.DWORD),
            ("tpBasePri", ctypes.c_long),
            ("tpDeltaPri", ctypes.c_long),
            ("dwFlags", wt.DWORD),
        ]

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


def press(pid: int, action: int) -> None:
    for tid in thread_ids(pid):
        u.PostThreadMessageW(tid, WM_HOTKEY, BASE + action, 0)


def windows(pid: int, cls: str, visible_only: bool = False):
    res = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        o = wt.DWORD()
        u.GetWindowThreadProcessId(h, ctypes.byref(o))
        if o.value == pid:
            b = ctypes.create_unicode_buffer(256)
            u.GetClassNameW(h, b, 256)
            if b.value == cls:
                vis = bool(u.IsWindowVisible(h))
                if visible_only and not vis:
                    return True
                r = wt.RECT()
                u.GetWindowRect(h, ctypes.byref(r))
                res.append((h, vis, (r.left, r.top, r.right, r.bottom)))
        return True

    u.EnumWindows(cb, 0)
    return res


def find_child(pid: int, parent_cls: str, ctrl_id: int):
    found = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        if u.GetDlgCtrlID(h) == ctrl_id:
            found.append(h)
        return True

    for h, _, _ in windows(pid, parent_cls):
        u.EnumChildWindows(h, cb, 0)
    return found[0] if found else None


def read_status_text(pid: int) -> str:
    hwnd = find_child(pid, "MagControlWindow", STATUS_ID)
    if not hwnd:
        return ""
    buf = ctypes.create_unicode_buffer(4096)
    copied = ctypes.c_size_t()
    if not u.SendMessageTimeoutW(
        hwnd, WM_GETTEXT, len(buf), ctypes.cast(buf, ctypes.c_void_p), SMTO_ABORTIFHUNG, 1000, ctypes.byref(copied)
    ):
        return ""
    return buf.value


def expected_filter_for_app(app: subprocess.Popen) -> tuple[str | None, str]:
    if "--bicubic" not in sys.argv:
        return "Point", ""
    status = read_status_text(app.pid)
    marker = "active_filter="
    if marker not in status:
        return None, status
    value = status.split(marker, 1)[1].split(" ", 1)[0].split("]", 1)[0]
    return ({"2": "Bilinear", "3": "Bicubic"}.get(value), status)


def launch(timeout: float = 20.0) -> subprocess.Popen:
    env = os.environ.copy()
    env["MAG_DIAG"] = "1"
    p = subprocess.Popen([str(EXE)], cwd=str(ROOT), env=env)
    deadline = time.time() + timeout
    while time.time() < deadline:
        time.sleep(0.25)
        if p.poll() is not None:
            raise RuntimeError(f"app exited early with code {p.returncode}")
        if windows(p.pid, "MagControlWindow"):
            time.sleep(1.2)
            return p
    p.terminate()
    raise RuntimeError("app never created MagControlWindow")


def quit_app(p: subprocess.Popen | None) -> None:
    if p is None:
        return
    if p.poll() is None:
        press(p.pid, QUIT_ACTION)
        try:
            p.wait(timeout=8)
        except subprocess.TimeoutExpired:
            p.terminate()
            try:
                p.wait(timeout=5)
            except subprocess.TimeoutExpired:
                p.kill()


def read_config() -> dict | None:
    try:
        return json.loads(CONFIG.read_text(encoding="utf-8"))
    except Exception:  # noqa: BLE001
        return None


def lparam(x: int, y: int) -> int:
    return ((y & 0xFFFF) << 16) | (x & 0xFFFF)


def drag(hwnd: int, x0: int, y0: int, x1: int, y1: int, steps: int = 6) -> None:
    u.PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lparam(x0, y0))
    time.sleep(0.12)
    for i in range(1, steps + 1):
        mx = x0 + (x1 - x0) * i // steps
        my = y0 + (y1 - y0) * i // steps
        u.PostMessageW(hwnd, WM_MOUSEMOVE, MK_LBUTTON, lparam(mx, my))
        time.sleep(0.06)
    u.PostMessageW(hwnd, WM_LBUTTONUP, 0, lparam(x1, y1))
    time.sleep(0.5)


def measure(text: str, height: int, face: str = "Microsoft YaHei UI") -> tuple[int, int]:
    dc = gdi.CreateCompatibleDC(None)
    font = gdi.CreateFontW(height, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 0, 0, face)
    old = gdi.SelectObject(dc, font)
    size = wt.SIZE()
    gdi.GetTextExtentPoint32W(dc, text, len(text), ctypes.byref(size))
    gdi.SelectObject(dc, old)
    gdi.DeleteObject(font)
    gdi.DeleteDC(dc)
    return size.cx, size.cy


def confirm_button_centre(area_client: tuple[int, int, int, int], dpi: int) -> tuple[int, int]:
    left, top, right, bottom = area_client
    area_w = right - left
    font_h = -k.MulDiv(14, dpi, 96)
    hint = "拖动框选 · 方向键微调 · 1-4 或 Tab 换形状 · Enter 确认 · Esc 取消"
    ok_text, cancel_text = "确定", "取消"
    hint_cx, hint_cy = measure(hint, font_h)
    ok_cx, _ = measure(ok_text, font_h)
    cancel_cx, _ = measure(cancel_text, font_h)

    pad, gap, button_pad = 16, 14, 22
    ok_w = max(84, ok_cx + 2 * button_pad)
    cancel_w = max(84, cancel_cx + 2 * button_pad)
    bar_h = max(48, hint_cy + 2 * pad)
    bar_w = min(pad + hint_cx + gap + ok_w + gap + cancel_w + pad, max(120, area_w - 40))
    x = left + (area_w - bar_w) // 2
    y = max(top, bottom - bar_h - 36)

    ok_right = x + bar_w - pad - cancel_w - gap
    ok_left = ok_right - ok_w
    button_y = y + 10
    button_h = bar_h - 2 * 10
    return (ok_left + ok_right) // 2, button_y + button_h // 2


def check_p0_1_picker_secondary(secondary: dict) -> bool:
    print("\n[1] P0-1: picker hint bar & confirm button on secondary monitor")
    if CONFIG.exists():
        CONFIG.unlink()
    orig_cursor = wt.POINT()
    had_cursor = bool(u.GetCursorPos(ctypes.byref(orig_cursor)))
    p = None
    try:
        p = launch()
        btn = find_child(p.pid, "MagControlWindow", PICK_ID)
        if btn is None:
            print("  FAIL: pick-region button not found")
            return False
        u.SendMessageW(btn, BM_CLICK, 0, 0)
        time.sleep(1.5)
        vis = windows(p.pid, "MagSelectionOverlayWindow", visible_only=True)
        if not vis:
            print("  FAIL: picker did not open")
            return False
        ph, _, prect = vis[0]
        ox, oy = prect[0], prect[1]

        sw = secondary["work"]
        sx0 = sw[0] + (sw[2] - sw[0]) // 4
        sy0 = sw[1] + (sw[3] - sw[1]) // 4
        sx1 = sx0 + 320
        sy1 = sy0 + 240

        area_client = (sw[0] - ox, sw[1] - oy, sw[2] - ox, sw[3] - oy)
        bx, by = confirm_button_centre(area_client, secondary["dpi"])
        screen_bx, screen_by = bx + ox, by + oy
        in_sec_work = rect_contains_pt(sw, screen_bx, screen_by)

        # Park the real cursor on the secondary monitor before dragging so
        # ReleaseCapture() on WM_LBUTTONUP does not synthesize a WM_MOUSEMOVE
        # back onto the primary monitor and relocate the hint bar before click.
        u.SetCursorPos(sx1, sy1)
        time.sleep(0.1)
        drag(ph, sx0 - ox, sy0 - oy, sx1 - ox, sy1 - oy)
        print(
            f"  dragged secondary rect [{sx0},{sy0},{sx1},{sy1}], "
            f"confirm at client ({bx},{by}) -> screen ({screen_bx},{screen_by}), "
            f"inside secondary work: {in_sec_work}"
        )
        if not in_sec_work:
            print("  FAIL: confirm button fell outside secondary monitor work area")
            return False

        u.SetCursorPos(screen_bx, screen_by)
        time.sleep(0.15)
        u.PostMessageW(ph, WM_LBUTTONDOWN, MK_LBUTTON, lparam(bx, by))
        u.PostMessageW(ph, WM_LBUTTONUP, 0, lparam(bx, by))
        time.sleep(1.8)
        closed = not windows(p.pid, "MagSelectionOverlayWindow", visible_only=True)
        cfg = read_config()
        got = cfg["selection_bounds_px"] if cfg else None
        print(f"  committed={got}, picker closed={closed}")
        if closed and got == [sx0, sy0, sx1, sy1]:
            print("  PASS")
            return True
        print(f"  FAIL: expected {[sx0, sy0, sx1, sy1]} and closed=True")
        return False
    finally:
        quit_app(p)
        if had_cursor:
            u.SetCursorPos(orig_cursor.x, orig_cursor.y)


def first_run_expected(shipped: tuple[int, int], mon_size: tuple[int, int]) -> tuple[int, int]:
    w, h = float(shipped[0]), float(shipped[1])
    mw, mh = float(mon_size[0]), float(mon_size[1])
    scale = min(1.0, mw * 2.0 / 3.0 / w, mh * 2.0 / 3.0 / h)
    return max(120, int(w * scale)), max(120, int(h * scale))


def check_p0_2_geometry_and_dead_zone(primary: dict, mons: list[dict], vd: tuple[int, int, int, int]) -> bool:
    print("\n[2] P0-2: first-run size, ResetSelection on primary work rect, and dead-zone snap")
    ok = True

    # 2a & 2b: fresh start + ResetSelection
    if CONFIG.exists():
        CONFIG.unlink()
    p = None
    try:
        p = launch()
        pm = primary["rect"]
        pw = primary["work"]
        ov = windows(p.pid, "MagOverlayWindow")
        if not ov:
            print("  FAIL: MagOverlayWindow not found on fresh start")
            return False
        wrect = ov[0][2]
        got_size = (wrect[2] - wrect[0], wrect[3] - wrect[1])
        exp_w, exp_h = first_run_expected((1280, 960), (pm[2] - pm[0], pm[3] - pm[1]))
        exp_cx = (pw[0] + pw[2]) // 2
        exp_cy = (pw[1] + pw[3]) // 2
        got_cx = (wrect[0] + wrect[2]) // 2
        got_cy = (wrect[1] + wrect[3]) // 2
        size_ok = got_size == (exp_w, exp_h) and abs(got_cx - exp_cx) <= 2 and abs(got_cy - exp_cy) <= 2
        print(
            f"  [2a] first-run window={wrect} size={got_size} (expected {(exp_w, exp_h)}, "
            f"centre ~({exp_cx},{exp_cy})) -> {size_ok}"
        )
        ok = ok and size_ok

        press(p.pid, RESET_SELECTION)
        time.sleep(1.5)
        cfg2 = read_config()
        sel = cfg2["selection_bounds_px"] if cfg2 else None
        work_w, work_h = pw[2] - pw[0], pw[3] - pw[1]
        exp_rw = min(work_w, max(120, work_w // 5))
        exp_rh = min(work_h, max(120, work_h // 5))
        exp_rl = pw[0] + (work_w - exp_rw) // 2
        exp_rt = pw[1] + (work_h - exp_rh) // 2
        exp_sel = [exp_rl, exp_rt, exp_rl + exp_rw, exp_rt + exp_rh]
        reset_ok = sel == exp_sel
        print(f"  [2b] ResetSelection={sel}, expected={exp_sel} (primary work={pw}) -> {reset_ok}")
        ok = ok and reset_ok
    finally:
        quit_app(p)

    # 2c: dead-zone config recovery
    dead = find_dead_zone_rect(vd, mons, 320, 240)
    if dead is None:
        print("  [2c] SKIP: current monitor arrangement has no dead zone inside virtual_desktop")
    else:
        cfg_seed = read_config()
        assert cfg_seed is not None
        cfg_seed["selection_bounds_px"] = list(dead)
        cfg_seed["selection_slots"][0]["bounds_px"] = list(dead)
        cfg_seed["output_position_auto"] = False
        cfg_seed["output_size_px"] = [640, 480]
        cfg_seed["output_position_px"] = [dead[0], dead[1]]
        CONFIG.write_text(json.dumps(cfg_seed, indent=2), encoding="utf-8")

        p2 = None
        try:
            p2 = launch()
            ov2 = windows(p2.pid, "MagOverlayWindow")
            live_win = ov2[0][2] if ov2 else None
            quit_app(p2)
            p2 = None
            time.sleep(0.5)
            after = read_config()
            assert after is not None
            sel_after = tuple(after["selection_bounds_px"])
            slot_after = tuple(after["selection_slots"][0]["bounds_px"])
            pos_after = after["output_position_px"]
            sz_after = after["output_size_px"]
            win_after = (pos_after[0], pos_after[1], pos_after[0] + sz_after[0], pos_after[1] + sz_after[1])

            sel_on = any(rect_intersects(sel_after, m["rect"]) for m in mons)
            slot_on = any(rect_intersects(slot_after, m["rect"]) for m in mons)
            win_on = (
                live_win is not None
                and sz_after == [640, 480]
                and any(rect_intersects(win_after, m["work"]) for m in mons)
                and live_win == win_after
            )
            snap_ok = sel_on and slot_on and win_on
            print(
                f"  [2c] dead-zone {dead} -> sel={sel_after} (on={sel_on}), "
                f"slot0={slot_after} (on={slot_on}), win={win_after} live={live_win} (on={win_on}) -> {snap_ok}"
            )
            ok = ok and snap_ok
        finally:
            quit_app(p2)

    print("  " + ("PASS" if ok else "FAIL"))
    return ok


def probe_imagegrab() -> bool:
    try:
        from PIL import ImageGrab

        ImageGrab.grab(all_screens=True)
        return True
    except Exception:  # noqa: BLE001
        return False


def crop_virtual(shot, box: tuple[int, int, int, int]):
    vx = u.GetSystemMetrics(SM_XVIRTUALSCREEN)
    vy = u.GetSystemMetrics(SM_YVIRTUALSCREEN)
    return shot.crop((box[0] - vx, box[1] - vy, box[2] - vx, box[3] - vy))


def mean_abs_diff(a, b) -> float:
    if a.size != b.size:
        b = b.resize(a.size)
    pa, pb = a.load(), b.load()
    step = max(1, min(a.width, a.height) // 48)
    total = n = 0
    for y in range(0, a.height, step):
        for x in range(0, a.width, step):
            ca, cb = pa[x, y], pb[x, y]
            total += abs(ca[0] - cb[0]) + abs(ca[1] - cb[1]) + abs(ca[2] - cb[2])
            n += 3
    return total / max(n, 1)


def make_pattern_window(x: int, y: int, w: int, h: int, colours: tuple[str, str, str, str], label: str):
    import tkinter as tk

    win = tk.Tk()
    win.overrideredirect(True)
    win.geometry(f"{w}x{h}+{x}+{y}")
    win.attributes("-topmost", True)
    canvas = tk.Canvas(win, width=w, height=h, highlightthickness=0)
    canvas.pack()
    for colour, qx, qy in [
        (colours[0], 0, 0),
        (colours[1], 1, 0),
        (colours[2], 0, 1),
        (colours[3], 1, 1),
    ]:
        canvas.create_rectangle(
            qx * w // 2, qy * h // 2, (qx + 1) * w // 2, (qy + 1) * h // 2, fill=colour, outline=""
        )
    for i in range(0, w // 2, 4):
        canvas.create_line(i, 0, i, h // 2, fill="#000000")
    canvas.create_oval(w // 4, h // 4, 3 * w // 4, 3 * h // 4, outline="#ffffff", width=4)
    canvas.create_text(w // 2, h // 8, text=label, fill="#ffffff", font=("Consolas", 18, "bold"))
    win.update()
    return win


def seed_pixel_config(sel: tuple[int, int, int, int], win_pos: tuple[int, int], factor: int) -> None:
    if CONFIG.exists():
        CONFIG.unlink()
    p = launch()
    try:
        press(p.pid, ZOOM_IN)
        time.sleep(1.5)
    finally:
        quit_app(p)
    cfg = read_config()
    assert cfg is not None
    w, h = sel[2] - sel[0], sel[3] - sel[1]
    cfg["selection_bounds_px"] = list(sel)
    cfg["selection_shape"] = "Rectangle"
    cfg["factor_q16"] = factor * 65536
    cfg["output_size_px"] = [w * factor, h * factor]
    cfg["output_position_auto"] = False
    cfg["output_position_px"] = list(win_pos)
    cfg["scale_filter"] = "Bicubic" if "--bicubic" in sys.argv else "Point"
    cfg["exclude_self_from_capture"] = False
    cfg["show_border"] = False
    cfg["show_cursor"] = False
    CONFIG.write_text(json.dumps(cfg, indent=2), encoding="utf-8")


def check_p0_3_secondary_pixel(primary: dict, secondary: dict) -> bool:
    from PIL import Image, ImageGrab

    print(
        f"\n[3] P0-3: pixel-exact 2x magnification of secondary monitor "
        f"({secondary['device']} rect={secondary['rect']} rot={secondary['rot']})"
    )
    sw = secondary["work"]
    pw = primary["work"]
    src_w, src_h, factor = 240, 180, 2
    src_x = sw[0] + (sw[2] - sw[0] - src_w) // 2
    src_y = sw[1] + (sw[3] - sw[1] - src_h) // 2
    win_x = pw[0] + (pw[2] - pw[0] - src_w * factor) // 2
    win_y = pw[1] + (pw[3] - pw[1] - src_h * factor) // 2

    pat = make_pattern_window(
        src_x, src_y, src_w, src_h, ("#e02020", "#20c020", "#2040e0", "#f0c000"), "SEC"
    )
    app = None
    try:
        time.sleep(0.5)
        seed_pixel_config((src_x, src_y, src_x + src_w, src_y + src_h), (win_x, win_y), factor)
        app = launch()
        press(app.pid, TOGGLE_MAGNIFIER)
        time.sleep(3.5)
        ov = windows(app.pid, "MagOverlayWindow", visible_only=True)
        if not ov:
            print("  FAIL: magnifier window not visible")
            return False
        effective_filter, status = expected_filter_for_app(app)
        if effective_filter is None:
            print(f"  FAIL: Bicubic diagnostic state unavailable: {status!r}")
            return False
        if "--bicubic" in sys.argv:
            print(f"  requested=Bicubic, effective={effective_filter}")
        wrect = ov[0][2]
        shot = ImageGrab.grab(all_screens=True).convert("RGB")
        source = crop_virtual(shot, (src_x, src_y, src_x + src_w, src_y + src_h))
        resampling = (
            Image.Resampling.BICUBIC if effective_filter == "Bicubic" else
            Image.Resampling.BILINEAR if effective_filter == "Bilinear" else
            Image.Resampling.NEAREST
        )
        expected = source.resize((src_w * factor, src_h * factor), resampling)
        actual = crop_virtual(shot, wrect)
        OUT.mkdir(parents=True, exist_ok=True)
        source.save(OUT / "sec_source.png")
        actual.save(OUT / "sec_window.png")
        diff = mean_abs_diff(expected, actual)
        print(f"  window={wrect}, mean_abs_diff={diff:.2f}")
        if diff < 2.0:
            print("  PASS")
            return True
        print("  FAIL: secondary monitor pixels do not match")
        return False
    finally:
        quit_app(app)
        try:
            pat.destroy()
        except Exception:  # noqa: BLE001
            pass


def find_vertical_seam(mons: list[dict]) -> tuple[dict, dict, int, int, int] | None:
    """Find a pair (left_mon, right_mon, seam_x, y_lo, y_hi) that touch along x=seam_x."""
    for a in mons:
        for b in mons:
            if a is b:
                continue
            if a["rect"][2] == b["rect"][0]:
                y_lo = max(a["work"][1], b["work"][1])
                y_hi = min(a["work"][3], b["work"][3])
                if y_hi - y_lo >= 300:
                    return a, b, a["rect"][2], y_lo, y_hi
    return None


def check_p0_3_cross_monitor_seam(primary: dict, mons: list[dict]) -> bool:
    from PIL import Image, ImageGrab

    print("\n[4] P0-3: cross-monitor seam stitching (pixel-exact 2x across shared edge)")
    seam = find_vertical_seam(mons)
    if seam is None:
        print("  SKIP: monitors do not share a tall enough vertical seam")
        return True
    left_mon, right_mon, seam_x, y_lo, y_hi = seam
    half_w, src_h, factor = 140, 200, 2
    src_y = y_lo + (y_hi - y_lo - src_h) // 2
    sel = (seam_x - half_w, src_y, seam_x + half_w, src_y + src_h)

    pw = primary["work"]
    out_w, out_h = (half_w * 2) * factor, src_h * factor
    win_x = max(seam_x + half_w + 40, pw[0] + (pw[2] - pw[0] - out_w) // 2)
    win_y = pw[1] + (pw[3] - pw[1] - out_h) // 2

    # Independent Tk roots keep crisp per-monitor pixels. A shared Toplevel
    # interpreter crashes in Tcl's child destroy after the mixed-DPI capture
    # on this Python 3.14 installation; isolated roots pass the same scenario.
    p_left = make_pattern_window(
        seam_x - half_w, src_y, half_w, src_h, ("#e02020", "#ff8000", "#8020c0", "#20a0e0"), "L"
    )
    p_right = make_pattern_window(
        seam_x, src_y, half_w, src_h, ("#20c020", "#f0d000", "#2040e0", "#e040a0"), "R"
    )
    app = None
    try:
        time.sleep(0.5)
        seed_pixel_config(sel, (win_x, win_y), factor)
        app = launch()
        press(app.pid, TOGGLE_MAGNIFIER)
        time.sleep(3.5)
        ov = windows(app.pid, "MagOverlayWindow", visible_only=True)
        if not ov:
            print("  FAIL: magnifier window not visible")
            return False
        effective_filter, status = expected_filter_for_app(app)
        if effective_filter is None:
            print(f"  FAIL: Bicubic diagnostic state unavailable: {status!r}")
            return False
        if "--bicubic" in sys.argv:
            print(f"  requested=Bicubic, effective={effective_filter}")
        wrect = ov[0][2]
        shot = ImageGrab.grab(all_screens=True).convert("RGB")
        source = crop_virtual(shot, sel)
        resampling = (
            Image.Resampling.BICUBIC if effective_filter == "Bicubic" else
            Image.Resampling.BILINEAR if effective_filter == "Bilinear" else
            Image.Resampling.NEAREST
        )
        expected = source.resize((out_w, out_h), resampling)
        actual = crop_virtual(shot, wrect)
        OUT.mkdir(parents=True, exist_ok=True)
        source.save(OUT / "seam_source.png")
        actual.save(OUT / "seam_window.png")

        mid = out_w // 2
        diff_left = mean_abs_diff(expected.crop((0, 0, mid, out_h)), actual.crop((0, 0, mid, out_h)))
        diff_right = mean_abs_diff(
            expected.crop((mid, 0, out_w, out_h)), actual.crop((mid, 0, out_w, out_h))
        )
        diff_all = mean_abs_diff(expected, actual)
        print(
            f"  seam x={seam_x} ({left_mon['device']} rot={left_mon['rot']} | "
            f"{right_mon['device']} rot={right_mon['rot']}): "
            f"left_diff={diff_left:.2f}, right_diff={diff_right:.2f}, full_diff={diff_all:.2f}"
        )
        if diff_left < 2.0 and diff_right < 2.0 and diff_all < 2.0:
            print("  PASS")
            return True
        print("  FAIL: cross-monitor stitched output did not match source")
        return False
    finally:
        quit_app(app)
        try:
            p_right.destroy()
        except Exception:  # noqa: BLE001
            pass
        try:
            p_left.destroy()
        except Exception:  # noqa: BLE001
            pass


def main() -> int:
    require_pixels = "--require-pixels" in sys.argv
    backup = CONFIG.with_suffix(".json.multimon_bak")
    if backup.exists():
        print(f"ERROR: recover the previous run's config backup first: {backup}")
        print("No test process was started and neither config file was changed.")
        return 1
    mons = enum_monitors()
    vd = virtual_desktop()
    print("=" * 72)
    print("Screen Magnifier - Multi-Monitor Acceptance Harness")
    print("=" * 72)
    for m in mons:
        print(
            f"  {m['device']} primary={m['primary']} rect={m['rect']} "
            f"work={m['work']} dpi={m['dpi']} rot={m['rot']}"
        )
    print(f"  virtual_desktop={vd}")

    if len(mons) < 2:
        print("\nSKIP: fewer than 2 physical monitors attached")
        return 0

    primary = next((m for m in mons if m["primary"]), mons[0])
    secondary = next((m for m in mons if not m["primary"]), mons[1])

    kill_leftovers()
    had_config = CONFIG.exists()
    if had_config:
        shutil.copy2(CONFIG, backup)

    failures = 0
    skipped = 0
    try:
        if not check_p0_1_picker_secondary(secondary):
            failures += 1
        if not check_p0_2_geometry_and_dead_zone(primary, mons, vd):
            failures += 1

        if probe_imagegrab():
            if not check_p0_3_secondary_pixel(primary, secondary):
                failures += 1
            if not check_p0_3_cross_monitor_seam(primary, mons):
                failures += 1
        else:
            skipped += 2
            print(
                "\n[3] & [4] SKIP: ImageGrab/DWM screen capture is unavailable on this "
                "desktop session (run from the active interactive desktop for pixel checks)."
            )
    finally:
        kill_leftovers()
        if had_config and backup.exists():
            shutil.move(str(backup), str(CONFIG))
        elif not had_config and CONFIG.exists():
            CONFIG.unlink()

    print("\n" + "=" * 72)
    print(f"Summary: failures={failures}, skipped={skipped}")
    print("=" * 72)
    if failures > 0:
        return 1
    if skipped > 0 and require_pixels:
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
