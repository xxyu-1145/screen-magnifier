"""Stage 2A real-desktop regressions. All configuration is isolated."""
from __future__ import annotations

import _test_profile  # must precede importing existing harnesses
import ctypes as c
import ctypes.wintypes as w
import json
import os
import re
import sys
import time
os.environ["MAG_DIAG"] = "1"

import verify_v120 as h

u = h.u


def main():
    if h.find_running_magnifiers():
        print("ERROR: an existing magnifier is running; close it before testing")
        return 1
    cursor = w.POINT()
    if not u.GetCursorPos(c.byref(cursor)):
        print("ERROR: active desktop required; no checks skipped")
        return 1
    work = w.RECT()
    u.SystemParametersInfoW(0x30, 0, c.byref(work), 0)
    spawned = []
    swatch = None
    failures = checks = 0

    def check(label, ok, detail=""):
        nonlocal failures, checks
        checks += 1
        failures += not ok
        print(f"[{'PASS' if ok else 'FAIL'}] {label} {detail}", flush=True)

    def size(p):
        r = h.windows(p.pid, "MagOverlayWindow")[0][2]
        return r[2] - r[0], r[3] - r[1]

    def click(p, ident):
        hwnd = h.find_child(p.pid, ident)
        if not hwnd:
            raise RuntimeError(f"missing control {ident}")
        u.SendMessageW(hwnd, h.BM_CLICK, 0, 0)
        time.sleep(.2)

    def resize(p, width, height):
        for ident, value in ((h.ID_OUT_W, width), (h.ID_OUT_H, height)):
            u.SendMessageW(h.find_child(p.pid, ident), 0x000C, 0,
                           c.create_unicode_buffer(str(value)))
        click(p, h.ID_OUT_APPLY)

    try:
        cfg = {"selection_bounds_px": [100, 100, 420, 340],
               "factor_q16": 4 * 65536, "output_size_px": [400, 300],
               "output_position_auto": False, "output_position_px": [600, 400],
               "follow_cursor": True, "follow_cursor_floating": True,
               "keep_aspect_ratio": False, "show_cursor": False,
               "show_border": False, "exclude_self_from_capture": False, "target_fps": 60}
        h.CONFIG.parent.mkdir(parents=True, exist_ok=True)
        h.CONFIG.write_text(json.dumps(cfg), encoding="utf-8")
        u.SetCursorPos(work.left + 120, work.top + 120)
        p = h.launch(tracker=spawned)
        check("app starts", p.poll() is None)
        h.press(p.pid, h.ACT_TOGGLE, settle=.4)
        resize(p, 400, 300)
        h.press(p.pid, h.ACT_ZOOM_IN, settle=.3)
        check("manual 400x300 @4x becomes 500x375 @5x", size(p) == (500, 375), str(size(p)))
        h.press(p.pid, h.ACT_ZOOM_OUT, settle=.3)
        check("zoom round trip restores manual size", size(p) == (400, 300), str(size(p)))
        for _ in range(3):
            h.press(p.pid, h.ACT_ZOOM_IN, settle=.12)
            h.press(p.pid, h.ACT_ZOOM_OUT, settle=.12)
        check("repeated zoom has no rounding drift", size(p) == (400, 300), str(size(p)))
        resize(p, 1000, 750)
        for _ in range(4):
            h.press(p.pid, h.ACT_ZOOM_IN, settle=.12)
        sw, sh = size(p)
        capw, caph = (work.right-work.left)*70//100, (work.bottom-work.top)*70//100
        check("high zoom is capped to 70% of one work area", sw <= capw and sh <= caph,
              f"size={sw}x{sh}, cap={capw}x{caph}")
        check("cap preserves 4:3 aspect", abs(sw*3-sh*4) <= 4)
        for _ in range(4):
            h.press(p.pid, h.ACT_ZOOM_OUT, settle=.12)
        check("lowering after cap restores reference size", size(p) == (1000, 750), str(size(p)))
        from verify_multimonitor import enum_monitors
        monitors = enum_monitors()
        print("Measured topology:", monitors, flush=True)
        for monitor in monitors:
            if monitor["primary"]:
                continue
            l, t, r, b = monitor["work"]
            u.SetCursorPos((l+r)//2, (t+b)//2)
            time.sleep(.25)
            for _ in range(4):
                h.press(p.pid, h.ACT_ZOOM_IN, settle=.1)
            cap = min(2.5, max(120, (r-l)*70//100)/1000, max(120, (b-t)*70//100)/750)
            expected = int(1000*cap+.5), int(750*cap+.5)
            actual_rect = h.windows(p.pid, "MagOverlayWindow")[0][2]
            check("floating zoom uses cursor monitor work area (negative coordinates)",
                  size(p) == expected and actual_rect[0] >= l and actual_rect[1] >= t and
                  actual_rect[2] <= r and actual_rect[3] <= b, f"{actual_rect}; expected size={expected}")
            h.press(p.pid, 6, settle=.2)
            check("secondary cap preserves original size reference", size(p) == (1000, 750))
        u.SetCursorPos(work.left+120, work.top+120)
        time.sleep(.25)
        saved = json.loads(h.CONFIG.read_text(encoding="utf-8"))
        check("floating zoom preserves fixed position", saved["output_position_px"] == [600, 400], str(saved["output_position_px"]))
        click(p, h.ID_FLOATING_LENS)
        resize(p, 400, 300)
        before = size(p)
        h.press(p.pid, h.ACT_ZOOM_IN, settle=.3)
        check("fixed-window follow preserves output size", size(p) == before)
        saved = json.loads(h.CONFIG.read_text(encoding="utf-8"))
        check("fixed selection is preserved", saved["selection_bounds_px"] == cfg["selection_bounds_px"])
        click(p, h.ID_FOLLOW_CURSOR)
        h.press(p.pid, 6, settle=.2)  # preset 2 = 4x
        resize(p, 400, 300)
        overlay = h.windows(p.pid, "MagOverlayWindow")[0][0]
        before = h.windows(p.pid, "MagOverlayWindow")[0][2]
        def wheel(delta, ctrl=False):
            u.SendMessageW(overlay, 0x020A, ((delta & 0xffff) << 16) | (8 if ctrl else 0), 0)
            time.sleep(.18)
        wheel(60)
        check("half-notch does not zoom", h.read_cfg()["factor_q16"] == 4*65536)
        wheel(60)
        check("two half-notches zoom once", h.read_cfg()["factor_q16"] == 5*65536)
        wheel(-120)
        check("reverse wheel returns one zoom step", h.read_cfg()["factor_q16"] == 4*65536)
        for ident, mode in ((1207, "ctrl"), (1208, "off"), (1206, "direct")):
            button = h.find_child(p.pid, ident)
            check(f"wheel mode {mode} has a settings control", bool(button))
            if not button:
                continue
            click(p, ident)
            check(f"wheel mode {mode} persists", h.read_cfg().get("overlay_wheel_zoom") == mode)
            initial = h.read_cfg()["factor_q16"]
            wheel(120)
            check(f"{mode}: plain wheel policy", h.read_cfg()["factor_q16"] ==
                  (5*65536 if mode == "direct" else initial))
            if mode == "ctrl":
                wheel(120, True)
                check("Ctrl-only accepts Ctrl+wheel", h.read_cfg()["factor_q16"] == 5*65536)
                wheel(-120, True)
        h.press(p.pid, 6, settle=.2)
        resize(p, 400, 300)
        before = h.windows(p.pid, "MagOverlayWindow")[0][2]
        origin = h.read_cfg()["selection_bounds_px"]
        u.SendMessageW(overlay, 0x0201, 0x0005, (150 << 16) | 200)
        u.SendMessageW(overlay, 0x0200, 0x0005, (110 << 16) | 220)
        u.SendMessageW(overlay, 0x0202, 0x0004, (110 << 16) | 220)
        time.sleep(.3)
        expected = [origin[0]-5, origin[1]+10, origin[2]-5, origin[3]+10]
        check("Shift+drag pans source using inverse factor", h.read_cfg()["selection_bounds_px"] == expected,
              str(h.read_cfg()["selection_bounds_px"]))
        check("source pan leaves output window in place", h.windows(p.pid, "MagOverlayWindow")[0][2] == before)
        # Known source pattern: compare pixels rather than only saved settings.
        import tkinter as tk
        from PIL import ImageGrab, ImageChops
        from verify_visual import crop_virtual
        swatch = tk.Tk()
        swatch.overrideredirect(True)
        swatch.attributes("-topmost", True)
        swatch.geometry("500x500+20+20")
        canvas = tk.Canvas(swatch, width=500, height=500, highlightthickness=0)
        canvas.pack()
        for x in range(500):
            canvas.create_line(x, 0, x, 500, fill=f"#{32+x*17%192:02x}{32+x*29%192:02x}{32+x*41%192:02x}")
        swatch.update()
        cw = h.windows(p.pid, "MagControlWindow")[0][0]
        u.ShowWindow(cw, 0)
        # A child-free topmost swatch stays clear of the output at x >= 600.
        time.sleep(.5)
        def image():
            return crop_virtual(ImageGrab.grab(all_screens=True), h.windows(p.pid, "MagOverlayWindow")[0][2])
        def drag_pan(middle=False):
            down, up = (0x207, 0x208) if middle else (0x201, 0x202)
            flags = 0x10 if middle else 0x5
            u.SendMessageW(overlay, down, flags, (150 << 16) | 200)
            u.SendMessageW(overlay, 0x200, flags, (150 << 16) | 220)
            u.SendMessageW(overlay, up, 0, (150 << 16) | 220)
            time.sleep(.3)
        for follow in (False, True):
            if follow:
                click(p, h.ID_FOLLOW_CURSOR)
            u.SetCursorPos(work.left+250, work.top+250)
            swatch.update()
            saved_source = h.read_cfg()["selection_bounds_px"]
            time.sleep(.3)
            live_before = image()
            h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=.6)
            frozen_before = image()
            drag_pan()
            shifted = image()
            out = h.ROOT / "build" / "v130-validation"
            out.mkdir(parents=True, exist_ok=True)
            live_before.save(out / f"pan-{follow}-live.png")
            frozen_before.save(out / f"pan-{follow}-frozen.png")
            shifted.save(out / f"pan-{follow}-shifted.png")
            left = frozen_before.crop((8, 8, frozen_before.width-28, frozen_before.height-8))
            right = shifted.crop((28, 8, shifted.width-8, shifted.height-8))
            check(f"frozen {'follow' if follow else 'fixed'} pan shifts real pixels by 20px",
                  ImageChops.difference(left, right).getbbox() is None and
                  ImageChops.difference(frozen_before, shifted).getbbox() is not None,
                  f"rect={h.windows(p.pid, 'MagOverlayWindow')[0][2]}, diff={ImageChops.difference(left, right).getbbox()}")
            check("frozen pan does not persist selection", h.read_cfg()["selection_bounds_px"] == saved_source)
            h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=.5)
            image().save(out / f"pan-{follow}-restored.png")
            check("unfreeze clears transient pan and restores live view",
                  ImageChops.difference(live_before, image()).getbbox() is None)
        click(p, h.ID_FOLLOW_CURSOR)
        middle_origin = h.read_cfg()["selection_bounds_px"]
        drag_pan(True)
        check("unbound middle button pans source", h.read_cfg()["selection_bounds_px"][0] == middle_origin[0]-5)
        u.ShowWindow(cw, 4)
        h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=1)
        def frames():
            m = re.search(r"frames=(\d+)", h.status_line(p.pid))
            return int(m.group(1)) if m else -1
        a = frames()
        time.sleep(1.2)
        b = frames()
        check("unchanged frozen frame is not repeatedly presented", a >= 0 and b == a, f"{a}->{b}")
        h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=.3)
        # Inspect the real native menu, then exercise its command dispatch.
        pump = h.windows(p.pid, "MagHostPumpWindow")[0][0]
        u.SendMessageW.restype = c.c_ssize_t
        u.GetSubMenu.argtypes = [w.HMENU, c.c_int]
        u.GetSubMenu.restype = w.HMENU
        u.GetMenuItemCount.argtypes = [w.HMENU]
        u.GetMenuItemID.argtypes = [w.HMENU, c.c_int]
        u.GetMenuStringW.argtypes = [w.HMENU, w.UINT, w.LPWSTR, c.c_int, w.UINT]
        u.PostMessageW(overlay, 0x205, 0, (150 << 16) | 200)
        time.sleep(.3)
        menus = h.windows(p.pid, "#32768")
        check("right-click opens native context menu", bool(menus))
        if menus:
            menu = u.SendMessageW(menus[0][0], 0x01E1, 0, 0)
            count = u.GetMenuItemCount(menu)
            ids = [u.GetMenuItemID(menu, i) for i in range(count)]
            check("menu exposes picker and floating lens", 1002 in ids and 1011 in ids)
            subs = [u.GetSubMenu(menu, i) for i in range(count)]
            subs = [m for m in subs if m]
            check("menu has preset and colour submenus", len(subs) == 2)
            if len(subs) == 2:
                labels = []
                for i in range(u.GetMenuItemCount(subs[0])):
                    text = c.create_unicode_buffer(80)
                    u.GetMenuStringW(subs[0], i, text, 80, 0x400)
                    labels.append(text.value)
                check("native submenu displays current four presets", labels == ["2×", "4×", "8×", "10×"], str(labels))
        u.PostMessageW(pump, 0x1F, 0, 0)  # cancel TrackPopupMenu on its owner thread
        time.sleep(.2)
        def command(ident):
            u.SendMessageW(pump, h.WM_COMMAND, ident, 0)
            time.sleep(.25)
        command(1014)
        check("preset submenu command changes factor", h.read_cfg()["factor_q16"] == 8*65536)
        command(1017)
        check("colour submenu command changes filter", h.read_cfg()["color_filter"] == "Invert")
        command(1016)
        command(1011)
        check("floating menu enables follow and floating", h.read_cfg()["follow_cursor"] and h.read_cfg()["follow_cursor_floating"])
        click(p, h.ID_FOLLOW_CURSOR)
        command(1011)
        check("floating menu re-enables a remembered floating preference", h.read_cfg()["follow_cursor"] and h.read_cfg()["follow_cursor_floating"])
        if h.read_cfg()["follow_cursor_floating"]:
            click(p, h.ID_FLOATING_LENS)
        if h.read_cfg()["follow_cursor"]:
            click(p, h.ID_FOLLOW_CURSOR)
        # A bound middle button belongs to the global hotkey, not source pan.
        field = h.find_child(p.pid, 1122)
        u.SendMessageW(field, h.WM_LBUTTONDOWN, 1, 0)
        u.SendMessageW(field, 0x207, 0x10, 0)
        time.sleep(.3)
        bound_origin = h.read_cfg()["selection_bounds_px"]
        drag_pan(True)
        check("bound middle button does not pan", h.read_cfg()["selection_bounds_px"] == bound_origin)
        u.SendMessageW(field, h.WM_LBUTTONDOWN, 1, 0)
        u.SendMessageW(field, h.WM_KEYDOWN, 8, 0)
        time.sleep(.2)
        # In pass-through, real OS wheel input reaches a test window underneath.
        command(1013)
        resize(p, 400, 300)
        r = h.windows(p.pid, "MagOverlayWindow")[0][2]
        swatch.geometry(f"{r[2]-r[0]}x{r[3]-r[1]}+{r[0]}+{r[1]}")
        wheel_events = []
        native_clicks = []
        canvas.bind("<MouseWheel>", lambda event: wheel_events.append(event.delta))
        canvas.bind("<Button-1>", lambda event: native_clicks.append((event.x, event.y)))
        swatch.update()
        u.SetWindowPos(w.HWND(overlay), w.HWND(-1), 0, 0, 0, 0, 0x13)
        h.press(p.pid, h.ACT_TOGGLE_PASSTHROUGH, settle=.3)
        old_factor = h.read_cfg()["factor_q16"]
        u.SetCursorPos((r[0]+r[2])//2, (r[1]+r[3])//2)
        u.mouse_event(0x2, 0, 0, 0, 0)
        u.mouse_event(0x4, 0, 0, 0, 0)
        time.sleep(.2)
        swatch.update()
        check("pass-through forwards physical click to underlying app", bool(native_clicks), str(native_clicks))
        u.mouse_event(0x0800, 0, 0, 120, 0)
        time.sleep(.2)
        swatch.update()
        check("pass-through forwards physical wheel to underlying app", bool(wheel_events), str(wheel_events))
        check("pass-through wheel does not change magnification", h.read_cfg()["factor_q16"] == old_factor)
        h.press(p.pid, h.ACT_TOGGLE_PASSTHROUGH, settle=.3)
        swatch.geometry("500x500+20+20")
        swatch.update()
        # Independent scalar 4x4 Catmull-Rom oracle, compared to real pixels.
        from PIL import Image, ImageTk, ImageDraw, ImageFont
        import math
        pattern = Image.new("RGB", (500, 500))
        pattern.putdata([((x*37+y*11)%192+32, (x*13+y*31)%192+32, (x*7+y*23)%192+32)
                         for y in range(500) for x in range(500)])
        draw = ImageDraw.Draw(pattern)
        font = ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf", 15)
        bounds = h.read_cfg()["selection_bounds_px"]
        cx, cy = (bounds[0]+bounds[2])//2-20, (bounds[1]+bounds[3])//2-20
        text_box = draw.textbbox((0, 0), "Aa", font=font)
        draw.rectangle((cx-18, cy-12, cx+18, cy+12), fill="white")
        draw.text((cx-(text_box[0]+text_box[2])/2, cy-(text_box[1]+text_box[3])/2),
                  "Aa", fill="black", font=font)
        photo = ImageTk.PhotoImage(pattern, master=swatch)
        canvas.delete("all")
        canvas.create_image(0, 0, anchor="nw", image=photo)
        swatch.update()
        u.ShowWindow(cw, 0)
        def kernel(t):
            t = abs(t)
            return (1.5*t-2.5)*t*t+1 if t <= 1 else ((-.5*t+2.5)*t-4)*t+2 if t < 2 else 0
        for factor, preset in ((4, 1021), (8, 1022)):
            click(p, preset)
            resize(p, 400, 320)
            click(p, 1213)
            time.sleep(.5)
            bounds = h.read_cfg()["selection_bounds_px"]
            vw, vh = 400//factor, 320//factor
            left = bounds[0]+(bounds[2]-bounds[0]-vw)//2
            top = bounds[1]+(bounds[3]-bounds[1]-vh)//2
            screen = ImageGrab.grab(all_screens=True).convert("RGB")
            source = crop_virtual(screen, (left-2, top-2, left+vw+2, top+vh+2))
            actual = image().convert("RGB")
            actual.save(out / f"bicubic-{factor}x.png")
            errors = []
            for y in range(24, 296, 23):
                for x in range(24, 376, 7):
                    px, py = 2+(x+.5)/factor-.5, 2+(y+.5)/factor-.5
                    ix, iy = math.floor(px), math.floor(py)
                    want = [0., 0., 0.]
                    for sy in range(iy-1, iy+3):
                        for sx in range(ix-1, ix+3):
                            weight = kernel(px-sx)*kernel(py-sy)
                            colour = source.getpixel((sx, sy))
                            for channel in range(3):
                                want[channel] += colour[channel]*weight
                    got = actual.getpixel((x, y))
                    errors.extend(abs(got[i]-max(0, min(255, round(want[i])))) for i in range(3))
            mean = sum(errors)/len(errors)
            check(f"{factor}x Bicubic matches independent Catmull-Rom pixel oracle", mean < .75 and max(errors) <= 3,
                  f"mean={mean:.3f}, max={max(errors)}")
            u.ShowWindow(cw, 4)
            time.sleep(.7)
            gpu = re.search(r"gpu=([0-9.]+)ms", h.status_line(p.pid))
            check(f"{factor}x Bicubic GPU time below 8ms downgrade threshold",
                  bool(gpu and 0 < float(gpu.group(1)) < 8), gpu.group(0) if gpu else "missing measurement")
            u.ShowWindow(cw, 0)
        # Layered pass-through must not survive into hidden/composition teardown.
        for i in range(3):
            if i == 1:
                h.press(p.pid, h.ACT_TOGGLE_PASSTHROUGH, settle=.2)
            h.press(p.pid, h.ACT_TOGGLE, settle=.5)
            h.press(p.pid, h.ACT_TOGGLE, settle=.6)
            u.ShowWindow(cw, 4)
            time.sleep(.6)
            check(f"lifecycle cycle {i+1}: UI pump and renderer resume after Off",
                  h.windows(p.pid, "MagOverlayWindow")[0][1] and
                  "conState=1" in h.status_line(p.pid), h.status_line(p.pid)[-170:])
            u.ShowWindow(cw, 0)
        # Restoring defaults must update the live input policy, not only JSON.
        click(p, 1208)
        click(p, 1304)
        check("restore defaults persists direct wheel mode", h.read_cfg()["overlay_wheel_zoom"] == "direct")
        wheel(120)
        check("restore defaults immediately restores direct wheel behavior",
              h.read_cfg()["factor_q16"] == 5*65536, str(h.read_cfg()["factor_q16"]/65536))
    finally:
        for p in spawned:
            h.stop_app(p)
        u.SetCursorPos(cursor.x, cursor.y)
        if swatch is not None:
            swatch.destroy()
    print(f"v1.3.0: {checks} checks, {failures} failures, 0 skipped", flush=True)
    return int(failures != 0)


if __name__ == "__main__":
    raise SystemExit(main())
