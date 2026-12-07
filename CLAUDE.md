# Screen Magnifier — working notes


A Windows screen magnifier: C++20, Win32, DXGI Desktop Duplication for capture, DirectComposition
for per-pixel-alpha presentation. Chinese by default with an in-app English switch.

## Build and test

There is **no MSVC and no Windows SDK on this machine**. The only Visual Studio is 2010, which
predates C++20 and ships no `windows.h`. Build with the clang bundled in the `ziglang` package:

```bash
./build.sh package      # dist/ScreenMagnifier.exe + the .zip  (the shippable artifacts)
./build.sh release      # build/magnifier.exe
./build.sh test         # 6483 core + 61 real input registration checks
./build.sh console      # same as release, keeps a console attached
```

Acceptance harnesses, each of which launches the real executable:

```bash
python tests/verify_v120.py       # v1.2.0 features (--require-live-desktop on active desktop)
python tests/verify_v130.py --require-live-desktop # 2A pixels + 2B drawers/themes/native tooltips/real typography regressions
python tests/verify_v131.py --require-live-desktop # P0-6 continuous-scroll pixels, precision wheels, hidden HWNDs
python tests/verify_v140.py --require-live-desktop # Hold-to-Peek and focus/caret tracking
python tests/verify_hotkey_conflicts.py --require-live-desktop --out build/hotkey-conflict-check # duplicate capture/replacement and load repair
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

<!-- maintenance-verification-20261207 -->
## Current v1.4.1 release state (2026-12-07)

- T-01 单活动实例与停止序、T-02 绘图表面缩容/释放、T-03 字号缓存及 Peek 发布防呆、O-04 弹窗正文等待均已补齐桌面复验；T-04 仅初始化等待有 2 秒上限，同步 join 最坏阻塞仍保留。
- 核心 6483/6483、真实输入 61/61、Python 10/10；release、package、资源检查通过。三项前置专项 + 单次连续 1→19 门禁全部退出 0（在版本升号前的同源码二进制 `a076abf9...` 上通过）；UI 2202/2202（312 精确像素零差异）、状态 3/3、v130 320/320、v131 151/151（56 滚动像素零差异）、v140 57/57、冲突 30/30、收口 60/60。
- 最终性能动态 9.77% 单核 CPU / 81.98MB / 55.87fps，7 项原预算通过。10s 隐藏空闲 0.31%（该样本严格零目标未达）；补充 30s 计时观测 0.00%；均无焦点线程/钩子残留。
- 首轮在第 17 项动态 CPU 14.06% 失败，完整保留；随后固定 ABBA 四次均通过，再另起完整流水线，未拼接前缀。历史波动原因未确认，不声称性能始终达标。
- **v1.4.1 最终发布产物**：EXE `1,572,864` 字节，SHA-256 `5a505ceeecb74e32d2f83797865e50c3cba7fed04e4b7f477fa25544c373c6b5`（`build/dist/ZIP` 内 EXE 逐字节一致）；ZIP `ScreenMagnifier-1.4.1.zip` `662,695` 字节，SHA-256 `415867f0ea1cc82622446aa3c9cf6111739d1f1742fdb493e4b56e348c99f129`。逐字节比对确认最终 EXE 与通过 19 项桌面门禁的 `a076abf99666eaf2f21ead21c12f602f663fd6b0b2e92657eed18ae30b8f1848` 仅在偏移 `1570929` 存在 1 字节差异（`RT_MANIFEST` 中 `version="1.4.0.0"` → `version="1.4.1.0"`），编译代码段与导入表（16 系统 DLL + 11 API-set）完全一致；最终 `1.4.1` 产物已复跑 `./build.sh test`、`./build.sh package`、`check_resources.py` 与 Python 单测 10/10，未在隔离沙箱桌面重跑 19 项交互门禁。
- 已升级版本至 `1.4.1`（`tools/make_zip.py`、`tools/embed_resources.py`），未实施 B-3～B-6。

Source of truth: 本地归档 `build/v141-validation/closeout-20261207T212140+0800/report.md` and [pending items](docs/V140_PENDING_ITEMS_2026-12-06.md). The `v1.4.0` release section below refers to historical `236d048b` acceptance.

## Current v1.4.0 release state (2026-12-06)

<!-- v140-final-closeout:start -->
### v1.4.0 正式发布收口（2026-12-06，Round 6 UI 优化后）

在上一轮 `607c8935...` 收口（R-01 平台原生原子替换、`CmdReloadConfig` 全子系统同步及审查方 8 组增量修复）基础上，本轮完成设置窗缩放/抽屉展开防花屏与性能优化及按钮卡片布局对齐：

- **UI 重绘与布局修复（`src/app/control_window.h/.cpp`）**：移除 `toggle_drawer()` 中 `WM_SETREDRAW(FALSE/TRUE)` 改用单次 `DeferWindowPos` + 一次性同步重绘；`WM_SIZE` 允许 Win32 合并拖拽帧；新增复用 32bpp DIB `PaintSurface`（`g.Clear` 清除复用表面防止抗锯齿边缘残留）与 DPI 缓存 `GdipFontCache`；纯色主题改 `SolidBrush`、视口外卡片裁剪、布局前收敛滚动条临界高度、改用 `AdjustWindowRectExForDpi` 并计入滚动条耦合高度；`Impl::set_status_text()` 跳过未变化文本的 `SetWindowTextW` 避免无意义擦除重绘。顶部左右卡片及高级设置左右卡片等高对齐，底部操作区改为左 4（主动作）+ 右 2（保存设置、退出）分组，行内状态/毫秒列右对齐。
- **验收（同一未改二进制 `236d048b...`）**：核心 6483/6483 + InputThread 50/50 + Python 单测 10/10 + `check_resources` 通过；新增 Round 6 UI 实机专项 `verify_round6_ui` **2202/2202（312 精确像素 0 失败；抽屉均值 37.98ms，resize 均值 23.23ms）**、`verify_status_updates` 3/3 通过。19 项交互桌面门禁分两段全部退出 0：首轮 `gates-20261206T211838+0800` 第 1–15 项（含 v130 320/320、v131 151/151、v140 全通过）通过，第 16 项 `verify_hotkey_conflicts` 1/30 失败（中文 Mouse5 取消场景弹窗正文未采到，根因未证实、原失败保留）；随后同一未改产物独立补跑第 16–19 项（`rerun16-19-20261206T223205+0800`）4/4 通过（冲突 UI 30/30、性能 7/7、收口 60/60、隐藏空闲完成）。注意：19 项为同产物 1–15 + 补跑 16–19，非单次连续 1→19。
- **产物与截图**：EXE `1,572,352` 字节，SHA-256 `236d048b1e82a7f289b89eb86e9bec317b554fc3f65b9ce0a06391119ed4ed1e`；ZIP `662,391` 字节，SHA-256 `8720e3d08a180f1f2ef817641cf06236da42d49d9bf0fa12992726e3779db8dd`；build/dist/ZIP 内 EXE 逐字节一致，87 个输入冻结。真实配置 SHA-256 `3ab9738eff9f23e905a7a4fabd07e7ebe4ed747db57258a7df52ba18a254fbfe` 前后不变。`docs/settings.png`、`docs/settings-dark.png`、`docs/settings-expanded.png` 已刷新为 `236d048b...` 实机无遮挡截图。
- **性能**：`measure_perf` 动态 7.81% 单核 CPU / 69.62MB / 55.87fps（idle 0.39%、static 3.47%、frozen 1.55%、off 1.94%），7 项既有预算通过；10s 隐藏空闲 CPU 为 0.31%（未达到严格 0.00% 目标），焦点线程=0、焦点钩子=0。
- **既有边界与历史观察项保留**：R-06 同步 join 最坏等待、OBS-01 历史 CPU 波动、OBS-02 物理侧键人工签收与 UAC 丢 UP、OBS-03 历史状态栏第二行单次像素差异，以及上一轮 `607c8935...` 的性能/剪贴板夹具/截图补正记录均保留在对应报告目录，不将最终通过外推为普遍零 CPU/零内存增长。
- **证据**：`build/v140-validation/ui-closeout-20261206T202200+0800/`（含 `final-green-ui.log`、`serial-gates-after-dpi-fix.log`、`rerun16-19-20261206T223205+0800/report.md`）及上一轮 `build/v140-validation/final-closeout-20261206T173335+0800/report.md`。未实施 B-3～B-6；本次提交并发布 `v1.4.0` tag 与 GitHub Release。
<!-- v140-final-closeout:end -->

Earlier hotkey-conflict fix acceptance: core 6424/6424 + real InputThread 37/37, UI 30/30 (ZH/EN), all 17 fresh serial same-hash gates exit 0. EXE b7d5c4d6ca3042802f48409a9db83c42d2ca77aa19cb6513d9ba6b4ea3823887; ZIP a39a414504ddaf2e61364ff0cd2a6718ad9e76ac6380971f728c4323449bdc9b. Hidden idle 0.16% (one sample only). Earlier evidence: build/v140-validation/hotkey-conflicts-20261206T142241+0800/report.md and artifact-integrity.json. Native duplicate-confirmation defaults No; only confirmation at every required stage replaces all earlier owners. Same-action same-key is a no-op. validate keeps the lowest-index owner and the startup cleanup notice survives registration. No commit/push/tag/publication.

### Historical state before this hotkey-conflict fix

Latest experience-fix acceptance: core 6284/6284, 16/16 fresh serial gates on the new final EXE, v140 57/57, v130 320/320, v131 151/151; scroll pixels 56/56 mean/max/changed=0. Hidden idle 10s 0.16%, focus worker/hooks 1→0/0. Source of truth: build/v140-validation/experience-20261206T114204+0800/artifact-integrity.json and report.md. Earlier sections below are historical records, not the current artifact hash.

- Whole-settings queued mouse recording plus direct EDIT delivery handles padding/STATIC/blank-window and DOWN/DBLCLK; XBUTTON returns TRUE. Existing IDs remain; new close-to-tray 1234 and pass-through status 1235.
- Wheel-only fixed-follow resize uses the shared integer reference with 100% monitor-work-area cap and 120px lower bound. Keep-size applies to all modes. Keyboard/preset/slider fixed-follow contracts remain unchanged; floating cap remains 70%.
- Toggle pass-through shows live Active/Edge armed/Off state. close_to_tray defaults true and is persisted; WM_CLOSE cancels recording, then hides with one native balloon request per process or exits normally when disabled.
- EXE 1556480 bytes SHA-256 bf817d24755fd26d9609e87ade914668bbfebceda39355c608aacc3527751649; ZIP 652806 bytes SHA-256 652fcd263f3a6071c5581da967c5a95e100aa5d54edbfb42be25635eec884a31. Build/dist/archive EXEs match. Real config unchanged this round: d6f6bbe6a142f435b03c00d0680e25f6ee3a9dcee056ba40f28cdfb7505c1a8c. Normal-mode product screenshots refreshed. No new direct DLL imports or third-party dependencies.
- Preserve all red/fixture-failure logs and old CPU/GPU samples. Physical side-button sign-off, UAC lost-UP, broader UIA/rotation/multi-GPU boundaries remain unverified. Do not infer universal 0% CPU or zero memory growth from one sample. No B-3～B-6 or commit/push/tag/publication.

### Historical acceptance before these experience fixes


Latest independent quiet-desktop retest (2026-12-06): unchanged EXE/ZIP, core 6269/6269 and all 16 desktop gates freshly run serially with exit 0, no resumed prefix. Hidden idle 10s 0.00% versus prior 0.16%; strict zero observed this sample=True. Focus worker/hooks stop; physical side-button/UAC and broader coverage boundaries remain. Evidence: build/v140-validation/quiet-retest-20261206T105123+0800/artifact-integrity.json. User stated no interaction; do not infer causality from one comparison.

P2-1/P2-2, side-button/single-key/wheel-size changes and the five review fixes are locally packaged. Latest published stable remains 1.3.1. No B-3 through B-6, commit/push/tag or publication is authorized or performed.

- Core 6269/6269, desktop gates 16/16, v140 35/35, v130 288/288, v131 151/151; 56/56 scrolling pixel scenes have mean/max/changed=0. Evidence: build/v140-validation/review-20261206T091531+0800/gates-20261206T101345+0800, build/v140-validation/final-acceptance.json and artifact-integrity.json. Preserve red-core.log (11 failures) and red-v140-final.log (11/35 failures) in build/v140-validation/review-20261206T091531+0800.
- EXE 1550848 bytes, SHA-256 908cbfccd0f7570f5af80bc0c2fde2e9eaac7ea5519d29bc784bfa54326195b7; ZIP 650173 bytes, SHA-256 477465bc7a150296b9befd096f6f833c19e61f5f4e9817354a3a0835d3df06ae. Build/dist/archive EXEs match. Real config unchanged this round at bfe09d47c5182048549742c4136d23d3fbd38b162f62dad1604b4d545c948c13; do not compare this user-edited baseline with an earlier round's hash.
- FocusArbiter has separate mouse/focus anchors: mouse motion <=8px while Focus owns the lens does not take over; old focus samples within 1px never retake Mouse ownership. WinEvent location callbacks ignore OBJID_CURSOR and unrelated HWND trees. Each worker owns one CUIAutomation8/IUIAutomation2 with both timeouts set to 200ms; old CUIAutomation returned E_NOINTERFACE for this interface on this machine. Publish thread ID only after PeekMessage creates its queue; recheck UIA element PID to reject own-process elements.
- Explicit selection/slot/reset disables focus follow; restore_defaults ends peek and synchronizes focus teardown. Peek excludes focus-worker startup. No on single-key warning cancels capture and resumes registrations. Native MB_YESNO ignores Esc; tests then choose No. Fixed-size wheel zoom refreshes the floating reference: 400x300@4x -> 400x300@8x -> 500x375@10x.
- Swallowed mouse DOWN never polls GetAsyncKeyState release; matching UP is swallowed and cleanup resets hold flags. Four injected Mouse4/Mouse5 settings/cold-start cases each hold >=0.40s: presses=1, poll releases=0, then input releases=1 and closed. Manual physical hardware sign-off remains unexecuted; UAC/elevated-window lost mouse UP remains a boundary.
- Earlier review performance: idle: 0.00% CPU / 45.10MB；static: 1.93% CPU / 77.88MB；frozen: 1.16% CPU / 77.86MB；dynamic: 7.81% CPU / 78.21MB；off: 1.55% CPU / 3.19MB; dynamic 55.80fps, frozen zero repeated frames; seven budgets pass. Hidden idle 10s is 0.16%; strict zero observed for this sample=False. Preserve the prior 0.31% sample and the 34.47/45.26MB v131/v140 idle comparison: do not claim zero memory growth. Preserve CPU/GPU outliers and existing Bilinear fallback; a fallback pass is not proof every frame is <8ms. Focus tests cover the independent Win32 edit/button process, not all UIA/elevated providers.
- The first full run failed features because synthetic slider input left the live cursor on the title bar; capture delivered WM_MOUSEMOVE there and reset zoom to 1x. The unchanged product gives 7.98x with the cursor aligned. The next serial run passed gates 1-7, then v121 punctuation capture failed/hung: foreground activation alone was insufficient for its mixed injected-modifier/sent-key path. Preserve the foreground/focus/dialog captures and both failures; activate the test UI, inject both keys on the native queue with scan codes, and clean up unexpected warnings after retaining the assertion failure. The next continuation passed v121 but v130's 4x oracle captured 1280x960 instead of 400x320 because size edits had not synchronized after the preset. Wait for those edits before resizing and assert the actual aperture; retain the unchanged pixel limits. The final continuation kept 8 verified same-hash prefix gates and reran gates 9-16. Final JSON records resumed_from/resume_note and all failed attempts; this was not an uninterrupted first-attempt pass. Prior normal-mode docs/settings images remain because this review changes no layout.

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

Every standalone acceptance/performance script imports `tests/_test_profile.py` before resolving config paths; never remove this isolation. The current local package is `1.4.0`; the latest published stable release is `1.3.1`. Stage 2B adds two default-collapsed drawers (1250 advanced / 1251 hotkeys), preserving all child handles, control IDs and 0..23 hotkey indices. Tests that operate advanced/hotkey controls must reveal the drawer via `tests/_settings_ui.py` first. Do not remove hidden-control command guards to make an old harness pass. `0 fps` can be valid demand rendering: assert presented content/stage/heartbeat or animate a controlled source, not a minimum rate on a static desktop. `python tests/verify_multimonitor.py --require-pixels --bicubic` additionally covers the cubic path. Do not assume HTTRANSPARENT alone routes input across processes, or that a new DXGI token always contains changed source pixels.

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
