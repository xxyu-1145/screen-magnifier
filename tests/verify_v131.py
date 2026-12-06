"""P0-6: real desktop scroll pixels must equal a clean repaint at that offset.

The actual capture only waits for desktop composition; it never repairs paint.
The reference invalidates the entire parent/child tree after that capture.
This catches copied stale child pixels rather than comparing two clean frames.
"""
from __future__ import annotations

import _test_profile  # isolate APPDATA before importing any app harness
import argparse
import ctypes as c
import ctypes.wintypes as w
import hashlib
import json
import os
from pathlib import Path
import time

from PIL import ImageChops, ImageGrab
import verify_v120 as h
from verify_v121 import activate_settings
from _settings_ui import set_drawers
from verify_multimonitor import enum_monitors
from verify_visual import crop_virtual

u = h.u
u.GetScrollInfo.argtypes = [w.HWND, c.c_int, c.POINTER(h.SCROLLINFO)]
u.SetScrollInfo.argtypes = [w.HWND, c.c_int, c.POINTER(h.SCROLLINFO), w.BOOL]
u.RedrawWindow.argtypes = [w.HWND, c.c_void_p, w.HRGN, w.UINT]
u.GetDpiForWindow.argtypes = [w.HWND]
u.SetWindowPos.argtypes = [w.HWND, w.HWND, c.c_int, c.c_int, c.c_int, c.c_int, w.UINT]
u.WindowFromPoint.argtypes = [w.POINT]
u.WindowFromPoint.restype = w.HWND
u.GetAncestor.argtypes = [w.HWND, w.UINT]
u.GetAncestor.restype = w.HWND


class SCROLLBARINFO(c.Structure):
    _fields_ = [("cbSize", w.DWORD), ("rcScrollBar", w.RECT),
                ("dxyLineButton", c.c_int), ("xyThumbTop", c.c_int),
                ("xyThumbBottom", c.c_int), ("reserved", c.c_int),
                ("rgstate", w.DWORD * 6)]


u.GetScrollBarInfo.argtypes = [w.HWND, w.LONG, c.POINTER(SCROLLBARINFO)]


class GUITHREADINFO(c.Structure):
    _fields_ = [("cbSize", w.DWORD), ("flags", w.DWORD),
                ("hwndActive", w.HWND), ("hwndFocus", w.HWND),
                ("hwndCapture", w.HWND), ("hwndMenuOwner", w.HWND),
                ("hwndMoveSize", w.HWND), ("hwndCaret", w.HWND),
                ("rcCaret", w.RECT)]


u.GetGUIThreadInfo.argtypes = [w.DWORD, c.POINTER(GUITHREADINFO)]
u.GetWindowThreadProcessId.argtypes = [w.HWND, c.POINTER(w.DWORD)]


def ensure_settings_foreground(hwnd):
    return u.GetForegroundWindow() == hwnd or activate_settings(hwnd)


def scroll_info(parent, axis):
    info = h.SCROLLINFO(c.sizeof(h.SCROLLINFO), 0x17)
    if not u.GetScrollInfo(parent, axis, c.byref(info)):
        raise c.WinError(c.get_last_error())
    return info


def positions(parent):
    # Removed native bars retain old SCROLLINFO. Only active bars have offsets.
    style = u.GetWindowLongPtrW(parent, -16)
    return [scroll_info(parent, axis).nPos if style & (0x100000 << axis) else 0
            for axis in (0, 1)]


def anchor_rect(parent):
    rc = w.RECT()
    u.GetWindowRect(u.GetDlgItem(parent, 1250), c.byref(rc))
    return [rc.left, rc.top, rc.right, rc.bottom]


def wheel(parent, delta, horizontal=False, shift=False):
    u.SendMessageW(parent, 0x20E if horizontal else 0x20A,
                   ((delta & 0xFFFF) << 16) | (4 if shift else 0), 0)


def drain_paint(parent):
    # No RDW_INVALIDATE here: flushing must not conceal missing invalidation.
    u.RedrawWindow(parent, None, None, 0x80 | 0x100)
    c.WinDLL("dwmapi").DwmFlush()
    time.sleep(.025)


def capture_client(parent):
    origin, rc = w.POINT(), w.RECT()
    u.ClientToScreen(parent, c.byref(origin))
    u.GetClientRect(parent, c.byref(rc))
    return crop_virtual(ImageGrab.grab(all_screens=True),
                        (origin.x, origin.y, origin.x+rc.right,
                         origin.y+rc.bottom)).convert("RGB")


def unobscured(parent):
    origin, rc = w.POINT(), w.RECT()
    u.ClientToScreen(parent, c.byref(origin))
    u.GetClientRect(parent, c.byref(rc))
    return all(u.GetAncestor(u.WindowFromPoint(w.POINT(origin.x+x, origin.y+y)), 2) == parent
               for x in range(8, rc.right, 48) for y in range(8, rc.bottom, 48))


def child_handles(parent):
    result = {}

    @c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def visit(hwnd, _):
        result[hwnd] = (u.GetDlgCtrlID(hwnd), bool(u.IsWindowVisible(hwnd)))
        return True

    u.EnumChildWindows(parent, visit, 0)
    return result


def drag_vertical_thumb(parent, fraction):
    """Use the real nonclient drag loop so SIF_TRACKPOS is genuinely populated."""
    bar = SCROLLBARINFO()
    bar.cbSize = c.sizeof(bar)
    if not u.GetScrollBarInfo(parent, -5, c.byref(bar)):  # OBJID_VSCROLL
        raise c.WinError(c.get_last_error())
    rect = bar.rcScrollBar
    x = (rect.left+rect.right)//2
    start = rect.top+(bar.xyThumbTop+bar.xyThumbBottom)//2
    travel = rect.bottom-rect.top-2*bar.dxyLineButton-(bar.xyThumbBottom-bar.xyThumbTop)
    target = rect.top+bar.dxyLineButton+(bar.xyThumbBottom-bar.xyThumbTop)//2+round(travel*fraction)
    u.SetCursorPos(x, start)
    u.mouse_event(2, 0, 0, 0, 0)  # LEFTDOWN, handled by the native scrollbar
    try:
        for step in range(1, 7):
            u.SetCursorPos(x, start+(target-start)*step//6)
            time.sleep(.025)
        # Also deliver an explicit SB_THUMBTRACK while the real track state is live.
        tracked = scroll_info(parent, 1).nTrackPos
        u.SendMessageW(parent, 0x115, 5 | ((tracked & 0xFFFF) << 16), 0)
    finally:
        u.mouse_event(4, 0, 0, 0, 0)
    # Native mouse input is asynchronous. Do not compare images while the
    # scrollbar still owns capture and is processing THUMBPOSITION/ENDSCROLL.
    thread = u.GetWindowThreadProcessId(parent, None)
    gui = GUITHREADINFO()
    gui.cbSize = c.sizeof(gui)
    deadline = time.monotonic()+5
    while time.monotonic() < deadline:
        u.GetGUIThreadInfo(thread, c.byref(gui))
        if not gui.hwndCapture:
            break
        time.sleep(.02)
    else:
        raise RuntimeError("native scrollbar did not release capture")
    return tracked


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=h.EXE)
    parser.add_argument("--out", type=Path, default=h.ROOT / "build/v131-validation/green")
    parser.add_argument("--require-live-desktop", action="store_true")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    h.EXE = args.exe.resolve()
    os.environ.pop("MAG_DIAG", None)  # normal UI: no changing diagnostic counters
    if h.find_running_magnifiers():
        raise RuntimeError("Close the existing magnifier before running isolated UI tests")
    checks, pixels = [], []

    def check(name, ok, detail=""):
        checks.append({"name": name, "passed": bool(ok), "detail": detail})
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f": {detail}" if detail else ""), flush=True)

    cursor = w.POINT()
    u.GetCursorPos(c.byref(cursor))
    monitors = enum_monitors()
    check("active monitor inventory available", bool(monitors), str(monitors))
    spawned = []
    try:
        for theme in ("swiss", "fluent_dark"):
            h.CONFIG.parent.mkdir(parents=True, exist_ok=True)
            h.CONFIG.write_text(json.dumps({"language": "zh", "ui_theme": theme}), encoding="utf-8")
            p = h.launch(tracker=spawned)
            try:
                parent = h.windows(p.pid, "MagControlWindow")[0][0]
                # Win11's rounded bottom client corners blend with the live
                # desktop. Make only this test HWND rectangular so every
                # captured client pixel belongs to the product, not wallpaper.
                corner = c.c_int(1)  # DWMWCP_DONOTROUND; harmless on Win10
                dwm = c.WinDLL("dwmapi")
                dwm.DwmSetWindowAttribute.argtypes = [w.HWND, w.DWORD, c.c_void_p, w.DWORD]
                dwm.DwmSetWindowAttribute(parent, 33, c.byref(corner), c.sizeof(corner))
                set_drawers(parent, advanced=True, hotkeys=True)
                handles = child_handles(parent)
                check(f"{theme}: both drawers expose 110+ native children",
                      sum(shown for _, shown in handles.values()) >= 110,
                      str(sum(shown for _, shown in handles.values())))
                for monitor in sorted(monitors, key=lambda m: not m["primary"]):
                    left, top, right, bottom = monitor["work"]
                    u.SetWindowPos(parent, w.HWND(-1), left+40, top+40, 0, 0, 0x1 | 0x10)
                    dpi = u.GetDpiForWindow(parent)
                    px = lambda value: (value*dpi+48)//96
                    u.SetWindowPos(parent, None, left+40, top+40,
                                   min(px(760), right-left-80), min(px(600), bottom-top-80), 0x4)
                    check(f"{theme}-{dpi}dpi: settings window activates before desktop input",
                          ensure_settings_foreground(parent))
                    u.SetCursorPos(right-8, bottom-8)
                    prefix = f"{theme}-{dpi}dpi"

                    def sample(name):
                        # Observe the product's completed scroll message without
                        # repairing pending child paint on its behalf.
                        c.WinDLL("dwmapi").DwmFlush()
                        before = positions(parent)
                        clear_actual = ensure_settings_foreground(parent) and unobscured(parent)
                        actual = capture_client(parent)
                        u.RedrawWindow(parent, None, None, 0x1 | 0x80 | 0x100)
                        drain_paint(parent)
                        clear_reference = ensure_settings_foreground(parent) and unobscured(parent)
                        reference = capture_client(parent)
                        diff = ImageChops.difference(actual, reference)
                        hist = diff.histogram()
                        total = sum(count*(index % 256) for index, count in enumerate(hist))
                        mean = total/(actual.width*actual.height*3)
                        maximum = max(high for _, high in diff.getextrema())
                        changed = sum(value != (0, 0, 0) for value in diff.get_flattened_data())
                        stem = f"{prefix}-{name}"
                        actual.save(args.out / f"{stem}-actual.png")
                        reference.save(args.out / f"{stem}-clean.png")
                        if maximum:
                            diff.save(args.out / f"{stem}-diff.png")
                        after = positions(parent)
                        pixels.append({"case": stem, "offset": before, "reference_offset": after,
                                       "unobscured": clear_actual and clear_reference,
                                       "size": actual.size, "mean_channel_error": mean,
                                       "max_channel_error": maximum, "changed_pixels": changed,
                                       "actual": f"{stem}-actual.png", "reference": f"{stem}-clean.png"})
                        check(f"{stem}: scroll equals clean repaint pixel for pixel",
                              clear_actual and clear_reference and before == after and maximum == 0 and total == 0,
                              f"offset={before}, mean={mean:.8f}, max={maximum}, changed={changed}, unobscured={clear_actual and clear_reference}")

                    def burst(message, values):
                        u.SetWindowPos(parent, w.HWND(-1), 0, 0, 0, 0, 0x1 | 0x2 | 0x10)
                        for value in values:
                            u.SendMessageW(parent, message, value, 0)

                    u.SendMessageW(parent, 0x115, 6, 0)
                    u.SendMessageW(parent, 0x114, 6, 0)
                    u.RedrawWindow(parent, None, None, 0x1 | 0x80 | 0x100)
                    sample("before")
                    for name, deltas in (("wheel-down", [-120]*4),
                                         ("wheel-up-burst", [120]*3),
                                         ("wheel-many-down", [-120]*12),
                                         ("wheel-many-up", [120]*9)):
                        u.SetWindowPos(parent, w.HWND(-1), 0, 0, 0, 0, 0x1 | 0x2 | 0x10)
                        for delta in deltas:
                            wheel(parent, delta)
                        sample(name)
                    burst(0x115, [1]*5)
                    sample("vscroll-lines-down")
                    burst(0x115, [0]*3)
                    sample("vscroll-lines-up")
                    for fraction in (.75, .2):
                        before = positions(parent)[1]
                        tracked = drag_vertical_thumb(parent, fraction)
                        u.SetCursorPos(right-8, bottom-8)
                        check(f"{prefix}: native SB_THUMBTRACK moves to {fraction}",
                              positions(parent)[1] != before and tracked > 0,
                              f"before={before}, tracked={tracked}, after={positions(parent)[1]}")
                        sample(f"thumbtrack-{fraction}")
                    u.SetWindowPos(parent, None, 0, 0, px(480), px(520), 0x2 | 0x4)
                    check(f"{prefix}: narrow window exposes horizontal range", scroll_info(parent, 0).nMax >= scroll_info(parent, 0).nPage)
                    burst(0x114, [1]*4)
                    sample("hscroll-right-burst")
                    burst(0x114, [0]*2)
                    sample("hscroll-left")
                    for delta in [120]*3:
                        wheel(parent, delta, horizontal=True)
                    sample("hwheel-right")
                    for delta in [120]*2:
                        wheel(parent, delta, shift=True)
                    sample("shift-wheel-left")

                    # Sub-notch accumulation, reversal and boundary reset are
                    # externally visible offsets, independent of painter code.
                    for axis, message, horizontal in ((1, 0x115, False), (0, 0x114, True)):
                        u.SendMessageW(parent, message, 6, 0)
                        direction = 1 if horizontal else -1
                        for _ in range(3):
                            wheel(parent, direction*30, horizontal=horizontal)
                        check(f"{prefix}: axis {axis} waits for a full wheel notch", positions(parent)[axis] == 0)
                        wheel(parent, direction*30, horizontal=horizontal)
                        first = px(36 if horizontal else 26)*3
                        check(f"{prefix}: axis {axis} accumulates four 30-unit deltas", positions(parent)[axis] == first, str(positions(parent)[axis]))
                        u.SendMessageW(parent, message, 6, 0)
                        wheel(parent, direction*90, horizontal=horizontal)
                        wheel(parent, -direction*30, horizontal=horizontal)  # reverse at boundary
                        wheel(parent, direction*30, horizontal=horizontal)
                        check(f"{prefix}: axis {axis} reversal discards old residual", positions(parent)[axis] == 0)
                        for _ in range(3):
                            wheel(parent, direction*30, horizontal=horizontal)
                        check(f"{prefix}: axis {axis} new direction accumulates normally", positions(parent)[axis] == first)
                        u.SendMessageW(parent, message, 7, 0)
                        wheel(parent, direction*90, horizontal=horizontal)  # outward at bottom/right
                        wheel(parent, -direction*30, horizontal=horizontal)
                        at_end = positions(parent)[axis]
                        for _ in range(3):
                            wheel(parent, -direction*30, horizontal=horizontal)
                        check(f"{prefix}: axis {axis} boundary discards outward residual", positions(parent)[axis] == at_end-first)
                        u.SendMessageW(parent, message, 6, 0)
                        wheel(parent, direction*240, horizontal=horizontal)
                        wheel(parent, direction*90, horizontal=horizontal)
                        wheel(parent, -direction*30, horizontal=horizontal)
                        check(f"{prefix}: axis {axis} interior reversal starts a fresh notch", positions(parent)[axis] == 2*first)
                        wheel(parent, -direction*90, horizontal=horizontal)
                        check(f"{prefix}: axis {axis} interior reversed notch moves one step", positions(parent)[axis] == first)
                    sample("after-high-resolution-wheel")
                    check(f"{prefix}: all child HWNDs and drawer visibility survive scrolling", child_handles(parent) == handles)
                    check(f"{prefix}: no WS_EX_COMPOSITED", not u.GetWindowLongPtrW(parent, -20) & 0x02000000)
                    u.ShowWindow(parent, 0)
                    burst(0x115, [0, 1, 7, 7, 6, 6])
                    burst(0x114, [0, 1, 7, 6])
                    wheel(parent, -120)
                    wheel(parent, 120, horizontal=True)
                    u.SendMessageW(parent, 0x111, 201, 0)  # retranslate while hidden
                    u.SetWindowPos(parent, None, 0, 0, px(480), px(540), 0x2 | 0x4 | 0x10)
                    check(f"{prefix}: scrolling/resize/retranslate keep hidden parent hidden", not u.IsWindowVisible(parent))
                    u.ShowWindow(parent, 4)
                    u.SendMessageW(parent, 0x111, 200, 0)
                    set_drawers(parent)
                    u.SetWindowPos(parent, None, left+40, top+40, right-left-80, bottom-top-80, 0x4)
                    check(f"{prefix}: collapsed full-size fixture has no scrollbars", not u.GetWindowLongPtrW(parent, -16) & 0x300000)
                    anchor = anchor_rect(parent)
                    for horizontal in (False, True):
                        wheel(parent, 90, horizontal=horizontal)
                        wheel(parent, -90, horizontal=horizontal)
                    check(f"{prefix}: non-scrollable wheel input leaves both offsets zero", positions(parent) == [0, 0] and anchor_rect(parent) == anchor)
                    set_drawers(parent, advanced=True, hotkeys=True)
            finally:
                h.stop_app(p)
    finally:
        for p in spawned:
            h.stop_app(p)
        u.SetCursorPos(cursor.x, cursor.y)
        failures = sum(not item["passed"] for item in checks)
        report = {"binary": str(h.EXE), "binary_sha256": hashlib.sha256(h.EXE.read_bytes()).hexdigest(),
                  "recorded_at": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "profile": str(_test_profile.APPDATA),
                  "checks": checks, "pixels": pixels, "failures": failures, "skipped": 0}
        (args.out / "scroll-pixels.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"v1.3.1: {len(checks)} checks, {failures} failures, 0 skipped", flush=True)
    return int(failures != 0)


if __name__ == "__main__":
    raise SystemExit(main())
