# Screen Magnifier — working notes

A Windows screen magnifier: C++20, Win32, DXGI Desktop Duplication for capture, DirectComposition
for per-pixel-alpha presentation. Chinese by default with an in-app English switch.

## Build and test

There is **no MSVC and no Windows SDK on this machine**. The only Visual Studio is 2010, which
predates C++20 and ships no `windows.h`. Build with the clang bundled in the `ziglang` package:

```bash
./build.sh package      # dist/ScreenMagnifier.exe + the .zip  (the shippable artifacts)
./build.sh release      # build/magnifier.exe
./build.sh test         # 6178 core unit checks
./build.sh console      # same as release, keeps a console attached
```

Acceptance harnesses, each of which launches the real executable:

```bash
python tests/verify_v120.py       # v1.2.0 features (--require-live-desktop on active desktop)
python tests/verify_v130.py --require-live-desktop # 2A pixels + 2B drawers/themes/native tooltips/real typography regressions
python tests/verify_v131.py --require-live-desktop # P0-6 continuous-scroll pixels, precision wheels, hidden HWNDs
python tests/verify_v121.py --require-live-desktop # v1.2.1 border/drag/buttons/hotkeys/tray/single-instance regressions
python tests/verify_v110.py       # v1.1.0 hotkeys, follow cursor, autostart (--require-live-cursor)
python tests/verify_multimonitor.py # asymmetric multi-monitor (--require-pixels)
python tests/verify_package.py    # the shipped .zip: unpack it, run it, magnify something
python tests/verify_features.py   # shipped defaults: language, centring, 10x cap, slider, reset
python tests/verify_picker.py     # region picker: move, confirm button, double click, Enter
python tests/verify_runtime.py    # 22 black-box acceptance checks
python tests/verify_visual.py     # pixel-exact magnification, all four shapes
python tests/verify_stress.py     # show/hide races and WM_DISPLAYCHANGE
python tests/verify_resolutions.py  # real display-mode ladder + live mode changes; disrupts the desktop
python tests/verify_rotation.py     # pixel-exact under the live orientation; --sweep rotates the display
python tests/measure_perf.py      # the resource budgets
python tests/profile_cpu.py       # attributes CPU to window / capture / renderer
python tools/check_resources.py   # what the shell sees in a built executable
```

## Two traps that produce convincing false failures

1. **`SendInput`/`keybd_event` do not trigger `RegisterHotKey` here.** A Python self-test that
   registers its own hotkey and injects the matching chord receives nothing, so injecting keystrokes
   tests the harness rather than the product. The harnesses verify OS registration separately by
   requiring `ERROR_HOTKEY_ALREADY_REGISTERED`, then drive everything downstream by posting
   `WM_HOTKEY` to the app's input thread.
   `RegisterHotKey` is the *only* thing injected keys miss: they reach a `WH_KEYBOARD_LL` hook
   normally, which is why `verify_runtime.py` can test the hotkey fallback end to end — it takes
   `Ctrl+Alt+M` for itself before launching the app, then types it.
2. **A Python harness must call `SetProcessDpiAwarenessContext(PER_MONITOR_AWARE_V2)`**
   (`ctypes.c_void_p(-4)`). Otherwise Windows silently virtualises `GetWindowRect` and `ImageGrab`
   by the display scale factor, and every measurement comes back wrong by that factor — which looks
   exactly like an application bug and is not one.

## Before changing anything

- `README.md` explains the design and the reasoning behind it.
- `docs/STATUS.md` is the current state: what was fixed and why, and the list of known gaps.
- **Honour `GpuFrame::rotation`, and re-measure the display before trusting a green pixel test.**
  Desktop Duplication returns frames in the monitor's *native* orientation, so on a pivoted display
  every pixel comes from the wrong place unless the compensation runs — invisible on a landscape
  screen, total on a pivoted one. The machine has two states (external `2560x1440` @ 180 Hz,
  orientation 0, 125 % scaling; internal `1600x2560` @ 165 Hz, orientation 270), and which one is
  active decides what a run covers, so re-measure first. Coverage as of 2026-10-25: rotation 0 by
  every pixel harness, **90 and 270 pixel-exact via `python tests/verify_rotation.py`** (add
  `--sweep` to rotate the live display through the other orientations and restore afterwards);
  **180 is refused by this panel's driver** (`DISP_CHANGE_FAILED`) and stays unverified. Do not
  read any automated result as covering a pivoted display unless that is how it actually ran.
- The settings window paints through GDI+ (`src/app/ui_draw.*`). Do not put `WS_EX_COMPOSITED` back:
  it recomposites the whole window and every child on any invalidation, and cost ~8 % of a core on
  its own. `WS_CLIPCHILDREN` plus a diff-based `sync()` are what actually prevent flicker.
- A change counts as verified only when a test that *runs the app* exercises it. Prefer extending
  `tests/verify_features.py` or `tests/verify_visual.py` over asserting from the source.

## Stage 2A test discipline (2026-12-04)

Every standalone acceptance/performance script imports `tests/_test_profile.py` before resolving config paths; never remove this isolation. The current local package is `1.3.1`; the published release remains `1.3.0`. Stage 2B adds two default-collapsed drawers (1250 advanced / 1251 hotkeys), preserving all child handles, control IDs and 0..23 hotkey indices. Tests that operate advanced/hotkey controls must reveal the drawer via `tests/_settings_ui.py` first. Do not remove hidden-control command guards to make an old harness pass. `0 fps` can be valid demand rendering: assert presented content/stage/heartbeat or animate a controlled source, not a minimum rate on a static desktop. `python tests/verify_multimonitor.py --require-pixels --bicubic` additionally covers the cubic path. Do not assume HTTRANSPARENT alone routes input across processes, or that a new DXGI token always contains changed source pixels.

Stage 2A local acceptance is complete: 6144 core checks, 56 stage 2A checks, 22 runtime checks and all 14 acceptance gates passed for the same final binary. Keep gate hashes with the evidence. Performance sampling must align fresh diagnostic snapshots with their observation times; a cached initial status counter gives a false frame rate. Preserve the historical 11.72% dynamic CPU outlier. The historical 2A English label ellipses motivated 2B; current typography tests measure GDI+ button text and native EDIT/STATIC fonts, separately from scroll-canvas reachability.

## Stage 2B / local v1.3.0 discipline (2026-12-04)

- Baseline is the clean local checkpoint `0700c35`. P1-1/P1-2 only; no Backlog, commit, push or release publishing is authorised in this task.
- Reuse the native BUTTON/EDIT/TOOLTIPS_CLASSW and existing GDI+ drawing layer. All themes share the D-4 token table in `ui_draw.cpp`; `UiTheme::System` reads `AppsUseLightTheme` and maps light to Swiss / dark to FluentDark. Never change the OS theme for tests.
- Collapse uses ShowWindow(SW_HIDE), not DestroyWindow; batch layout with WM_SETREDRAW and preserve a previously hidden settings window. Retain horizontal/vertical scrolling and clamp automatic frame height to current-monitor work height minus 40 physical pixels.
- EDIT class names are case-insensitive. Read-only chord fields send WM_CTLCOLORSTATIC; both it and WM_CTLCOLOREDIT must use the field brush and text palette. Brushes are owned and rebuilt on theme changes; DWM titlebar follows the effective dark setting.
- Status is multiline: read control 1400 rather than taking child_texts().split("\n")[0] or treating drawer summary FPS as status. MAG_DIAG exposes full diagnostic text to the harness; screenshots intended for the README run without it.
- `build/v130-final-validation/` holds current logs, same-binary gate hashes and ZH/EN × 4 themes × collapsed/expanded screenshots. Pixel sampling must raise the isolated test settings window to avoid capturing an unrelated foreground browser.
- Final local acceptance after visual-review fixes: 6178 core checks, v130 261/261, runtime 22/22 and all 14 same-binary gates passed. EXE/ZIP sizes are 1,463,296/599,649 bytes; hashes and unchanged real-config hash are in `artifact-integrity.json`. Performance finally passed 7/7: dynamic 4.30% / 56.2fps, visible idle 1.55%, static 0.00%; hidden tray idle 0.00%. Preserve the first static 7.01% failure, transient GPU timing failures and historical dynamic 11.72% outlier. No commit/push/tag/publication was made.
- Owner-draw buffers must use explicit destination width/height in DrawImage for 1:1 physical pixels across mixed DPI. Button roles stored via SetProp must be nonzero; reserve the Header's last pixel below the opaque title STATIC. The 83-check paint regression must fail against the saved pre-fix EXE. Desktop pixel captures flush pending paint/DWM; chord tests wait for the actual recorded config; GPU tests require fresh changing-source frames and preserve all samples. See `ui-paint-fix/` and `review-capture-manifest.json` for red/green and 26 normal screenshots.
