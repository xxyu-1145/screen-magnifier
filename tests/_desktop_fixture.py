"""The shared controlled desktop already used by the resource-budget tests."""
import ctypes
import ctypes.wintypes as wt
import tkinter as tk


def create_desktop_fixture():
    """Cover changing wallpaper/apps on every screen without changing them."""
    u = ctypes.WinDLL("user32", use_last_error=True)
    u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    vx, vy, vw, vh = (u.GetSystemMetrics(i) for i in (76, 77, 78, 79))
    fixture = tk.Tk()
    fixture.overrideredirect(True)
    fixture.geometry(f"{vw}x{vh}+0+0")
    canvas = tk.Canvas(fixture, highlightthickness=0, bg="#608080")
    canvas.pack(fill="both", expand=True)
    block = canvas.create_rectangle(100-vx, 100-vy, 420-vx, 340-vy,
                                    fill="#204060", outline="")
    fixture.update()
    u.GetParent.argtypes = [wt.HWND]
    u.GetParent.restype = wt.HWND
    u.SetWindowPos.argtypes = [wt.HWND, wt.HWND, ctypes.c_int, ctypes.c_int,
                              ctypes.c_int, ctypes.c_int, wt.UINT]
    u.SetWindowPos.restype = wt.BOOL
    wrapper = u.GetParent(fixture.winfo_id()) or fixture.winfo_id()
    if not u.SetWindowPos(wrapper, wt.HWND(-1), vx, vy, vw, vh, 0x10):
        fixture.destroy()
        raise ctypes.WinError(ctypes.get_last_error())
    fixture.update()
    rect = wt.RECT()
    if not u.GetWindowRect(wt.HWND(wrapper), ctypes.byref(rect)):
        fixture.destroy()
        raise ctypes.WinError(ctypes.get_last_error())
    actual = rect.left, rect.top, rect.right, rect.bottom
    expected = vx, vy, vx+vw, vy+vh
    if actual != expected:
        fixture.destroy()
        raise RuntimeError(f"desktop fixture does not cover all monitors: {actual} != {expected}")
    print(f"fixture rect={actual}", flush=True)
    return fixture, canvas, block, vx, vy
