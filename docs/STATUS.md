# Status

_Last updated: 2026-12-04 (v1.3.1 P0-6 scroll-corruption hotfix verified, packaged, tagged `v1.3.1`, and published to GitHub Releases; v1.4.0 P2-1/P2-2 remain pending.)_

## v1.3.1 — released (2026-12-04)

Only P0-6 is implemented. The settings layout collects the existing child HWND positions and commits them with native DeferWindowPos using NOCOPYBITS/NOREDRAW; a failed batch replays every pending position through SetWindowPos without ending an invalid HDWP. Once the layout and scrollbar geometry are stable, one RedrawWindow invalidates the parent and all children, updating immediately only while visible. Vertical scroll targets clamp before the no-op check; both wheel messages reuse the existing step accumulator with reversal, axis and boundary resets. No WS_EX_COMPOSITED, new dependency, changed hotkey index, destroyed child HWND or v1.4.0 feature was introduced.

The new isolated `tests/verify_v131.py` exposes **142 native children** and tests SwissLight/FluentDark on the real **125% and 150% monitors**. It covers wheel bursts in both directions, line scrolling, native thumb dragging/SB_THUMBTRACK, narrow horizontal scrolling, native/Shift horizontal wheels, sub-notch accumulation and reversal, boundary resets and hidden-window/handle preservation. Actual frames are captured without repairing pending product paint, then compared to a complete clean repaint at the same offset. Test windows alone use rectangular DWM corners to exclude transparent desktop blending; the product's corners are unchanged. Thresholds remain **mean=0.00, max=0, changed pixels=0** for the full opaque client.

TDD evidence is retained: before changing production code, **28/56 pixel cases failed** (52/123 then-current assertions) with no occlusion or changing offsets. The final regression against the saved v1.3.0 EXE fails **64/147**, including **32/56 pixel cases**, worst mean **13.48882943**. The final v1.3.1 EXE passes **147/147**, including all **56/56 exact pixel comparisons**, with zero skips. Early harness mistakes and corner-blending failures remain in `build/v131-validation/`; none is counted as a product pass.

**Final acceptance:** `build.sh test/release/package` and the independent resource check exit 0; **6178 core checks, all 14 same-binary desktop gates, v130 261/261, v131 147/147, runtime 22/22 and visual 5/5** pass. Every gate reran without cached skips between **18:57:14 and 19:08:26 +08:00**. The v130 and v131 scripts share one version-regression gate. Point secondary/seam errors are all 0.00; Bicubic secondary/seam left/right/full are **0.73/0.63/0.68/1.06**. Stress passes 15 cycles and the topology broadcast (1311 frames). Current 0-degree rotation is exact; the real secondary remains at 270 degrees.

The seven performance budgets pass: visible idle/static/frozen/dynamic/off CPU is **1.56/1.17/0.78/3.91/0.39%** of one core; working sets **45.1/78.2/78.2/78.4/3.7MB**. Dynamic presentation is **56.2fps**; frozen frames do not repeat; hidden/tray idle is **0.00% CPU**. Static content still caused **29 conservative redraws / 7.8fps**, so zero presentation is not universal. To investigate the 45.1MB idle sample versus the historical 33.9MB, one matched old/new performance run was added separately: both pass 7/7, idle working sets **33.68/33.73MB**, CPU **2.73/0.77%**; dynamic **9.37/6.25%**, **56.2/55.8fps**. This did not reproduce sustained memory growth and does not establish a general speedup. Keep the formal 45.1MB sample, historical dynamic 11.72% outlier and GPU timing limitations; renderer code and downgrade rules are unchanged.

The local package `dist/ScreenMagnifier-1.3.1.zip` is **600,094 bytes**; its portable EXE is **1,463,808 bytes** (512 bytes above v1.3.0). Build, dist and archive EXEs match byte for byte. Manifest version is **1.3.1.0**; seven icons are valid, and all 14 concrete DLL imports are Windows components (plus 11 API sets). EXE SHA-256: `fe17652891020738008ed20e5eb165a6753048caa53c3cc0a91e13aea7171d00`; ZIP SHA-256: `8b1d15ebfdd0b558b48bdfa6562808d047bcf1609d459ed56bbfab01ec03fe1a`.

Real config SHA-256 before/after is **`85cf4dd1730442f649fcbe342d5b25dead95261488de64cb70ed6712b535b8ce`**. All app tests still import `_test_profile.py`; the earlier lost configuration is not claimed recovered. No OS theme/DPI/resolution/orientation was changed, and no new 90/180-degree, physical multi-GPU or real system light-to-dark broadcast coverage is claimed. P2-1/P2-2 remain pending. This hotfix is released on `main`, tag `v1.3.1`, and GitHub Releases (`ScreenMagnifier-1.3.1.zip`).

Evidence: `build/v131-validation/gates.json`, `artifact-integrity.json`, `final-integrity-check.log`, `scroll-capture-manifest.json`, `scroll-final/scroll-pixels.json`, `red-final-rectangular/scroll-pixels.json`, the corresponding actual/clean/diff PNGs and all gate/build/failure logs. The red and green sets each contain 56 actual/reference pairs; the manifest records each image and EXE hash. The existing v130/performance scripts accept `MAG_VALIDATION_DIR` only to keep this evidence separate from v1.3.0 history. Full commands, reuse decisions and measurements are in [IMPROVEMENT_PLAN.md](IMPROVEMENT_PLAN.md).


## v1.3.0 — released (2026-12-04)

Implemented P1-1/P1-2 from clean checkpoint `0700c35`, retaining all 2A behaviour and the 0..23 hotkey indices. Backlog was untouched; final verified build is released on `main`, tag `v1.3.0`, and GitHub Releases (`ScreenMagnifier-1.3.0.zip`).

The visual-review follow-up changes exactly three production lines in `control_window.cpp`: explicit destination width/height avoids GDI+ DPI scaling of owner-drawn buttons; `Primary = 1` prevents a NULL Win32 property from falling back to Secondary; title height `header_h - 1` exposes the full Header separator. The new real-desktop regression covers 32 language/theme/layout/DPI combinations: **80 pixel assertions + 3 monitor/DPI prerequisites**. It failed **80/83** against the saved pre-fix EXE, then passed **83/83** after the fix. Both red/green logs and pixel JSON are retained in `build/v130-final-validation/ui-paint-fix/`.

- The settings window opens at **920×789 at 125% DPI**, with the common settings in two columns. Advanced (1250) and hotkeys (1251) are collapsed by default; their native child HWNDs survive every collapse. Batched redraw, current-monitor height clamping and both scrollbars keep expanded content reachable (full expansion 1340px on a 1380px work area).
- One drawing skeleton uses the three D-4 palettes for four saved choices: SwissLight (default), FluentLight, FluentDark and System. Borderless native EDITs retain input semantics inside rounded containers; read-only chord fields receive the same dark fill/text treatment. Themes, cold-start persistence and DWM dark titlebar were measured. System reads AppsUseLightTheme and responds to ImmersiveColorSet; only the current OS light setting was exercised, without changing the OS preference.
- A single native Tooltip serves 15 controls. Hover, current-language text, preset shortcut details and saved-slot coordinates/size/shape updates were exercised. Contextual status uses the actual recovery shortcut (tested with Ctrl+J), edge recovery and frozen Shift+drag hints. Ten normal ZH/EN state combinations need 40–60px inside the available 75px status area.
- Real GDI/GDI+ text-width checks now accompany canvas reachability checks; ZH/EN × all four themes × collapsed/expanded plus the real 150% secondary DPI passed. `docs/settings.png` is the current default normal UI; the 24 normal review images and secondary captures are in `build/v130-final-validation/`.

**Final evidence:** 6178 core checks; all 14 acceptance gates reran against the fixed EXE and exit 0, with per-gate timestamps and matching hashes; v130 261/261 with zero skips (original 175 + 83 paint/DPI checks + 3 test prerequisites); runtime 22/22; visual 5/5; Point secondary/seam differences 0.00; Bicubic secondary 0.48 and seam left/right/full 0.46/0.75/0.86. The independent cubic reference has 4x/8x means 0.047/0.016, max error 1; final GPU samples 0.040/3.431ms. A 4x intermediate sample of 26.069ms remains recorded, so these are not universal GPU timing guarantees. Stress survived 15 show/hide cycles (1373 frames) and topology broadcast; current 0-degree rotation was pixel-exact. No mode or orientation was changed; no new 90/180 coverage is claimed.

`measure_perf.py --label v130-release` finally passed all seven checks: idle/static/frozen/dynamic/off CPU **1.55/0.00/0.78/4.30/0.78%** of one core; working sets **33.9/65.3/65.5/66.4/2.3MB**; dynamic **56.2fps**, static **0fps**, frozen **0 repeated frames**. Separate hidden/tray idle measurement was **0.00%**. The first fixed-binary performance run failed at static **7.01% / 15.9fps**; its log and raw JSON are retained. The historical 2A dynamic 11.72% outlier and conservative static damage remain limitations; this run does not establish a universal 0% visible-window CPU or zero presentation in every static scene.

The formal package is `dist/ScreenMagnifier-1.3.0.zip` (**599,649 bytes**), with a single portable EXE (**1,463,296 bytes**) and UTF-8 BOM README. Seven icons and the manifest are valid. All 14 concrete imported DLLs are Windows components (plus 11 API-set contracts). Build, dist and archived executables match byte for byte. EXE SHA-256: `787f06bb2afd06eb00fe075d1ee389fd190794d0e419292b373f911bace55531`; ZIP SHA-256: `43ed1bafc61e04830b81c6d3e7908df28ce7ac0124666b5cf17b162fc49595c3`.

Real config SHA-256 before/after is `0c752282f51ef52c7c11095965ab03a8818bbc4c0f9684b02ae396d5b1952d8a`. Every app test still uses `_test_profile.py`; the historical v1.2.1 configuration loss below is not claimed to be recovered. The optional off-source cursor-dirty optimisation was not implemented.

Retained red/diagnostic logs include initial text-fit failures, a browser obscuring two palette samples, a missing drawer reveal, stale native scrollbar metadata in the helper, and the runtime harness discarding all but the first status line (initially 19/22). These were investigated and the complete final gates rerun after the relevant repair. Read status control 1400 in full; do not identify drawer summaries as status or treat removed scrollbars' cached SCROLLINFO as an active range.

Full command/results and all limitations are in [IMPROVEMENT_PLAN.md](IMPROVEMENT_PLAN.md). Current machine-readable evidence: `build/v130-final-validation/gates.json`, `artifact-integrity.json`, `perf-v130-release.json`, `normal-status-layout.json` and the per-gate logs. The earlier preview section below is historical.

All 24 normal ZH/EN × theme × compact/expanded/bottom review images and both 150% secondary captures were refreshed with MAG_DIAG unset. `docs/settings.png` shows the black solid primary action and continuous Header rule. `review-capture-manifest.json` records all 26 image hashes, DPI and final EXE hash. The ordinary status text still fits in ten ZH/EN cases (40–60px required, 75px available).

Follow-up failures are retained, not counted as passes: `features` initially sampled before deferred scroll painting/composition completed (72.72/channel; a 3-run diagnostic reproduced it twice), and now flushes pending paint/DWM without invalidating the language rows; the final difference is 0.00. The v130 recorder now injects the chord through one native input queue and waits for the actual saved binding. Its Bicubic timing uses a fixed changing-source interval and requires fresh frames/ticks while retaining every sample and the original 8ms/pixel limits. Earlier GPU samples reached 36.906–51.497ms; the saved pre-fix EXE also reproduced 52.006/74.331ms and automatic filter degradation. Background GPU activity was observed even without the magnifier, but causality is not established. Renderer source and downgrade rules were not changed, and none of these timing failures is claimed to be fixed by the three UI lines.

## v1.3.0-2A preview — local acceptance complete (2026-12-04)

Stage 2A implements P1-0 / P1-3 / P1-4 / P1-5 in the living [improvement plan](IMPROVEMENT_PLAN.md). At that checkpoint, stage 2B had not started; it is now implemented and verified in the final section above. No commit, push or online release was performed in this task.

- Floating zoom scales from the last manual size/factor, caps proportionally at 70% of the cursor monitor work area, and retains the fixed position and uncapped reference.
- Direct/Ctrl/off wheel policy persists; high-resolution wheel deltas accumulate. Shift-drag and an unbound middle button pan the source; frozen navigation is transient. Native context menus expose picking, floating mode, presets and filters.
- Real cross-process click/wheel tests exposed the old HTTRANSPARENT-only limitation. Temporary layered+transparent native styles preserve the DirectComposition visual while routing input to the underlying application; interactive mode removes the styles.
- On-demand presentation tracks snapshots, source damage, parameters, cursor, client size, recovery and clipboard requests. DXGI dirty/move metadata is accumulated across unconsumed frames; unknown or rotated nonempty metadata remains conservative. Static 0fps is valid; stage/heartbeat and controlled changing-scene tests detect stalls.
- Bicubic is a true separable 4×4 Catmull-Rom kernel with per-tap half-texel clamping; Auto, Point and Bilinear keep their previous paths.
- Every standalone app acceptance/performance harness now imports `_test_profile.py` before resolving configuration. Real APPDATA is not a test fixture. The historical v1.2.1 configuration-loss incident below remains unresolved; this work does not claim to recover it.

The final version uses an 8ms live wait to retain capture/composition headroom: its 60Hz dynamic rate is 55.20–55.86fps in three paired runs. CPU medians before/after demand rendering are static 5.85%/0.78%, frozen 4.29%/1.17%, dynamic 6.64%/9.76%. Static and frozen scenes presented no duplicate frames in those three runs. Dynamic CPU is variable (3.52–11.72% after; one sample failed the 10% gate), so this is a median-budget result, not a claim that every sample passed or dynamic CPU improved.

The final binary (`4704876056de9018927729912931459e94af6aa659448f9daae8a6a7ed6fc24f`) passed all 14 acceptance gates, each tied to that same hash in `build/v130-validation/gates.json`. It also passed 6144 core checks and resource validation. Coverage includes package launch, real drag/typing and preset edits, visual 5/5, multi-monitor Point/Bicubic on the 270-degree secondary and seam, v110/v120/v121, stage 2A 56/56 with no skipped checks, runtime 22/22, picker, 15 show/hide stress cycles with topology broadcast, and current landscape rotation (diff 0.00). Point seam errors remain 0.00; Bicubic secondary/seam mean errors are 0.74/1.05. The independent 4x/8x cubic reference comparison has mean channel errors 0.047/0.016 and maximum error 1, with GPU times 0.175/0.039ms.

The final single performance run passed all seven checks: static/frozen/dynamic CPU 1.56%/0.00%/5.47%, dynamic 55.5fps, idle/off working set 44.8/3.2MB. That static run still presented about 5fps; conservative damage regions can produce some redraws, so zero presentation is not promised for every static scene. The earlier 11.72% dynamic CPU sample remains part of the evidence.

An earlier real-input run failed drag/typing/cursor restoration while `SetCursorPos` returned FALSE (thread/input desktop Default; foreground Mem Reduct). Once desktop input was available again, every remaining gate passed, including physical cross-process click/wheel forwarding and cursor/clipboard restoration. The failed run is preserved as `features-input-denied-final-build.log`; it is not counted as a pass.

The local EXE is 1,447,424 bytes and ZIP is 592,269 bytes; build/dist/archive executables match byte for byte. The user's real config hash still matches the value recorded before these gates. Package naming uses `1.3.0-2A` explicitly to avoid claiming the unfinished full v1.3.0 release.

The isolated ZH/EN settings screenshots were also inspected. The new wheel controls are readable in both languages, but some existing English labels still ellipsize (Restore defaults, Rectangle, Launch at startup). Earlier layout assertions checked control bounds, not full text visibility; the planned 2B layout remains necessary.

## v1.2.1 — local verified build (2026-12-03)

All five P0 items in [IMPROVEMENT_PLAN.md](IMPROVEMENT_PLAN.md) are implemented. The local package is `dist/ScreenMagnifier.exe` + `dist/ScreenMagnifier-1.2.1.zip` (online release not yet published).

- **Visible borders:** one HLSL distance calculation now drives the antialiased aperture and DPI-scaled inner stroke for Rectangle / Circle / Ellipse / RoundedRectangle. Blue `(46,158,255)` and frozen amber `(245,158,36)` were measured on the live desktop; disabling the border restores the source pixels.
- **Anchored edge resizing:** existing drag geometry now resolves once in `core/magnification_controller.*`; the controller adopts the final rectangle without recentering it. The overlay forwards the drag and avoids repeated `SetWindowPos` for unchanged geometry. Eight handles preserve opposite edges/corners, paired bounds preserve the aspect ratio, and Ctrl temporarily reverses the ratio preference. Frozen Floating Lens resizing starts from the actual lens rectangle and retains the fixed-window position.
- **Off-state feedback:** Freeze and Copy are disabled and visibly muted while Off. Hotkeys/tray actions explain that magnification must start first. Hidden settings still defer UI updates until shown.
- **Readable shortcuts:** main-keyboard punctuation uses `= - , . / ; [ ] \ ' ` symbols; old `Oem*` aliases still parse, persisted numeric chords are unchanged, and `Num+` now round-trips separately from the main plus key. The 24 existing action indices were not changed.
- **Tray / activation:** one click opens settings, double click toggles magnification, `TaskbarCreated` restores a missing icon, and launching a second process brings the first settings window to the foreground and exits 0. `--minimized` stays silent. The recovery test removes only its own tray icon and queries the shell after the simulated broadcast; the user's Explorer process was not restarted.

### Fresh validation

| Command | Observed result |
|---|---|
| `./build.sh test` | 5965 core checks passed |
| `./build.sh release` / `./build.sh package` | Success; EXE 1,422,848 bytes, ZIP 583,382 bytes |
| `python tools/check_resources.py dist/ScreenMagnifier.exe` | 7 icon sizes and manifest valid |
| `python tests/verify_package.py` | Unpacked from Chinese/space path, rendered and exited 0; all 14 concrete DLL imports are Windows components |
| `python tests/verify_v121.py --require-live-desktop` | 59 checks passed; 0 skipped, including real shortcut recording and visible disabled labels |
| `python tests/verify_features.py` | 0 failures; language repaint diff 0.00; ZH/EN layout and scrolling passed |
| `python tests/verify_visual.py` | 5/5 passed; rectangle and viewport-factor comparison diff 0.00 |
| `python tests/verify_multimonitor.py --require-pixels` | 0 failures / 0 skipped; secondary rotation 270 and cross-monitor seam diffs 0.00 |
| `python tests/verify_v110.py --require-live-cursor` | Passed; no skipped live-cursor checks |
| `python tests/verify_v120.py --require-live-desktop` | Passed; no skipped checks; four clipboard formats restored and verified |
| `python tests/verify_stress.py` | 15 show/hide cycles plus WM_DISPLAYCHANGE passed |
| `python tests/verify_picker.py` / `python tests/verify_runtime.py` | Picker passed; runtime 22/22 passed |
| `python tests/measure_perf.py` | Fresh isolated-profile run: idle 48.2 MB / 0.00% one-core CPU; running 82.7 MB / 6.56% / 56 fps; off 3.0 MB |

The measured desktop was `Default`, with primary `2560×1440 / 125% / 0°` and secondary `1600×2560 / 150% / 270°` at `(-1600,-484)`. No display mode was changed; this run does not claim 90° or 180° coverage. Raw logs are in `build/v121-validation/`. The screenshot `docs/settings.png` shows the current friendly shortcuts and disabled footer actions.

### Failures, harness repairs and unresolved effects

The first performance sample failed the one-core CPU gate at **10.31%**; a comparison measured baseline 1.2.0 at 9.06% and 1.2.1 close to 10%, and a later fresh-profile run passed at 6.56%. These are separate observations, not a claim of a CPU optimization; the first sample and comparison remain in the logs.

The old visual harness compared source pixels with `show_border=true`. With the border finally visible, it correctly measured a 4.22 difference confined to the outline. `verify_visual.py` now disables that intentional overlay for exact source comparisons, while `verify_v121.py` explicitly checks the outline colours and transitions.

The multi-monitor harness twice crashed in Python 3.14 / Tcl while destroying a mixed-DPI `Toplevel` after all pixel assertions passed. A single-case reproduction isolated the same failure; independent Tk roots completed that same scene cleanly. The harness now uses independent roots and destroys both, and its full rerun exits 0.

**Configuration-restoration incident remains unresolved:** the early native harness crash bypassed `finally`; a later rerun overwrote the crash's recovery backup. The real `%APPDATA%\Magnifier\config.json` was replaced by test settings (including selection `[-140,590,140,790]`, factor 2× and output 560×400). The task-start configuration has not been recovered. A copy of the remaining state is saved at `build/v121-validation/config-before-isolated-runs.json`. Subsequent runs use an isolated `APPDATA` and verify the real file is unchanged; `verify_multimonitor.py` now refuses to overwrite an existing `.json.multimon_bak` and that guard was exercised with byte-for-byte checks. Successful restoration messages from later isolated runs do not prove restoration of the lost task-start configuration.

At the v1.2.1 checkpoint, D-1 / D-2 / D-3 were finalized and v1.3.0 had not started. Current stage 2A progress is recorded above; detailed changes, reuse decisions and per-item evidence are in [IMPROVEMENT_PLAN.md](IMPROVEMENT_PLAN.md).

## v1.2.0 baseline history

**v1.2.0 is built, verified on the live asymmetric dual-monitor desktop, and packaged** (`dist/ScreenMagnifier.exe` + `dist/ScreenMagnifier-1.2.0.zip`). It lands all P0/P1/P2 items from [docs/ROADMAP.md](ROADMAP.md) plus pre-release hardening while keeping the 125% DPI settings window at `1315×990` (`≤ 1035px` budget, zero clipping / zero overlap in ZH & EN):
- **P0**: Live `show_border` hot-update (`RenderService::set_show_border`); bare `Backspace`/`Delete` hotkey unbinding (`Unbound` + OS hotkey release); UI entries for `target_fps` (including **Follow screen refresh rate** `0` / `30` / `60` / `120`, reading per-monitor `DEVMODEW.dmDisplayFrequency` in `topology.cpp`), RoundedRectangle `selection_corner_radius_px` slider, and `start_in_pass_through`; refreshed `docs/settings.png`.
- **P1**: GPU deep-copy **Freeze Frame** (owned `D3D11_USAGE_DEFAULT` tile copies requiring every monitor tile intersecting the magnified source region to copy cleanly via `required_outputs_for_region()`, bounded retries + `FreezeFailed` notice, frozen cursor snapshot, amber border indicator, transient runtime state) & **Copy magnified view** (`CF_DIB` 32-bit `BI_RGB` bottom-up backbuffer readback opened with valid overlay `HWND`, checked Win32 return codes, un-premultiplied over white); live **Window Opacity** (`20%–100%`) via DirectComposition premultiplied alpha; `ToggleFreeze = 22` and `CopyMagnified = 23` appended after `ToggleFollowCursor = 21` (default `Unbound`).
- **P2 & Hardening**: **Centre crosshair** (HLSL hollow dual-tone, default off); **Floating Lens** sub-mode (`compute_floating_lens_rect` with edge-flip and multi-monitor negative-coordinate support; zoom resizes the lens around the selected source area; cursor tracking continues during `PassThrough`; dwelling on the active work-area edge docks the lens under the pointer for recovery; `EdgeArmed`/`Frozen` hold its position; fixed window position restores on exit); **Reading colour filters** (`Normal / Invert / GrayHighContrast` in HLSL); **Interactive overlay right-click menu** reusing `TrayIcon` command IDs (`1001..1010`); **narrow-screen / high-DPI horizontal scrolling** (`WM_HSCROLL` / `WM_MOUSEHWHEEL` + `min_track_w` floor); per-output **complete capture-failure diagnostics** surfaced in `AppHost::refresh_status()`; and deterministic startup ordering (`MagHostPumpWindow` + initial overlay geometry applied before `MagControlWindow`).

### Review follow-up (2026-12-02)

- Copy requests now retain every completion callback through rendering, fail pending requests when the renderer stops or cannot initialize, and reject new requests after shutdown. Frozen frames own a copied cursor handle and invalidate the cursor texture cache before releasing it.
- The settings window now verifies horizontal and vertical scrolling independently. The package verifier follows the version in `tools/make_zip.py` and uses pointer-sized Toolhelp handles.
- This follow-up passed `build.sh test` (4043 checks), `build.sh release`, `build.sh package`, `tools/check_resources.py`, `verify_package.py`, and `verify_v120.py --layout-only`. The first full live-desktop retry passed every check except Floating Lens movement because cursor injection was temporarily denied. After cursor input became available, a fresh `verify_v120.py --require-live-desktop` run passed all 37 checks, including live edge tracking/flip, pass-through pinning, edge-dwell recovery, three CF_DIB copy routes, and clipboard-busy failure handling. The harness's eight clipboard formats and contents were snapshotted and verified identical after restoration; the original cursor position was restored.

### Floating Lens follow-up (2026-12-02)

- Floating Lens now keeps tracking while click-through is enabled. Edge-dwell recovery watches the active monitor work-area edge; once armed, the lens docks under the parked pointer and retains the same dwell zone until the user clicks or leaves it. Zoom and preset changes resize the output to keep the selected source aperture visible at the chosen factor.
- Added live regressions for pass-through movement, zoom-driven resizing, and edge recovery. Fresh validation passed: all 4043 core checks, `build.sh release`, `build.sh package`, resource checks, `verify_package.py`, and `verify_v120.py --require-live-desktop` with no skipped checks.

### Follow Cursor zoom and edge-click follow-up (2026-12-02)

- Restored the v1.1 contract for fixed-window Follow Cursor: zoom and preset changes update magnification while preserving the current output size. Fixed-region mode and Floating Lens still fit the window to the selected source at the chosen factor.
- Edge-dwell recovery now centres the Floating Lens on the parked cursor and clamps it to the active work area. This keeps the cursor inside the half-open window rectangle at left/right/top/bottom edges, including negative-origin displays. Added eight pure geometry checks and live right-edge dwell/click recovery; the existing live test covers left-edge recovery.
- The generated package README now documents continued Floating Lens tracking during pass-through and the work-area-edge recovery gesture.
- Fresh validation: `build.sh test` (4051 checks), `build.sh release`, `build.sh package`, `tools/check_resources.py dist/ScreenMagnifier.exe`, `verify_v110.py --require-live-cursor` (0 skipped), `verify_v120.py --require-live-desktop` (0 skipped), `verify_package.py`, and `verify_features.py` all passed.

### Final verification and harness cleanup (2026-12-02)

- A fresh v1.1 live run confirmed the fixed-window Follow Cursor contract: zoom changed from `4×` to `5×` while the output stayed `2048×1104`; cursor sampling also passed on a negative-coordinate monitor.
- The v1.2 live zoom check now derives expected lens dimensions from the selected source bounds and Q16 factor. On the current live desktop it verified `4× → 5× → 4×`, with the lens changing from the test's `400×300` viewport to `1600×1200`, then returning to the factor-based `1280×960`. This avoids comparing against the unrelated fixed-window size captured before entering Follow Cursor.
- The fresh `verify_v120.py --require-live-desktop` run passed with **0 skipped**, including live pass-through tracking, left- and right-edge dwell/click recovery, clipboard copy routes, freeze pixels, and lossless fixed-position restoration. Its exit checks confirmed that the original configuration, cursor position, and clipboard formats/data were restored and no magnifier process remained.
- `verify_features.py` now snapshots and verifies the original configuration and cursor position, refuses to start over an existing magnifier, and checks that its test processes are gone. Its fresh run passed with **0 assertion failures** and confirmed both restorations.
- Final run results: `./build.sh test` **4051 checks passed**; `./build.sh release` succeeded; `./build.sh package` succeeded and produced the `0.56 MB` v1.2.0 archive; standalone resource validation, `verify_package.py`, `verify_v110.py --require-live-cursor`, `verify_v120.py --require-live-desktop`, and `verify_features.py` all passed.

```
package:    ./build.sh package      -> dist/ScreenMagnifier.exe + .zip
build:      ./build.sh release
tests:      ./build.sh test
            python tests/verify_v120.py --require-live-desktop
            python tests/verify_v110.py --require-live-cursor
            python tests/verify_multimonitor.py --require-pixels
            python tests/verify_package.py
            python tests/verify_features.py
            python tests/verify_picker.py
            python tests/verify_runtime.py
            python tests/verify_resolutions.py
            python tests/verify_visual.py
            python tests/measure_perf.py
            python tests/verify_stress.py
            python tests/profile_cpu.py
```

### Recorded validation

| Suite | Result |
|---|---|
| `build.sh test` | **4051 / 4051** core checks pass (+94 checks over v1.1.0: 24-action indices `0..23`, default Unbound `22..23`, `target_fps=0`/opacity/color_filter/crosshair/floating-lens validation & round-trip, `compute_floating_lens_rect` edge-flip & negative-coord multi-monitor geometry, four-edge docked-lens cursor containment, `PassThrough → EdgeArmed → Interactive` dwell recovery, `required_outputs_for_region` cross-monitor freeze tile coverage & `FreezeFailed` strings) |
| `verify_v120.py --require-live-desktop` | **PASS (0 skipped)** on the live asymmetric dual-monitor desktop. Includes ZH/EN layout, both scrollbar axes, hotkey unbind, FPS/corner controls, live freeze pixels, CF_DIB copy via hotkey/settings/tray, clipboard-busy failure, opacity/color/crosshair, Floating Lens tracking/zoom sizing/edge flip/pass-through tracking/left- and right-work-area edge recovery with click restoration/lossless position restoration, and pass-through cold start. |
| `verify_v110.py --require-live-cursor` | **PASS (0 skipped)** on live asymmetric dual monitors; fixed-window Follow Cursor zoom kept the output at `2048×1104` while factor changed from `4×` to `5×`. |
| `verify_multimonitor.py --require-pixels` | **PASS (4/4, 0 skipped)** on live asymmetric dual monitors (`DXGI Desktop Duplication x2`) |
| `verify_picker.py` | **PASS (3/3)** on live asymmetric dual monitors (v1.2.0 pre-hardening run; picker code unchanged since) |
| `verify_resolutions.py` | **39 / 39** (v1.0.4 baseline; not re-run in v1.2.0) |
| `verify_rotation.py` | **PASS at orientations 90 and 270**, pixel-exact at 2× (mean abs diff 0.00); 180 refused by driver (v1.0.4 baseline; not re-run in v1.2.0) |
| `verify_features.py` | **PASS (16/16)** on live asymmetric dual monitors (`1315×990` landscape settings window, `0.00/ch` ZH→EN fresh-paint match, vertical scrollbar reachability) |
| `verify_runtime.py` | **PASS (22/22)** acceptance checks on live desktop |
| `verify_visual.py` | **PASS (5/5)** on live asymmetric dual monitors (`DXGI Desktop Duplication x2`) |
| `measure_perf.py` | idle 43.9 MB / 0.00 % CPU; running **4.69 %** CPU (gate < 10 %); released to 3.1 MB when switched off (v1.0.4 baseline; not re-run in v1.2.0) |
| `verify_stress.py` | **PASS** — 15 show/hide cycles, frames climbing; `WM_DISPLAYCHANGE` acknowledged (v1.2.0 pre-hardening run) |
| `verify_package.py` | **PASS** on live desktop (`dist/ScreenMagnifier-1.2.0.zip` 0.56 MB: unpacked launch, live magnification, UTF-8 BOM `README.txt`, Windows system DLL imports only) |
| `tools/check_resources.py` | **PASS** on freshly packaged `dist/ScreenMagnifier.exe`: 7 icons, group icon 1, manifest 1 (version `1.2.0.0`); shell reports the icon |

### Known verification boundaries (not live-hardware tested)

- **Physical heterogeneous dual-GPU hardware**: both attached displays on the test machine connect to `Adapter[0]` (RTX 4060), so the cross-adapter DXGI staging bridge in `dxgi_capture.cpp` is verified by code inspection rather than physical dual-GPU capture.
- **Live Windows system-wide 100% / 150% / 200% DPI switching**: live desktop tests ran at native `125%` primary (`2560×1440`) + `150%` secondary (`1600×2560` rot=270); narrow-viewport horizontal scroll reachability was verified by shrinking `MagControlWindow` to its `min_track_w` floor (`543px`) in `verify_v120.py`, rather than toggling Windows global DPI across all four scale factors.
- **Display mode ladder & CPU benchmark (`verify_resolutions.py`, `verify_rotation.py --sweep`, `measure_perf.py`)**: retained from the v1.0.4 baseline and not re-executed in this v1.2.0 pass (180° orientation remains refused by the display driver).
## The v1.1.0 Tier-1 revision (Scheme B, 2026-12-01)

* **B1 — High-frequency global hotkeys (`events.h`, `event_bus.cpp`, `config.*`, `i18n.*`, `app_host.cpp`, `control_window.cpp`)**:
  * Appended six `HotkeyAction` entries strictly after `Quit = 15` (`PickRegion = 16`, `RecallSlot1..4 = 17..20`, `ToggleFollowCursor = 21`, `Count = 22`), preserving `0..15` indices for all existing harnesses and `WM_HOTKEY` ids.
  * Shipped non-conflicting defaults (`Ctrl+Alt+G`, `Ctrl+Alt+F`, `Ctrl+Alt+Shift+1..4`; `Ctrl+Alt+Z`/`N` untouched); legacy `config.json` files inherit defaults cleanly.
  * Decoupled settings-window display order (`kHk1Order` / `kHk2Order`, 11 + 11 rows) from enum values and added full ZH/EN labels.
* **B2 — Follow Cursor / Lens mode (`types.h`, `input.*`, `tray.*`, `app_host.*`, `control_window.*`)**:
  * Pure `center_rect_on()` / `follow_cursor_selection()` derive transient cursor-centred sampling rects in `AppHost::publish_snapshot()` without mutating `SelectionController` or saved slots `1~4`, reusing `RenderService`'s multi-monitor & `GpuFrame::rotation` pipeline untouched.
  * `InputThread::set_cursor_tracking()` uses `GetCursorPos` (never `WH_MOUSE_LL`), switches poll interval dynamically (`0 ms` idle / `50 ms` edge-dwell / `16 ms` active follow), suppresses stationary publishes, and tags follow-only ticks (`has_dwell = false`) so `EdgeArmed` is never disturbed.
  * Accessible via global hotkey, settings checkbox (Interaction card), and checked tray menu item (`CmdToggleFollowCursor`); zooming in follow mode preserves the lens window size, and picking/recalling/resetting a fixed selection exits follow mode automatically.
  * Added GPU real-cursor overlay (`show_cursor` default `true`, `scale_cursor` default `true`) in `RenderService`: dual-backdrop `DrawIconEx` rasterisation cached by `HCURSOR` (handles both colour alpha cursors and monochrome XOR I-beam cursors with dark-theme halo), masked by `ShapeCoverage()` across DXGI/GDI and `rot=0/90/270`, with live Rendering-card checkboxes (`Show cursor` + `Scale cursor`).
* **B3 — Launch at startup + start minimized to tray (`platform/autostart.*`, `main.cpp`, `app_host.*`, `control_window.*`)**:
  * Added per-user `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\ScreenMagnifier` helper (quoted executable path, no UAC required) with immediate read-back verification so silent blocks by security software revert the checkbox and surface a status notice instead of false-succeeding.
  * Added `start_minimized_to_tray` config flag and `--minimized` CLI argument (`CommandLineToArgvW`); silent launch keeps `MagControlWindow` hidden at **0.00 %** idle CPU while tray commands (`CmdSettings`, `CmdToggleFollowCursor`, etc.) and global hotkeys remain active.
  * Added an 8th balanced **Startup / 启动** card to the bottom of column 0 in `ControlWindow` (verified zero clipping and zero overlap in both Chinese and English).

## The multi-monitor P0 revision (2026-12-01)

Exercised against a live asymmetric dual-monitor setup (`DISPLAY1` 2560×1440 @ 180 Hz, rot=0, 125 % DPI at `(0,0)`; `DISPLAY2` 1600×2560 @ 165 Hz, rot=270, 150 % DPI at `(-1600,-484)`; virtual desktop `4160×2560` with dead zones above and below the primary monitor).

* **P0-1 (`SelectionOverlay`)**:
  * `set_topology()` passes the full monitor list so `draw_hint_bar()` centres on the active pointer monitor's `work_rect_px` at that monitor's DPI rather than the bottom of `virtual_desktop_px` (which landed in the dead zone at `y≈1992`).
  * `draw_readout()` and `update_loupe()` clamp inside the selection/cursor monitor rect instead of `virtual_desktop_px`.
  * Fixed a negative-origin hit-test defect in `WM_LBUTTONDOWN`: it had been passing virtual-desktop coordinates (offset by `-1600, -484`) to `over_hint_button()`, which expects client coordinates — breaking mouse Confirm/Cancel whenever any monitor sits left of or above primary.
* **P0-2 (`AppHost` & `core/types.h`)**:
  * `first_run_output_size()` now scales against the primary monitor's `monitor_rect_px` rather than the multi-monitor bounding box.
  * `reset_selection()` now centres a 1/5 region on the primary monitor's `work_rect_px`.
  * Added pure core helper `ensure_rect_on_monitors()` (19 new unit checks in `tests/test_core.cpp`) that preserves legitimate cross-monitor selections/windows while sliding dead-zone-stranded rectangles onto the nearest physical monitor on config load, selection commit, window drag end, and topology changes.
* **P0-3 (`capture_factory.cpp`, `dxgi_capture.cpp`, `render_service.cpp`, `app_host.cpp`)**:
  * `probe_desktop_duplication()` now creates a probe `ID3D11Device` per adapter that owns outputs instead of probing all adapters with Adapter 0's device.
  * `RenderService::create_device()` prefers the hardware adapter owning the primary (or first attached) output so capture and DirectComposition share the same GPU on hybrid-graphics laptops.
  * `DxgiCaptureBackend` now tracks the capture adapter LUID, fixes `Resources::adopt()` to copy `rotation`, keeps the zero-copy `OpenSharedResource1` path on same-adapter setups, and transparently enables a capture-thread staging-readback → render-device upload bridge when capture and render sit on different adapters (or when `OpenSharedResource1` is refused).
  * `CaptureGroup::build()` now probes each monitor independently so one refused output falls back to GDI without forcing every other output to GDI.
* **Hardware coverage note**:
  * All four sections of `tests/verify_multimonitor.py --require-pixels`, `tests/verify_visual.py` (5/5), `tests/verify_features.py` (16/16), and `tests/verify_picker.py` (3/3) passed on the live asymmetric dual-monitor desktop (`DXGI Desktop Duplication x2`, `0.00` mean abs diff on both secondary 270° and cross-monitor seam stitching).
  * Physical heterogeneous dual-GPU hardware was not present on this machine (both displays attach to `Adapter[0]` RTX 4060), so the cross-adapter staging bridge in `dxgi_capture.cpp` is verified by code review rather than physical dual-GPU measurement.

## The resolution-adaptation revision (2026-10-25)

Everything the harnesses had ever proven was proven on one 2560×1440 desktop. This revision adds a
harness that switches the *real* display mode (2560×1440 → 1920×1080 → 1366×768 and back), runs the
app at each rung, and — the part that paid for itself on its first run — changes the mode while the
magnifier is running, three times over.

### Two crashes on the live-change path, both fixed

`tests/verify_resolutions.py`'s very first run crashed the app with an access violation on the first
live mode change. Diagnosis — a minidump written by a new `MAG_CRASH_DUMP` hook in `main.cpp` and
walked without a debugger, plus breadcrumb prints — found two independent faults in the same chain:

1. **`on_topology_changed()` rebuilt the capture group while the render thread was still running.**
   The render service holds raw `ICaptureBackend*` and calls `acquire()` on them every frame; the
   old code destroyed and rebuilt the backends *first* and stopped the render thread *after* — its
   comment claimed the opposite order. Stop + join now happens before `captures_->rebuild()`.
2. **`~RenderService()` walked `cfg.captures` — raw pointers into a capture group a topology
   rebuild may already have replaced.** `release_all()` calls `backend->release_all_textures()`,
   which is correct on the render thread (the backends are alive there by construction) and a
   dangling virtual call from the destructor, which runs on the UI thread after the rebuild. The
   destructor now skips the backend retirement: a backend drops its own texture cache when it is
   destroyed, so nothing leaks. (Found second: the first fix merely moved the crash two switches
   later, into this destructor's heap corruption — the canary allocator in the console build is what
   separated a dangling-vtable read from everything else.)

Both were invisible before because nothing had ever changed a display mode for real —
`verify_stress.py` forges `WM_DISPLAYCHANGE` with the magnifier off.

### What the new harness checks

Per rung (full checks at 1920-width and above, recorded-only below): a cold start reports the new
desktop in its status line; the first-run region is centred on the new work area; the magnifier
renders and stays inside the desktop; the settings window and every control fit the work area; a
known pattern is magnified pixel-exactly (4× on the large rungs, 2× on 1366×768); clean exit. Then
the live section: three rounds of 2560→1920→1366→2560 with the magnifier running — the process
survives, the display-changed notice arrives, frames recover, the window stays inside the desktop,
and a rung smaller than the shipped 1280×960 window leaves the window shrunk to fit. The user's
config directory is moved aside for the run and the display mode is restored on every exit path;
the desktop is disrupted while it runs.

### The adaptations

* **`shrink_into_virtual_bounds()`** (`MagnificationController`): a desktop that shrank underneath a
  running window scales the window down to fit, both axes by the same factor so the aperture keeps
  its shape; the factor is untouched. This is the live counterpart of `validate()`'s startup clamp —
  `clamp_into()` used to pin the position and leave an oversized size.
* **First-run default size** (`first_run_output_size()`, core): the shipped 1280×960 window is
  scaled down to at most two thirds of the desktop on a first run (1280×960 on 2560×1440, 960×720 on
  1920×1080, 682×512 on 1366×768). An existing config is never touched.
* **Settings window width** (`layout_controls()`): at very high scaling the three-column natural
  width outran the screen, and `WM_GETMINMAXINFO` forbade the only size that fits. The chord field —
  the one element with room to give — now compresses before the layout overflows (the 1080p target
  never triggers it; it is insurance for 200 % scaling).
* **GDI+ button text** (`paint_button()`): the offscreen bitmap defaulted to 96 DPI, so point-sized
  label text stopped growing with the monitor while the layout rectangles around it scaled. The
  bitmap now matches the control's DPI. The picker's hint-bar and size-readout fonts are
  DPI-scaled too.
* **`WM_DPICHANGED`** now reaches the host pump: a scale-factor change without a mode change used to
  leave the cached monitor DPI stale forever. The handler is identical to the `WM_DISPLAYCHANGE`
  one. Windows refuses to let another process *synthesize* the message — verified in the harness:
  the send fails silently while a forged `WM_DISPLAYCHANGE` to the same window goes through — so
  the DPI-only branch is reasoned-verified, not harness-verified; real coverage needs a manual
  scale change.
* **GDI fallback recovery** re-derives the monitor rect from the current display enumeration instead
  of the build-time one, so a recovery after a missed mode change reads the screen as it is now.
  (The DXGI backend already self-corrected: its ordinal fallback re-queries the live
  `DesktopCoordinates`.)
* **`AppHost::start_render_thread()`** — one body for the startup path and the rebuild path, so the
  two cannot drift again. A renderer that dies on its own (`DeviceRemoved`) now republishes
  `TopologyChanged` instead of leaving a permanently blank magnifier, bounded to three restarts a
  minute. `topology_.snapshot()` calls are guarded: an exception unwinding through the wndproc
  would terminate the process on a mid-hotplug enumeration failure.

### Coverage note

The rotation path is unchanged and still unverified (see known gaps): every rung here runs at
orientation 0. The DPI-only branch (`WM_DPICHANGED` without a mode change) has no automated
coverage — see above. `dist/` holds the released 1.0.4 artifacts, repackaged and re-verified with
`verify_package.py` as part of the release.

Two measurement notes from this revision, both environment rather than product:

* Running CPU measured **7.19 %** right after the full battery (the handover session recorded
  4.7–5.9 %, earlier revisions ~1 %). Still inside the 10 % gate. The machine had just run seven
  suites back to back; attribution remains open — `tests/profile_cpu.py` exists for exactly this.
* One `verify_features.py` run failed 3 checks (screenshot-based) when executed immediately after
  `verify_resolutions.py` inside a back-to-back battery; it passed in the same sequence afterwards
  and three times standalone. Working theory: the desktop was still settling after the mode
  restore. If a pixel-checking suite fails right after a display-mode harness, rerun it on a
  settled desktop before believing it.

## The hostile-config and rotation revision (2026-10-25, evening)

Three of the six standing gaps closed in one pass, and the rotation table went from one
incidental data point to three verified entries. The external monitor was off and the laptop's
internal panel (1600×2560 @ 165 Hz, orientation 270) was the only display — exactly the
configuration the rotation path needs, so the opportunity was taken.

### The three closed gaps

1. **`validate()` sanitises rect edges before any span arithmetic.** A hand-edited config could
   name edges that each fit Px while their *span* overflowed it (INT32_MIN..INT32_MAX), making
   every `width_of()` undefined before the desktop clamps ran. Edges are now pinned into a band
   of one megapixel around the desktop (`sanitize_rect_edges()`), inside which every span is
   representable; the desktop clamps then do what they always did.
2. **`ConfigStore::last_error()` has a reader.** A config that could not be opened, read, or
   parsed silently reverted every setting, which reads as "my settings vanished". The status
   line now says why, in a slot of its own (`config_load_error_`, for the same reason
   `render_error_` has one: the hotkey-conflict notice that startup raises later would bury a
   plain notice — that exact burial was caught by verify_features [15], which drives the whole
   path: corrupt file → status names it → the first save heals the file).
3. **The JSON reader bounds the parsed graph, not just the file's bytes.** Depth was already
   capped at 32 (half the old gap text was stale); a value counter now caps the graph at 2^20
   values too, so a hostile 16 MB file of `0,` fails the parse instead of expanding in memory.
   Unit-tested in both directions — 3503 core checks, +11.

### Rotation: 0 / 90 / 270 verified; 180 refused by this hardware

`tests/verify_rotation.py` measures the live orientation and runs one pixel-exact 2× check
(verify_visual's methodology, parameterised), always naming the orientation its verdict ran
under. `--sweep` additionally rotates the live display through the other orientations and
checks each — the same class of real display change verify_resolutions.py makes — restoring
the original mode on every exit path.

On this panel: **90 PASS, driven live by the sweep** (no longer just the incidental campaign
of the earlier note), and **270 PASS in the panel's native evening state** — both pixel-exact,
mean abs diff 0.00. **180 is refused by the driver**: the panel enumerates no rotated modes at
all, and a direct `DM_DISPLAYORIENTATION` request returns DISP_CHANGE_FAILED, so 180 waits for
hardware that accepts it. Rotation 0 stays covered by every pixel harness, as always.

### And a first: verify_features ran whole on a portrait screen

All fifteen sections green at 1600×2560, orientation 270 — the settings window came up 1591
wide on a 1600 work area with every control inside the client. Two harness hardenings came out
of it: [9]'s resize check assumed room to grow that a 1600-wide desktop does not have, so it
now grows taller when width is exhausted (the same reflow is exercised), and [15] is the
corrupt-config check above.

## The short-screen usability revision (2026-10-26)

The three known-unfixed items that genuinely affected use in specific scenarios, closed in one
pass. Each is verified by a harness that runs the app.

### The settings window scrolls when the screen is short

A work area shorter than the natural layout (a short laptop panel at high scaling) used to
strand the footer's Start/Save/Quit below the fold, and `WM_GETMINMAXINFO` forbade the only
height that fit — the window was unusable, not just cramped. The window now scrolls as one
unit: header, cards and footer all shift together (the header carries the offset; every other
rectangle derives from it), so nothing scrolls under a fixed band and no child ever overlaps
another. The minimum track height became a floor (header + footer + a row of cards) instead of
the natural height, `WM_VSCROLL`/`WM_MOUSEWHEEL` are handled, and the scrollbar only exists
while the content overflows.

Two faults surfaced while wiring it, both instructive:

* **The initial window size was an accident all along.** The first layout sized the frame to
  `content_height`, which stops at the cards — footer not included — and only landed on the
  right height because `WM_GETMINMAXINFO` clamped the request *up* to the natural minimum.
  Lowering the minimum (which scrolling makes safe) removed the accidental clamp and the
  window opened too short, footer below the fold — caught immediately by verify_features [9]
  and [14], and by an interactive probe against a freshly built HEAD binary that pinned the
  old behaviour as load-bearing accident. The initial sizing now names `natural_h`
  explicitly.
* **The harness's checkbox clicks were unreliable.** [11]'s keep-aspect checkbox sometimes
  ignored a synthesized `WM_LBUTTONDOWN`/`UP` pair, which read as the lock (or its release)
  doing nothing; three sequential checkbox interactions in the extended [11] turned the flake
  into a visible failure. All keep-box clicks now use `BM_CLICK`, the same reliable mechanism
  the harness already used for push buttons, and the unlock sub-case prints its result.

verify_features [16] drives the whole feature end to end: shrink the settings window to its
floor → the scrollbar appears with the right range → `WM_VSCROLL` to the bottom → the start
button is inside the client → clicking it really turns the magnifier on → the window is
restored.

### The feel constants scale with the monitor now

Four physical-pixel constants were 100 % values that shrank relative to everything else as the
scale factor grew: the edge-dwell grab band (scaled where it is pushed to the input thread,
capped at the minimum window edge), the Ctrl+Alt+arrow resize step (40 px at 100 %), the
magnifier's border (2 px) and the first-run corner radius (16 px). The picker's 5-px handle
band remains unscaled — it lives in the DPI-less core hit tester, and plumbing DPI into it
was not worth the layering breach for a cosmetic margin.

### An oversized typed size clamps instead of vanishing

Typing 99999 into the width box used to be silently ignored: the UI clamped only the minimum,
the controller rejected the maximum, and Apply did nothing at all. `commit_size_edits()` now
clamps both axes to the desktop — the same contract the typed factor already had — and [11]
verifies it: the expected result is the ratio-preserving size that fits the desktop, either
axis allowed to be the binding one (2560×1440 bound the height first: 900×600 → 2160×1440).

### Verification

`verify_features.py` grew to sixteen sections and passes whole: [9] resize-reflow, [11]
ratio lock + oversized clamp, [14] language switch, [16] the scroll feature; the rest
unchanged. The other suites ran green after the change (runtime 22/22, picker, visual, stress,
perf) — see the green table above for this revision's row updates. Core unit count is
unchanged at 3503: everything in this revision is UI- or platform-layer.

One harness hardening came out of the battery: verify_visual's shrunk-shape check mixed the
masked rim into its whole-window average, and the rim is transparent — it shows whatever the
desktop has behind the window, which changed when the external monitor's return rearranged
the icons. Circle failed at 60.4 against a 60 threshold while its centre, corners and scale
were all correct; the metric now samples the interior only (central 60 %, opaque under any
inscribed shape), which is both immune to the desktop's housekeeping and a tighter bound on
the region that matters. Corner-mask and centre assertions are unchanged.

## The ratio-and-chord-field revision (2026-09-19)

Two more faults from use, and one report that could not be reproduced at all — recorded here with
what was checked, because "works here" is only useful alongside the list of attempts.

### "Keep aspect" only locked the size slider

`apply_size_slider()` derived one axis from the other; nothing else did. Typing a width and pressing
Apply resized to exactly that width and left the height alone, and so did the arrow hotkeys and an
edge drag on the window — so the checkbox meant "keep the ratio when you use *this* control", which
is not what it says.

The lock now lives in `MagnificationController::with_ratio_lock()`, which **every** resize path goes
through: the typed size and Apply, `step_output_size()` (the arrow hotkeys), the size slider, and the
edge drag on the window itself. The axis the caller moved decides which one is authoritative; when
both moved — a corner drag, or two typed numbers — the width wins, since it is the axis people read
first. Two details worth keeping:

* **The derived side is clamped into the desktop, the moved side is not.** A drag that reaches the
  edge of the screen should stop growing, not make the whole resize silently do nothing; but a width
  that is genuinely out of range still has to throw, which is `resize_output()`'s documented
  contract. So the derived side is clamped, and if that clamp bites, the moved side follows it —
  unless the moved side was out of range itself, in which case it is left alone for the range check
  to refuse.
* **`fit_output_to_selection()` deliberately does not lock.** It has to be able to set the region at
  the factor exactly, or a region whose proportions differ from the window's could never be shown
  whole. The ratio is the *window's*, not the selection's.

**Checked** by 155 new core checks (one axis moves and the other follows; a both-axes change keeps the
width; a step and its undo land back where they started rather than drifting a pixel at a time; the
ceiling clamps instead of going lopsided; with the lock off one axis moves alone) and by a new step in
`verify_features.py` [11], which types 800 into 宽, presses Apply, requires the window to become
800×600 of the 960×720 it started at, then unticks the box and requires the same edit to move the
width alone.

### A second chord field clicked straight after another was dead

`begin_chord_capture()` armed the field and *then* called `SetFocus()`. SetFocus delivers
`WM_KILLFOCUS` **synchronously** to the field being left behind, and its handler cancels the capture
— which resets `chord_capture_index_` to `-1`. The newly clicked field therefore showed
`请按新的组合键…` while nothing was armed, and every key after it was ignored. Changing one hotkey
and then clicking the next field made the second one dead, which reads as the program refusing the
key. Reproduced directly: with the old code, `ZoomIn` stayed at its shipped `Ctrl+Alt+OemPlus`
through an attempt to set `Ctrl+Alt+B`, and two more fields did the same.

The arming moved after the focus move, and `WM_KILLFOCUS` now only cancels when the field losing
focus is the one that is actually armed (`is_armed_field()`), so the two cannot interfere whatever
order the messages arrive in. `InputThread`'s suspend/resume also became idempotent: re-arming while
already suspended used to overwrite the "was the hook up" flag with `false`, which would have lost
the fallback hook for good the next time it resumed.

**Checked** by a new acceptance check: click the Taller field, click the Wider field straight after
it without touching the window in between, press `Ctrl+Alt+N`, and require `GrowWidth` to become
`[3, 78]`. It fails on the previous build, where the field keeps its shipped chord.

**And one chord cannot be recorded at all**: pressing `Win` opens the Start menu and takes the
focus, so the capture ends before the rest of the chord arrives. That is the shell's doing, not the
field's, and it is now documented in both readmes rather than left as a mystery. `Ctrl`, `Alt` and
`Shift` chords all record.

### "Save region does nothing" — not reproduced, and what was tried

Every mechanical path works, and each was checked against the real executable:

* framing a region with the picker, clicking 保存选区, framing another, clicking the numbered button
  and getting the first one back — bounds, shape and corner radius all restored;
* the write target following the lit button, and the lit button following the save;
* the saved slot reaching `config.json` and surviving the reload;
* every control being the window under its own centre at both the default size and the window's
  minimum, so nothing is covered or clipped;
* a real mouse click (not `BM_CLICK`) on the button, which is how a user would press it.

What could still read as "it does nothing" was the gesture itself: **the write target is the lit
button and it does not move when the region does**, so saving twice in a row overwrites the same slot
and produces no visible change at all. Asked directly, the report was "completely no reaction, no
visible change", with the magnifier off — which is exactly that case, since the only thing a save
used to change on screen was a light that was already on. The gesture now confirms itself:

* the button says `已保存 ✓` for a second and a half where the click landed, and
* the status line names the slot it went to (`已保存到选区 2`).

Both readmes explain that a different slot means clicking its number first. If the report meant
something else, the remaining suspects are a magnifier window covering the settings window (it is
topmost, and a click that lands on it drags it instead of pressing the button) and a saved region
that is no longer on the desktop after a display change.

## The shape-and-mouse revision (2026-09-19)

Two more faults reported from use, both found by running the thing rather than by reading it.

### Shrinking the window turned a circle back into a rectangle

The mask was the *selection's* extent, grown to the window when the window was the larger of the
two. That reads well — the window can show the desktop outside the region and still be shaped by the
region — but it fails in the other direction: make the window smaller than the shape and the mask
stays the shape's size while the window becomes a crop of its middle. A circle's middle is all
circle, so the window filled edge to edge and the shape was simply gone. Measured with the probe
below: a circle kept its shape down to 640px and was a plain rectangle at 400px.

The mask is now **the window itself**. The shape is the aperture the magnifier looks through, so it
shrinks with the window instead of being cropped by it; the selection still decides where the view
is centred, how big the window starts, and which shape and corner radius are drawn. At the natural
size — a window of exactly `region × factor` — the two definitions agree, which is why the four
original shape checks are unchanged.

**Checked** by extending `verify_visual.py`: after the natural-size measurement each shape drags the
size slider down to 406×305 and requires the corners to behave the same way they did at full size —
masked away for the circle, ellipse and rounded rectangle, showing content for the rectangle. On the
previous build the three shaped cases report content at the corners and fail.

### A mouse button could not be bound at all

`RegisterHotKey` is the registered path for every chord, and it has no mouse chords. Worse, it does
not say so: **it accepts a mouse virtual key and returns success**, and the system then never
delivers one, so asking would have produced a chord that looks registered and does nothing — the one
failure this whole subsystem exists to prevent. Mouse buttons now go straight past `RegisterHotKey`
into the fallback table, which is what the low-level hook is for, and a `WH_MOUSE_LL` hook joins the
keyboard one to serve them.

Details worth keeping:

* **The mouse hook is installed only while a mouse-button binding exists.** A `WH_MOUSE_LL` hook
  costs every mouse event in the session — moves included, hundreds a second — a trip to the
  program's input thread, and a keyboard chord another application owns does not need it. `apply_low_level()`
  asks `fallback_has_mouse_chord()` before installing it.
* **A bound mouse button is swallowed**, the same rule the keyboard chords follow: it stops reaching
  the window under the cursor. Binding the middle button stops middle-drag everywhere. That is
  documented in both readmes rather than softened, because the alternative — firing the action *and*
  letting the button through — silently changes what the button does in every other program.
* **A bare mouse button is allowed**, where a bare letter is not: nothing else uses a side button,
  and "Ctrl + back button" is not a gesture anyone reaches for.
* **The left button is deliberately not bindable.** Clicking the field with it is what starts the
  capture, so binding it would make the arming gesture end the capture instead of beginning it.
* `HotkeyChord` needed no new fields: `VK_XBUTTON1` and friends are virtual-key codes, so the model
  already had room for them. What it needed was names — `Mouse4`, `Mouse5`, `MouseMiddle`,
  `MouseRight`, plus `MouseBack`/`XButton1`-style aliases — so the field can show them and a
  hand-edited file can spell them.

**Checked** by two new pieces: 406 core checks that every shipped chord round-trips through its own
text and that the mouse names parse, describe and survive the configuration file; and a runtime
check that clicks a chord field, presses the back button, requires the app to store `[0, 5]` and to
say the binding is hook-served, then presses the button for real and requires the magnification to
change (1280×960 → 1600×1200). The status line's notice for this is its own string — a mouse chord
is not "owned by another application", and reporting it as a conflict would have been a lie.

## The viewport-and-rebind revision (2026-09-19)

Three faults reported from actual use. None of them was visible in the code that looked
responsible, and one of them was a design decision rather than a slip.

### 1. Resizing the window changed the magnification

The renderer scaled the source to *fit* the window, so the window size and the factor were two ways
of saying the same thing and the factor box was only ever right when the window happened to be
exactly `region × factor`. On the shipped defaults — a 320×240 region claiming 4× in a 640×480
window — the picture was really being drawn at 2× from the first frame, and every drag of an edge
or of the size slider moved the true scale while the read-out went on showing 4.00×.

`compute_viewport()` now derives the scale from the factor and nothing else, and the window becomes
what the README had been claiming it was: a viewport. It shows `window ÷ factor` worth of desktop
centred on the region, so a resize changes how much is in view and never how big it is. The shape
mask grows with the window to match, which is what lets a rectangle region show the desktop beside
it; a window *smaller* than the region at that factor crops instead, and because the mask keeps the
region's own size the circle stays a circle.

Two things fell out of it:

* **The shipped default window is now 1280×960**, which is the shipped region at the shipped
  factor. A shipped window that shows only part of the shipped region is a worse first run than one
  that is merely large. An existing config keeps its size, which now means "the viewport is this
  big" — `适配选区` / *Fit to source* puts it back to the whole region.
* **`keep_aspect_ratio` no longer selects a fit policy** (contain/cover cannot both exist when the
  scale is fixed). It still locks the window's proportions while the size slider is dragged, which
  is what `apply_size_slider()` and the edge-drag path already used it for. The README section that
  documented contain and cover is gone with it.

**Checked** by a new case in `verify_visual.py`: park a known pattern, drag the size slider, and
require the window's pixels to still be that pattern at exactly **4×** while the visible source
grows from 320×240 to 364×273. The same comparison at the scale a *fit* would have produced scores
48.6 against 4.2, so the check discriminates rather than agreeing with whatever is on screen. The
245 new core checks cover the viewport directly: the natural size is the region, a bigger window
shows more desktop centred on it, a smaller one crops it, and the scale is the factor for every
combination of five factors and five window sizes.

### 2. Switching language drew the new labels on top of the old ones

Look at a screenshot of the English interface before this: the checkboxes read "Exclude from
capture" *and* `捕获时排除自身`, in the same row, in the same pixels.

Every owner-drawn control composes into a bitmap and blits it whole, and a bitmap that starts
transparent leaves whatever was underneath it alone. The segmented buttons fill their whole
rectangle so they were fine; a **checkbox paints only a box and some text**, so the rest of its
rectangle stayed as it was — and nothing had repainted it, because an owner-drawn button never
erases its own background. The slider had already been given the fix (`fill the card colour
first`, with a comment saying why); the buttons had not.

`paint_button()` now fills with the colour of the surface it is actually sitting on, worked out by
the parent — flat white inside a card or the header, the page's own gradient everywhere else — so
the anti-aliased edges of a rounded button blend into the right backdrop too.

Two smaller ones in the same family were found while fixing it, both visible in the same
screenshot: the **start/stop button** never retranslated (it is labelled from the interaction state,
and `sync()` only rewrites it when the state changes), and the **status line's notices** were stored
as text captured when the event happened, so a hotkey conflict reported at startup stayed Chinese
after switching to English. The notice is now a string *id* plus its detail and is composed when the
line is drawn.

**Checked** by `verify_features.py` **[14]**: click English, then compare the checkbox rows against a
*fresh paint* of the same controls — relaunch the app, which comes up in the language just chosen —
and require them to be identical (0.00 per channel, where leftover glyphs are tens of units). A
screenshot cannot tell "correct" from "correct with leftovers" on its own; a second, independent
paint can. The same check requires no label to still be Chinese and no control to be pushed out of
the client area by the re-laid-out window. `screenshot_lang.py`'s tolerance dropped from three
Chinese labels to one — the `中文` toggle, whose label *is* the language it selects.

### 3. Some keys could not be set, and some did nothing

Two faults, stacked, and the first made the second hard to see.

**Pressing a modifier committed a chord of its own.** The Windows message for Ctrl arrives with Ctrl
already down, so `handle_chord_key()` — which had no idea that a modifier is not a key — built
`Ctrl + VK_11` from it and ended the capture there. The letter the user was actually reaching for
was never seen. Reproduced with a probe: `Ctrl+Alt+J` stored `[2, 17]`, Ctrl and the VK_CONTROL key,
and the field showed `Ctrl+VK_11`. Modifier keys are now ignored as keys, so the capture waits for
the key the chord ends on.

**A chord the program already owned could not be typed at all.** `RegisterHotKey` consumes the
combinations the program holds, so pressing `Ctrl+Alt+M` into a field fired Show/hide and the field
received nothing — and the chords most likely to be tried while reassigning are the ones already in
the table. `InputThread::set_registration_suspended()` now releases every chord *and the low-level
hook* while a field is armed, and puts both back afterwards; the suspend/resume shares the message
handshake the existing re-register and fallback paths use.

**A refused key now says so.** A bare letter is still refused — binding it would swallow that key in
every program — but the field used to ignore the press in silence, which is indistinguishable from
being broken. It now shows `需要配合 Ctrl / Alt / Shift / Win` and stays armed for the next attempt.
The function keys are still allowed on their own.

**Checked** by two new checks in `verify_runtime.py`. The first types `Ctrl+Alt+M` into the field for
"Narrower" and requires: the app owns the chord beforehand, does **not** own it while the field is
armed, stores `[3, 77]` afterwards (Ctrl+Alt+M, not Ctrl+VK_11), holds it again afterwards, and the
magnifier stayed hidden throughout — the old action must not fire while its chord is being given
away. The second presses a bare `J` and requires the field's text to change rather than stay silent.
Both fail on the previous build: the first on `released`, `rebound` and `still_hidden`.

### A harness trap this uncovered

`SetForegroundWindow` from a process that is not itself in the foreground is **refused silently**,
and attaching thread input only half fixes it. Every injected keystroke then lands in whatever window
does hold the foreground, which looks exactly like an application that ignores input: an earlier
version of the probe reported "every second rebind fails" and it was the probe. The checks that type
now click the window's title bar first — a real click is always granted — and `verify_features.py`'s
[8] and [12], which used to SKIP with "the settings window would not come to the front" whenever the
machine was busy, no longer do.

## The kept-regions revision (2026-09-19)

### Four regions you can keep, and four presets you can set

Two things the app made you redo by hand: dragging out a region you had already framed, and living
with the four shipped preset factors.

* **`AppConfig` gained `selection_slots` and `selection_slot`.** Four regions, each the whole
  `SelectionConfig` -- bounds, shape and corner radius -- so recalling one brings back the shape it
  was framed with. The shape card grew a row: four numbered buttons to recall, and a save button to
  write the region in force into whichever button is lit. The lit one is the write target and is
  remembered across restarts; all four start as the shipped region, so recalling one always goes
  somewhere rather than appearing to do nothing.
* **The preset fields are editable.** The four factors were a constant; they are now a field under
  each preset button, sharing the factor box's parser and its 500 ms debounce, so the button, the
  field and the `Ctrl+Alt+1..4` chord cannot disagree -- all three read the same array.
  `parse_factor_text` was pulled out of `commit_factor_edit` for the two of them to share.

Two bugs the new checks found, both of which the eye would have missed:

* **`restore_defaults()` seeded the slots with a region in the corner.** It resets the config and
  then re-centres *the selection*, and `validate()` can only fill an empty slot from the rectangle
  it is handed -- which at that moment is the shipped 0,0 320x240. Check [13] recalls a slot and
  found it at (0,0).
* **The preset button kept its old label.** `commit_preset_edit` writes the new value into the
  window's own copy of the config before firing the callback, so the sync that follows compares
  equal values, sees no change and skips the refresh. It now refreshes the labels itself.

## The hotkey-fallback revision (2026-09-19)

### A hotkey another application owns now works

This was gap 1, and the one most likely to make someone conclude the program is broken: press the
chord, nothing happens, and the only trace is a line in the status bar. `RegisterHotKey` fails when
the combination is already taken, and by far the most common owners of `Ctrl+Alt+M` on a Chinese
desktop are QQ, WeChat, an input method or a driver utility.

Everything needed was already there and switched off. `register_all()` had been building the
fallback table correctly all along -- **only the chords that failed**, with a comment explaining that
a chord both paths handled would publish twice and swallow a key the shell had already delivered --
and `set_low_level_fallback()` had been implementing the hook install. What was missing was the one
line that turns it on: a search of the whole tree found `set_low_level_fallback` called exactly once,
with `false`. The header comment ("only installed when the user turns strict mode off") described an
intent the code never had, and has been corrected.

All four places that register chords -- startup, a rebind, the strict-mode toggle and restore-defaults
-- now go through one `reregister_hotkeys()`, which settles the fallback and the notice together.
Turning strict mode on used to leave the input thread's own flag stale, so a later rebind could have
re-installed the hook; `InputThread::set_strict_compat()` fixes that, and it also takes the hook down
rather than only refusing to put it up.

Verified end to end, which is possible because **`SendInput` does reach a `WH_KEYBOARD_LL` hook even
though it does not trigger `RegisterHotKey` here** -- the opposite of the trap that shapes the rest
of the harnesses. `verify_runtime.py` now takes `Ctrl+Alt+M` for itself before launching the app,
types it, and requires the magnifier window to appear; with strict compatibility mode on it requires
the opposite.

## The centring revision (2026-09-19)

### Resizing no longer walks the window across the screen

`resize_output()`, `step_output_size()` and `fit_output_to_selection()` all changed the size and
left the top-left corner alone, so every resize dragged the window across the desktop by half the
growth — and zooming did the same. All three now hold the **centre**: the new top-left is derived
from the old rectangle, so the window grows and shrinks in place. Where the clamp then pushes it
back inside the desktop is the one case that cannot hold, and the test says so rather than failing.

### A hotkey and a drag bar for the window

* **Ctrl+Alt+C** puts the magnifier window back in the middle of the primary screen, the same
  gesture `Ctrl+Alt+R` has always done for the selection. The selection had a reset; the window,
  which is the thing that actually wanders, did not.
* The 放大窗口 card gained a **size slider**, between the width and height boxes and the buttons
  that commit them, so all three ways of setting the size sit together. It drives the output width
  directly and scales the height with it while the ratio is locked, which means dragging it changes
  how much screen the window covers without changing how much of the selection is in view.

Adding the action moved `HotkeyAction::Quit` from 14 to 15, which broke four harnesses that post
the index by number and one that has a named table. `verify_runtime.py`'s table is the better
pattern and now carries a comment saying why it has to move with the enum; the others fail loudly
when their index is stale, which is how this was caught.

Two checks were added: **[10]** drags the window away from the middle and asserts the hotkey brings
it back to within 2px, and **[11]** drags the size slider and asserts the window's middle does not
move (0px both ways). The core tests gained eight checks for the same property at the geometry
level, where it is exact rather than approximate.

## The packaging revision (2026-09-19)

### The archive is verified as an archive

What goes to someone else is `dist/ScreenMagnifier-1.0.0.zip`, so `tests/verify_package.py` now
tests that and not the build tree: it unpacks the archive into an empty directory **named with
Chinese characters and a space in it** (where a Chinese recipient will actually put it, and this
toolchain links an ANSI entry point), runs the executable from there, checks the magnifier window
comes up showing something rather than black, and checks it exits 0.

The check that earns its keep is the **import table**. A build can pass every other test on this
machine and still be dead on the recipient's, because the loader finds a library here that will not
exist there. Nothing the executable imports is outside Windows — the C++ runtime is linked in
statically — and the check now says so. Listing the process's *loaded* modules does not answer this
question: every process on a machine with an audio or input-method add-on has that vendor's DLLs in
it, which is how the first version of this test came to accuse the app of needing Nahimic and WeType.

### A first run now says how to start

The program opens with the magnifier off. Nothing on screen said what to press, which is the first
thing a new user meets and the first place to conclude that it does not work. The status line now
reads `已关闭（按快捷键，或点下方「开启放大」）` in that state and drops the hint once it is running.

The readme shipped in the archive gained a troubleshooting section, ordered by what the status line
will be showing: a chord another program owns (very common — QQ, WeChat, input methods and driver
utilities all take this class of chord, and the app reports it rather than falling back), a capture
that has dropped to the GDI fallback, a black window, and an exclusive-fullscreen game. Its last
entry asks the recipient to send back that status line, because it carries everything needed to
place the fault.

## What this revision changed

### The settings window is a compact grid that answers a resize

The previous revision's three columns were sized by the chord fields: fifteen of them doubled up
inside one card made that card **806 px wide**, half the window, and the window came out at
**2071 × 734** — barely smaller in area than the single tall column it had replaced, and long and
thin. Making it taller changed nothing at all, because the cards were pinned to the top of their
columns.

Three changes, in the order they were worth:

* **The chords are split across two cards**, `快捷键 · 显示与倍率` and `快捷键 · 窗口与程序`, by what
  each block of actions does. No card is now much wider than the others, which is what lets the
  columns be equal — and equal columns are what make the window read as one grid rather than as
  three unrelated strips. A single chord row is the widest thing left in the window.
* **The column floor is what the cards actually need**, not a comfortable round number. Every card
  but the chords reflows inside about 290 px; the constant said 330, which set the whole window's
  width for no reason. Card heights do not depend on column width, so the arrangement is solved from
  a list of heights before anything is placed.
* **Columns are assigned, not packed.** A greedy shortest-column packer balanced them about 4 %
  better but put 放大倍率 in the bottom right, and it would shuffle the cards when the language
  changes. A fixed split keeps the magnification where the eye starts and is the same in both
  languages.

The result is **1268 × 800**. The footer is pinned to the bottom edge and the cards open up when the
window is stretched, so a resize finally does something: check [9] of `verify_features.py` measures
how far down the window the controls reach before and after (772 px → 862 px), which makes "a taller
window changed nothing" a failure rather than an impression.

One test had to change with the layout: the slider check asserted the dragged factor to ±0.01, which
a track a few hundred pixels wide cannot honour — one pixel of travel is worth about 0.03×. It now
allows for the pixel it asked for, since what it is really checking is that dragging applies at all.

Two mistakes worth recording from this pass, both caught by looking at a screenshot rather than by a
test: the rendering card lost its height budget when a row was added to it (it overflowed onto the
status line), and the chord field was narrowed to the point that `Ctrl+Alt+OemMinus` was clipped.
Neither harness would have failed. **Screenshot the window after a layout change.**

## The typed-factor revision (2026-09-19)

### The settings window is landscape now, and the factor can be typed

Two complaints, one cause: the window was a single column of cards and stood **1377 px tall on a
1380 px work area**, so it was effectively full-screen, and the only way to set the factor was to
drag the slider.

The layout is now **three columns**: the hotkeys card takes the middle one at exactly the width its
two chord columns need, and the other five cards share the outer two, which are the columns a resize
grows. That puts the window at **2071 × 734** — half the height — and it is resizable
(`WS_THICKFRAME`, plus a `WM_GETMINMAXINFO` minimum computed by `layout_controls()` so a resize can
never clip a control out of reach). Every card reflows inside whatever column it is given, so card
heights do not depend on the column width and the layout only has to be solved once.

The zoom read-out (control 1012) is an **edit field** now, keeping its id and its place next to the
slider. It commits itself rather than waiting for a button: `EN_CHANGE` arms a 500 ms timer that is
restarted on every keystroke, so a number takes effect when typing pauses and "10" never applies 1
on the way. `EN_KILLFOCUS` commits too and puts the canonical `4.00x` text back. Anything that
parses is clamped into 1–10×; anything that does not is left alone until the field is done with.
`writing_factor` marks the window's own writes so their `EN_CHANGE` is not mistaken for typing —
without it the periodic sync, which rewrites the box several times a second, killed and re-armed the
timer so that it never once fired.

### Two traps found while testing it

Both cost real time and neither is the app's fault, so they are worth writing down.

* **`SetWindowText` from another process does not raise `EN_CHANGE`.** A harness cannot type into
  the field by setting its text; it produces no notification and nothing commits. The check in
  `verify_features.py` drives it with `SendInput` instead.
* **`GetWindowText` cannot read an edit control's contents across processes.** It returns the window
  manager's *cached* title, so the box appeared to still read `4.00x` long after the app had written
  `2.50x` and read it back correctly. The test judges by the app's own state — the output size in the
  status line — rather than by the box.

## The black-window revision (2026-09-19)

### The magnifier came back black after being switched off and on again

Reported as: switch the magnifier on, drag its window, and switch it on again — or just switch it
off and on — and the magnifier window shows pure black and never recovers.

It was the self-exclusion. `exclude_self_from_capture` applies
`SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)` so the magnifier cannot mirror itself, and that
setting does not survive a teardown of the window's DirectComposition target. Switching the
magnifier off releases the whole GPU session — device, composition target, swap chain — and coming
back rebuilds it, after which the window **still reads back as `WDA_EXCLUDEFROMCAPTURE` from
`GetWindowDisplayAffinity`** while DWM composites it opaque black and no longer excludes it. Nothing
revisited the affinity, so it stayed black.

Three findings made the fix findable, and each ruled out the obvious guess:

* The renderer was never at fault. Clearing the exclusion from the settings window brought the
  magnified picture straight back, so the capture pipeline had been producing correct content the
  whole time — the render loop reported 56 fps with no device resets and no capture-lost notice.
* Re-applying the affinity *before* the rebuilt target presented did nothing, and neither did
  re-applying the same value afterwards: **DWM only reacts to a transition**. It has to be cleared
  while the target is rebuilt and set again once a frame has gone out.
* Dragging or moving the window never triggered it, on its own or afterwards — only the off/on
  cycle, which is the only thing that tears the composition down.

`RenderService` now clears the affinity in `create_composition()` and restores the configured value
after the first `Present()` that follows (`reassert_affinity`). `verify_features.py` gained check
**[7]**, which parks a known colour behind the window and compares the same crop before and after an
off/on cycle — it reports "the window came back black" on the old code and passes on the new.

A second, smaller defect was found while fixing this: `RenderService::Config` is constructed in two
places, and only one was given the new field, so at startup it took its default of `true` and the app
excluded itself even with the setting turned off. `verify_visual.py` caught it — the window stopped
compositing entirely and all four shapes failed. Both construction sites now set it.

## The archive revision (2026-09-18)

The application was packaged as a single executable with its icon and manifest embedded, an archive
was added for handing to someone else, and a CPU regression was found and fixed along the way.

* **`dist/ScreenMagnifier-1.0.0.zip`** holds the executable and `README.txt`, built by
  `tools/make_zip.py`. The readme exists because the executable cannot explain itself: that Windows
  will warn about a downloaded, unsigned program and how to get past it, the default hotkeys, where
  the settings live, and how to remove it. It is written with a UTF-8 BOM so the Chinese renders in
  any editor. Verified by extracting into an empty folder and running it from there.
* **The icon and manifest are embedded after linking.** The toolchain has no resource compiler and
  its linker rejects a `.res` file, so `tools/embed_resources.py` builds the resource directory and
  appends it as a `.rsrc` section. `tools/check_resources.py` verifies the result the way the shell
  sees it. `./build.sh package` produces `dist/ScreenMagnifier.exe`.
* **The embedded manifest is now the runtime one**: PerMonitorV2, the comctl32 v6 dependency, and
  `asInvoker`. The app no longer writes a temporary manifest at startup for `CreateActCtx`.
* **The app uses its embedded icon** rather than drawing one, so the window, the tray and Explorer
  cannot disagree.

### The CPU regression

`verify_runtime.py` failed its CPU gate at 11.56 % of one core, against a 10 % budget. Attributing
the cost with `tests/profile_cpu.py` showed where it actually was:

| State | Before | After |
|---|---:|---:|
| Magnifying, settings window visible | 9.96 % | **1.95 %** |
| Magnifying, settings window hidden | 1.95 % | 3.91 % (noise) |
| Idle | 4.42 % | 0.00 % |

The capture and render path was only ever ~2 %. The rest was `WS_EX_COMPOSITED` on the settings
window: that style makes the system recomposite the whole window and all fifty children on *any*
invalidation, which cost roughly 8 % of a core just for the window existing. It had been added early
to stop flicker, but the two changes that actually fixed the flicker were `WS_CLIPCHILDREN` and the
diff-based `sync()`, so the style was pure cost by then.

A second, smaller change went with it: a hidden settings window is no longer refreshed. The status
line changes on every refresh, so an invisible window was reformatting and re-setting text several
times a second for nothing.

## Fixes carried over from earlier revisions

* **The display's rotation is undone when sampling.** Desktop Duplication returns frames in the
  monitor's native orientation, so on a pivoted display every pixel came from the wrong place. The
  constant buffer carries the tile's UV origin *and its per-axis derivatives* — a min/max UV
  rectangle cannot express a quarter turn.
* **The interface is painted with GDI+** — anti-aliased rounded paths, gradients, soft shadows, a
  self-painting slider and owner-drawn checkboxes — rather than flat fills behind a one-pixel pen.
* **The renderer could die permanently after hiding** — `acquire()` throws while a session is being
  torn down and the loop only caught `DeviceRemoved`.
* **`ps_bicubic` AddRef leak**; **`RenderStats` data race**; **`ErrorReported::text` was a bare
  `const char*`** crossing a thread boundary.
* **The tray icon was inert**; **display and DPI changes were never observed**.
* **Edge-dwell recovery was unreachable**; **the edge-dwell field recursed into itself** through
  `EN_UPDATE` until the stack ran out.
* **The region picker had no way to confirm with the mouse**, and a preset hotkey did not persist.
* **The hotkey labels were clipped** by a feedback loop: the label column was measured from the
  control whose width the layout itself set.

## Known remaining gaps

1. Physical heterogeneous multi-GPU (outputs split across two distinct hardware adapters, e.g. iGPU + dGPU) is implemented via per-adapter probing, primary-output render adapter selection, and a cross-adapter staging bridge, but remains unverified on physical dual-GPU display wiring (single-adapter dual-monitor with mixed DPI, negative coordinates, and mixed 0°/270° rotation is now pixel-exact verified as of 2026-12-01).
2. The executable is unsigned. The design document calls for Authenticode signing; no certificate
   was available, and the embedder recomputes no checksum, so signing would have to happen after
   packaging.
3. Rotation 180 is the one unverified orientation entry: 90 and 270 are pixel-exact as of
   2026-10-25 (`verify_rotation.py`), but this panel's driver refuses a 180° mode change
   (`DISP_CHANGE_FAILED`), so it waits for hardware that accepts one.

(The out-of-range-selection overflow in `validate()`, the unread `ConfigStore::last_error()`,
and the JSON reader's parsed-graph bound were closed on 2026-10-25 evening — see the revision
section above.)

## Verification method caveat

On this machine `SendInput`/`keybd_event` do **not** trigger `RegisterHotKey`. The harnesses verify
OS registration separately (by requiring `ERROR_HOTKEY_ALREADY_REGISTERED`) and drive the pipeline by
posting `WM_HOTKEY` to the input thread. Any Python harness must also call
`SetProcessDpiAwarenessContext(PER_MONITOR_AWARE_V2)` or every measurement comes back scaled by the
display factor. Both traps are documented in `README.md`.

A third one is specific to testing the magnifier window's own pixels. It excludes itself from capture
by default, so with the shipped settings **a screenshot of that window is not the magnified image at
all** — it is whatever is behind it, and a window that has gone wrong reads as opaque black. A test
that crops the window therefore cannot tell "rendering correctly" from "not rendering", and one that
turns the exclusion off to look inside stops reproducing anything that depends on it. Park a known
solid colour behind the window and compare the same crop across the transition instead: the colour
means the window is composited and properly excluded, black means it is broken, and either way the
comparison is what has teeth. `verify_features.py` check [7] does this.

A fourth: a second instance of the app exits immediately with code 0, so one left running from an
earlier harness makes the next launch look like it failed to start. Check for a stray `magnifier.exe`
before trusting a harness failure.

A fifth: `SetForegroundWindow` from a process that is not itself in the foreground is refused, and
it is refused *silently*. Any keystroke the harness injects afterwards goes to whichever window does
hold the foreground, so a check that types into a field reports the program ignoring input when the
program never saw the keys. Click the target window's title bar instead — a real click is always
granted — and `take_foreground()` in `verify_features.py` / `verify_runtime.py` does that. This one
cost an afternoon: it produced a convincing "every second rebind is lost" that was entirely the
probe.
