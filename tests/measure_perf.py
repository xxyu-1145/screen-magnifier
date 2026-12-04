"""Measure the magnifier against the design document's performance gates.

Reports idle and running working set, CPU, thread/handle counts and present
frame rate. Idle is measured with the magnifier switched off, which is the
state the 50 MB budget actually refers to.

Run from the project root:  python tests/measure_perf.py
"""

import _test_profile  # isolate APPDATA before resolving config paths

import ctypes
import ctypes.wintypes as wt
import os
import re
import subprocess
import sys
import time

u = ctypes.WinDLL("user32", use_last_error=True)
k = ctypes.WinDLL("kernel32")
psapi = ctypes.WinDLL("psapi")

EXE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                   "build", "magnifier.exe")
WM_HOTKEY = 0x0312
BASE = 0x4000
TOGGLE_MAGNIFIER = 0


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


def thread_ids(pid):
    s = k.CreateToolhelp32Snapshot(0x4, 0)
    out = []
    te = TE()
    te.dwSize = ctypes.sizeof(te)
    if k.Thread32First(s, ctypes.byref(te)):
        while True:
            if te.th32OwnerProcessID == pid:
                out.append(te.th32ThreadID)
            te.dwSize = ctypes.sizeof(te)
            if not k.Thread32Next(s, ctypes.byref(te)):
                break
    k.CloseHandle(s)
    return out


def mem(handle):
    c = PMC()
    c.cb = ctypes.sizeof(c)
    if not psapi.GetProcessMemoryInfo(handle, ctypes.byref(c), c.cb):
        return 0.0, 0.0
    return c.WorkingSetSize / 1048576.0, c.PagefileUsage / 1048576.0


def cpu(handle):
    def t():
        cr, ex, ke, us = (wt.FILETIME() for _ in range(4))
        k.GetProcessTimes(handle, ctypes.byref(cr), ctypes.byref(ex),
                          ctypes.byref(ke), ctypes.byref(us))
        f = lambda ft: (ft.dwHighDateTime << 32 | ft.dwLowDateTime) / 1e7  # noqa: E731
        return f(ke) + f(us)
    return t


def handles(handle):
    c = wt.DWORD()
    k.GetProcessHandleCount(handle, ctypes.byref(c))
    return c.value


def find(pid, cls):
    res = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        o = wt.DWORD()
        u.GetWindowThreadProcessId(h, ctypes.byref(o))
        if o.value == pid:
            b = ctypes.create_unicode_buffer(256)
            u.GetClassNameW(h, b, 256)
            if b.value == cls:
                res.append(h)
        return True

    u.EnumWindows(cb, 0)
    return res


def status_text(pid):
    """The complete multiline status, identified by stable control ID 1400.

    Preserve the full text after the contextual first line.
    """
    out = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        b = ctypes.create_unicode_buffer(2048)
        u.GetWindowTextW(h, b, 2048)
        if u.GetDlgCtrlID(h) == 1400:
            out.append(b.value)  # status is multiline; keep counters and notices
        return True

    for h in find(pid, "MagControlWindow"):
        u.EnumChildWindows(h, cb, 0)
    return out[0] if out else ""


def sample(handle, seconds=4.0):
    """Return (cpu-percent-of-one-core, cpu-percent-of-all-cores, wall)."""
    t = cpu(handle)
    a = t()
    w0 = time.perf_counter()
    time.sleep(seconds)
    b = t()
    w1 = time.perf_counter()
    wall = max(w1 - w0, 1e-6)
    one = (b - a) / wall * 100.0
    return one, one / (os.cpu_count() or 1)


def main():
    import argparse
    import json
    import tkinter as tk
    from pathlib import Path
    import verify_v120 as app

    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", type=Path, default=Path(EXE))
    parser.add_argument("--label", default="after-demand")
    args = parser.parse_args()
    if app.find_running_magnifiers():
        print("ERROR: existing magnifier; no test changes made")
        return 1
    app.EXE = args.exe.resolve()
    os.environ["MAG_DIAG"] = "1"
    k.OpenProcess.argtypes = [wt.DWORD, wt.BOOL, wt.DWORD]
    k.OpenProcess.restype = wt.HANDLE
    k.GetProcessTimes.argtypes = [wt.HANDLE] + [ctypes.POINTER(wt.FILETIME)]*4
    k.GetProcessHandleCount.argtypes = [wt.HANDLE, ctypes.POINTER(wt.DWORD)]
    k.CloseHandle.argtypes = [wt.HANDLE]
    psapi.GetProcessMemoryInfo.argtypes = [wt.HANDLE, ctypes.POINTER(PMC), wt.DWORD]

    # Cover changing wallpaper, clocks and other apps on ALL physical screens.
    # The magnifier is shown afterwards, above this one plain test canvas.
    vx, vy, vw, vh = (u.GetSystemMetrics(i) for i in (76, 77, 78, 79))
    fixture = tk.Tk()
    fixture.overrideredirect(True)
    fixture.geometry(f"{vw}x{vh}+0+0")
    canvas = tk.Canvas(fixture, highlightthickness=0, bg="#608080")
    canvas.pack(fill="both", expand=True)
    block = canvas.create_rectangle(100-vx, 100-vy, 420-vx, 340-vy, fill="#204060", outline="")
    fixture.update()
    u.GetParent.argtypes = [wt.HWND]
    u.GetParent.restype = wt.HWND
    wrapper = u.GetParent(fixture.winfo_id()) or fixture.winfo_id()
    u.SetWindowPos(wt.HWND(wrapper), wt.HWND(-1), vx, vy, vw, vh, 0x10)
    fixture.update()
    fixture_rect = wt.RECT()
    u.GetWindowRect(wt.HWND(wrapper), ctypes.byref(fixture_rect))
    print(f"fixture rect={(fixture_rect.left, fixture_rect.top, fixture_rect.right, fixture_rect.bottom)}", flush=True)
    app.CONFIG.parent.mkdir(parents=True, exist_ok=True)
    app.CONFIG.write_text(json.dumps({
        "selection_bounds_px": [100, 100, 420, 340], "factor_q16": 4*65536,
        "output_size_px": [800, 600], "output_position_auto": False,
        "output_position_px": [1000, 400], "show_cursor": False,
        "show_border": False, "target_fps": 60, "exclude_self_from_capture": True
    }), encoding="utf-8")
    p = None
    handle = None
    rows, measurements = [], {}
    def record(name, dynamic=False):
        a = cpu(handle)()
        start = time.perf_counter()
        initial = re.search(r"ticks=(\d+)", app.status_line(p.pid))
        previous_tick = int(initial.group(1)) if initial else -1
        observations = []
        tick = 0
        while time.perf_counter()-start < 4:
            # The UI caches render stats for about a second. Comparing that
            # stale initial counter to an arbitrary final read counts startup
            # frames as static work and underestimates dynamic presentation.
            status = app.status_line(p.pid)
            stamp = re.search(r"ticks=(\d+)", status)
            frames = re.search(r"frames=(\d+)", status)
            if stamp and frames and int(stamp.group(1)) != previous_tick:
                previous_tick = int(stamp.group(1))
                observations.append((time.perf_counter(), int(frames.group(1))))
            if dynamic:
                canvas.itemconfigure(block, fill="#2060a0" if tick%2 else "#c08040")
                fixture.update()
                tick += 1
                time.sleep(max(0, start+tick/60-time.perf_counter()))
            else:
                time.sleep(.05)
        elapsed = time.perf_counter()-start
        one = (cpu(handle)()-a)/elapsed*100
        ws, private = mem(handle)
        if len(observations) < 2:
            raise RuntimeError(f"{name}: no fresh render-stat snapshots; cannot measure frame rate")
        first_time, first = observations[0]
        last_time, last = observations[-1]
        observed_interval = last_time-first_time
        status = app.status_line(p.pid)
        result = {"cpu_one_core_pct": one, "working_set_mb": ws,
                  "private_mb": private, "frame_delta": last-first,
                  "observed_present_fps": max(0, last-first)/observed_interval,
                  "observed_interval_seconds": observed_interval,
                  "fresh_snapshot_count": len(observations), "status": status}
        from PIL import ImageGrab
        screen = ImageGrab.grab(all_screens=True)
        result["source_center_rgb"] = screen.getpixel((200-vx, 200-vy))
        print("source pixel:", result["source_center_rgb"], flush=True)
        measurements[name] = result
        print(f"{name:7} CPU={one:.2f}% WS={ws:.1f}MB presents={last-first} "
              f"({result['observed_present_fps']:.1f}/s)", flush=True)
        return result
    try:
        p = app.launch()
        if p.poll() is not None:
            raise RuntimeError("app failed to start")
        handle = k.OpenProcess(0x0400 | 0x1000, False, p.pid)
        if not handle:
            raise RuntimeError("OpenProcess failed")
        idle = record("idle")
        app.press(p.pid, 0, settle=1.5)
        static = record("static")
        app.press(p.pid, 22, settle=1)
        frozen = record("frozen")
        app.press(p.pid, 22, settle=.5)
        dynamic = record("dynamic", True)
        app.press(p.pid, 0, settle=2)
        off = record("off")
        rows = [
            ("idle working set <50MB", idle["working_set_mb"] < 50),
            ("static CPU <5% of one core", static["cpu_one_core_pct"] < 5),
            ("frozen CPU <3% of one core", frozen["cpu_one_core_pct"] < 3),
            ("frozen unchanged frame is not presented again", frozen["frame_delta"] == 0),
            ("dynamic CPU <10% of one core", dynamic["cpu_one_core_pct"] < 10),
            ("60Hz changing scene presents >=54fps", dynamic["observed_present_fps"] >= 54),
            ("off working set <50MB", off["working_set_mb"] < 50),
        ]
        output = Path(os.environ.get("MAG_VALIDATION_DIR",
                      Path(__file__).resolve().parent.parent/"build"/"v130-validation"))
        output.mkdir(parents=True, exist_ok=True)
        (output/f"perf-{args.label}.json").write_text(json.dumps(measurements, indent=2), encoding="utf-8")
        for name, ok in rows:
            print(f"[{'PASS' if ok else 'FAIL'}] {name}", flush=True)
        return sum(not ok for _, ok in rows)
    finally:
        if p is not None:
            app.stop_app(p)
        if handle:
            k.CloseHandle(handle)
        fixture.destroy()


if __name__ == "__main__":
    sys.exit(main())
