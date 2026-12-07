# Status


_Last updated: 2026-12-07 (v1.4.1 released: 6483 core + 61 input + 10 python; contiguous 19/19 on same-code a076abf9; final 1.4.1 manifest-only diff EXE 5a505cee.)_


<!-- maintenance-verification-20261207 -->
## v1.4.1 正式发布收口（2026-12-07）

- T-01 单活动实例与停止序、T-02 绘图表面缩容/释放、T-03 字号缓存及 Peek 发布防呆、O-04 弹窗正文等待均已补齐桌面复验；T-04 仅初始化等待有 2 秒上限，同步 join 最坏阻塞仍保留。
- 核心 6483/6483、真实输入 61/61、Python 10/10；release、package、资源检查通过。三项前置专项 + 单次连续 1→19 门禁全部退出 0（在版本升号前的同源码二进制 `a076abf9...` 上通过）；UI 2202/2202（312 精确像素零差异）、状态 3/3、v130 320/320、v131 151/151（56 滚动像素零差异）、v140 57/57、冲突 30/30、收口 60/60。
- 最终性能动态 9.77% 单核 CPU / 81.98MB / 55.87fps，7 项原预算通过。10s 隐藏空闲 0.31%（该样本严格零目标未达）；补充 30s 计时观测 0.00%；均无焦点线程/钩子残留。
- 首轮在第 17 项动态 CPU 14.06% 失败，完整保留；随后固定 ABBA 四次均通过，再另起完整流水线，未拼接前缀。历史波动原因未确认，不声称性能始终达标。
- **v1.4.1 最终发布产物**：EXE `1,572,864` 字节，SHA-256 `5a505ceeecb74e32d2f83797865e50c3cba7fed04e4b7f477fa25544c373c6b5`（`build/dist/ZIP` 内 EXE 逐字节一致）；ZIP `ScreenMagnifier-1.4.1.zip` `662,695` 字节，SHA-256 `415867f0ea1cc82622446aa3c9cf6111739d1f1742fdb493e4b56e348c99f129`。逐字节比对确认最终 EXE 与通过 19 项桌面门禁的 `a076abf99666eaf2f21ead21c12f602f663fd6b0b2e92657eed18ae30b8f1848` 仅在偏移 `1570929` 处存在 1 字节差异（`RT_MANIFEST` 中 `version="1.4.0.0"` → `version="1.4.1.0"`），编译代码段与导入表完全一致；`1.4.1` 产物已复跑 `./build.sh test`、`./build.sh package`、`check_resources.py` 与 Python 单测 10/10，未在隔离沙箱桌面重跑 19 项交互门禁。
- 27 项导入为 16 个系统 DLL + 11 个 API-set，新增 0；87 个构建/测试输入在桌面复验期间哈希不变。测试期间真实配置 SHA-256 `3ab9738eff9f23e905a7a4fabd07e7ebe4ed747db57258a7df52ba18a254fbfe` 前后不变；剪贴板 7 格式恢复校验通过。
- T-04 慢 UIA join、T-05 安全/提权桌面丢 UP、O-01 实体侧键/驱动签收仍未闭环；O-02 CPU 波动及 O-03 历史像素差继续观测。未证明全部提供方、长期无内存增长、全部 GPU 帧或所有过渡帧。
- 已升级版本至 `1.4.1`（`tools/embed_resources.py`、`tools/make_zip.py`），提交至 `main`、打 tag `v1.4.1` 并发布至 GitHub Releases；未实施 B-3～B-6。

详见 [待处理报告](V140_PENDING_ITEMS_2026-12-06.md) 与本地归档 `build/v141-validation/closeout-20261207T212140+0800/report.md`。后文 2026-12-06 的 `v1.4.0` 发布产物/验收为历史基线。

<!-- v140-final-closeout:start -->
## v1.4.0 正式发布收口（2026-12-06，Round 6 UI 优化后）

在上一轮 `607c8935...` 收口（R-01 平台原生单次原子替换、`CmdReloadConfig` 全子系统同步及审查方 8 组增量修复）基础上，本轮完成设置窗缩放/抽屉展开防花屏与性能优化、高 DPI 布局修正及按钮/卡片分布优化：

- **UI 重绘与布局修复（`src/app/control_window.h/.cpp`）**：移除 `toggle_drawer()` 中 `WM_SETREDRAW(FALSE/TRUE)` 改用单次 `DeferWindowPos` + 一次性同步重绘；`WM_SIZE` 不再强刷 `RDW_UPDATENOW` 以合并拖拽帧；新增复用 32bpp DIB `PaintSurface`（`g.Clear` 清除复用表面防止抗锯齿边缘残留）与 DPI 缓存 `GdipFontCache`；纯色主题改 `SolidBrush`、视口外卡片裁剪、布局前收敛滚动条临界高度、改用 `AdjustWindowRectExForDpi` 并计入滚动条耦合高度；`Impl::set_status_text()` 跳过未变化文本的 `SetWindowTextW` 防止无意义擦除闪动。顶部左右卡片及高级设置左右卡片等高对齐，底部操作区左 4（主动作）+ 右 2（保存设置、退出）分组，行内状态/毫秒列右对齐。
- **验收（同一未改二进制 `236d048b...`）**：核心 6483/6483 + InputThread 50/50 + Python 单测 10/10 + `check_resources` 通过；新增 Round 6 UI 实机专项 `verify_round6_ui` **2202/2202（312 精确像素 0 失败；抽屉切换均值 37.984ms/最大 67.145ms，resize 均值 23.231ms/最大 52.530ms）**、`verify_status_updates` 3/3 通过。19 项交互桌面门禁分两段全部退出 0：首轮 `gates-20261206T211838+0800` 第 1–15 项（含 v130 320/320、v131 151/151、v140 全通过）通过，第 16 项 `verify_hotkey_conflicts` 29/30 通过、1 项失败（中文 Mouse5 取消场景弹窗已弹出且状态恢复正确，但测试端采集正文仅读到 `"是(&Y) | 否(&N)"`，根因未证实、原失败完整保留）；随后同一未改产物独立补跑第 16–19 项（`rerun16-19-20261206T223205+0800`）4/4 通过（冲突 UI 30/30、性能 7/7、收口 60/60、隐藏空闲完成）。注意：19 项为同产物 1–15 + 独立补跑 16–19，不冒充单次连续 1→19。
- **产物与截图**：EXE `1,572,352` 字节，SHA-256 `236d048b1e82a7f289b89eb86e9bec317b554fc3f65b9ce0a06391119ed4ed1e`；ZIP `662,391` 字节，SHA-256 `8720e3d08a180f1f2ef817641cf06236da42d49d9bf0fa12992726e3779db8dd`；build/dist/ZIP 内 EXE 逐字节一致，manifest 1.4.0.0，87 个构建/测试输入冻结。真实配置 SHA-256 `3ab9738eff9f23e905a7a4fabd07e7ebe4ed747db57258a7df52ba18a254fbfe` 前后不变。`docs/settings.png` (`f2c1e1fa...`)、`docs/settings-dark.png` (`83c8361e...`)、`docs/settings-expanded.png` (`00464530...`) 已更新为 `236d048b...` 实机无遮挡截图。
- **性能**：`measure_perf` 动态 7.81% 单核 CPU / 69.62MB / 55.87fps（idle 0.39%/36.97MB、static 3.47%/68.64MB、frozen 1.55%/68.85MB、off 1.94%/2.40MB），7 项既有预算通过；10s 隐藏空闲 CPU 为 0.31%（未达到严格 0.00% 目标），焦点线程=0、焦点钩子=0。
- **既有边界与历史记录保留**：R-02 为真实输入总线拒收重试验证；R-07 为退化矩形纯函数覆盖，未证明所有 UIA 提供方；R-06 同步 join 最坏等待未闭环；OBS-01 历史 CPU 超预算、OBS-02 物理侧键人工签收与 UAC 丢 UP、OBS-03 上一轮状态栏第二行单次像素差异，以及上一轮 `607c8935...` 的性能对照/剪贴板夹具/截图补正记录完整保留，不将最终通过外推为普遍零 CPU/零内存增长。
- **证据**：`build/v140-validation/ui-closeout-20261206T202200+0800/`（含 `final-green-ui.log`、`green-status.log`、`serial-gates-after-dpi-fix.log`、`rerun16-19-20261206T223205+0800/report.md`）及上一轮 `build/v140-validation/final-closeout-20261206T173335+0800/report.md`。未实施 B-3～B-6；本次提交并发布 `v1.4.0` tag 与 GitHub Release。
<!-- v140-final-closeout:end -->

## v1.4.0 程序内快捷键重复冲突回修（2026-12-06，未发布）

本轮继续当前 main 未提交工作区，HEAD 保持 1fb53a3c652dcef86c5681ebf761182832106ef0；保留 P2-1/P2-2 与此前回修，未实施 B-3～B-6，未 commit/push/tag/线上发布。

- **纯逻辑与加载修复**：新增 find_hotkey_conflict、assign_hotkey_with_conflict_resolution、deduplicate_hotkeys；同动作不冲突，未绑定忽略，拒绝替换不改数组，确认后清空所有旧冲突。validate() 按索引保留首次绑定；磁盘配置清理提示独立于瞬时注册 notice，启动重注册不会覆盖，仍支持语言切换。
- **录键交互**：先检查程序内重复，原生 Yes/No 弹窗显示按键和原功能、默认“否”；拒绝时结束录键并恢复全局热键。单键重复按“重复确认→单键风险”顺序处理，两次均确认才保存；同功能同键直接结束且刷新原标签。两种模态返回后都检查捕获状态，设置窗关闭不会继续写入失效槽位。原生 MB_YESNO 没有 Cancel，Esc 不关闭该弹窗；按“否”可拒绝，不能把它写成 Esc 可取消。
- **注册防御**：InputThread 跳过后续相同 chord，仅写内部重复诊断，不调用 RegisterHotKey、不加入 out_conflicts 或低级钩子表；键盘/右键/中键/Mouse4/Mouse5/HoldToPeek 均覆盖，真实外部占用仍正常报告。
- **TDD 与验收**：原 validate 行为红灯 8/6296 → 核心 6424/6424；真实输入线程红灯 24/37 → 37/37；中英 UI 红灯 30/30 失败 → 30/30 通过。缺失 API 的编译红灯另行保留，不冒充运行期断言。正式 test→release→package→resources 均退出 0；原 16 门禁加新增冲突专项，共 17/17 从头串行同哈希门禁退出 0，无接续前缀。v130 320/320、v131 151/151、v140 57/57；32 布局场景与 56 滚动像素场景通过，mean/max/changed=0、无跳过。
- **产物与配置**：EXE 1,558,528 字节，SHA-256 b7d5c4d6ca3042802f48409a9db83c42d2ca77aa19cb6513d9ba6b4ea3823887；ZIP 654,295 字节，SHA-256 a39a414504ddaf2e61364ff0cd2a6718ad9e76ac6380971f728c4323449bdc9b。build/dist/ZIP 内 EXE 逐字节一致，manifest 1.4.0.0。直接导入 27 项、本轮新增 0，无新第三方产品依赖。真实配置本轮前后 SHA-256 均为 b2e75d656468d5ed5767effbe169f56ba8f6b7f75e61f92e21d5096ce475f562（本轮开始前已有用户修改，以本轮实际基线为准）。
- **性能与边界**：动态 7.03% 单核 CPU / 67.06MB / 55.84fps，冻结重复呈现 0，原七项预算通过。独立隐藏空闲 10.000398 秒：0.16%，本次未达到严格 0.00%；FocusTracker 1→0、hooks→0。Windows 注入/原生消息测试不替代物理侧键人工签收，未解决吞 DOWN 后 UAC 丢 UP 风险，未扩展所有 UIA 提供方/90°/180°/物理多 GPU 覆盖，不声称内存零增长或所有 GPU 帧 <8ms。保留所有历史与失败样本。
- **证据**：build/v140-validation/hotkey-conflicts-20261206T142241+0800/report.md、final-acceptance.json、artifact-integrity.json；附红绿日志、最终中英弹窗截图、夹具修正和本轮增量补丁。设置窗永久布局未变，原三张正常模式产品图保留。
- **失败与验证边界**：首轮 runtime 因旧脚本未处理新增重复确认，19/22，更新为显式确认并增加原功能解绑断言后 22/22；次轮末动态 CPU 11.33% 超过原 <10% 预算。其后交错对照：旧版动态 CPU 7.03/7.42/9.37%，新版 7.03/7.03/10.16%；新版另有一次冻结 CPU 4.29% 超过原 <3% 预算。第三轮在冲突专项 19/30：11 项因保存完成后立即读取原生 EDIT，早于下一次事件泵刷新；同一未改动 EXE 的定点探针确认标签在 92.676/98.484/117.495ms 刷新。测试改为在原有 3s 提交预算内同时等待配置与两个正确标签，定点 30/30；未改产品代码或放宽预算。所有样本和非零退出码保留，未用中位数替代正式门禁；未证明性能始终达标，也未对孤立超预算样本做因果归因。最终清单为另一次从第 1 项开始的完整门禁，不拼接前缀。中英模态/提示补测 6/6：启动提示热切换、重复框原生 Esc 行为、在第二个风险框中关闭设置窗后无失效提交且全局热键恢复。

## v1.4.0 真机体验反馈回修与交互增强（2026-12-06，未发布）

本轮在 `1fb53a3` 之上的未提交 v1.4.0 工作区增量完成；保留 P2-1/P2-2 和上一轮五项回修，不实施 B-3～B-6，未 commit/push/tag/线上发布。

- **侧键录制**：复用设置窗消息循环，在 TranslateMessage/DispatchMessage 前捕获整个 HWND 子树的右键/中键/侧键 DOWN 与 DBLCLK；保留 EDIT 的 SendMessage 路径。视觉圆角框内边距可左键激活录键，空白左键取消；XBUTTON 严格区分 1/2，并返回 TRUE。Mouse4/Mouse5 的父窗、相邻 STATIC、EDIT DOWN/DBLCLK、父窗 DBLCLK 和内边距共 12 项通过。
- **滚轮尺寸策略**：保尺寸开关在全部模式生效；关闭时固定选区仍适配选区，浮窗仍以 70% 工作区封顶，固定窗跟随复用整数基准比例算法、以当前单屏工作区 100% 封顶并保护 120px 下限。鼠标单开、焦点单开、双跟随均实测 400×300@4× → 500×375@5× → 400×300@4×；保尺寸时宽高不变。进入跟随、手动改尺寸/拖边/适配、保尺寸滚轮后刷新基准；快捷键/预设/滑块仍沿用原固定窗契约，v110/v120 全过。
- **穿透反馈**：原 ID 1200 改为「切换鼠标穿透 / Toggle pass-through」，同一行新增 ID 1235；PassThrough 与 EdgeArmed 按钮高亮，分别显示「已穿透 / Active」「已穿透 · 待唤回 / Edge armed」，其它状态显示「未穿透 / Off」。中英热切换与真实边缘停靠状态通过。
- **尺寸与消息边界补测 11/11**：三种固定窗跟随组合在 2560×1380 工作区均实测 1000×750@4× → 1840×1380@10×（等比封顶）→ 1000×750@4×。手动尺寸、保尺寸滚轮后刷新基准，以及鼠标跟随/双跟随下键盘缩放后接续滚轮通过；未知 XBUTTON 不误记 Mouse5，右键/中键双击录入正确。见 supplemental.json。
- **关闭行为**：新增 `close_to_tray=true` 及 ID 1234「关闭窗口时最小化到托盘」，旧配置缺省保持默认。WM_CLOSE 先取消录键；开启则隐藏且每进程首次请求原生托盘气泡，关闭则正常退出 0。录键中关闭后全局 Peek 热键仍可用。恢复默认沿用 AppConfig 默认 true。
- **TDD 与异常留档**：核心旧实现 4/6284 失败 → 6284/6284；桌面旧 EXE 专项 19/23 失败 → 23/23，全量 v140 最终 57/57。所有红灯、夹具修正和首轮 Peek 跟随断言单次失败保留；定点探针旧/新版都跟随，套件现固定独立鼠标起点并记录目标/实际/状态，未改原 2 秒/2px 阈值，不归因于用户操作。见 `build/v140-validation/experience-20261206T114204+0800/fixture-corrections.md`。
- **同哈希验收**：test → release → package → resources 全部退出 0；16/16 门禁从头串行退出 0，无接续前缀。核心 6284/6284，v130 320/320，v131 151/151，v140 57/57；56 个滚动像素场景 mean=0.00 / max=0 / changed=0，无跳过。
- **正常模式 UI**：MAG_DIAG 未设置、APPDATA 隔离，刷新 26 张正常图与三张 docs/settings*.png。四主题×中英×125%/150% DPI×折叠/展开的 32 场景检查全控件可达、无重叠、文本完整，包含穿透状态最长中英文文案；原主按钮/底线/副屏 1:1 绘制门禁通过。14 个正常状态栏场景均在 75px 内（最长实测 60px）。
- **产物**：EXE 1,556,480 字节，SHA-256 `bf817d24755fd26d9609e87ade914668bbfebceda39355c608aacc3527751649`；ZIP 652,806 字节，SHA-256 `652fcd263f3a6071c5581da967c5a95e100aa5d54edbfb42be25635eec884a31`。build/dist/ZIP 内 EXE 逐字节一致。直接导入仍为 27 项（16 Windows DLL + 11 API-set），本轮新增 0；相对 v1.3.1 的 ole32.dll/OLEAUT32.dll 保留。
- **配置与性能**：真实配置前后 SHA-256 `d6f6bbe6a142f435b03c00d0680e25f6ee3a9dcee056ba40f28cdfb7505c1a8c`，本轮开始前已由用户改过，以本轮基线核验，未覆盖旧配置。动态 6.25% 单核 CPU / 79.29MB / 55.87fps，冻结重复呈现 0，原七项预算通过。独立隐藏空闲为 2 秒稳定 + 10 秒测量，CPU 0.16%；FocusTracker 1→0、hooks→0；本次未达到严格 0.00%，不以常规性能预算通过替代该目标。此前 0.00%/0.16%/0.31% 和所有慢样本仍保留。
- **验证边界**：自动化为 Windows 注入/原生消息，未代替物理 Mouse4/Mouse5 人工签收；吞 DOWN 后 UAC/提权桌面丢 UP 风险未消除，未证明所有 UIA 提供方兼容；未新增 90°/180° 或物理多 GPU 覆盖，不声称内存零增长或每帧 GPU <8ms。Windows 通知策略可能抑制托盘气泡的实际展示。
- **证据**：`build/v140-validation/experience-20261206T114204+0800/report.md`、`final-acceptance.json`、`artifact-integrity.json`；根目录验证清单指向本轮，原清单和旧产物已保存在 before-artifacts/。


## v1.4.0 静置桌面独立全量复测（2026-12-06）

- 用户表示本轮不操作鼠标或桌面；脚本按原流程自行注入输入/切换窗口。未独立认证不存在任何物理输入；不将单次对照等同于因果归因。
- 未改产品源码、测试阈值或重新打包，EXE/ZIP 与前轮冻结哈希一致；核心 6269/6269、独立资源检查通过。全部 16 项门禁从头串行执行并退出 0，无接续旧通过项；v130 288/288、v131 151/151、v140 35/35，56 个滚动像素场景 mean/max/changed 全为 0。
- 隐藏空闲沿用相同 2 秒稳定 + 10 秒测量流程：前轮 0.16%，本次 0.00%；本次样本达到 0.00%，不代表所有运行均为零，也不能单次对照断言前轮开销由用户操作造成。FocusTracker 线程 1→0、hooks→0，设置窗与放大窗均隐藏。
- 动态 6.64% 单核 CPU / 78.83MB / 55.90fps，冻结重复呈现 0，原七项预算通过。所有样本完整保留，未择优丢弃本轮结果。
- Mouse4/Mouse5 设置录键保存与冷启动四路径通过，每次可见 ≥0.40s，held=True/presses=1/poll_releases=0；释放后 input_releases=1/poll_releases=0 并关闭，固定选区/配置无污染。仍是注入测试，物理侧键人工签收和 UAC 丢 UP 风险未消除；UIA/旋转/物理多 GPU/内存零增长/GPU 所有帧低于 8ms 的覆盖边界不变。
- EXE 1,550,848 字节，SHA-256 `908cbfccd0f7570f5af80bc0c2fde2e9eaac7ea5519d29bc784bfa54326195b7`；ZIP 650,173 字节，SHA-256 `477465bc7a150296b9befd096f6f833c19e61f5f4e9817354a3a0835d3df06ae`。build/dist/ZIP 内 EXE 逐字节一致；真实配置前后 SHA-256 `bfe09d47c5182048549742c4136d23d3fbd38b162f62dad1604b4d545c948c13`，HEAD 保持 1fb53a3，无测试放大镜进程残留。未 commit/push/tag/发布。
- 证据：`build/v140-validation/quiet-retest-20261206T105123+0800/final-acceptance.json`、`build/v140-validation/quiet-retest-20261206T105123+0800/artifact-integrity.json`、`build/v140-validation/quiet-retest-20261206T105123+0800/hidden-idle/measurement.json`；原审查清单已保存在本轮 before/，原红灯、失败和历史 CPU 样本继续保留。

## v1.4.0 五项代码审查回修：同哈希全量复验（2026-12-06，未发布）

- **范围与五项修复**：保留当前 main/HEAD `1fb53a3` 上全部已有功能与未提交改动；未实施 B-3～B-6；本次提交并发布 `v1.4.0` tag 与 GitHub Release。
  1. **高-1**（src/core/magnification_controller.h/.cpp、src/platform/focus_tracker.h/.cpp、src/app/app_host.cpp）：FocusArbiter 分离鼠标与焦点锚点，8px 死区累计位移、首次显式锚定、旧焦点或 1px 微抖不抢回；开启双跟随先读取真实鼠标位置。FocusTracker 过滤 OBJID_CURSOR 与非前台子树的位置事件，消息队列建立后才发布 thread_id；每线程复用一个系统 CUIAutomation8/IUIAutomation2，Connection/TransactionTimeout 均设置为 200ms，退出统一 Release/Unhook/CoUninitialize；UIA 元素 PID 再过滤自身进程。本机旧 CUIAutomation 查询 IUIAutomation2 返回 E_NOINTERFACE，因此使用 Windows 10/11 内置 CUIAutomation8，未增加依赖。
  2. **高-2**（src/app/app_host.cpp）：恢复默认清理临时 peek 并同步停止焦点线程；显式框选/召回/重置固定选区关闭 follow_focus；停止后仲裁与当前焦点样本复位，focus_thread/focus_hooks 归零，累计采样计数保留。
  3. **中-3**（src/app/control_window.cpp）：单键风险告警回答非 Yes 时调用 cancel_chord_capture，恢复原绑定展示与全局注册。原生 MB_YESNO 的 Esc 保持弹窗打开，并不会关闭；回归验证 Esc 后再点 No 能正常取消。
  4. **中-4**（src/app/app_host.cpp）：保尺寸滚轮缩放更新浮窗逻辑基准，接续键盘缩放实测 `400×300 @4× → 400×300 @8× → 500×375 @10×`，不再跳到 1000×750。
  5. **低-5**（src/app/app_host.cpp）：sync_focus_tracker 排除 peek_active，临时 peek 不启动多余焦点线程或钩子，配置 follow_focus 原值保留。
- **红灯 → 绿灯**：`build/v140-validation/review-20261206T091531+0800/red-core.log` 为 6269 项中 11 项失败；`build/v140-validation/review-20261206T091531+0800/red-v140-final.log` 对保存的旧 EXE 为 35 项中 11 项失败。修复后 `./build.sh test` **6269/6269**，最终 v140 **35/35**，v130 **288/288**，v131 **151/151**；v131 全部 56 个滚动像素场景 mean=0.00/max=0/changed=0，0 跳过。旧 EXE/源文件、初稿与校正后的红灯均保留在 `build/v140-validation/review-20261206T091531+0800`。
- **门禁与失败留档**：test → release → package → 独立资源检查全部退出 0；最终 **16/16** 门禁以同一冻结 EXE/ZIP 串行执行并退出 0，清单 `build/v140-validation/review-20261206T091531+0800/gates-20261206T101345+0800`。首次 features 滑块失败留档：真实光标留在标题栏时，合成按下触发捕获后的 WM_MOUSEMOVE 将倍率拉到 1×；两组对照均复现。仅夹具对齐光标后实测 7.98×，原容差不变。其后前 7 项通过，v121 因前台/混合修饰键注入路径失败停滞；激活仍失败的原窗口/焦点/弹窗快照保留。夹具把 Ctrl 与主键统一按原生队列注入并提供扫描码，7 个标点断言转绿；异常告警会记录失败后清理。下一次 v130 的 4× 像素失败截图实际为 1280×960，并非所需 400×320；待预设变化同步到尺寸 EDIT 后再写入新值，新增两项 aperture 实测断言，不改变原像素阈值。最终保留同哈希且日志哈希未变的前 8 项，并从失败门禁向后重跑；resumed_from/resume_note 与各次失败清单记录接续过程，**不是未中断的首次全绿**。
- **Mouse4/Mouse5**：两种侧键各自的 1124 录键保存与冷启动四路径均持续显示 ≥0.40s；每次按住 `peek_held=True / presses=1 / poll_releases=0`，松开 `input_releases=1 / poll_releases=0` 并关闭，固定选区、槽位、follow_cursor、窗口位置无污染。它们是 Windows 注入输入/原生消息，不是物理侧键人工硬件签收。
- **最终产物**：EXE **1,550,848 字节**，SHA-256 `908cbfccd0f7570f5af80bc0c2fde2e9eaac7ea5519d29bc784bfa54326195b7`；ZIP **650,173 字节**，SHA-256 `477465bc7a150296b9befd096f6f833c19e61f5f4e9817354a3a0835d3df06ae`。build/dist/ZIP 内 EXE 逐字节一致，manifest 1.4.0.0 与 7 组图标通过。导入总数 27；本轮新增 DLL 导入 **0**，相对 v1.3.1 仍仅新增 `OLEAUT32.dll`, `ole32.dll`，全部为 Windows 系统组件。门禁清单与审计为 `build/v140-validation/final-acceptance.json` / `build/v140-validation/artifact-integrity.json`，本轮也有独立副本。
- **多屏像素实测**：Point 副屏与接缝左/右/全幅均为 0.00；Bicubic 用例副屏实际 Bicubic，误差 0.46，接缝实际走既有 Bilinear 安全降级，左/右/全幅误差 0.87/0.78/1.34，均小于原阈值 2；不宣称接缝仍是 Bicubic。
- **性能与保护**：idle: 0.00% CPU / 45.10MB；static: 1.93% CPU / 77.88MB；frozen: 1.16% CPU / 77.86MB；dynamic: 7.81% CPU / 78.21MB；off: 1.55% CPU / 3.19MB；动态 **55.80fps**，冻结 0 重复帧，原七项预算通过。10 秒隐藏空闲样本为 0.16%，严格 0.00% 目标仍未达，FocusTracker 线程 1→0、hooks→0，设置窗/放大窗均隐藏；原始样本 `build/v140-validation/review-20261206T091531+0800/hidden-idle/measurement.json`。真实配置 SHA-256 本轮前后均为 `bfe09d47c5182048549742c4136d23d3fbd38b162f62dad1604b4d545c948c13`（与前轮历史配置不同，以本轮开始值为准）。
- **文档同步与未覆盖边界**：D-5 的单键和鼠标异步轮询描述、P2-1/P2-2 总表文件与未达边界、连续更新日志表格已修正；README 与包内统一「滚轮缩放保持窗口大小」；CLAUDE 明确本地 1.4.0/线上正式 1.3.1。设置窗布局未改，沿用前轮三张正常产品图；本轮 v130/v131 重跑实际布局/绘制/滚动。仍不宣称物理侧键人工签收、所有 UIA 提供方或 Admin/UAC 均兼容、内存零增长、每帧 GPU <8ms；旧失败、历史 CPU/GPU 波动与前轮 0.31% 样本保留。吞鼠标 DOWN 后 UAC/提权切窗丢 UP 的边界未消除；没有新增 90°/180° 全方向或物理多 GPU 测试。


## v1.4.0 侧键与交互补修：本地包已刷新，严格零 CPU 目标未达（2026-12-05，未发布）

- **范围与复用五问**：保留 `1fb53a3` 上的 P2-1/P2-2，补修侧键、单键录入与滚轮尺寸策略。①复用平台 Win32 低级钩子/RegisterHotKey/MessageBox/原生 EDIT 与 Tooltip/COM 与 WinEvent；②复用本地 InputThread、录键/配置/i18n、step_factor、跟随定位与测试窗口激活辅助函数；③现有依赖已足够；④原生及本地两层命中，不引入第三方 GUI/UIA 包；⑤不另建组件库或服务，FocusTracker 只封装系统 COM/WinEvent 与值事件总线。B-3～B-6 未实施；未 commit/push/tag/线上发布。
- **侧键根因与修复**：WH_MOUSE_LL 吞 DOWN → GetAsyncKeyState 无法可靠观察按住 → 16ms 误发 Released → 与 UI 30ms 批处理的 Pressed 抵消 → 侧键看似无法开启。`peek_poll_release_` 只对未吞键键盘/WM_HOTKEY 置真；吞键鼠标路径禁用异步释放轮询，清理同步复位。严格解析 XBUTTON1/2，匹配 UP 释放并吞掉，避免底层后退/前进或右键副作用。鼠标路径不再声称具有基于 GetAsyncKeyState 的丢失 KEYUP 兜底；重绑、取消注册及停止仍清理临时态。
- **单键与滚轮选项**：普通字母、数字、功能键可不带 Ctrl/Alt，录键后原生双语 Yes/No 风险框确认才保存（默认否）；Esc 取消，裸 Backspace/Delete 解绑，单独修饰键不完成录入。交互卡 ID 1233「滚轮缩放保持窗口大小 / Keep window size on wheel zoom」及 Tooltip 已接入，`wheel_zoom_keep_window_size=false` 保留原默认；开启只影响滚轮入口，预设/快捷键仍用原尺寸策略。实测 `640×480@4× → 5×`：开启后仍 `640×480`，关闭为 `800×600`。仓库 README 和包内 UTF-8 README.txt 已同步。
- **核心与红绿证据**：`./build.sh test` **6242/6242**；release/package/独立资源检查均退出 0，日志 `build/v140-validation/final-build-docsync-20261205/`。初轮 `tdd-red-baseline.log` 是基线缺少新增 API 的编译红灯；扩展旧二进制回归失败保存在 `mouse-red-before-fix/`，其中缺少新诊断的断言不能冒充物理鼠标故障复现。原始失败均保留，不计为通过。
- **Mouse4/Mouse5 四路径**：最终 v140 **24/24**，覆盖设置录键框 1124 录入/保存与冷启动配置。四场景均可见持续 **≥0.40s**；按住时 `peek_held=true / peek_presses=1 / peek_poll_releases=0`，松开后 `peek_input_releases=1 / peek_poll_releases=0` 并关闭，固定选区、槽位、follow_cursor 与窗口位置未污染。证据 `build/v140-validation/rerun-20261205T222219+0800/v140-final/verify_v140.json`。这些是 Windows 注入 XBUTTON 输入经低级钩子的自动回归，以及录键框的 WM_XBUTTONDOWN 消息路径，**不是人工物理鼠标硬件签收**。
- **同一最终产物门禁**：2026-12-05T22:22:19.492+08:00 至 2026-12-05T22:54:45.226+08:00 串行 **16/16** 退出 0；`build/v140-validation/review-20261206T091531+0800/before/build/v140-validation/final-acceptance.json` 每项记录相同最终 EXE/ZIP 哈希；各项均实际执行，中断后续跑仍校验同一冻结哈希，失败记录保留。涵盖 package/features/visual、Point/Bicubic 多屏、v110/v120/v121/v130/v131/v140、picker/runtime/stress/rotation/measure_perf。v130 **286/286**、v131 **151/151**、v140 **24/24**；上述版本专项 0 跳过。v131 **56/56** 滚动像素场景严格 `mean=0.00 / max=0 / changed=0`。
- **产物与导入**：EXE **1,550,848 字节**，SHA-256 `f76c9422fb3f313b827d3d90684f6573e968fbb9618f17c82da6066c988dc421`；ZIP **649,920 字节**，SHA-256 `950aa5007db0349254734bb724c3d0ab74590462e2d0ea7a8cf5f59145faff68`。build/dist/ZIP 内 EXE 逐字节一致，manifest `1.4.0.0`、7 组图标通过。直接导入 **27 项：16 个 Windows DLL + 11 个 API-set**；相对 v1.3.1 新增 `OLEAUT32.dll`、`ole32.dll`，无第三方 DLL；UI Automation 通过系统 COM 获取。完整清单、日志哈希与字节一致性见 `build/v140-validation/review-20261206T091531+0800/before/build/v140-validation/artifact-integrity.json`。
- **性能与配置**：idle: 1.94% CPU / 45.31MB；static: 0.39% CPU / 78.52MB；frozen: 0.39% CPU / 78.55MB；dynamic: 8.98% CPU / 78.79MB；off: 0.78% CPU / 3.31MB；dynamic **56.15fps**，frozen **0 重复帧**，7 项预算均通过；CPU 为单逻辑核心百分比。真实用户配置本轮前后 SHA-256 均为 `36e7c84084ab8b90ba051ddb9c6d5a0259c36bdadb04415569a2468f24c10d6c`，这不替代历史轮次的配置恢复记录。保留历史 dynamic 11.33% 及其他慢样本，不宣称所有运行都低于预算或已有普遍性能提升。
- **正常产品图与 UI**：`MAG_DIAG` 未设置、隔离 APPDATA，刷新 **26** 张正常模式图、三张 `docs/settings*.png`；清单 `build/v140-validation/final-ui-20261205/ui-review/review-capture-manifest.json` 绑定最终 EXE。**14** 个中英状态场景（含焦点单开/双跟随）均在 75px 行内。v130 覆盖四主题×中英×125%/150% 字体、主按钮、分隔线与副屏绘制。首轮 features 的失败图实际为其他前台窗口，失败图及日志保留；复用已有激活函数并明确本测试窗口层级后通过，未放宽像素阈值。
- **滤镜与覆盖边界**：MAG_DIAG 的 `active_filter` 来自实际绘制帧，历史 `filter_downgraded` 不能代表当前滤镜；隐藏设置窗不更新诊断，像素测试保持诊断可见且避开源区。原有安全策略可能把 Bicubic 降为 Bilinear，独立像素参考按实绘滤镜选择，阈值不变。v130 GPU 条件为低于 8ms **或**安全降级已生效，并保存原始慢数据；通过降级场景不代表每帧均低于 8ms。焦点覆盖当前独立 Win32 文本/按钮测试进程，不外推所有 UIA 提供方或提权/UAC 桌面；未新增 90°/180° 全方向或物理多 GPU 验证。

- **必须保留的未达值与复测过程**：FocusTracker 已实测从 1 线程降为 0、放大镜与设置窗均隐藏；独立 10 秒空闲样本为 **0.31% CPU**，**未达到严格 0.00%**，不能用通过常规预算门禁代替此目标。受控同场景单次 v1.3.1/v1.4.0 空闲工作集为 **34.47/45.26MB**，均小于 50MB，但不声称内存完全无增加。runtime 未受控场景曾为 **14.06% / 12.19%**，原始失败留档；复用 measure_perf 的桌面背景仅限制资源采样阶段，10% 阈值不变，录键阶段移除背景并复用既有窗口激活函数。最终清单接续本轮同一冻结哈希的前 12 个已实跑通过门禁，runtime 重跑后继续最后 3 项；原始 gate-progress 与失败 attempt 保留，详见 resumed_from/resume_note 字段。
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
