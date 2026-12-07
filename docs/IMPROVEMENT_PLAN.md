# 屏幕放大镜改进计划（v1.2.0 之后）


> **文档性质**：本文件是随修复与迭代持续更新的**活文档（Living Plan）**，供方案确认及后续在 Codex 中逐项推进使用。  
> **当前状态**：`v1.4.1` 已完成代码加固与验收发布（最终 EXE `5a505cee…` / ZIP `415867f0…`，与通过三项前置及连续 1→19 桌面门禁的同源码二进制 `a076abf9…` 仅存在 1 字节 `RT_MANIFEST` 版本号差异；核心 6483 + 输入 61 + Python 10 + UI 2202 全通过）。首轮性能失败、10s 隐藏空闲 0.31% 与 30s 0.00% 及保留边界详见第九节。
> **最后更新**：2026-12-07

---

## 更新规范（执行必读）

- **状态标记约定**：
  - `[ ]` 待办（未开始）
  - `[~]` 进行中
  - `[x]` 已完成（**必须**附改动文件、实测验证命令与结果）
  - `[?]` 待确认设计决策
  - `[-]` 暂缓 / 明确不做
- **严禁假完成**：任何未在真实桌面或单测中实跑验证的项，不得标为 `[x]`；若处于隔离桌面（如 `exebox-...`）无法跑像素/光标验收，须显式注明“待活动桌面复测”。
- **配置保护红线**：任何自动化验证脚本必须使用独立隔离的 `APPDATA` 目录，严禁在无保护状态下覆盖用户真实的 `%APPDATA%\Magnifier\config.json`。
- **同步更新**：每完成一个条目，必须同步更新本文档的**进度总表**、对应**条目详情**及文末**更新日志**。

---

## 一、版本排期与进度总表

| ID | 归属阶段 | 事项 | 状态 | 涉及核心文件 |
|---|---|---|---|---|
| `D-1` | 方案确认 | 浮窗随动模式下缩放倍率时的窗口尺寸策略（已拍板：同比例缩放 + 单屏工作区上限） | `[x]` | 见 `P1-0` |
| `D-2` | 方案确认 | v1.3.0 设置窗减负布局形态（已拍板：常用主区 + 可折叠高级抽屉 + 路线 A 视觉重构） | `[x]` | 见 `P1-1` |
| `D-3` | 方案确认 | v1.3.0 放大窗滚轮缩放触发手势（已拍板：用户可自行设置） | `[x]` | 见 `P1-3` |
| `D-4` | 方案确认 | 路线 A 视觉主题风格选定（已拍板：风格 3 极简骨架 + 默认极简暖白 + 可选 Fluent 浅/深/跟随系统） | `[x]` | 见 `P1-1` |
| `D-5` | 方案确认 | `B-2` 按住临时放大触发策略（已拍板：仅关闭态临时开启并默认跟随鼠标，松开自动关闭复原，开启态不误关） | `[x]` | 见 `P2-1` |
| `D-6` | 方案确认 | `B-1` 跟随键盘焦点/插入点与「跟随鼠标」关系（已拍板：独立开关可共存，最近活跃者胜出） | `[x]` | 见 `P2-2` |
| `P0-1` | **v1.2.1** | 修复矩形边框与冻结琥珀边框实际不可见（HLSL 真内描边） | `[x]` | `src/render/render_service.cpp` |
| `P0-2` | **v1.2.1** | 修复拖拽放大窗边缘缩放双写 `SetWindowPos` 与比例锁冲突 | `[x]` | `src/app/overlay_window.cpp`, `src/app/app_host.cpp`, `src/core/magnification_controller.*` |
| `P0-3` | **v1.2.1** | 关闭态（`Off`）置灰「冻结画面 / 复制画面」或统一反馈 | `[x]` | `src/app/control_window.cpp`, `src/app/app_host.cpp`, `src/core/i18n.h` |
| `P0-4` | **v1.2.1** | 快捷键友好展示（替换 `OemPlus`/`OemMinus` 等枚举名） | `[x]` | `src/core/config.cpp`, `src/app/control_window.cpp` |
| `P0-5` | **v1.2.1** | 托盘单击唤起设置、`TaskbarCreated` 自愈与单实例置前唤醒 | `[x]` | `src/platform/tray.*`, `src/app/main.cpp`, `src/app/app_host.cpp` |
| `P1-0` | **v1.3.0 (2A)** | 浮窗随动按当前尺寸同比例缩放 + 单屏工作区比例上限（落地 `D-1`） | `[x]` | `src/core/types.h`, `src/core/magnification_controller.*`, `src/app/app_host.*` |
| `P1-3` | **v1.3.0 (2A)** | 放大窗直接操作闭环（可配置滚轮缩放 `D-3`、源区平移、右键菜单增强） | `[x]` | `src/core/config.*`, `src/app/overlay_window.*`, `src/app/app_host.*`, `src/platform/tray.*` |
| `P1-4` | **v1.3.0 (2A)** | 静止画面与冻结态按需渲染降频节能 | `[x]` | `src/capture/capture.h`, `src/capture/dxgi_capture.cpp`, `src/render/render_service.*` |
| `P1-5` | **v1.3.0 (2A)** | 真正的高质量 Bicubic 着色器（替换 5 点微模糊） | `[x]` | `src/render/render_service.cpp` |
| `P1-1` | **v1.3.0 (2B)** | 设置窗信息架构与四主题重构（落实 `D-2`/`D-4`，含三项审图回修） | `[x]` | `src/core/config.*`, `src/app/ui_draw.*`, `src/app/control_window.*`, `src/app/app_host.cpp`, `src/core/i18n.h` |
| `P1-2` | **v1.3.0 (2B)** | 行为说明与非侵入式提示（原生 Tooltip + 槽位预览 + 状态栏场景短提示） | `[x]` | `src/app/control_window.*`, `src/core/i18n.h` |
| `P0-6` | **v1.3.1** | 修复设置窗滚动时子控件 `BitBlt` 脏搬移与未重绘导致的花屏残影 | `[x]` | `src/app/control_window.cpp`, `tests/verify_v131.py`, 两个版本脚本 |
| `P2-1` | **v1.4.0 (A)** | 按住临时放大（Hold-to-Peek，落实 `B-2` / `D-5`，追加热键索引 `24`） （物理侧键待人工硬件签收；隐藏空闲静置复测 0.00%，历史 0.16%/0.31%；边界见第九节）| `[x]` | `src/core/events.*`, `src/core/config.*`, `src/core/i18n.h`, `src/core/magnification_controller.*`, `src/platform/input.*`, `src/app/app_host.*`, `src/app/control_window.*`, `src/render/render_service.*`, `tests/test_core.cpp`, `tests/verify_v140.py` |
| `P2-2` | **v1.4.0 (B)** | 跟随键盘焦点 / 文本插入点（落实 `B-1` / `D-6`，独立线程三层探测） （隐藏空闲静置复测 0.00%，严格零目标按第九节样本实测；UIA/提权覆盖有限）| `[x]` | `src/platform/focus_tracker.*`, `src/core/events.h`, `src/core/config.*`, `src/core/i18n.h`, `src/core/magnification_controller.*`, `src/app/app_host.*`, `src/app/control_window.*`, `src/render/render_service.*`, `build.sh`, `tests/test_core.cpp`, `tests/verify_v140.py` |
| `T-01` | **v1.4.1** | 输入线程单活动实例与停止序；完整复验通过 | `[x]` | src/platform/input.*、tests/test_input_hotkeys.cpp |
| `T-02` | **v1.4.1** | 绘图表面缩容及隐藏/最小化释放；完整复验通过 | `[x]` | src/app/control_window.cpp |
| `T-03` | **v1.4.1** | 字号缓存键及 Peek 满载按下防呆；完整复验通过 | `[x]` | src/app/control_window.cpp、src/platform/input.* |
| `O-04` | **v1.4.1** | 弹窗正文采集同步与连续 19 项门禁；完整复验通过 | `[x]` | tests/verify_hotkey_conflicts.py、build/v141-validation/ |
| `B-3` | 归档/不做 | 中心像素坐标与取色（HEX/RGB 一键复制） | `[-]` | — |
| `B-4` | 归档/不做 | 放大画面直接保存为 PNG（基于系统内置 WIC） | `[-]` | — |
| `B-5` | 归档/不做 | HDR 显示器色彩适配（`DuplicateOutput1` + 色调映射） | `[-]` | — |
| `B-6` | 归档/不做 | 色彩滤镜切换全局快捷键 | `[-]` | — |

---

## 二、已拍板的设计决策（D-1 ～ D-6）

### `[x]` D-1：浮窗随动（Floating Lens）缩放时的窗口尺寸策略
- **最终决定**：**按当前浮窗尺寸同比例缩放，并施加单屏工作区比例上限**（归入 `P1-0` 实施）。
- **历史上下文**：v1.2.0 保留了“固定窗跟随鼠标时缩放不改窗口尺寸”的 v1.1 约定，并修复了“浮窗随动下改倍率时窗口随倍率自动调整大小”；但原实现直接调用 `fit_output_to_selection(selection_->current())`，导致用户把浮窗手动调小（如 `400×300`）后再缩放时，窗口突然跳回 `selection_bounds × factor`（如 `1600×1200`）。
- **落地细则**：
  1. 维护浮窗逻辑基准 `(floating_ref_size_px, floating_ref_factor_q16)`，防止连续缩放四舍五入漂移或撞上限后降回倍率被永久压扁；
  2. 进入浮窗随动或用户主动改窗口大小（拖边 / 大小滑块 / 宽高输入框 / `Ctrl+Alt+方向键` / 「适配选区」）时，刷新该基准；
  3. 浮窗随动下改变倍率到 `new_factor` 时，用 `int64` 计算目标尺寸 `round(ref_size * new_factor / ref_factor)`；
  4. 按光标所在显示器（回退主屏）`work_rect_px` 的 **`70%`** 作为单屏上限（下限不低于 `kMinOutputEdgePx = 120`）；若任一轴超限，按同一缩小系数**等比夹紧**，保持长宽比并留出光标避让空间；
  5. 固定选区模式继续按适配选区处理。v1.4.0 真机反馈增量更新：固定窗跟随的快捷键/预设/滑块保持尺寸，滚轮在未勾选保尺寸时复用整数逻辑基准等比缩放，以单屏工作区 100% 封顶、120px 下限；勾选保尺寸后所有模式仅改倍率。浮窗随动默认 70% 工作区上限不变。

### `[x]` D-2：v1.3.0 设置窗减负的界面形态
- **最终决定**：**可折叠分区（常用主区默认展开 + 高级区与快捷键区默认折叠）**（归入 `P1-1` 实施）。
- **落地细则**：
  1. **常用主区（2 列，默认展开）**：
     - 左列：`放大倍率`（滑块 + 4 预设按钮 + 带小标签的预设值输入框） + `选区形状`（4 形状 + 1–4 槽位 + 保存选区 + 圆角滑块）；
     - 右列：`放大窗口`（宽高 + 应用 + 大小滑块 + 适配选区/保持比例 + 不透明度） + `交互`（立即穿透 + 跟随鼠标 + 浮窗随动 + 滚轮缩放策略 `D-3` + 边缘唤回）。
     - 默认折叠态窗体自然尺寸从 3 列 `1315×990` 收敛为 2 列紧凑尺寸（约 `~880×700` @ 125% DPI），打开清爽且 1080p/高 DPI 下仍一屏容纳。
  2. **2 个可折叠高级抽屉（默认收起，带 GDI+ 自绘展开/收起栏与状态摘要）**：
     - **抽屉 1（固定控件 ID `kIdToggleAdvanced = 1250`）**：`▸ 高级设置（渲染、滤镜与启动）` — 展开后以 2 列并排显示「渲染与外观」卡 + 「启动与兼容」卡（含开机自启、启动即穿透、启动最小化、严格兼容模式）；折叠栏右侧可显示简短摘要（如 `自动 · 60fps · 正常`）。
     - **抽屉 2（固定控件 ID `kIdToggleHotkeys = 1251`）**：`▸ 快捷键设置（24 项）` — 展开后以 2 列并排显示「显示与倍率（12 项）」+「窗口与选区（12 项）」，顶部附 1 行操作提示（`点击录键 · Esc 取消 · Backspace/Delete 清空`）。
  3. **无闪烁与尺寸自适应策略（必守）**：
     - 折叠收起时仅对抽屉内子控件 `ShowWindow(SW_HIDE)`，**绝不销毁控件句柄**，既有控件 ID（`1000..1400`）全部保留；
     - 展开/收起时用 `WM_SETREDRAW FALSE` → 批量 `ShowWindow` + `MoveWindow` → `WM_SETREDRAW TRUE` + `RedrawWindow(..., RDW_INVALIDATE | RDW_ALLCHILDREN)`，严禁引入 `WS_EX_COMPOSITED`；
     - 展开时自动将窗口高度平滑扩展至 `min(new_natural_h, work_h - 40)`（确保不越出工作区底部），超出部分交由既有 `WS_VSCROLL` 滚动；收起时回缩高度至对应 `natural_h` 并夹紧 `scroll_y`，不留大块空白。

### `[x]` D-3：v1.3.0 放大窗滚轮缩放触发手势
- **最终决定**：**用户可自行设置**（归入 `P1-3` 实施）。
- **落地细则**：
  1. `src/core/config.h` 新增枚举 `enum class WheelZoomMode { Direct = 0, CtrlOnly = 1, Disabled = 2 };`；
  2. `AppConfig` 新增 `WheelZoomMode overlay_wheel_zoom{WheelZoomMode::Direct};`（默认 `Direct`：仅可操作态生效，穿透态直接透传底层应用不干扰滚动；JSON 键名 `"overlay_wheel_zoom"`，值 `"direct" | "ctrl" | "off"`，旧配置缺省平滑回退默认值）；
  3. 设置窗「交互」卡片新增紧凑 3 段切换按钮：`滚轮缩放：[直接] [Ctrl+滚轮] [关闭]`（EN：`Wheel: [Direct] [Ctrl] [Off]`）；
  4. `OverlayWindow` 处理 `WM_MOUSEWHEEL` 时维护高精度滚轮累加器（满 `WHEEL_DELTA = 120` 触发一步），按当前模式过滤修饰键并回调 AppHost 的滚轮专用分支，按“滚轮缩放保持窗口大小”选择保尺寸或模式对应缩放策略；固定窗跟随的滚轮例外见 D-1，不改变快捷键/预设/滑块的旧契约。

### `[x]` D-4：路线 A 视觉重构主题风格
- **最终决定**：**采用路线 A（Win32 + GDI+），以「风格 3：极简暖白 / 瑞士精密风」为默认主题与统一控件骨架，同时保留「风格 1：Fluent 浅色」「风格 2：Fluent 深色」与「跟随系统深浅」4 档主题实时切换**（归入 `P1-1` 实施）。
- **核心架构（零重复代码）**：
  - 所有主题共用同一套现代极简控件绘制骨架（`1px` 细描边无重影卡片、无系统边框的圆角输入框容器、胶囊分段轨 Segmented Pill Rail、现代 Toggle Switch、清晰主次按钮层级），仅通过切换 `ui_draw.cpp` 的 `Theme` 色板结构体 + Win11 `DWMWA_USE_IMMERSIVE_DARK_MODE` 实现 4 档热切换，不新增额外绘图分支。
- **配置模型（`src/core/config.h/.cpp`）**：
  - 新增 `enum class UiTheme { SwissLight = 0, FluentLight = 1, FluentDark = 2, System = 3 };`
  - `AppConfig` 新增 `UiTheme ui_theme{UiTheme::SwissLight};`（JSON 键 `"ui_theme"`，值 `"swiss" | "fluent_light" | "fluent_dark" | "system"`，旧配置缺省平滑回退 `"swiss"`）。
  - 选择 `System` 时读取 `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize\AppsUseLightTheme` 并响应 `WM_SETTINGCHANGE`（`lParam == "ImmersiveColorSet"`）：系统浅色映射到 `SwissLight`，系统深色映射到 `FluentDark`。
- **3 套精选色板 Token 参考（集中定义于 `src/app/ui_draw.cpp`）**：
  | Token | `SwissLight`（极简暖白·默认） | `FluentLight`（Fluent 浅色） | `FluentDark`（Fluent 深色） |
  |---|---|---|---|
  | 画布背景 `page` | `#F6F5F3` | `#F3F5F8` | `#1B1D22` |
  | 卡片底色 `card` | `#FFFFFF` | `#FFFFFF` | `#252830` |
  | 卡片描边 `card_edge` (`1px`) | `#E4E4E7` | `#E5E7EB` | `#353945` |
  | 主强调色 `accent` / 悬停 | `#18181B` / `#27272A` | `#0067C0` / `#005A9E` | `#2563EB` / `#3B82F6` |
  | 强调色文字 `on_accent` | `#FFFFFF` | `#FFFFFF` | `#FFFFFF` |
  | 输入框/分段轨 `field` / 边框 | `#F4F4F5` / `#E4E4E7` | `#F8FAFC` / `#D1D5DB` | `#181A1F` / `#3B4252` |
  | 主文字 / 次要文字 / 禁用文字 | `#18181B` / `#71717A` / `#A1A1AA` | `#111827` / `#6B7280` / `#9CA3AF` | `#F3F4F6` / `#9CA3AF` / `#6B7280` |
  | Win11 标题栏暗色属性 | `FALSE` | `FALSE` | `TRUE` |
- **UI 入口**：置于「高级设置（折叠抽屉 1）→ 渲染与外观」卡片中一行紧凑 4 段胶囊按钮：`主题：[极简] [浅蓝] [深色] [跟随]`（EN：`Theme: [Minimal] [Light] [Dark] [Auto]`），切换即时热生效并持久化。

### `[x]` D-5：`B-2` 按住临时放大（Hold-to-Peek）行为契约
- **最终决定**：**仅在关闭态（`Off`）按住时临时开启并默认跟随鼠标，松开自动关闭复原；若原本已开启放大镜则不误关**（归入 `v1.4.0` `P2-1` 实施）。
- **落地细则**：
  1. 在 `HotkeyAction` 末尾追加 `HoldToPeek = 24`（严禁改动 `0..23` 索引），默认 `Unbound`（未设置），可在「快捷键设置」绑定组合键、单键（绑定前弹窗提示冲突风险）或鼠标按键；
  2. 仅当触发按下时 `InteractionState == Off` 才进入临时放大态（`peek_active_ = true`）：临时开启放大镜并启用实时光标跟随（若用户已开启浮窗随动则同步沿用），**不覆盖用户已保存的 `config_.follow_cursor`、固定选区或选区槽位**；
  3. 触发按键松开时立即退出临时放大态、关闭放大镜回到 `Off`，无损恢复原固定选区与 `follow_cursor` 配置；若按下前放大镜原本已开启（`Interactive / PassThrough / EdgeArmed`），本次按住/松开不执行关闭以免误关常驻放大镜；
  4. **双路径松开检测与防卡死**：普通模式由 InputThread 低级钩子监听按下/松开；严格兼容模式按下走 RegisterHotKey、松开走 16ms 轮询。键盘与严格兼容模式配 GetAsyncKeyState 兜底轮询防卡死；吞键鼠标路径禁用异步轮询兜底，由配对 UP 及重绑/注销/停止清理（UAC/提权切窗丢 UP 为已知边界）。

### `[x]` D-6：`B-1` 跟随键盘焦点 / 文本插入点与「跟随鼠标」的协同关系
- **最终决定**：**独立可勾选开关，可与「跟随鼠标」共存，采用“最近活跃者胜出”仲裁策略**（归入 `v1.4.0` `P2-2` 实施）。
- **落地细则**：
  1. `AppConfig` 新增 `bool follow_focus{false};`（JSON 键 `"follow_focus"`，默认 `false`），与 `follow_cursor` 互相独立；任一开启（或同时开启）且放大镜非 `Off`、非冻结时即驱动动态采样中心；
  2. **仲裁规则（最近活跃者胜出）**：
     - 仅开启「跟随鼠标」：保持既有 100% 行为；
     - 仅开启「跟随键盘焦点 / 插入点」：采样中心跟随焦点/文本插入点，退出后无损恢复原固定选区；
     - 两者同时开启：鼠标移动超过死区（如 `8px` 物理像素）时活跃源切回鼠标；收到新的键盘焦点或文本插入点位置变化事件时活跃源切至插入点/焦点，两者自然接力不争抢；
  3. 仅在 follow_focus 开启且放大镜非 Off、非临时 peek 态时启动独立低优先级 COM 工作线程（FocusTracker），关闭即停止并 CoUninitialize；严格 0% 是目标，实际隐藏空闲样本与未达边界见第九节，不得以线程已退出推定 CPU 必为零。
  4. 忽略放大镜自身进程窗口（调整设置时不自激跳回设置窗），过滤超大整窗容器（如宽/高超过当前显示器 `60%` 的容器），遇提权（Admin/UAC）窗口静默跳过。

---

## 三、阶段一：v1.2.1（实测缺陷修复 + 速赢打磨）— 已本地验收

### v1.2.1 执行记录（2026-12-03）

- 范围：仅 P0-1～P0-5；三项设计决策独立保留，v1.3.0 与 Backlog 不在本轮实施。
- 顺序：读源码/复现 → 增加真实行为回归 → 最小修复 → 单测/构建/打包/活动桌面验收 → 同步进度、状态与日志。
- 环境实测：线程桌面 `Default`，光标 API 可用；虚拟桌面 `(-1600,-484)..(2560,2076)`。基线 `./build.sh test`：4051 checks passed。
- 真实约束：单文件/系统 DLL、24 个既有热键索引不变、core 无 Windows 头、混合横竖多屏/负坐标、用户配置/剪贴板/光标必须恢复。主要约束点是几何存在两处计算与写入，须收敛为一次控制器提交，而不是给结果追加位置补偿。
- 五问复用链：①平台原生能否完成？②本地已有实现能否复用？③已有依赖能否完成？④成熟公开实现能否直接采用？⑤若需自建，是否明显更优？逐项结论如下；命中后沿用现有模块，不新增组件或服务。

| 条目 | 原生能力 / 本地复用 | 依赖 / 成熟实现调研 | 最终选择与理由 |
|---|---|---|---|
| P0-1 | 现有 HLSL mask 与边框参数 | D3D11 已在用；覆盖率与内缩遮罩复用同一形状计算 | 在现有着色器中补内描边，无 GUI/图像依赖 |
| P0-2 | 现有边缘拖拽算法、MagnificationController、RecordingBus 单测 | Win32 SetWindowPos 已在用，无需第三方窗口组件 | 复用拖拽算法并集中到 core，保留对侧锚点与单次几何提交 |
| P0-3 | Win32 EnableWindow、现有 sync 与 Notice/i18n | 无新增依赖需求 | 沿用按钮状态同步与现有提示路径 |
| P0-4 | 现有键名表、parse_chord、describe_chord | 无新增依赖需求；配置仍为数值键码 | 符号作展示、旧名作解析别名；同时覆盖 Num+ 的分隔符歧义 |
| P0-5 | Shell_NotifyIcon、TaskbarCreated、AllowSetForegroundWindow、WM_COMMAND | 查阅 Microsoft Learn notification-area 与 AllowSetForegroundWindow 官方文档 | 复用 TrayIcon、隐藏顶层 pump、CmdSettings 与 bring_to_front；无新 IPC 服务 |

- 逐层根因：边框不可见 ← 颜色权重来自 `1-coverage` ← 矩形 coverage 恒 1 ← border px 未消费；拖边抖动/锚边移动 ← 两次不同 SetWindowPos ← overlay 拖拽后再次中心缩放 ← 几何归属重复；关闭态静默 ← 按钮未置灰且冻结分支早返 ← UI 与动作前置条件未统一；键名生硬/Num+ 歧义 ← 展示共用枚举名/以 + 分词 ← 展示名与解析别名缺少分层；图标丢失/重复启动无唤醒 ← 未处理 shell 重建/仅弹窗 ← 托盘与现有设置命令未连接。
- 已先补 `tests/test_core.cpp` 标点/旧名/小键盘往返测试与 `tests/verify_v121.py` 实机回归；新增核心回归在旧代码上失败（251 / 5314），符合预期，该记录为修复前红灯结果；修复后结果见各条完成记录。

参考：<https://learn.microsoft.com/en-us/windows/win32/shell/notification-area>；<https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-allowsetforegroundwindow>。Context7 本轮连接失败，改读官方页面。

### `[x]` P0-1：修复矩形边框与冻结琥珀边框实际不可见
- **完成记录（2026-12-03）**：修改 `src/render/render_service.cpp`，复用单一 `ShapeDistance` 驱动遮罩与内描边（椭圆使用边缘梯度近似距离），消费 DPI 缩放的 `shape_params.z`，不改采样 UV/旋转路径；`tests/verify_v121.py` 覆盖 4 形状蓝框/无框/冻结琥珀框/冻结关框及边框内侧源像素。
- **实测**：`python tests/verify_v121.py --require-live-desktop` 通过、0 跳过；蓝框 `(46,158,255)`、琥珀框 `(245,158,36)`，关框恢复源色 `(64,128,96)`。`python tests/verify_visual.py` 5/5 通过，矩形与倍率保持比对误差 `0.00`；`python tests/verify_multimonitor.py --require-pixels` 0 失败/0 跳过，270° 副屏与跨屏左右/整体误差全部 `0.00`。
- **验证脚本同步**：`verify_visual.py` 明确关闭边框后比较源像素；内描边本身由专项像素测试验证。`verify_multimonitor.py` 改用独立 Tk 根窗口，修复本机 Python 3.14 混合 DPI 子窗销毁访问冲突，并阻止覆盖上次崩溃遗留配置备份。

### `[x]` P0-2：修复拖拽放大窗边缘缩放时双写 `SetWindowPos` 与比例锁冲突
- **完成记录（2026-12-03）**：修改 `src/core/magnification_controller.h/.cpp`、`src/app/overlay_window.h/.cpp`、`src/app/app_host.cpp`；把既有拖边几何收敛为 core 的 `resize_output_rect()`，由 `set_output_rect()` 一次提交、窗口层只转发拖拽；`apply_geometry()` 对相同矩形不再写入。对侧边/角固定，锁比例时宽高成对夹紧，`Ctrl` 临时反转配置。浮窗从实际放大窗矩形开始拖拽，保留固定窗口位置。
- **实测**：`./build.sh test` 5965 项全过，含 8 手柄 × 比例开/关的锚点、收缩/增长、最小尺寸、边界与负坐标。`python tests/verify_v121.py --require-live-desktop` 验证右边/右下角无锚点漂移、Ctrl 双向反转、冻结浮窗拖边及退出浮窗恢复固定位置，0 失败/0 跳过。

### `[x]` P0-3：关闭态（`Off`）下「冻结画面 / 复制画面」按钮状态一致
- **完成记录（2026-12-03）**：修改 `src/app/control_window.cpp`、`src/app/app_host.cpp`、`src/core/i18n.h`；复用 `sync()/EnableWindow`、自绘调色板的 `text_muted` 与 Notice，中英文关闭态按钮禁用并灰显，冻结热键/托盘路径显示先开启提示。隐藏设置窗继续延迟 UI 同步，显示时立即刷新。
- **实测**：`python tests/verify_v121.py --require-live-desktop` 检查开/关启用状态、中英文布局及灰显截图：关闭态两按钮深色文字像素 `[0,0]`、开启态 `[136,150]`。`python tests/verify_v120.py --require-live-desktop` 的关闭态复制断言改走热键，保留提示覆盖。

### `[x]` P0-4：快捷键友好展示（替换 `OemPlus` / `OemMinus` 等内部键名）
- **完成记录（2026-12-03）**：修改 `src/core/config.cpp`，主键盘使用 `= - , . / ; [ ] \ ' ` 等符号，保留所有 `Oem*` 别名；另修复 `Num+` 被 `+` 分词误读的问题。`config.json` 继续保存数值键码，既有 24 动作索引未变。
- **实测**：`./build.sh test` 5965 项全过；新增 13 组标点/小键盘键 × 16 修饰键组合，覆盖旧名、新符号、展示回读及 `Ctrl+Alt++` 兼容。`python tests/verify_v121.py --require-live-desktop` 实际录入 `Ctrl+= / - / , / / / [ / \ / Num+` 均即时显示正确，ZH/EN 无裁切/重叠；默认放大显示 `Ctrl+Alt+=`。

### `[x]` P0-5：托盘原生交互、Explorer 重启自愈与单实例唤醒
- **完成记录（2026-12-03）**：修改 `src/platform/tray.h/.cpp`、`src/app/main.cpp`、`src/app/app_host.cpp`；单击/键盘选择复用 `CmdSettings`，双击仍切换放大镜。pump 处理 `TaskbarCreated` 并复用持有的图标重新注册；第二实例用既有 `WM_COMMAND` 和 `AllowSetForegroundWindow` 唤醒原设置窗后退出 0，`--minimized` 重启保持静默。
- **实测**：`python tests/verify_v121.py --require-live-desktop` 验证单击唤醒、双击显隐、第二次启动退出 0 且设置窗置前、重复 `--minimized` 静默；从 shell 移除本测试图标后模拟发送 `TaskbarCreated`，通过 `Shell_NotifyIconGetRect` 确认重新注册，重复广播也正常。未实际重启用户的 Explorer 进程。

---

## 四、阶段二：v1.3.0（已定稿开发方案）

> **推荐执行顺序**：先完成 **阶段 2A（`P1-0 → P1-3 → P1-4 → P1-5`）** 再收口 **阶段 2B（`P1-1 → P1-2`）**。  
> 原因：先落地核心行为、滚轮缩放配置项、按需节能与 Bicubic 着色器，可保持既有 UI 脚本全程绿灯验证；最后一次性在 `P1-1` 中完成带全部最终控件的折叠布局重构并统一更新 UI 验收脚本，避免重构两次 `control_window.cpp`。  
> **前置动作建议**：在启动 v1.3.0 前，建议先提交当前的 v1.2.1 改动（单独 commit），保留清晰的回滚基线。

### 阶段 2A：核心交互、渲染画质与节能


#### 2A 执行记录（2026-12-04，本地验收完成）

- 基线：工作区起始干净，HEAD `85dc7d3`（v1.2.1 修复与已定稿方案）；基线核心测试 `5965/5965`。本轮不实施 2B 折叠布局/主题/Tooltip，不改变 24 个快捷键动作索引。
- 顺序：P1-0 → P1-3 → P1-4 → P1-5；先运行失败回归，再最小实现，最后整体验收。所有 `verify_*.py`、`measure_perf.py`、`profile_cpu.py` 与设置窗截图脚本通过 `tests/_test_profile.py` 自动创建独立 `APPDATA`，测试配置留在忽略目录 `build/test-profiles/` 便于复查，原生崩溃也不需要写回用户配置。
- 已实现文件：`core/magnification_controller.*`（不变基准同比例缩放与保留固定位置）、`core/config.*` / `types.h`（滚轮策略、精确平移）、`app/overlay_window.*` / `app_host.*`（源区/冻结漫游与真实跨进程穿透）、`platform/tray.*`（原生子菜单）、`app/control_window.*` / `core/i18n.h`（就地三档滚轮控件）、`capture/capture.h` / `dxgi_capture.cpp` / `render/render_service.*`（原生损伤元数据、按需呈现、真正 Bicubic）。
- 五问复用链：①Windows 原生是否可做？②本地已有模块是否可复用？③已有依赖是否可做？④成熟公开实现能否复用？⑤是否有必要自建？结论：不新增运行依赖、组件库或服务；沿用现有 Win32/GDI+/D3D11 与控制器。

| 条目 | 原生 / 本地能力与成熟实现核对 | 选择及理由 |
|---|---|---|
| P1-0 | 现有 Q16、SizePx、监视器 work rect、MagnificationController | 纯整数缩放函数 + AppHost 临时基准；尺寸变更复用控制器并可保留固定位置，避免另建几何服务 |
| P1-3 | WM_MOUSEWHEEL/MK_CONTROL、鼠标捕获、SelectionController、原生 HMENU；现有冻结整屏纹理 | 复用现有分段按钮/命令与冻结快照。滚轮按消息修饰键过滤后累加，被拒绝手势不污染后续残量；冻结平移不写入固定选区 |
| P1-4 | SnapshotMailbox、纹理 token、DXGI dirty/move rect、已有统计/计时 | 单靠 token 的计划假设被实测否定；接入原生损伤元数据，合并未消费历史并保守处理未知/旋转元数据，无 GPU/CPU 图像比对新管线 |
| P1-5 | 现有 HLSL/Sampler/GetDimensions；标准 Catmull-Rom 算子 | 采用计划允许的标准可分离 4×4 核，代码短且每个邻域采样能直接夹紧；不引入独立采样组件，GPU 预算用实测验证 |

- 根因链（源码与实测）：
  - 浮窗跳大 ← 倍率变化触发适配选区 ← 手动尺寸被覆盖 ← 缺少跨倍率不变的逻辑基准；基准不随上限夹紧结果更新，解决回降不可恢复与舍入漂移。
  - 源区拖动误移动窗口 ← 既有手势只有 move/resize ← 未区分图像导航与输出几何；新增 Shift/未绑定中键手势，冻结偏移只存在 AppHost 内，解冻/关闭清零，并限制在实际成功深拷贝的监视器范围。
  - 静态 CPU 不降 ← DWM 相同像素呈现仍产生 token ← 逐 token 重绘继续触发呈现 ← 原路径不消费原生损伤信息。DXGI 空损伤集是有效“无像素变化”；读损伤 API 必须传有效缓冲区，不能用 NULL 探测尺寸。未消费帧的损伤合并，避免“源区更新后又发生无关更新”丢失；未知元数据回退整屏，旋转输出非空元数据保守回退该输出，不改旋转采样。
  - 穿透时底层实际收不到点击/滚轮 ← 内核仍命中本进程窗口 ← 仅返回 HTTRANSPARENT 只处理同线程下层窗口 ← 旧注释把 layered 与 DirectComposition 当成不可共存。活动桌面实验确认：临时 `WS_EX_LAYERED | WS_EX_TRANSPARENT` + 原生 Alpha 255，同时保留 `WS_EX_NOREDIRECTIONBITMAP`，既保留实测源色 `(64,128,96)` 又向另一进程透传真实点击/滚轮；回到可操作态移除两位，透明度仍由 HLSL 控制。
  - 旧 Bicubic 模糊 ← 实为中心/四邻域五点平均 ← 未使用三次重建核与源纹理 texel；替换为 4×4 Catmull-Rom，边缘所有 tap 夹紧至半 texel 内，颜色饱和夹紧，不改 Auto/Point/Bilinear 的选择契约。
- 最终二进制完整功能实测：核心 `6144/6144`；`verify_v130.py --require-live-desktop` `56/56`、0 跳过，包含负坐标副屏工作区上限、3 次关闭重开与恢复默认后的实时滚轮行为。4×/8× 文字 + 高频图案的独立 Catmull-Rom 像素平均通道误差 `0.047/0.016`，最大误差均 1；最终该轮 GPU `0.175/0.039ms`，均小于 8ms。
- 回归中定位的实际问题：隐藏放大窗不应保留临时 layered 输入样式；否则 DirectComposition 关闭后 UI 的计时器可能不再推进。修复为仅对可见窗启用，并在隐藏时移除；关闭重开、穿透后关闭重开和 15 次压力循环均通过。恢复默认遗漏同步运行时滚轮策略，先以实际滚动仍停在 4× 复现，再同步配置，复测滚动后为 5×。
- 脚本修正与失败留档：旋转脚本沿用开启边框的配置，误差 `4.22` 仅来自蓝框；裁去 6px 后误差为 `0.00`、边缘为 `(46,158,255)`。共享 `verify_resolutions.seed_config()` 现关闭边框，旋转脚本误差 `0.00`。首次真实输入门禁的拖动/输入/光标恢复失败，在活动桌面重跑通过；原日志保留，不将输入未生效当作产品功能已验证。
- 性能测量修正：早期脚本把缓存的状态栏帧计数直接除以当前墙钟区间，导致静态场景混入启动帧、动态帧率偏低；这些旧帧率仅保留作诊断，不作为最终性能结论。`measure_perf.py` 现按新 `ticks` 快照对齐帧计数与采样时间，少于两个新快照直接失败。最初动态 CPU `11.33%` 的失败日志保留；后续交替运行优化前后程序各三轮，同时报告中位数与范围。16ms 实时空闲等待下动态中位数 `53.975fps`，低于本轮采用的 `54fps` 检查值；改为最多 8ms 等待，为采集与合成留出余量，冻结仍为 20ms。新三轮动态 `55.20–55.86fps`，帧率检查通过。
- 最终性能对照：同一 `800×600 / 4× / 60fps`、双屏静态遮盖与 60Hz 变化源；按需渲染前后各三轮交替测量，表中为中位数，括号为新程序范围。

| 场景 | 优化前单核 CPU | 新程序单核 CPU | 优化前 / 新程序呈现率 |
|---|---:|---:|---:|
| 静态 | 5.85% | 0.78%（0.00–0.78%） | 55.72 / 0.00 fps |
| 冻结 | 4.29% | 1.17%（1.17–2.34%） | 56.18 / 0.00 fps |
| 60Hz 变化源 | 6.64% | 9.76%（3.52–11.72%） | 55.80 / 55.56 fps |

- 性能边界：中位数预算检查通过，但新程序第 3 轮动态 CPU 样本 `11.72%` 超过 10%，该轮单次脚本退出 1；不能称每轮性能均通过或宣称动态 CPU 降低。旧程序动态范围 `6.25–10.16%` 也有超预算样本，动态开销波动的来源尚未归因。本项已验证的收益是静态与冻结不再重复呈现及 CPU 下降，不保证任何场景恒定 60fps 或每个 4 秒样本低于 10%。新程序空闲工作集 `33.61 MB`、关闭后 `2.32 MB`（中位数）。数据与逐轮退出码见 `build/v130-validation/perf-final-paired-samples.json` / `perf-final-paired-summary.json`，复现编排为 `python build/run_v130_perf_pairs.py`，底层仍复用 `tests/measure_perf.py --exe ... --label ...`。
- **最终二进制全套验收通过**：8ms 版本 SHA-256 为 `4704876056de9018927729912931459e94af6aa659448f9daae8a6a7ed6fc24f`。其 14 项门禁均退出 0，且 `gates.json` 中每项 `binary_sha256` 都与该版本一致；覆盖 package、features、visual、双屏 Point/Bicubic、v110/v120/v121/v130、picker、runtime、stress、当前方向 rotation 与最终性能采样。核心测试 `6144/6144`、资源检查另行通过。首次真实输入回归曾因系统拒绝 `SetCursorPos` 失败（线程/输入桌面 `Default`、前台 `Mem Reduct`）；用户切回 Codex 后检测到 `SetCursorPos=TRUE`，重跑全部剩余门禁通过，真实拖动/输入、光标及剪贴板恢复均实测通过。失败原日志仍保留于 `features-input-denied-final-build.log`，不计作通过证据。
- 最终单次 `python tests/measure_perf.py --label final` 的 7 项预算检查通过：静态 CPU `1.56%`、冻结 `0.00%`、动态 `5.47%` / `55.5fps`，空闲/关闭后工作集 `44.8/3.2 MB`。该次静态仍有约 `5fps` 的少量呈现，三轮对照的静态则均为 0；原生损伤的保守区域可能触发少量重绘，因此不宣称所有静态场景都绝对零呈现。此前动态 `11.72%` 的超预算样本与三轮范围仍有效，不能用最后一轮通过掩盖波动。
- 产物一致性已核验：build、dist 和 ZIP 内 EXE 逐字节相同；EXE `1,447,424` 字节，`ScreenMagnifier-1.3.0-2A.zip` `592,269` 字节，7 档图标与清单有效。用户真实配置 SHA-256 与门禁前一致（见 `artifact-integrity.json`）；这不等于恢复历史丢失配置。本轮未提交、未推送、未发布，2B 未开始。
- UI 实图自查：已在隔离配置下截取并检查 `settings-2A-zh.png` / `settings-2A-en.png`，新增滚轮三档在中英文中均可见。英文既有控件（如 Restore defaults、Rectangle、Launch at startup）仍出现省略号；既有脚本的“布局通过”只证明控件外框未越界，不能证明全部文字无省略。该项留给已定稿的 2B 布局工作，不把当前界面称为中英文零裁切。
- API 参考链接：Microsoft Learn 的 [WM_NCHITTEST](https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-nchittest)、[Extended Window Styles](https://learn.microsoft.com/en-us/windows/win32/winmsg/extended-window-styles)、[SetLayeredWindowAttributes](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setlayeredwindowattributes)、[GetFrameDirtyRects](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgioutputduplication-getframedirtyrects)。本轮网页读取未成功，不把这些链接作为已在线核验的证据；Catmull-Rom 的正确性由独立 CPU 标量参考与真实 GPU 像素比对验证。

#### `[x]` P1-0：浮窗随动同比例缩放与单屏工作区上限（落实 `D-1`）
- **完成记录（2026-12-04）**：改动 `src/core/magnification_controller.h/.cpp`、`src/app/app_host.h/.cpp`；复用控制器提交尺寸并保留固定坐标。不变参考避免累积舍入漂移，单屏上限与 120px 下限成对夹紧。`./build.sh test` `6144/6144`；`python tests/verify_v130.py --require-live-desktop` `56/56`，验证 `400×300@4× → 500×375@5× → 400×300@4×`、撞上限回降恢复、负坐标副屏与固定窗模式保持尺寸；`verify_v120.py --require-live-desktop` 同步新约定后通过，0 跳过。
- **实现要点**：
  - 在 `src/core/types.h`（或 `src/core/magnification_controller.h/.cpp`）新增纯函数：
    `SizePx scale_floating_lens_size(SizePx ref_size_px, Q16 ref_factor_q16, Q16 new_factor_q16, SizePx max_work_size_px, int max_ratio_pct = 70) noexcept;`
  - 使用 `int64` 四舍五入计算 `wanted_w / wanted_h`，超限时对宽高同系数等比缩小至 `<= work * max_ratio_pct / 100`（并确保下限 `>= kMinOutputEdgePx`、上限 `<= work_size`）。
  - 在 `AppHost` 中维护 `floating_ref_size_px_` 与 `floating_ref_factor_q16_`：
    - 进入浮窗随动、拖边改大小、大小滑块、输入宽高、`Ctrl+Alt+方向键`、点击「适配选区」时更新基准；
    - 浮窗随动下 `set_factor()` / `step_factor()` / `Preset1..4` 改用该纯函数计算目标浮窗尺寸（不再调用 `fit_output_to_selection()`），且不修改固定选区或固定窗口坐标；
    - 退出浮窗随动时清除临时基准，恢复固定窗口位置不变。
- **对既有测试的影响**：
  - 需同步更新 `tests/verify_v120.py` 中旧的 `400×300 → 1600×1200` 浮窗缩放断言，改为验证 `400×300 @ 4× → 500×375 @ 5× → 400×300 @ 4×`。
- **验收标准**：
  - `tests/test_core.cpp` 覆盖同比例放大/缩小往返零漂移、超单屏 `70%` 工作区上限等比夹紧、降回倍率无损恢复、最小 `120px` 下限保护与负坐标多屏工作区选择。
  - `tests/verify_v130.py` 实机验证手动调小浮窗后连续缩放（含触及上限与回降）与固定窗跟随鼠标仍保尺寸不变。

#### `[x]` P1-3：放大窗直接操作闭环（含 `D-3` 可配置滚轮缩放 + 源区平移 + 右键菜单增强）
- **完成记录（2026-12-04）**：改动 `src/core/config.*`、`types.h`、`app/overlay_window.*`、`app/app_host.*`、`app/control_window.*`、`platform/tray.*`、`core/i18n.h`。复用原生消息、鼠标捕获、冻结纹理与 HMENU；24 个动作索引不变。`./build.sh test` `6144/6144`；`python tests/verify_v130.py --require-live-desktop` `56/56`、0 跳过，覆盖三档持久化/高精度累积、固定/冻结平移的像素与恢复、中键绑定互斥、实际菜单及子菜单命令、真实跨进程点击/滚轮透传、恢复默认和关闭重开。`verify_features.py` 中英文布局、输入与滚动回归通过。
- **1. 可配置滚轮缩放（`D-3`）**：
  - `src/core/config.h/.cpp` 新增 `WheelZoomMode { Direct, CtrlOnly, Disabled }` 及字段 `overlay_wheel_zoom`（默认 `Direct`），JSON 键 `"overlay_wheel_zoom"`（`"direct" | "ctrl" | "off"`），补齐 `validate()` / `from_json()` / `to_json()` 与核心单测。
  - `src/app/overlay_window.h/.cpp` 新增 `on_wheel_zoom(int steps)` 回调；在 `WM_MOUSEWHEEL` 中仅于非穿透、非拖拽态处理，先按同步的滚轮策略与消息中的 `MK_CONTROL` 过滤，再使用 `wheel_delta_accum_` 累积（满 `±WHEEL_DELTA` 发一步，兼容高精度触控板），交由 `AppHost::step_factor(steps)` 统一改变倍率；切换策略、恢复默认或拒绝手势时清除旧残量。
  - `src/app/control_window.cpp` 在「交互」卡增加 `滚轮缩放：[直接] [Ctrl+滚轮] [关闭]` 控件（在 2A 先就地接入或占位，2B 纳入新布局）。
- **2. 采样源微调平移**：
  - 可操作态下按住 **`Shift + 左键拖动`**（以及当 `VK_MBUTTON` 未被绑定为快捷键时的**中键拖动**）平移采样源区域，不移动放大窗本身：
    - 位移换算：桌面位移 `src_delta = -drag_delta / factor_q16`（使用定点数精确换算，拖动手感如“抓取画面”）；
    - 固定选区模式：平移 `SelectionController` 选区（边界夹紧至物理显示器，不脱离屏幕空洞），松手后持久化；
    - 冻结态（无论固定选区或跟随鼠标）：在已深拷贝的整屏冻结纹理范围内维护临时平移偏移 `frozen_pan_offset_px_`（解冻或关闭放大镜时清零，无损恢复原选区）。
- **3. 放大窗右键菜单增强（`src/platform/tray.cpp` + `src/app/app_host.cpp`）**：
  - 在现有 6 项基础上新增：
    - `框选区域…`（复用 `CmdPickRegion`）
    - `浮窗随动`（勾选态，仅跟随鼠标开启时可用或勾选即同步开启跟随鼠标）
    - 二级子菜单 `倍率预设`（动态显示当前 4 组预设值，选中即跳转）
    - 二级子菜单 `色彩滤镜`（`正常 / 反色 / 灰阶高对比`，带单选勾选）
  - 穿透态继续不拦截右键。
- **验收标准**：
  - 核心单测覆盖 `WheelZoomMode` 持久化往返、高精度滚轮步进累加、源区平移定点换算与空洞夹紧。
  - 实机测试验证三种滚轮模式（直滚 / Ctrl+滚轮 / 关闭）、穿透态透传、`Shift+左键拖动` 固定选区与冻结态漫游、以及右键新增菜单项与子菜单命令。

#### `[x]` P1-4：静止画面与冻结态按需渲染降频节能
- **完成记录（2026-12-04）**：改动 `src/capture/capture.h`、`dxgi_capture.cpp`、`src/render/render_service.*`；复用原生损伤、mailbox、参数与光标事件，不做 CPU 图像比对。`python tests/verify_v130.py --require-live-desktop` `56/56`，冻结不重复呈现、参数/平移/解冻仍刷新；`verify_runtime.py` `22/22`，`verify_stress.py` 15 次循环通过。三轮交替对照中，静态 CPU 中位数 `5.85% → 0.78%`，冻结 `4.29% → 1.17%`，两者均 0 重复呈现；动态 `55.56fps`。最终 `python tests/measure_perf.py --label final` 7 项预算检查通过（静态/冻结/动态 `1.56/0.00/5.47%`，动态 `55.5fps`）。动态最高样本 `11.72%` 的波动与静态可能有少量保守重绘的边界如上保留，不宣称每轮或所有机器都通过预算。
- **背景与数据依据**：v1.2.1 实测 `measure_perf.py` 运行态单核 CPU 在 `6.56% ~ 10.31%` 波动（逼近 10% 预算门禁），主要原因是 [src/render/render_service.cpp](file:///d:/claude%20code/magnifier/src/render/render_service.cpp#L1838-L1938) 在冻结态或静态桌面无任何变化时仍按 `target_fps`（高刷屏可达 `165–180 fps`）空转执行 `render_frame()` + `Present()`。
- **实现要点**：
  - 在 `RenderService::Impl` 中引入 `bool frame_dirty{true}`，以下任一条件置脏：
    1. 任一输出捕获到新 `texture_token`，且合并后的损伤与当前采样视口（含 Bicubic 的 2 源像素邻域）相交；未知损伤保守按整个输出处理，旋转屏非空元数据同样保守处理；
    2. `mailbox` 收到新 `RenderSnapshot`（含选区/倍率/状态/平移变化）；
    3. 窗口客户区尺寸变化或刚完成设备重建；
    4. `show_cursor` 开启且实时光标位置 / `HCURSOR` / 显示状态相对上一帧发生变化（冻结态不追踪实时光标）；
    5. 渲染参数变化（`show_border`、`opacity_pct`、`color_filter`、`show_crosshair`、`scale_filter`、`show_cursor`、`scale_cursor`、`frozen`）；
    6. 存在待处理的剪贴板复制请求；
    7. 首次进入非 `Off` 状态或尚需 `reassert_affinity`。
  - 当 `!frame_dirty` 时跳过 `render_frame()` 与 `Present()`，改用轻量休眠（冻结态 `20ms`，实时静态态 `min(frame_budget, 8ms)`；由原定 16ms 缩短，为 60Hz 下的采集发布与合成留出余量），避免静止后恢复动态时多等一轮。
  - 兼顾既有验收脚本：检查 `tests/verify_stress.py`、`tests/verify_runtime.py`、`tests/measure_perf.py` 对 `frames_presented` / `present_fps` 的断言，确保在静态桌面下不会把“按需节能跳过重复帧”误判为“渲染卡死”（例如测试场景有窗口移动/闪烁或断言 `stage >= StageRendered` / 有内容变化时帧数递增）。
- **验收标准**：
  - `python tests/measure_perf.py` 实测静态桌面与冻结态 CPU 占用稳定显著下降（留出充足 10% 门禁余量），同时动态窗口拖动/跟随鼠标保持满帧顺滑。

#### `[x]` P1-5：真正的高质量 Bicubic 采样着色器
- **完成记录（2026-12-04）**：改动 `src/render/render_service.cpp`，复用 HLSL/Sampler/GetDimensions，替换五点平均为带半 texel 夹紧和颜色饱和的 4×4 Catmull-Rom。`python tests/verify_v130.py --require-live-desktop` 独立标量参考比对 4×/8× 文字与高频图案：平均误差 `0.047/0.016`、最大均 1，GPU `0.175/0.039ms < 8ms`；`python tests/verify_multimonitor.py --require-pixels --bicubic` 0 失败/0 跳过，270° 副屏误差 `0.74`，跨屏左右/整体 `0.64/0.71/1.05`，均低于既有阈值 2。Point 路径同场景仍为 `0.00`；未改变显示方向。
- **实现要点**：
  - 替换 [src/render/render_service.cpp](file:///d:/claude%20code/magnifier/src/render/render_service.cpp#L158-L167) 的 5 点 `SampleSmoothed`，在 HLSL 中实现标准 **4×4 Catmull-Rom（或 9-tap 硬件双线性优化 Bicubic）** 采样函数：
    - 使用 `g_source.GetDimensions(tex_w, tex_h)` 获取真实源纹理尺寸，避免手传额外常量；
    - 坐标边界严格 `clamp` 在 `[0.5 / tex_size, 1.0 - 0.5 / tex_size]`，防止跨屏接缝或 `90° / 270°` 旋转屏边缘采样越界产生黑线；
    - 保持与 `Auto`（整数倍 Point、小数倍 Bilinear）、`Point`、`Bilinear` 的原有路径不变。
- **验收标准**：
  - 实机测试 4× / 8× 放大文字与高频图案，确认 Bicubic 边缘清晰且无伪影/振铃溢色；
  - 验证 `gpu_frame_ms` 远低于 `8.0 ms` 自动降级阈值；
  - 验证 `verify_multimonitor.py --require-pixels`（270° 副屏 + 跨屏接缝）在 Bicubic 模式下无黑缝/越界。

---

### 阶段 2B：设置窗折叠减负与非侵入式提示

#### 执行记录（2026-12-04，正式本地验收完成）

- 基线核实：`0700c35`，开始时工作区干净。本轮只做 P1-1/P1-2 与正式 1.3.0 本地收口，不动 Backlog、不提交/推送/发布。
- 问题本质：降低首次打开设置的认知负担，同时完整保留高级操作与 24 个快捷键。障碍链：三列最小宽度由热键决定 → 全部控件常驻 → 高频设置被低频项淹没 → 旧绘制固定白底/渐变且统一截断文字 → 仅测外框无法证明文字完整。对策是复用原控件，按可见性组织两列抽屉，并按实际字体测量可用宽度，独立验证文字与像素。
- 五问复用链：①Win32 已提供 `ShowWindow`、`WM_SETREDRAW`、双向滚动、原生 Tooltip、注册表与 DWM 标题栏；②本项目已有 GDI+ 路径/按钮/滑块、双语词表、配置 JSON 与测试隔离；③不需要新依赖；④采用系统 `TOOLTIPS_CLASSW`/原生 EDIT/现有 GDI+ 骨架，不引入第三方 GUI（Context7 本轮请求失败，在线资料未核实）；⑤无需自建组件库或服务，只在现有模块补抽屉状态、共享色板与 EDIT 容器。测试复用已有真机 harness，共享抽屉展开帮助函数，避免重复脚本逻辑。
- 约束/假设：控件 ID、句柄及热键索引不变；折叠仅隐藏，系统深浅映射不改系统配置；工作区来自当前显示器，超长保留双向滚动；所有脚本先导入 `_test_profile.py`。真实配置仅记录 SHA-256 作前后比对，不读取/改写其内容。
- 已验证红灯：新主题核心回归在旧实现因缺少 `UiTheme/ui_theme` 编译失败；新增真窗口回归在 2A 二进制报告缺少 1250/1251 且高级/热键未隐藏（0/2）。日志保留于 `build/v130-final-validation/`。最终通过数据与同一 EXE 哈希的对应关系见下方正式收口记录。


#### 正式 v1.3.0 本地收口（2026-12-04）

- **完成范围**：P1-1 + P1-2，落实 D-2/D-4；零第三方运行库、原有控件 ID/句柄与 `0..23` 热键索引不变。未修改 Backlog；可选的实时光标离屏脏检查未实施，本轮没有改动渲染路径。
- **两列折叠布局**：左列倍率/形状，右列窗口/交互；高级设置 `1250` 和快捷键 `1251` 默认收起。复用原 BUTTON/EDIT/STATIC，收起仅隐藏；展开/收起成批 `WM_SETREDRAW`，保留原先隐藏的父窗状态。自然默认尺寸实测 **920×789 @125% DPI**（2A 为 1315×990，面积减少约 44%）；完整展开实测高度 **1340px**，等于主屏工作区 1380−40，底部不越界；收起恢复默认高度且滚动位置夹紧。超长/窄窗继续双向滚动。底部保留 `1302` 保存按钮，兼容显式保存与损坏配置修复的已有入口。
- **统一视觉与主题**：`src/core/config.h/.cpp` 添加 `UiTheme` 四档及 JSON `ui_theme`；`src/app/ui_draw.h/.cpp` 集中 D-4 色板，共用无厚重阴影的细描边卡片、Toggle Switch 和胶囊轨。`src/app/control_window.h/.cpp` 保留原生 EDIT 的输入能力，移除系统边框，在同一绘制层包圆角容器，覆盖普通 EDIT 与只读录键框的两类颜色消息；主题热切换/冷启动、深色文字与准确背景 Token、DWM 暗标题栏均经真实 API/像素验证。System 读取 AppsUseLightTheme，接收 ImmersiveColorSet 通知并重建画刷；本机系统为浅色，实测映射到 Swiss。
- **原生提示**：同一 `TOOLTIPS_CLASSW` 挂 15 个目标（跟随/浮窗、滚轮 3 档、唤回开关/毫秒、槽位 4 个、预设编辑 4 个）。回调读取最新配置；真实悬停不抢焦点，中英切换无旧文残留，保存新形状/坐标/尺寸立即更新槽位预览。状态栏以当前绑定的恢复键（实录 `Ctrl+J`）、边缘唤回及 `Shift+拖动` 组成短提示。正常非诊断模式的开/关/冻结/穿透/冻结+穿透 × 中英 **10 个场景**均完整显示：文本需 40–60px，可用 75px。
- **脚本同步**：复用 `tests/_settings_ui.py` 在输入前展开抽屉，并区分控件矩形可达与真实字体宽度。`verify_features/v110/v120/v121/v130/runtime` 均适配录键/高级控件；`verify_features/v110/v120/runtime/stress/visual/measure_perf/drive_hotkeys` 保留完整多行状态文本。`verify_v130.py` 覆盖折叠/回缩、隐藏防误触、句柄保留、125%/150% 实际 DPI、中英全控件文字、4 档热切换/冷启动/持久化、深色 EDIT、原生 Tooltip 及场景短提示。所有启动仍先经过 `_test_profile.py` 隔离 APPDATA。
- **真实失败与诊断记录**：初次字体测量暴露了标签/英文分段空间不足；先保留红灯，再扩大标签空间、给分段使用一致的小字号，最终全过。EDIT 类名大小写曾使容器与只读背景分支未命中，已改为不区分大小写并用像素验证。两次色板截图抓到了遮挡设置窗的浏览器，测试改为仅将自己的窗口置顶采样；热键抽屉操作遗漏已同步。旧滚动条隐藏后 Windows 保留的 SCROLLINFO 曾导致假越界，最小复现实测客户区 1104px、控件底 1084px，助手现仅在相应滚动条样式启用时使用其范围。运行时首轮 19/22 因旧脚本截断多行状态而丢失计数/提示/尺寸，完整读取后 22/22。失败日志没有计入通过证据，均保存在验证目录（含 `*-previous-*.log`）。
- **正式包**：`tools/make_zip.py` 已从 `1.3.0-2A` 改为 **`1.3.0`** 并移除预览提示。EXE **1,463,296 字节**；ZIP **599,649 字节**，内含单 EXE 与 UTF-8 BOM README；7 档图标、1 清单有效；25 个导入中 14 个真实 DLL 均为 Windows 系统文件，另 11 个是 API set。build、dist 与 ZIP 内 EXE 逐字节一致。
- **截图与文档**：`docs/settings.png` 为关闭 MAG_DIAG 后真实截取的默认暖白/中文/折叠态。`build/v130-final-validation/review-settings-*` 留存中英 × 4 主题 × 折叠/展开及展开底部共 24 张正常产品截图；专项还保留副屏 150% DPI 截图。README、CLAUDE、STATUS、ROADMAP 已同步；原始结果与本轮数据集中在 `build/v130-final-validation/`。
- **验证边界**：本轮未切换系统主题、全局 DPI 或分辨率，未新增 90°/180° 实测；System 浅色映射与通知、手选 FluentDark 以及 DWM 深色标题栏已测，不能据此声称实测了 OS 从浅到深的真实广播。控件可达性覆盖长内容双向滚动；MAG_DIAG 调试长文本供脚本完整读取，不把其超长诊断在屏幕上的截断称为普通产品文案。字体/像素实测依赖本机可用字体与 125%/150% DPI，未宣称覆盖所有系统字体替换。历史 v1.2.1 配置丢失事件仍未解决。
- **配置/交付**：真实用户配置 SHA-256 前后一致；只对其做哈希核对，没有把真实配置作为测试夹具。v1.3.0 正式提交、tag `v1.3.0` 与 GitHub Release 见文末更新日志。

#### `[x]` 人工审图定向回修（2026-12-04）

- **范围与约束**：在现有 2B 工作区继续，仅修复 `src/app/control_window.cpp` 的三处绘制问题；不回退 2B、不改 Backlog、控件 ID/句柄/热键索引不变；不提交、推送、打 tag 或发布。所有桌面测试仍先导入 `_test_profile.py`，真实用户配置只做前后哈希比较。
- **本质 / 障碍 / 因果链**：控件矩形与文本测量通过不代表最终像素正确。副屏按钮缩小 ← GDI+ 依据分辨率自动换算尺寸 ← 三参数 `DrawImage` 未指定物理目标宽高 ← 位图 144 DPI 与目标 HDC 120 DPI 不一致；主按钮失去强调色 ← 角色回退 Secondary ← `GetPropW` 把空句柄当缺省 ← `Primary == 0` 被存为 NULL；Header 左半段缺线 ← 父窗分隔像素被盖住 ← 不透明 STATIC 覆盖整段高度 ← 标题高度没有为底线保留 1px。杠杆点均为现有绘制调用/角色值/布局边界，无需增加补偿绘图层。
- **五问复用链**：①平台 GDI+ 与 Win32 属性/布局已具备能力；②复用现有 `paint_button`、共享 D-4 色板、ImageGrab/双屏与配置隔离 harness；③已有依赖足够，不增加任何库；④没有新增模块/组件，不需要引入公开 GUI 实现；⑤不自建组件，只改三行生产代码，并将真实像素检查加入 `verify_v130.py`。
- **三处修复**：`ButtonKind::Primary = 1` 避免 NULL 角色；按钮 `DrawImage(..., width, height)` 按物理像素 1:1 绘制；标题 STATIC 高度改为 `header_h - 1`，露出父窗分隔线。相对本轮开始时的增量 diff 保存在 `ui-paint-fix/source-fix.diff`。
- **TDD 红 / 绿**：新增 83 项检查（80 项像素 + 3 项实际显示器/DPI 前置），覆盖中英 × 4 主题 × 折叠/展开 × 125% 主屏/150% 副屏的 32 个组合。生产代码未改时 **3/83、80 失败**（主按钮 32、分隔线 32、副屏边界 16）；修复后 **83/83、0 失败/0 跳过**。边界测试最初误要求抗锯齿边缘逐像素完全对称，修订为四侧边界可见描边与内部正确填充；修订后的同一断言再次跑保存的旧 EXE，仍为 80 失败。日志/像素 JSON：`ui-paint-fix/red-final.*`、`green.*` 与 `settings-paint-pixels.json`；旧/新 EXE 哈希随记录保留。
- **真实失败保留**：全套门禁首轮 `features` 语言比对失败，差值 **72.72/通道**。截图证实 fresh 一侧抓到了滚动前底部按钮；隔离复现 3 次有 2 次在立即采样时出现同值，而等待绘制完成后为正确开关。`verify_features.py` 在滚动后同步既有待绘制区及 DWM，明确不使用 INVALIDATE，避免用强制重绘掩盖旧文残留。失败日志、截图和三次复现数据保留在 `ui-paint-fix/`；重跑语言比对恢复 **0.00/通道**。
- **全套门禁**：`./build.sh test` **6178/6178**；release / package / `check_resources.py dist/ScreenMagnifier.exe` 均退出 0。正式版本号仍为 `1.3.0`；14 项活动桌面门禁全部按新哈希重跑并退出 0，不沿用旧哈希缓存；逐项时间戳为 `2026-12-04 14:36:18–15:14:26 +08:00`。v130 **261/261、0 跳过**（原 175 + 绘制回归 83 + 测试前置 3）；runtime 22/22、visual 5/5、性能最终 7/7。生产代码相对本轮起点仅三行修改，渲染代码未改。
- **其余失败与测试同步**：v130 两轮曾因恢复键仍为旧配置、GPU 单样本 `36.906–51.497ms` 失败；保存的旧 EXE 单跑原 2A 也复现 `52.006/74.331ms` 及自动降级后的像素不符，因此不能归为本次三行修复独有。录键改用同一原生输入队列，实录配置到 `[2,74]` 后才测提示；像素采样补齐待绘制区/DWM 同步（期间曾抓到白色背景）。Bicubic 改固定 20 次/60ms 的源像素更新，避开 oracle 样本足迹，增加新帧/新 ticks 前置断言，保留全部采样，**8ms/像素门槛不变，不循环重试直到达标**。最终最后样本为 `0.040/3.431ms`，独立 oracle 误差仍 `0.047/0.016`、最大 1；该轮 4× 中间样本仍有 **26.069ms**，不能称所有 GPU 样本均低于 8ms。失败日志和实验脚本均留存，未改渲染路径或自动降级规则。
- **性能边界**：本轮首次性能门禁静态 CPU **7.01%**（58 帧 / 15.9fps）超过 5%，该次退出 1；最终通过样本静态 0.00%、动态 4.30% / 56.2fps。无放大镜时另观测到 GPU 100% 和多进程 CPU 活动，后续 GPU 样本 65%，仅为环境相关证据，不能断言已定位波动根因。`ui-paint-fix/perf-initial-failed.*`、`environment-*`、`v130-initial-failed.log`、`2a-before-diagnostic.log` 与 `*-previous-*.log` 保留；历史 2A 动态 11.72% 超预算声明继续有效。
- **产物 / 截图**：EXE **1,463,296 字节**，SHA-256 `787f06bb2afd06eb00fe075d1ee389fd190794d0e419292b373f911bace55531`；ZIP **599,649 字节**，SHA-256 `43ed1bafc61e04830b81c6d3e7908df28ce7ac0124666b5cf17b162fc49595c3`。build/dist/ZIP 内 EXE 逐字节一致；真实配置前后仍为 `0c752282f51ef52c7c11095965ab03a8818bbc4c0f9684b02ae396d5b1952d8a`。关闭 MAG_DIAG 重拍 24 张中英/主题/折叠/展开截图及 2 张 150% 副屏截图，覆盖 `docs/settings.png`；26 张图的哈希、DPI、模式及 EXE 哈希见 `review-capture-manifest.json`。默认中文暖白图已检查黑色主按钮和完整顶部底线；副屏图已检查抽屉/分段/底栏铺满。正常状态栏 10 场景仍需 40–60px / 可用 75px。未切换系统主题/DPI/分辨率/方向，未提交/推送/tag/发布。

#### `[x]` P1-1：设置窗信息架构与路线 A 视觉重构 —— 2 列常用主区 + 2 个可折叠抽屉（落实 `D-2` & `D-4`）
- **完成记录**：修改 `src/core/config.*`、`src/app/ui_draw.*`、`src/app/control_window.*`、`src/app/app_host.cpp`、`src/core/i18n.h`；复用既有原生控件与 GDI+ 骨架。`./build.sh test` 6178/6178；`verify_v130.py --require-live-desktop` 261/261、0 跳过；同一最终二进制 14 项门禁通过，具体命令、像素、DPI 与性能数据见本轮验收表。
- **视觉体系焕新（路线 A，改 `src/app/ui_draw.*` + `src/app/control_window.*`）**：
  1. **消除原生方框割裂感**：所有数值输入框（倍率、预设值 1–4、宽/高、边缘唤回毫秒）及 24 个快捷键录键框移除系统直角灰边（去掉 `WS_BORDER` / `WS_EX_CLIENTEDGE`），外包一层由 GDI+ 自绘的圆角容器（含默认态、悬停态、焦点高亮态边框与填充），并配合 `WM_CTLCOLOREDIT` 同步背景与文字色，彻底消除 Win95/XP 方框感；
  2. **去重影、强层级**：去掉厚重的多层灰色 `drop_shadow` 与偏老气的深蓝渐变，改用干净的 `1px` 细描边卡片 + 清晰画布/卡片亮度差 + 更大的内边距与留白；
  3. **现代控件质感**：
     - 布尔开关（如保持比例、跟随鼠标、浮窗随动、边缘唤回、显示边框/指针/准星、启动项）升级为现代胶囊 Toggle Switch（或细线圆角勾框，按 `D-4` 最终风格定稿）；
     - 分段控件（缩放算法、帧率、滤镜、滚轮缩放、选区形状、语言）升级为槽位胶囊分段条（Segmented Pill Rail）；
     - 底部主按钮（「开启放大 / 停止放大」）建立清晰主次层级，与次要按钮及禁用灰态拉开对比；
  4. **多主题实时切换与原生窗口协调**：实现 `D-4` 定义的 `UiTheme` 4 档切换（默认 `SwissLight` 极简暖白，另提供 `FluentLight`、`FluentDark`、`System` 跟随系统）；切换时同步刷新 `DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, ...)`、重建 `WM_CTLCOLOREDIT` / `WM_CTLCOLORSTATIC` 缓存 `HBRUSH`（确保深色模式下输入框无白底穿帮）并整窗重绘；
  5. **色板参数化**：所有颜色集中定义在 `ui_draw.cpp` 的 3 套 `Theme` 常量表中（不散落硬编码），运行时按生效主题解析。
- **布局设计**：
  - **顶部栏**：标题 + 「恢复默认」+ 「中文 / English」不变。
  - **常用主区（2 列，始终展开）**：
    - 列 0：`放大倍率`（滑块 + 4 预设按钮 + 带小标签「预设倍率」的 4 个编辑框） + `选区形状`（4 形状 + 1–4 槽位 + 「保存选区」+ 圆角滑块）；
    - 列 1：`放大窗口`（宽/高 + 「应用」+ 大小滑块 + 「适配选区」/「保持比例」+ 不透明度滑块） + `交互`（立即穿透 + 跟随鼠标 + 浮窗随动 + 滚轮缩放 3 段按钮 `D-3` + 边缘唤回）。
  - **折叠栏 1（`kIdToggleAdvanced = 1250`，跨 2 列，默认收起）**：
    - 标题：`▸ 高级设置（渲染、滤镜与启动）`（展开后 `▾`），右侧带当前配置灰字摘要（例如 `自动 · 60fps · 正常`）。
    - 展开内容（2 列并排）：
      - 左卡 `渲染与外观`：缩放算法、帧率档位、色彩滤镜、界面主题（`极简 / 浅蓝 / 深色 / 跟随`）、捕获排除自身、显示边框、显示指针/放大指针、中心准星；
      - 右卡 `启动与兼容`：开机自启、启动即鼠标穿透、启动时最小化到托盘、严格兼容模式。
  - **折叠栏 2（`kIdToggleHotkeys = 1251`，跨 2 列，默认收起）**：
    - 标题：`▸ 快捷键设置（24 项）`（展开后 `▾`），右侧带提示摘要（`点击录键 · Backspace 清空`）。
    - 展开内容（2 列并排）：`显示与倍率（12 项）` + `窗口与选区（12 项）`。
  - **底部常驻区**：状态栏 + 操作栏（`框选区域…`、`开启/关闭放大`、`冻结画面`、`复制画面`、`退出`；评估移除冗余的「保存设置」按钮或确认既有脚本依赖后同步清理）。
- **关键工程要求**：
  - 折叠区收起时仅 `ShowWindow(SW_HIDE)`，绝不销毁子控件句柄；保留既有所有控件 ID。
  - 展开/收起切换时使用 `WM_SETREDRAW` 成批刷新，窗口高度按 `min(natural_h, work_h - 40)` 自动扩展/回缩且不越出工作区底部；超长时启用现有横竖双向滚动条。
  - 中英文双语零裁切、零省略号（顺带根治 2A 自查发现的英文 `Restore defaults` / `Rectangle` / `Launch at startup` 省略号问题）、零重叠；2B 完成后同步将 `tools/make_zip.py` 收口为正式版 `1.3.0`（移除 2A 预览提示）并更新 `docs/settings.png` 展示默认紧凑折叠态。
- **对既有测试的影响**：
  - 同步更新 `tests/verify_features.py`、`tests/verify_v110.py`、`tests/verify_v120.py`、`tests/verify_v121.py`：在操作高级设置或快捷键控件前，先通过 `kIdToggleAdvanced` / `kIdToggleHotkeys` 展开对应折叠区；并新增折叠/展开、高度回缩、隐藏控件不可误点与中英切换零像素偏差的专项测试。

#### `[x]` P1-2：模式行为说明与非侵入式提示
- **完成记录**：修改 `src/app/control_window.*` 与 `src/core/i18n.h`，复用 1 个原生 Tooltip 及现有状态同步；动态槽位、实际悬停、恢复键重绑、冻结与中英即时切换均由 `verify_v130.py --require-live-desktop` 的 175 项全过验证。正常产品状态栏另测 10 个中英场景，40–60px 文字完整显示在 75px 行区内。
- **实现要点**：
  - 在 `ControlWindow` 复用系统原生 `TOOLTIPS_CLASSW`（单 Tooltip 句柄挂载到需要解释的子控件，零第三方库）：
    - 「跟随鼠标模式」：说明采样中心随光标移动，退出后无损恢复固定选区；
    - 「浮窗随动」：说明放大窗口贴近光标自动避让屏幕边缘，缩放按当前浮窗同比例调整，穿透态停靠屏幕边缘可唤回；
    - 「滚轮缩放」：说明仅可操作态生效，穿透态直接透传底层应用；
    - 「边缘唤回」：说明穿透态停靠边界达设定毫秒数即亮框唤回交互；
    - 「选区槽位 1–4」：按最新 `config_.selection_slots[i]` 动态更新提示文本（例如 `槽位 1：320×240 @(1120, 570) · 矩形`）；
    - 「倍率预设输入框」：说明修改对应按钮及 `Ctrl+Alt+1..4` 跳转倍率。
  - 状态栏场景化短提示：
    - 穿透态直接拼入操作提示（如 `鼠标穿透中（停靠边缘唤回或按 Ctrl+Alt+P）`，快捷键动态取当前绑定文本）；
    - 冻结态提示 `画面已冻结（Shift+拖动可浏览周边，拖动/缩放仍可用）`。
- **验收标准**：
  - 中英文双语词表补齐，切换语言后所有 Tooltip 文本与状态栏短提示即时更新，无残留旧语言字符。

---

## 五、阶段三：v1.3.1（设置窗滚动花屏紧急热修）— 已正式发布

### `[x]` P0-6：修复设置窗滚动时子控件 `BitBlt` 脏搬移与未重绘导致的花屏残影
- **执行边界（2026-12-04）**：基线 HEAD `cc72e02`；开始时仅本计划有用户新增的排期改动，完整保留。只实施 P0-6，生产改动限于 `control_window.cpp` 和两个版本脚本；不实施 P2-1/P2-2，不提交/推送/打 tag/发布。
- **五问复用链**：①原生 Win32 `DeferWindowPos` / `SetWindowPos` / `RedrawWindow` 完全覆盖目标；②复用现有 `place` 布局、抽屉、`wheel_zoom_steps` 和 `_settings_ui` / `_test_profile` / 桌面截图工具；③现有系统 DLL 足够，无新依赖；④核对 Microsoft Learn 的成熟平台约定，失败 HDWP 不可继续调用 `EndDeferWindowPos`；⑤不新增组件/服务，失败时按收集的位置逐项原生回退，统一在最终稳定布局后重绘一次。参考：<https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-deferwindowpos>、<https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos>、<https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-redrawwindow>。
- **完成记录（2026-12-04）**：`control_window.cpp` 的 `place` 收集原有控件位置，以 `BeginDeferWindowPos` / `DeferWindowPos` / `EndDeferWindowPos` 一次提交，统一使用 `SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_NOREDRAW`。HDWP 失败后不结束无效批次，按原生 `SetWindowPos` 回放全部位置，避免丢失失败前尚未提交的定位。稳定布局末尾统一 `RedrawWindow(RDW_INVALIDATE | RDW_ALLCHILDREN | (visible ? RDW_UPDATENOW : 0))`，四条滚动消息、尺寸/DPI/语言更新复用这一出口，避免重复重绘；保留所有 HWND、控件 ID、抽屉与隐藏状态，无 `WS_EX_COMPOSITED`。
- **边界与复用**：竖向目标先夹紧再判断是否移动；横/竖高精度滚轮复用 `wheel_zoom_steps`，补方向归一化、换向/切轴/不可滚动/边界残量清零，完整一格前不重排。`make_zip.py` 版本为 `1.3.1`，manifest 为 `1.3.1.0`；无渲染、热键索引或 v1.4.0 功能改动。
- **TDD 与真实像素证据**：先补 `tests/verify_v131.py`，生产代码未改时已获得有效红灯（`red-final/`：28/56 像素失败、52/123 总断言失败，无遮挡且偏移一致）。最终脚本再次运行保存的原版 v1.3.0 EXE：**64/147 失败，其中 32/56 像素失败**，最坏平均通道误差 **13.48882943**，日志/截图在 `red-final-rectangular/` 和 `red-final-rectangular.log`。修复后同一最终 EXE：**147/147，0 跳过；56/56 像素场景平均误差 0.00、最大通道误差 0、变化像素 0**，见 `scroll-final/`。两主题 × 两屏真实 120/144 DPI，双抽屉展开实际 **142** 个可见原生子控件；覆盖快速滚轮往返、长连发、竖向行滚动、原生拖条及 `SB_THUMBTRACK`、窄窗横滚、水平/Shift 滚轮、小步累积/内部换向/边界清零、句柄与隐藏父窗保持。
- **采样纪律与失败留档**：实际图仅等待 DWM 合成，不主动失效/刷新子控件；之后才全树干净重绘生成参考。初稿主动刷新掩盖像素故障，已移除；重复 STATIC ID 计数、原生拖条输入尚未结束、移除滚动条仍返回旧 SCROLLINFO 的测试问题均已修正。副屏圆角曾混入桌面变化（16 个场景仅少量角落像素差 1–6），仅对测试 HWND 设置 `DWMWCP_DONOTROUND`，完整不透明客户区仍严格要求零误差；产品圆角不变。旧采样与各次失败日志保留，未计为通过。
- **完整收口**：`./build.sh test/release/package`、独立资源检查通过；**6178/6178 核心检查、14/14 活动桌面门禁、v130 261/261、v131 147/147、runtime 22/22** 全绿，构建/分发/ZIP 内 EXE 逐字节一致，真实配置哈希不变。全量门禁无跳过缓存，2026-12-04 **18:57:14–19:08:26 +08:00** 全部对应同一最终 EXE；详细产物哈希、性能样本与边界见第九节 v1.3.1。
- **实测故障现象（2026-12-04 用户实机上报）**：展开设置窗「高级设置」与「快捷键设置」（约 110+ 可见子控件）后使用滚轮或拖动滚动条滚动，控件文字出现横条切碎，连续滚动时 `显示边框`、`1 2 3 4 保存选区` 等控件块沿垂直方向阶梯状重复残影（严重花屏）。
- **根因链（已定位 `src/app/control_window.cpp`）**：
  1. `WM_VSCROLL` / `WM_HSCROLL` / `WM_MOUSEWHEEL` / `WM_MOUSEHWHEEL` 每次滚动调用 `layout_controls()`；
  2. `layout_controls()` 对全部 110+ 子控件逐个调用 `MoveWindow(h, x, y, w, h, TRUE)`；
  3. 未指定 `SWP_NOCOPYBITS` 时，Windows 对尺寸未变的子窗口移动默认执行屏幕像素 `BitBlt` 搬移；当相邻行控件在滚动步长中发生位置重叠或连续滚轮尚未完成前帧绘制时，直接将旧位置残缺/重叠像素搬移至新位置；
  4. 滚动消息末尾仅调用 `InvalidateRect(hwnd, nullptr, TRUE)`；父窗带 `WS_CLIPCHILDREN`（严禁加回 `WS_EX_COMPOSITED`），它只失效父窗背景，不保证移动后所有子控件完整重绘；局部有效区保留与未完成的绘制叠加，使脏像素滞留并在连续滚动中被反复复制。实际红灯不等同于断言每个子控件从未收到任何 `WM_PAINT`。
- **实现要点（零新依赖，严守不加回 `WS_EX_COMPOSITED` 红线）**：
  1. 在 `layout_controls()` 中改用 `BeginDeferWindowPos` → 批量 `DeferWindowPos(..., SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_NOREDRAW)` → `EndDeferWindowPos` 原子提交所有子控件新位置（若 `DeferWindowPos` 返回 null 按 Win32 约定回退 `SetWindowPos(..., SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_NOREDRAW)`）；
  2. 滚动路径与 `layout_controls()` 结束时，改用 `RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | (visible ? RDW_UPDATENOW : 0))`，确保父窗 GDI+ 双缓冲背景与全部可见子控件在单次帧内同步干净重绘，同时绝不暴露隐藏父窗；
  3. 同步收紧 `WM_VSCROLL` 边界 clamp 至 `[0, max_y]`（避免触底/触顶无效重排重绘），并为设置窗 `WM_MOUSEWHEEL` / `WM_MOUSEHWHEEL` 补高精度滚轮残量累加（兼容触控板平滑滚动）；
  4. 升级打包版本号：`tools/make_zip.py` 改为 `VERSION = "1.3.1"`、`tools/embed_resources.py` manifest 改为 `1.3.1.0`。
- **验收标准**：
  - 新增真机滚动像素回归（TDD 先在 v1.3.0 二进制上复现失败，再修复转绿）：展开高级与快捷键双抽屉，连续发送多步 `WM_MOUSEWHEEL`（含快速连发）、`WM_VSCROLL`（含 `SB_THUMBTRACK` 滑块拖动）以及窄窗横向 `WM_HSCROLL`，在多处停靠点截取设置窗并与“直接定位到同滚动偏移且强制干净重绘”的参考图逐像素比对，断言平均通道误差 `0.00` 且最大残影像素差为 `0`；
  - 同一最终 `1.3.1` 二进制全套 14 项门禁与 `6178` 核心单测全绿、空闲 CPU/内存无退化、真实用户配置哈希不变。

---

## 六、阶段四：v1.4.0（`B-2` 按住临时放大 + `B-1` 跟随键盘焦点/文本插入点）— 已发布

> **实际执行顺序**：在 `v1.3.1` 基线收口后，先完成 **阶段 4A（`P2-1` Hold-to-Peek）→ 阶段 4B（`P2-2` 跟随键盘焦点/文本插入点）**，再统一完成 UI、打包和全套门禁。

### `[x]` P2-1：按住临时放大（Hold-to-Peek，落实 `B-2` / `D-5`）
- **2026-12-06 回修复验**：临时 peek 不启动焦点线程；侧键四路径与单键 No 恢复通过，核心 6269/6269、v140 35/35、全量 16/16。10 秒隐藏空闲样本为 0.16%，严格 0.00% 目标仍未达；物理侧键待人工签收，证据见第九节。
- **实现要点**：
  1. **事件与配置模型（`src/core/events.*`、`src/core/config.*`、`src/core/i18n.h`）**：
     - `HotkeyAction` 严格在 `CopyMagnified = 23` 后追加 `HoldToPeek = 24`（`0..23` 枚举值与既有 JSON 键名零变动），默认 `Unbound`；
     - `events.h` 新增 `HotkeyReleased { std::uint32_t id; }`（或扩展事件载荷），保持跨线程值拷贝契约；
     - 补齐中英文词表与设置窗快捷键卡片展示（放在「显示与倍率」卡中，动态适应 13 + 12 行高度计算，确保双语零裁切）。
  2. **输入线程按住/松开检测（`src/platform/input.*`）**：
     - 当 `HoldToPeek` 已绑定且未开「严格兼容模式」时，在 `InputThread` 启用对应键盘/鼠标低级钩子，按下发 `HotkeyPressed(HoldToPeek)`（屏蔽连发 repeat，避免按住不动反复触发），松开发 `HotkeyReleased(HoldToPeek)`；
     - 开启「严格兼容模式」时，按下由 `RegisterHotKey` 触发，松开由 `InputThread` 16ms 定时轮询 `GetAsyncKeyState(vk)` 检测并发布 `HotkeyReleased`；
     - 仅未吞键键盘 / WM_HOTKEY 路径在 peek_held_ && peek_poll_release_ 期间异步检测释放；吞 DOWN 的鼠标路径禁止此检查，依赖匹配 UP 及取消注册/重绑/停止清理。
  3. **应用层状态机协同（`src/app/app_host.*`）**：
     - 仅在按下时状态为 `Off` 才进入 `peek_active_`：记录进入前的 `follow_cursor` 状态，临时开启放大镜并按当前光标实时跟随（沿用浮窗随动设置与否），**绝不写入 `config_.follow_cursor` 或修改固定选区/槽位**；
     - 松开时若 `peek_active_` 为真，立即退出临时态关闭放大镜回到 `Off` 并恢复原 `follow_cursor` 与固定选区；若按下前放大镜原本已开启，忽略本次按住/松开，不误关常驻放大镜。
- **验收标准**：
  - 核心单测覆盖 `HoldToPeek = 24` JSON 往返、旧 24 项配置无缝兼容、`HotkeyReleased` 与按住/松开状态恢复逻辑；
  - 真机测试覆盖关闭态按住开启（默认跟随鼠标）→ 移动光标实时跟随 → 松开自动关闭并复原固定选区/配置、开启态按住不误关、严格兼容模式轮询松开、鼠标侧键绑定按住松开，以及设置窗双语排版与滚动可达。
- **完成记录（2026-12-05）**：按键动作追加为索引 24，默认未绑定；普通模式复用低级键盘/鼠标钩子并区分首次按下与松开，严格兼容模式通过 RegisterHotKey 按下及 InputThread 轮询释放；补修后异步释放兜底仅限未吞键路径，鼠标通过配对 UP 结束。应用只在 Off 态进入 peek 临时态，松开关闭并恢复固定选区与 follow_cursor 运行态；原放大镜开启时按住/松开不改变常驻状态。
- **TDD / 回归证据**：初轮基线红灯为缺少新增 API 的编译失败；本轮核心 6242/6242、最终 v140 24/24，包含 Mouse4/Mouse5 录键保存/冷启动四路径、单键告警及两档滚轮尺寸策略。完整日志、最终哈希和物理输入验证边界见第九节。

### `[x]` P2-2：跟随键盘焦点 / 文本插入点（落实 `B-1` / `D-6`）
- **2026-12-06 回修复验**：独立鼠标/焦点锚点、旧焦点过滤、无关位置事件过滤、线程内 UIA 复用/超时与消息队列就绪顺序、默认恢复/固定选区清理已通过回归。10 秒隐藏空闲样本为 0.16%，严格 0.00% 目标仍未达；覆盖限当前独立测试控件，详情见第九节。
- **工具链实测前提**：已确认本机 `ziglang` MinGW-w64 原生完整提供 `uiautomation.h`、`oleacc.h`、`uiautomationcore.def`、`oleacc.def`，全部为 Windows 10/11 系统自带 DLL，零第三方依赖。
- **实现要点**：
  1. **配置与事件（`src/core/config.*`、`src/core/events.h`、`src/core/i18n.h`）**：
     - `AppConfig` 新增 `bool follow_focus{false};`（JSON 键 `"follow_focus"`，默认 `false`）；
     - `events.h` 新增 `FocusSampled { PointPx target_px; bool is_caret; };`；
     - 设置窗「交互」卡片（及托盘/右键菜单按需）新增开关「跟随键盘焦点 / 光标」（EN：`Follow keyboard focus`），补齐原生悬停 Tooltip 说明与双语词表。
  2. **独立后台焦点追踪线程（新增 `src/platform/focus_tracker.h/.cpp`，加入 `build.sh`）**：
     - **生命周期**：仅当 `follow_focus` 开启且放大镜处于非 `Off`、非临时 peek 态时启动工作线程（`CoInitializeEx(COINIT_MULTITHREADED)` 或独立 STA 线程 + `SetWinEventHook` 消息泵）；关闭放大镜或取消勾选时立即停止并 `join()` 线程、`CoUninitialize()`，0% 为设计目标，当前隐藏空闲实测及未达边界见第九节；
     - **三层递进探测（先快后全，全部在后台线程完成，永不阻塞 UI/渲染线程）**：
       - L1（Win32 原生微秒级）：`GetGUIThreadInfo(foreground_tid)` 读取 `hwndCaret` + `rcCaret` 转屏幕物理坐标（覆盖记事本/经典 Win32 编辑框/控制台等）；
       - L2（UIA 文本插入点）：由 `EVENT_OBJECT_FOCUS` / `EVENT_OBJECT_LOCATIONCHANGE` / `EVENT_OBJECT_TEXTSELECTIONCHANGED` 及节流防抖（~35ms）驱动，`IUIAutomation::GetFocusedElement()` → `TextPattern2::GetCaretRange` / `TextPattern::GetSelection` 读取精确插入点屏幕坐标（覆盖 Chrome/Edge/VS Code/Electron/WinUI/Word）；
       - L3（UIA 焦点元素回退）：非文本控件（按钮、列表、菜单、Tab 导航）取 `CurrentBoundingRectangle` 中心，过滤无效空矩形与超大整窗容器（宽或高超过所属显示器 `60%`），避免焦点落在大容器时视野乱跳；
     - **安全边界**：自动忽略放大镜自身进程窗口（防止操作设置窗时自激跳回）；对提权（Admin/UAC）窗口或慢响应 COM 调用静默跳过，绝不抛崩溃或卡顿渲染。
  3. **最近活跃者仲裁（`src/core/magnification_controller.*` 或纯函数 + `src/app/app_host.*`）**：
     - 在 `core/` 抽纯仲裁函数（便于完整单测）：记录当前活跃跟踪源（`Mouse` / `Focus`），鼠标移动超过死区（如 `8px`）切换为 `Mouse`，收到有效 `FocusSampled` 且位移超微抖阈值切换为 `Focus`；
     - 冻结态或关闭态不抢占采样中心；关闭「跟随键盘焦点」（且未开启「跟随鼠标」）时无损恢复原固定选区；与浮窗随动开启时自然避让焦点/插入点本身，避免放大窗口挡住正在打字的文本行。
- **验收标准**：
  - 核心单测覆盖 `follow_focus` 持久化往返、最近活跃者仲裁（死区防抖、鼠标/焦点交替接力、超大容器过滤、退出无损恢复固定选区）；
  - 真机活动桌面回归（隔离 `APPDATA`）：在独立测试编辑框/多控件窗口中打字与 `Tab` 切换焦点，验证采样中心准确跟踪插入点与焦点按钮，且移动鼠标超过死区后平滑切回跟随鼠标、放大自身设置窗时不自激、关闭后线程彻底退出且空闲 CPU 回到 0%。
- **完成记录（2026-12-05）**：新增 `FocusTracker` 独立 COM/WinEvent 消息线程与三层采样（Win32 caret → UIA 文本插入点/选择 → 焦点控件边界中心）；无效/超大矩形过滤及最近活跃者仲裁留在无 Windows 头的 core 纯逻辑。仅 follow_focus 开启且放大镜非 Off 时工作，关闭开关/放大镜即 join 并释放 hook/COM。设置窗增加 ID 1209 与原生 Tooltip，快捷键录键框扩到 ID 1124，并保留现有 ID 与滚动布局路径。
- **活动桌面结果与边界**：独立测试进程内多行编辑框的 caret、UIA 回退按钮、双跟随接力、设置窗不自激、关闭/取消开关后的线程退出均通过；证据在 `build/v140-validation/rerun-20261205T222219+0800/v140-final/verify_v140.json` 与门禁日志。此结果覆盖本机测试控件和当前桌面，不外推为所有 UIA 提供方或提权/UAC 窗口均兼容。

---

## 七、明确不做 / 归档项（已移出规划）

| ID | 事项 | 归档说明 |
|---|---|---|
| `B-3` | 中心像素坐标与取色（HEX/RGB 一键复制） | 已决策不纳入后续版本，保持核心放大体验精简聚焦。 |
| `B-4` | 放大画面直接保存为 PNG（基于系统内置 WIC） | 已有 32 位 `CF_DIB` 剪贴板复制满足主流程，已决策不排期。 |
| `B-5` | HDR 显示器色彩适配（`DuplicateOutput1` + 色调映射） | 已决策不纳入后续版本。 |
| `B-6` | 色彩滤镜切换全局快捷键 | 已决策不纳入后续版本（索引 `24` 已分配给 `HoldToPeek`）。 |

---

## 八、必守工程红线与通用验收门禁

后续在 Codex 中推进任何改动时，必须遵守以下约束（与 `CLAUDE.md`、`docs/ROADMAP.md` 一致）：

1. **轻量与零依赖红线**：保持 ~1.4–1.6 MB 单文件便携、仅依赖 Windows 10/11 系统 DLL、不引入第三方 GUI/图像库、空闲工作集与 CPU 维持低预算。
2. **快捷键索引兼容**：既有 HotkeyAction 0..24 枚举值不可重排；HoldToPeek = 24 已占用，未来动作只能继续末尾追加。
3. **生命周期与线程安全**：拓扑变更重建必须先 `render_->request_stop()` + `join()` 再 `captures_->rebuild()`；`~RenderService()` 严禁回调 `cfg.captures`。
4. **渲染与 UI 红线**：设置窗严禁加回 `WS_EX_COMPOSITED`；隐藏设置窗时不触发高频 UI 刷新；所有新渲染逻辑必须兼容非对称多屏负坐标与 `GpuFrame::rotation`（`0° / 90° / 270°`）。
5. **隔离配置测试红线**：所有端到端 Python 验收脚本须以隔离 `APPDATA` 运行，严禁破坏用户真实配置。
6. **标准验证命令**：
   ```bash
   ./build.sh test
   ./build.sh release
   ./build.sh package
   python tools/check_resources.py dist/ScreenMagnifier.exe
   python tests/verify_package.py
   python tests/verify_features.py
   python tests/verify_visual.py
   python tests/verify_multimonitor.py --require-pixels
   python tests/verify_v110.py --require-live-cursor
   python tests/verify_v120.py --require-live-desktop
   python tests/verify_v121.py --require-live-desktop
   python tests/verify_v130.py --require-live-desktop   # v1.3.0 新增专项回归
   python tests/verify_v131.py --require-live-desktop   # P0-6 连续滚动真实像素回归
   python tests/verify_v140.py --require-live-desktop   # Hold-to-Peek 与焦点/插入点跟随
   python tests/measure_perf.py
   ```
   *(若某轮改动涉及分辨率/旋转路径，按需补跑 `verify_resolutions.py`、`verify_rotation.py`、`verify_stress.py`。)*

---

## 九、验证记录与已知边界

<!-- maintenance-verification-20261207 -->
### v1.4.1 正式发布收口（2026-12-07，T-01～T-03 / T-04 初始化等待 / O-04）

- T-01 单活动实例与停止序、T-02 绘图表面缩容/释放、T-03 字号缓存及 Peek 发布防呆、O-04 弹窗正文等待均已补齐桌面复验；T-04 仅初始化等待有 2 秒上限，同步 join 最坏阻塞仍保留。
- 核心 6483/6483、真实输入 61/61、Python 10/10；release、package、资源检查通过。三项前置专项 + 单次连续 1→19 门禁全部退出 0（在版本升号前的同源码二进制 `a076abf9...` 上通过）；UI 2202/2202（312 精确像素零差异）、状态 3/3、v130 320/320、v131 151/151（56 滚动像素零差异）、v140 57/57、冲突 30/30、收口 60/60。
- 最终性能动态 9.77% 单核 CPU / 81.98MB / 55.87fps，7 项原预算通过。10s 隐藏空闲 0.31%（该样本严格零目标未达）；补充 30s 计时观测 0.00%；均无焦点线程/钩子残留。
- 首轮在第 17 项动态 CPU 14.06% 失败，完整保留；随后固定 ABBA 四次均通过，再另起完整流水线，未拼接前缀。历史波动原因未确认，不声称性能始终达标。
- **v1.4.1 最终发布产物**：EXE `1,572,864` 字节，SHA-256 `5a505ceeecb74e32d2f83797865e50c3cba7fed04e4b7f477fa25544c373c6b5`（`build/dist/ZIP` 内 EXE 逐字节一致）；ZIP `ScreenMagnifier-1.4.1.zip` `662,695` 字节，SHA-256 `415867f0ea1cc82622446aa3c9cf6111739d1f1742fdb493e4b56e348c99f129`。逐字节比对确认与通过 19 项桌面门禁的 `a076abf99666eaf2f21ead21c12f602f663fd6b0b2e92657eed18ae30b8f1848` 仅在偏移 `1570929` 处存在 1 字节差异（`RT_MANIFEST` 中 `1.4.0.0` → `1.4.1.0`），编译代码段与导入表（16 系统 DLL + 11 API-set）完全一致；最终 `1.4.1` 产物已复跑单测、打包与资源检查，未在隔离沙箱桌面重跑 19 项交互门禁。
- 测试期间真实配置 SHA-256 `3ab9738eff9f23e905a7a4fabd07e7ebe4ed747db57258a7df52ba18a254fbfe` 前后不变；剪贴板 7 格式恢复校验通过。
- T-04 慢 UIA join、T-05 安全/提权桌面丢 UP、O-01 实体侧键/驱动签收仍未闭环；O-02 CPU 波动及 O-03 历史像素差继续观测。未证明全部提供方、长期无内存增长、全部 GPU 帧或所有过渡帧。
- 已升级版本至 `1.4.1` 并提交打 tag 发布至 GitHub Releases；未实施 B-3～B-6。

详情见 [待处理报告](V140_PENDING_ITEMS_2026-12-06.md) 与本地归档 `build/v141-validation/closeout-20261207T212140+0800/report.md`。

<!-- v140-final-closeout:start -->
### v1.4.0 正式发布收口（2026-12-06，Round 6 UI 优化后）

在上一轮 `607c8935...` 收口（R-01 平台原生单次原子替换、`CmdReloadConfig` 全子系统同步及审查方 8 组增量修复）基础上，本轮完成设置窗缩放/抽屉展开防花屏与性能优化、高 DPI 布局修正及按钮/卡片分布优化：

- **UI 重绘与布局修复（`src/app/control_window.h/.cpp`）**：移除 `toggle_drawer()` 中 `WM_SETREDRAW(FALSE/TRUE)` 改用单次 `DeferWindowPos` + 一次性同步重绘；`WM_SIZE` 不再强刷 `RDW_UPDATENOW` 以合并拖拽帧；新增复用 32bpp DIB `PaintSurface`（`g.Clear` 清除复用表面防止抗锯齿边缘残留）与 DPI 缓存 `GdipFontCache`；纯色主题改 `SolidBrush`、视口外卡片裁剪、布局前收敛滚动条临界高度、改用 `AdjustWindowRectExForDpi` 并计入滚动条耦合高度；`Impl::set_status_text()` 跳过未变化文本的 `SetWindowTextW` 防止无意义擦除闪动。顶部左右卡片及高级设置左右卡片等高对齐，底部操作区左 4（主动作）+ 右 2（保存设置、退出）分组，行内状态/毫秒列右对齐。
- **验收（同一未改二进制 `236d048b...`）**：核心 6483/6483 + InputThread 50/50 + Python 单测 10/10 + `check_resources` 通过；新增 Round 6 UI 实机专项 `verify_round6_ui` **2202/2202（312 精确像素 0 失败；抽屉切换均值 37.984ms/最大 67.145ms，resize 均值 23.231ms/最大 52.530ms）**、`verify_status_updates` 3/3 通过。19 项交互桌面门禁分两段全部退出 0：首轮 `gates-20261206T211838+0800` 第 1–15 项（含 v130 320/320、v131 151/151、v140 全通过）通过，第 16 项 `verify_hotkey_conflicts` 1/30 失败（中文 Mouse5 取消场景弹窗正文未采到，根因未证实、原失败完整保留）；随后同一未改产物独立补跑第 16–19 项（`rerun16-19-20261206T223205+0800`）4/4 通过（冲突 UI 30/30、性能 7/7、收口 60/60、隐藏空闲完成）。注意：19 项为同产物 1–15 + 独立补跑 16–19，不冒充单次连续 1→19。
- **产物与截图**：EXE `1,572,352` 字节，SHA-256 `236d048b1e82a7f289b89eb86e9bec317b554fc3f65b9ce0a06391119ed4ed1e`；ZIP `662,391` 字节，SHA-256 `8720e3d08a180f1f2ef817641cf06236da42d49d9bf0fa12992726e3779db8dd`；build/dist/ZIP 内 EXE 逐字节一致，manifest 1.4.0.0，87 个构建/测试输入冻结。真实配置 SHA-256 `3ab9738eff9f23e905a7a4fabd07e7ebe4ed747db57258a7df52ba18a254fbfe` 前后不变。`docs/settings.png`、`docs/settings-dark.png`、`docs/settings-expanded.png` 已更新为 `236d048b...` 实机无遮挡截图。
- **性能**：`measure_perf` 动态 7.81% 单核 CPU / 69.62MB / 55.87fps（idle 0.39%、static 3.47%、frozen 1.55%、off 1.94%），7 项既有预算通过；10s 隐藏空闲 CPU 为 0.31%（未达到严格 0.00% 目标），焦点线程=0、焦点钩子=0。
- **既有边界与历史记录保留**：R-06 同步 join 最坏等待、OBS-01 历史 CPU 超预算、OBS-02 物理侧键人工签收与 UAC 丢 UP、OBS-03 历史状态栏第二行单次像素差异，以及上一轮 `607c8935...` 的性能/剪贴板夹具/截图补正记录均保留在对应验证目录，不将最终通过外推为普遍零 CPU/零内存增长。
- **证据**：`build/v140-validation/ui-closeout-20261206T202200+0800/`（含 `final-green-ui.log`、`green-status.log`、`serial-gates-after-dpi-fix.log`、`rerun16-19-20261206T223205+0800/report.md`）及上一轮 `build/v140-validation/final-closeout-20261206T173335+0800/report.md`。未实施 B-3～B-6；本次提交并发布 `v1.4.0` tag 与 GitHub Release。
<!-- v140-final-closeout:end -->

### v1.4.0 程序内快捷键重复冲突回修（2026-12-06，未发布）

本轮继续当前 main 未提交工作区，HEAD 保持 1fb53a3c652dcef86c5681ebf761182832106ef0；保留 P2-1/P2-2 与此前回修，未实施 B-3～B-6，未 commit/push/tag/线上发布。

- **纯逻辑与加载修复**：新增 find_hotkey_conflict、assign_hotkey_with_conflict_resolution、deduplicate_hotkeys；同动作不冲突，未绑定忽略，拒绝替换不改数组，确认后清空所有旧冲突。validate() 按索引保留首次绑定；磁盘配置清理提示独立于瞬时注册 notice，启动重注册不会覆盖，仍支持语言切换。
- **录键交互**：先检查程序内重复，原生 Yes/No 弹窗显示按键和原功能、默认“否”；拒绝时结束录键并恢复全局热键。单键重复按“重复确认→单键风险”顺序处理，两次均确认才保存；同功能同键直接结束且刷新原标签。两种模态返回后都检查捕获状态，设置窗关闭不会继续写入失效槽位。原生 MB_YESNO 没有 Cancel，Esc 不关闭该弹窗；按“否”可拒绝，不能把它写成 Esc 可取消。
- **注册防御**：InputThread 跳过后续相同 chord，仅写内部重复诊断，不调用 RegisterHotKey、不加入 out_conflicts 或低级钩子表；键盘/右键/中键/Mouse4/Mouse5/HoldToPeek 均覆盖，真实外部占用仍正常报告。
- **TDD 与验收**：原 validate 行为红灯 8/6296 → 核心 6424/6424；真实输入线程红灯 24/37 → 37/37；中英 UI 红灯 30/30 失败 → 30/30 通过。缺失 API 的编译红灯另行保留，不冒充运行期断言。正式 test→release→package→resources 均退出 0；原 16 门禁加新增冲突专项，共 17/17 从头串行同哈希门禁退出 0，无接续前缀。v130 320/320、v131 151/151、v140 57/57；32 布局场景与 56 滚动像素场景通过，mean/max/changed=0、无跳过。
- **产物与配置**：EXE 1,558,528 字节，SHA-256 b7d5c4d6ca3042802f48409a9db83c42d2ca77aa19cb6513d9ba6b4ea3823887；ZIP 654,295 字节，SHA-256 a39a414504ddaf2e61364ff0cd2a6718ad9e76ac6380971f728c4323449bdc9b。build/dist/ZIP 内 EXE 逐字节一致，manifest 1.4.0.0。直接导入 27 项、本轮新增 0，无新第三方产品依赖。真实配置本轮前后 SHA-256 均为 b2e75d656468d5ed5767effbe169f56ba8f6b7f75e61f92e21d5096ce475f562（本轮开始前已有用户修改，以本轮实际基线为准）。
- **性能与边界**：动态 7.03% 单核 CPU / 67.06MB / 55.84fps，冻结重复呈现 0，原七项预算通过。独立隐藏空闲 10.000398 秒：0.16%，本次未达到严格 0.00%；FocusTracker 1→0、hooks→0。Windows 注入/原生消息测试不替代物理侧键人工签收，未解决吞 DOWN 后 UAC 丢 UP 风险，未扩展所有 UIA 提供方/90°/180°/物理多 GPU 覆盖，不声称内存零增长或所有 GPU 帧 <8ms。保留所有历史与失败样本。
- **证据**：build/v140-validation/hotkey-conflicts-20261206T142241+0800/report.md、final-acceptance.json、artifact-integrity.json；附红绿日志、最终中英弹窗截图、夹具修正和本轮增量补丁。设置窗永久布局未变，原三张正常模式产品图保留。
- **失败与验证边界**：首轮 runtime 因旧脚本未处理新增重复确认，19/22，更新为显式确认并增加原功能解绑断言后 22/22；次轮末动态 CPU 11.33% 超过原 <10% 预算。其后交错对照：旧版动态 CPU 7.03/7.42/9.37%，新版 7.03/7.03/10.16%；新版另有一次冻结 CPU 4.29% 超过原 <3% 预算。第三轮在冲突专项 19/30：11 项因保存完成后立即读取原生 EDIT，早于下一次事件泵刷新；同一未改动 EXE 的定点探针确认标签在 92.676/98.484/117.495ms 刷新。测试改为在原有 3s 提交预算内同时等待配置与两个正确标签，定点 30/30；未改产品代码或放宽预算。所有样本和非零退出码保留，未用中位数替代正式门禁；未证明性能始终达标，也未对孤立超预算样本做因果归因。最终清单为另一次从第 1 项开始的完整门禁，不拼接前缀。中英模态/提示补测 6/6：启动提示热切换、重复框原生 Esc 行为、在第二个风险框中关闭设置窗后无失效提交且全局热键恢复。

### v1.4.0 真机体验反馈回修与交互增强（2026-12-06，未发布）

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


### v1.4.0 静置桌面独立全量复测（2026-12-06）

- 用户表示本轮不操作鼠标或桌面；脚本按原流程自行注入输入/切换窗口。未独立认证不存在任何物理输入；不将单次对照等同于因果归因。
- 未改产品源码、测试阈值或重新打包，EXE/ZIP 与前轮冻结哈希一致；核心 6269/6269、独立资源检查通过。全部 16 项门禁从头串行执行并退出 0，无接续旧通过项；v130 288/288、v131 151/151、v140 35/35，56 个滚动像素场景 mean/max/changed 全为 0。
- 隐藏空闲沿用相同 2 秒稳定 + 10 秒测量流程：前轮 0.16%，本次 0.00%；本次样本达到 0.00%，不代表所有运行均为零，也不能单次对照断言前轮开销由用户操作造成。FocusTracker 线程 1→0、hooks→0，设置窗与放大窗均隐藏。
- 动态 6.64% 单核 CPU / 78.83MB / 55.90fps，冻结重复呈现 0，原七项预算通过。所有样本完整保留，未择优丢弃本轮结果。
- Mouse4/Mouse5 设置录键保存与冷启动四路径通过，每次可见 ≥0.40s，held=True/presses=1/poll_releases=0；释放后 input_releases=1/poll_releases=0 并关闭，固定选区/配置无污染。仍是注入测试，物理侧键人工签收和 UAC 丢 UP 风险未消除；UIA/旋转/物理多 GPU/内存零增长/GPU 所有帧低于 8ms 的覆盖边界不变。
- EXE 1,550,848 字节，SHA-256 `908cbfccd0f7570f5af80bc0c2fde2e9eaac7ea5519d29bc784bfa54326195b7`；ZIP 650,173 字节，SHA-256 `477465bc7a150296b9befd096f6f833c19e61f5f4e9817354a3a0835d3df06ae`。build/dist/ZIP 内 EXE 逐字节一致；真实配置前后 SHA-256 `bfe09d47c5182048549742c4136d23d3fbd38b162f62dad1604b4d545c948c13`，HEAD 保持 1fb53a3，无测试放大镜进程残留。未 commit/push/tag/发布。
- 证据：`build/v140-validation/quiet-retest-20261206T105123+0800/final-acceptance.json`、`build/v140-validation/quiet-retest-20261206T105123+0800/artifact-integrity.json`、`build/v140-validation/quiet-retest-20261206T105123+0800/hidden-idle/measurement.json`；原审查清单已保存在本轮 before/，原红灯、失败和历史 CPU 样本继续保留。


### v1.4.0 五项代码审查回修：同哈希全量复验（2026-12-06，未发布）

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


### v1.4.0 侧键与交互补修：本地包已刷新，严格零 CPU 目标未达（2026-12-05，未发布）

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
### 正式 v1.3.1 热修（仅 P0-6，2026-12-04；已正式发布）

基线 `cc72e02`，全量编排 `python build/run_v131_final_acceptance.py` 在活动桌面串行重跑，**14/14 退出 0**，没有沿用成功缓存；v130 与 v131 两条命令合为一个版本回归门禁。每条子命令前后均核验 EXE、ZIP 和真实配置哈希，时间戳与结果见 `build/v131-validation/gates.json`；同一最终 EXE 的独立完整性审计 `python build/check_v131_final_artifacts.py` 退出 0。

| 命令 / 门禁 | 本次结果 |
|---|---|
| `./build.sh test`、`release`、`package`（门禁外构建） | 全部退出 0；核心 **6178/6178** |
| `tools/check_resources.py dist/ScreenMagnifier.exe`（门禁外资源核查） | 7 档图标、清单与 Explorer 图标有效；manifest **1.3.1.0** |
| `verify_package.py` | 中文/空格解压路径启动、实际放大、退出通过；仅 14 个 Windows 真实 DLL + 11 个 API set |
| `verify_features.py` | 语言、倍率、存槽及布局功能回归通过 |
| `verify_visual.py` | **5/5**，含四种形状与视口缩放 |
| `verify_multimonitor.py --require-pixels` | **0 失败/0 跳过**；270° 副屏及跨屏接缝 Point 均差全 **0.00** |
| `verify_multimonitor.py --require-pixels --bicubic` | **0 失败/0 跳过**；副屏 **0.73**，接缝左/右/整体 **0.63/0.68/1.06** |
| `verify_v110.py --require-live-cursor` | 通过；隐藏托盘空闲 CPU **0.00%** |
| `verify_v120.py --require-live-desktop` | 通过；光标与测试状态恢复、6 种剪贴板格式恢复核验通过 |
| `verify_v121.py --require-live-desktop` | 边框、拖边、关闭态动作、录键、托盘/单实例回归通过 |
| `verify_v130.py` + `verify_v131.py --require-live-desktop`（两者均要求真实桌面） | **261/261 + 147/147**，均 0 跳过；56 个滚动像素场景全部 **mean=0.00 / max=0**；原 83 项绘制/DPI 断言继续通过 |
| `verify_picker.py` | 通过 |
| `verify_runtime.py` | **22/22** |
| `verify_stress.py` | **15 次**显隐与拓扑广播通过，帧数到 **1311** |
| `verify_rotation.py`（当前方向） | 主屏 0°，2× 均差 **0.00**；未切换显示模式 |
| `measure_perf.py --label v131-release` | **7/7**，数据如下；正式门禁原始样本不被对照测量覆盖 |

| 场景 | 单核 CPU | 工作集 MB | 呈现率 / 帧增量 |
|---|---:|---:|---|
| 空闲（设置窗存在） | **1.56%** | **45.1** | **0.0fps / 0** |
| 静态源 | **1.17%** | **78.2** | **7.8fps / 29** |
| 冻结 | **0.78%** | **78.2** | **0.0fps / 0** |
| 60Hz 变化源 | **3.91%** | **78.4** | **56.2fps / 176** |
| 关闭放大后 | **0.39%** | **3.7** | **0.0fps / 0** |
| 隐藏设置窗/托盘（v110） | **0.00%** | — | — |

- 空闲工作集正式样本 45.1MB 高于 v1.3.0 历史 33.9MB、低于 50MB 门槛；为核清跨次差异，额外以同一夹具对保存的 v1.3.0 与最终 v1.3.1 各测一轮，两者均 **7/7**。旧/新空闲工作集 **33.68/33.73MB**、CPU **2.73/0.77%**，动态 **9.37/6.25% CPU、56.2/55.8fps**；未复现持续内存增长，也不据单次顺序对照宣称性能提升。见 `perf-comparison/summary.json`、`perf-old-control.log`、`perf-new-control.log`。
- 本轮静态源仍有 29 帧保守重绘，不能宣称所有静态场景均 0fps。历史动态 **11.72%** 超预算、GPU 瞬时超 8ms 与未归因波动保持有效；渲染代码和降级规则未变。v130 本次独立 cubic oracle 4×/8× 均差 **0.047/0.016**、最大误差 **1**，最终 GPU 样本 **0.036/0.035ms**，不作普遍时延保证。
- 主屏 **2560×1440 / 125% / 0°**，副屏 **1600×2560 / 150% / 270°**，副屏原点 **(-1600,-484)**。未改系统主题、DPI、分辨率或方向；未新增 90°/180°、真实双 GPU 接线或系统浅→深广播覆盖。历史配置丢失事故仍未恢复。
- 正式本地 EXE **1,463,808 字节**（较 v1.3.0 增 512 字节）；ZIP `dist/ScreenMagnifier-1.3.1.zip` **600,094 字节**，仅 EXE 与 UTF-8 BOM README。build/dist/ZIP 内 EXE 逐字节一致。
- EXE SHA-256：`fe17652891020738008ed20e5eb165a6753048caa53c3cc0a91e13aea7171d00`。
- ZIP SHA-256：`8b1d15ebfdd0b558b48bdfa6562808d047bcf1609d459ed56bbfab01ec03fe1a`。
- 本轮真实配置前后 SHA-256：`85cf4dd1730442f649fcbe342d5b25dead95261488de64cb70ed6712b535b8ce`（一致）；该值以本轮开始时的用户配置为准，全部桌面脚本仍经 `_test_profile.py` 隔离。
- 原始证据均在 `build/v131-validation/`：`baseline.json`、`gates.json`、`gate-attempts.jsonl`、`artifact-integrity.json`、`final-integrity-check.log`、`scroll-capture-manifest.json`、`scroll-final/scroll-pixels.json`、`red-final-rectangular/scroll-pixels.json`、构建/资源/各门禁与早期失败日志。红/绿各保存 56 对实际/干净参考图，截图索引记录逐图哈希与对应 EXE 哈希。`MAG_VALIDATION_DIR` 仅为既有 v130/性能脚本增加输出目录选择，不改门槛，v1.3.0 历史证据未被覆盖。
- P2-1/P2-2 保持待办；本版本已随 `v1.3.1` 提交并推送至 `origin/main`、附注 tag `v1.3.1` 及 GitHub Releases（上传 `dist/ScreenMagnifier-1.3.1.zip`）。

### 正式 v1.3.0（阶段 2B + 全版收口，2026-12-04）

全部门禁在活动桌面串行运行，`gates.json` 中 **14/14 退出 0**，每项哈希均对应同一最终 EXE。核心、构建、资源与额外截图/文字核查另行留档。

| 命令 / 检查 | 实测结果 |
|---|---|
| `./build.sh test` | **6178/6178**（新增 34 项主题配置兼容/往返/验证检查） |
| `./build.sh release`、`./build.sh package` | 均退出 0，正式 EXE / `ScreenMagnifier-1.3.0.zip` |
| `python tools/check_resources.py dist/ScreenMagnifier.exe` | 7 档图标、group 1、manifest 1、Explorer 图标有效 |
| `verify_package.py` | 中文/空格路径解压运行、实际放大、退出 0；仅 Windows 系统导入 |
| `verify_features.py` | 全部通过；真实输入、倍率/预设/选区、保存/恢复、滚动与配置恢复；中英重绘比对 **0.00/通道** |
| `verify_visual.py` | **5/5**，4 形状与调整窗口后倍率保持通过 |
| `verify_multimonitor.py --require-pixels` | **0 失败/0 跳过**；270° 副屏与接缝左右/整体 Point 误差均 **0.00** |
| `verify_multimonitor.py --require-pixels --bicubic` | **0 失败/0 跳过**；副屏均差 **0.48**，接缝左右/整体 **0.46/0.75/0.86**（阈值 2） |
| `verify_v110.py --require-live-cursor` | 通过；跟随、指针、开机/托盘启动、注册表恢复；隐藏空闲 **0.00% CPU** |
| `verify_v120.py --require-live-desktop` | 通过、0 跳过；冻结/复制/滤镜/浮窗/边缘恢复、双向滚动；6 种剪贴板格式恢复并核验 |
| `verify_v121.py --require-live-desktop` | 通过、0 跳过；边框/拖边/禁用文案/托盘自愈/单实例/友好录键 |
| `verify_v130.py --require-live-desktop` | **261/261**，0 跳过；保留原 175 项，增加 83 项绘制/DPI 回归及 3 项测试前置；四档冷启动、持久化、副屏 150% 字体/按钮像素通过 |
| `verify_picker.py`、`verify_runtime.py` | picker 通过；运行时 **22/22**，含全局快捷键接管与鼠标绑定实际触发 |
| `verify_stress.py` | **15 次**显隐与 `WM_DISPLAYCHANGE` 通过，帧数递增至 **1373** |
| `verify_rotation.py`（额外当前方向） | 主屏 0°，2× 像素均差 **0.00**；未做方向切换 |
| Bicubic 独立 CPU oracle（v130 内） | 4×/8× 均差 **0.047/0.016**，最大通道误差均 **1**；最终样本 GPU **0.040/3.431ms**，低于 8ms；4× 中间瞬时样本 26.069ms 如实保留 |
| `measure_perf.py --label v130-release` | **7/7** 预算通过，具体值见下表；按新 ticks 快照对齐采样 |
| 正常状态栏文字 / 本地图像核查 | 中英 10 场景，需 40–60px / 可用 75px；26 张正常模式截图更新，逐张哈希/DPI/最终 EXE 记录于 review-capture-manifest.json |

性能为本机本次样本，不作每轮恒定值的承诺。静态源仍可能因保守损伤重绘；2A 历史动态 **11.72%** 超预算样本和波动来源未归因的边界继续有效。可见设置窗的空闲 CPU 与隐藏托盘态区分如下：

| 场景 | 单核 CPU | 工作集 MB | 呈现率 / 观测帧增量 |
|---|---:|---:|---|
| 空闲（设置窗存在） | **1.55%** | **33.9** | **0.0fps / 0** |
| 静态源 | **0.00%** | **65.3** | **0.0fps / 0** |
| 冻结 | **0.78%** | **65.5** | **0.0fps / 0** |
| 60Hz 变化源 | **4.30%** | **66.4** | **56.2fps / 177** |
| 关闭放大后（设置窗存在） | **0.78%** | **2.3** | **0.0fps / 0** |
| 隐藏设置窗/托盘空闲（v110 独立采样） | **0.00%** | — | — |

- 环境：主屏 `2560×1440 / 125% / 0°`、工作区 `2560×1380`；副屏 `1600×2560 / 150% / 270°`，原点 `(-1600,-484)`、工作区 `(-1600,-484)..(0,2004)`。未变更系统主题/DPI/分辨率/方向。
- 最终 EXE SHA-256：`787f06bb2afd06eb00fe075d1ee389fd190794d0e419292b373f911bace55531`；ZIP SHA-256：`43ed1bafc61e04830b81c6d3e7908df28ce7ac0124666b5cf17b162fc49595c3`。
- 真实配置前后 SHA-256：`0c752282f51ef52c7c11095965ab03a8818bbc4c0f9684b02ae396d5b1952d8a`（一致）。哈希一致不代表恢复了历史丢失的配置。
- 原始证据：`build/v130-final-validation/gates.json`、`artifact-integrity.json`、`settings-paint-pixels.json`、`ui-paint-fix/`、`review-capture-manifest.json`、`perf-v130-release.json`、`normal-status-layout.json` 和全部 `.log`；可复跑编排 `python build/run_v130_final_acceptance.py`（按二进制哈希跳过已成功门禁，强制重跑可传门禁名）。
- 本版本随 `v1.3.0` 提交并推送至 `origin/main`、附注 tag `v1.3.0` 及 GitHub Releases（上传 `dist/ScreenMagnifier-1.3.0.zip`）。Backlog 均保持暂缓。


### v1.3.0-2A（2026-12-04）

| 命令 / 检查 | 最终结果 |
|---|---|
| `./build.sh test` | `6144/6144` |
| `./build.sh package`、`tools/check_resources.py`、产物一致性 | 构建成功；7 档图标与清单有效；build/dist/ZIP 内 EXE 相同 |
| `verify_package.py` | 中文及空格路径解压启动、实际放大、退出 0；14 个真实 DLL 导入均为系统组件 |
| `verify_features.py`、`verify_visual.py`、`verify_picker.py` | 通过；真实输入回归 0 失败；视觉 `5/5` |
| `verify_multimonitor.py --require-pixels` / `--bicubic` | 均 0 失败、0 跳过；Point 误差均 0.00；Bicubic 副屏/跨屏整体 0.74/1.05 |
| `verify_v110.py --require-live-cursor`、`verify_v120.py --require-live-desktop`、`verify_v121.py --require-live-desktop` | 全部通过；光标、剪贴板及隔离测试配置恢复通过 |
| `verify_v130.py --require-live-desktop`、`verify_runtime.py` | `56/56`、0 跳过；`22/22` |
| `verify_stress.py`、`verify_rotation.py` | 15 次显隐 + 拓扑广播通过；当前主屏方向 0° 误差 0.00；270° 路径由双屏脚本覆盖 |
| `measure_perf.py --label final` | 最终 7 项检查通过；静态/冻结/动态单核 CPU 1.56/0.00/5.47%，动态 55.5fps |
| 三轮交替性能对照 | 中位数预算通过；动态 CPU 范围 3.52–11.72%，一个单次样本超 10%，详见 2A 执行记录 |

- 最终二进制哈希与 14 项门禁逐项一致，见 `build/v130-validation/gates.json`；本轮未切换分辨率或方向，未新增 90°/180° 实测覆盖。
- 实际用户配置哈希与门禁前相同；历史 v1.2.1 配置恢复事故仍未解决，不以本轮隔离测试的成功恢复冒充找回历史原配置。
- 英文既有控件仍有省略号，2B 布局及 Tooltip 尚未开始；本轮没有提交、推送或线上发布。

### v1.2.1（2026-12-03）

- 活动桌面：`Default`；主屏 `2560×1440 / 125% / 0°`，副屏 `1600×2560 / 150% / 270°`，副屏原点 `(-1600,-484)`。本轮没有切换分辨率/方向，90°/180° 不属于本轮实测范围。
- 构建：`./build.sh test` 5965 checks passed；`./build.sh release`、`./build.sh package` 成功。本地 EXE `1,422,848` 字节；ZIP `ScreenMagnifier-1.2.1.zip`，资源为 7 档图标 + 1 清单；分发包 14 个真实导入均来自 Windows 系统。
- 验收通过：`tools/check_resources.py dist/ScreenMagnifier.exe`、`verify_package.py`、`verify_features.py`、`verify_visual.py`（5/5）、`verify_multimonitor.py --require-pixels`（0 失败/0 跳过）、`verify_v110.py --require-live-cursor`、`verify_v120.py --require-live-desktop`、`verify_v121.py --require-live-desktop`（59 项全过）、`verify_stress.py`（15 次开关 + 拓扑广播）、`verify_picker.py`、`verify_runtime.py`（22/22）。原始命令日志留在 `build/v121-validation/`。
- 性能：`python tests/measure_perf.py` 使用独立测试配置实测：空闲工作集 `48.2 MB` / CPU `0.00%` 单核；运行 `82.7 MB` / `6.56%` 单核、`56 fps`；关闭后 `3.0 MB`。首轮运行态 `10.31%` 未过 10% 门槛、对照复测旧版 `9.06%`/新版接近 `10%`；保留首轮与对照日志，明确 CPU 存在采样波动，本轮不宣称节能优化（该项优化已排入 v1.3.0 `P1-4`）。
- 验证中修复的脚本问题：边框原先不可见，旧视觉脚本默认开启边框比源图；本轮明确关闭视觉叠加后误差回到 `0.00`。跨屏 Tk 子窗口销毁曾导致 Python 访问冲突，独立根窗口后完整多屏脚本退出 0。
- **配置恢复事故（未解决）**：早期多屏脚本原生崩溃绕过 `finally`，随后重跑覆盖了遗留备份，导致 `%APPDATA%\Magnifier\config.json` 被测试配置替换（含选区 `[-140,590,140,790]`，输出 `560×400`，倍率 `2×`）。任务开始时配置未能找回，不能声称已恢复用户原配置。当前状态副本存于 `build/v121-validation/config-before-isolated-runs.json`；后续测试已改用独立 `APPDATA`，并验证实际配置逐字节未再变化。脚本现在在发现 `.json.multimon_bak` 时拒绝开始，防止再次覆盖恢复证据。
- `docs/settings.png` 更新为本次界面：友好热键与关闭态按钮；保留 3 列布局。已推送至 `origin/main` 并打 `v1.2.1` tag，未发布线上 GitHub Release。

---

## 十、更新日志

| 日期 | 版本/条目 | 变更摘要 | 验证结果 |
|---|---|---|---|
| 2026-12-07 | `v1.4.1` 正式提交与发布 | T-01/T-02/T-03、T-04 初始化等待及 O-04 加固验收后升级版本至 `1.4.1` / `1.4.1.0`，清理 `build/` 死链，提交 `main`、打 tag `v1.4.1` 并发布 GitHub Release。 | 核心 6483、输入 61、Python 10、资源检查 PASS；同源码 `a076abf9…` 通过前置 3/3 + 连续 19/19 与 UI 2202；最终 EXE `5a505cee…` 仅差 1 字节 manifest，ZIP `415867f0…` |
| 2026-12-03 | 初稿建立 | 汇总 v1.2.0 源码审查与产品评审意见，拆分为 v1.2.1 / v1.3.0 / Backlog，并列出 3 项待确认设计决策（`D-1`~`D-3`）。 | 仅文档创建，未改动代码 |
| 2026-12-03 | v1.2.1 / P0-1～P0-5 | 修复四形状内描边、单真源拖边与 Ctrl 比例反转、关闭态按钮禁用灰显与提示、标点/Num+ 解析、托盘与单实例；同步截图、包版本、文档与脚本。 | 5965 核心检查与上表活动双屏验收通过；性能波动与配置恢复事故如实记录；本地分发包完成、未线上发布 |
| 2026-12-03 | D-1～D-3 定稿 & v1.3.0 方案敲定 | 写入 D-1（浮窗同比例缩放 + 70% 单屏工作区上限）、D-2（2 列常用主区 + 2 个可折叠抽屉）、D-3（可配置滚轮缩放三档）；拆定 v1.3.0 执行顺序为 2A（核心/渲染）→ 2B（折叠 UI/提示），修复 P0-5 记录排版错位。 | 文档定稿，未改动代码 |
| 2026-12-03 | v1.2.1 本地提交 & 路线 A UI 视觉重构纳入 `P1-1` | v1.2.1 提交至本地 `main`（`fff7907`，`5965` 核测全过）；将路线 A 视觉重构细则补充进 `P1-1` 并拍板 `D-4`（极简暖白骨架为默认 + Fluent 浅色 / Fluent 深色 / 跟随系统 4 档可切换，附完整色板 Token）。 | `./build.sh test` 5965/5965 通过；`IMPROVEMENT_PLAN.md` 全案定稿 |
| 2026-12-04 | v1.3.0 阶段 2A 本地验收完成 | 实现浮窗尺寸基准、可配置滚轮/源区与冻结平移、右键子菜单、按需渲染、DXGI 原生损伤与真正 Catmull-Rom；修复真实穿透、隐藏 layered 生命周期与恢复默认滚轮同步；测试及截图自动隔离 APPDATA。 | 最终 8ms 二进制 14 项门禁均通过且哈希一致，核心 6144、专项 56、运行时 22 项通过；最终性能 7 项通过，历史动态 CPU 单次 11.72% 超预算留档；2B 未开始，尚未提交/推送/发布 |
| 2026-12-04 | v1.3.0 阶段 2B + 正式本地收口 | 从 0700c35 实现两列常用区、1250/1251 抽屉、D-4 四主题/圆角 EDIT/胶囊/开关、原生 Tooltip/动态槽位/场景短提示；包版本 1.3.0，更新截图/文档/验收脚本。 | 核心 6178、专项 175、运行时 22；同一最终 EXE 的 14 项门禁与性能 7 项全过；真实配置哈希不变；历史性能和硬件边界保留，未提交/推送/发布 |
| 2026-12-04 | v1.3.0 人工审图三项定向回修 | 三行修复按钮位图混合 DPI 缩放、Primary 零值回退与标题覆盖分割线；补 83 项真实像素/DPI 回归，并同步截图/测试采样。 | 红灯 80 项失败 → 83/83 绿灯；核心 6178、v130 261、runtime 22；新哈希 14/14 门禁；正式包/26 张正常图已刷新，失败/性能波动留档，真实配置不变 |
| 2026-12-04 | v1.3.0 正式提交与发布 | 更新 README 优化后说明图（极简暖白、Fluent 深色、展开态），收口文档状态并提交至 `main`、打附注 tag `v1.3.0`、推送远程并发布 GitHub Release（上传 `ScreenMagnifier-1.3.0.zip`）。 | 复跑 `./build.sh test` 6178/6178、资源与三方 EXE 哈希一致（`787f06bb...55531`），ZIP 哈希 `43ed1baf...5c3` |
| 2026-12-04 | 立项 v1.3.1 热修 & v1.4.0 规划定稿 | 定位设置窗滚动花屏根因（`MoveWindow` 默认 `BitBlt` 脏搬移 + `WS_CLIPCHILDREN` 下 `InvalidateRect` 未重绘子控件），立项 `v1.3.1`（`P0-6`）；拍板 `D-5`/`D-6`，将 `B-2`（`P2-1`）与 `B-1`（`P2-2`）排入 `v1.4.0`，`B-3`～`B-6` 明确归档不做。 | 源码定位与工具链（`uiautomation.h`/`oleacc.h`）核验完成，待进入 `v1.3.1` 修复实施 |
| 2026-12-04 | v1.3.1 P0-6 本地热修收口 | 原生无拷贝批量定位 + 稳定布局后全树重绘；补竖向边界与高精度滚轮；版本/manifest 升为 1.3.1 / 1.3.1.0。保留 `cc72e02` 基线与用户计划改动，P2-1/P2-2 未实施。 | 旧版最终红灯 64/147（32/56 像素）；新版 147/147、56 场景 mean/max 均 0；核心 6178、同一最终 EXE 14/14 门禁全绿；产物/配置哈希与性能对照见第九节、`build/v131-validation/` |
| 2026-12-04 | v1.3.1 正式提交与发布 | 人工审查源码/红绿滚动截图/三方哈希通过；同步 README/STATUS/IMPROVEMENT_PLAN 后提交至 `main`、打附注 tag `v1.3.1`、推送远程并发布 GitHub Release（上传 `ScreenMagnifier-1.3.1.zip`）。 | 复跑 `./build.sh test` 6178/6178、资源检查 PASS、EXE 哈希 `fe176528...1d00`、ZIP 哈希 `8b1d15eb...3fe1a` 一致 |
| 2026-12-05 | v1.4.0 P2-1 + P2-2 本地验收 | 在 `1fb53a3` 基线上按 P2-1 → P2-2 实施；更新 ID 1124/1209、25 项快捷键、独立 FocusTracker、三张正常模式设置图、README/STATUS/CLAUDE；B-3～B-6 未实施。 | 核心 6231/6231、v140 活动桌面 17/17、16/16 同一 EXE/ZIP 哈希门禁、资源检查及配置哈希一致；EXE `41cf6db3...d133` / ZIP `42ad3690...0781`；本地打包、未 commit/push/tag/发布。性能波动和验证边界见第九节 |
| 2026-12-05 | v1.4.0 侧键与交互补修收口 | 吞键侧键禁用异步误释放；单键确认与可选滚轮保尺寸；刷新产品图、说明及完整性审计。 | 核心6242、v140 24/24、16/16同哈希门禁；EXE f76c9422fb3f313b827d3d90684f6573e968fbb9618f17c82da6066c988dc421 / ZIP 950aa5007db0349254734bb724c3d0ab74590462e2d0ea7a8cf5f59145faff68；未 commit/push/tag/发布；验证边界见第九节 |
| 2026-12-06 | v1.4.0 五项审查回修 | 分离跟随锚点、过滤 WinEvent/复用带超时 UIA、默认/选区停止线程、单键 No 取消录键、滚轮刷新浮窗基准、peek 禁启焦点线程；同步文档三组漂移。 | 红灯核心 11/6269、桌面 11/35 失败 → 核心 6269/6269、v140 35/35、16/16 同哈希门禁；EXE 908cbfccd0f7570f5af80bc0c2fde2e9eaac7ea5519d29bc784bfa54326195b7 / ZIP 477465bc7a150296b9befd096f6f833c19e61f5f4e9817354a3a0835d3df06ae；隐藏空闲 0.16%，物理侧键待人工签收；未 commit/push/tag/发布 |
| 2026-12-06 | v1.4.0 静置桌面复测 | 不改代码/产物/阈值，从头串行重跑全部门禁并单独测隐藏空闲。 | 核心 6269/6269、16/16，v140 35/35；隐藏空闲 0.00%，前轮 0.16%；验证边界见第九节 |
| 2026-12-06 | v1.4.0 真机体验增量回修 | 侧键整窗录键/双击/内边距、固定窗滚轮等比尺寸、穿透旁显、可选关闭到托盘与首次气泡；复用原生能力，无新增依赖。 | 核心 6284、16/16 同哈希门禁、v140 57；隐藏空闲 0.16%，EXE bf817d24755fd26d9609e87ade914668bbfebceda39355c608aacc3527751649，ZIP 652fcd263f3a6071c5581da967c5a95e100aa5d54edbfb42be25635eec884a31；未 commit/push/tag/发布 |
| 2026-12-06 | v1.4.0 程序内快捷键冲突回修 | 原生确认替换、单键双阶段确认、同键短路、稳定去重/启动提示、输入线程重复防御。 | 核心 6424 + 输入 37、UI 30、17/17 同哈希门禁；EXE b7d5c4d6ca3042802f48409a9db83c42d2ca77aa19cb6513d9ba6b4ea3823887 / ZIP a39a414504ddaf2e61364ff0cd2a6718ad9e76ac6380971f728c4323449bdc9b；未 commit/push/tag/发布 |
| 2026-12-06 | v1.4.0 R-01 与重载最终收口 | 原生单次替换保护旧配置、双语运行期保存错误、完整重载；保留审查方 8 组增量；剪贴板夹具增加 OLE 拒绝防护。 | 核心 6483 + 输入 50、Python 10、19/19 从头串行同哈希门禁；收口 60；EXE 607c89358c090a3035609e55d24b865a1a51f3af018504a8a86ace28aa370419 / ZIP 4f255747c0e9273979a08fc6320bee06ba076f926ccc56617fcdf136a52e978a；历史性能与剪贴板失败保留，未 commit/push/tag/发布 |
