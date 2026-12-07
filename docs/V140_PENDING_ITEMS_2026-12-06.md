# Screen Magnifier v1.4.0 发布后待处理报告

_更新日期：2026-12-07（Asia/Shanghai）｜基线：`v1.4.0`（commit `e4d13944d5c24a0dc23d92727464b25e3ec8e57f`）_

---

> **当前状态（2026-12-07）**：T-01～T-03、T-04 初始化等待及 O-04 已完成代码复核、桌面验收并正式升版发布 `v1.4.1`；最终哈希、1 字节 manifest 差异核验、首轮失败样本与保留边界见第九节。

## 一、已发布基线快照（历史产物，非当前本地维护包）

- **已发布版本**：`v1.4.0`（GitHub Release: `https://github.com/xxyu-1145/screen-magnifier/releases/tag/v1.4.0`）
- **最终产物**：
  - `ScreenMagnifier.exe`：`1,572,352` 字节，SHA-256 `236d048b1e82a7f289b89eb86e9bec317b554fc3f65b9ce0a06391119ed4ed1e`
  - `ScreenMagnifier-1.4.0.zip`：`662,391` 字节，SHA-256 `8720e3d08a180f1f2ef817641cf06236da42d49d9bf0fa12992726e3779db8dd`
- **已完成验收**：
  - 单元测试：C++ 核心 `6483/6483`、真实 `InputThread` `50/50`、Python 夹具/解析单测 `10/10`、`tools/check_resources.py` 通过。
  - UI 专项：`tests/verify_round6_ui.py` `2202/2202`（312 项精确像素对比 0 失败）、`tests/verify_status_updates.py` `3/3` 通过。
  - 19 项交互桌面门禁：同一未改产物上第 1–15 项首轮通过 + 第 16–19 项独立补跑通过（非单次连续 1→19；首轮第 16 项单次失败记录已保留）。
- **总体判断**：该已发布基线的当时评估为**无已知高危/中危阻塞缺陷**。下文按优先级汇总全部待处理代码加固项、已知架构边界、实机待确认项及归档备忘，作为后续 `v1.4.1` 或下一阶段迭代的直接入口。

---

## 二、待处理总览

| 编号 | 级别 | 类型 | 摘要 | 建议时机 | 状态（2026-12-07） |
| --- | --- | --- | --- | --- | --- |
| `T-01` | P1 | 代码加固 | `InputThread` 单活动实例互斥与停止序加固 | `v1.4.1` | 已修复并验收；采用单活动实例互斥，未迁移全局通道字段 |
| `T-02` | P1 | 代码加固 | `PaintSurface` 高水位离屏位图缩容策略 | `v1.4.1` | 已修复并验收；UI/滚动/生命周期通过 |
| `T-03` | P1 | 代码加固 | `GdipFontCache` 缓存键补齐字号 + 鼠标 `HoldToPeek` 按下满载防呆 | `v1.4.1` | 已修复并验收；真实输入 61/61、v140 57/57 |
| `T-04` | P2 | 架构边界 | `FocusTracker::stop()` 同步 `join()` 遇卡死外部 UIA 进程最坏阻塞（原 `R-06`） | 视反馈决定 | 初始化等待已加 2s 上限并复验；同步 join 最坏阻塞仍保留 |
| `T-05` | P2 | 平台边界 | 吞键鼠标快捷键切入 UAC/管理员窗口丢 `UP`（原 `OBS-02`） | 平台限制，保持记录 | 平台限制，保持记录 |
| `O-01` | P3 | 实机签收 | 实体 Mouse4/Mouse5 侧键在多品牌驱动与游戏反作弊下的真机验证 | 随时补录 | 需实体侧键鼠标，未验证 |
| `O-02` | P3 | 性能观测 | 隐藏空闲 10s CPU 实测 `0.16%–0.31%` 与偶发静态 CPU 波动（原 `OBS-01`） | 持续观测 | 10s 0.31%、30s 0.00%；首轮动态 14.06% 留档，持续观测 |
| `O-03` | P3 | 偶发观测 | 历史单次状态栏第二行像素差（原 `OBS-03`，未复现） | 持续观测 | 本轮 v131/状态/UI 复验通过；历史根因未确认，持续观测 |
| `O-04` | P3 | 测试稳定性 | `verify_hotkey_conflicts` 中文弹窗正文采集偶发时序竞态 + 单次 1→19 全绿 | 下轮迭代前 | 正文采集 30/30、完整连续 1→19 已通过；旧失败保留 |

---

## 三、P1：建议在 `v1.4.1` 顺手收口的低成本代码加固

本节保留最初审查时的隐患描述与方案建议，供追溯决策；其中使用“当前”“现状”的原文均指当时的审查快照。T-01～T-03 现已修复并完成复验，当前结论以第二节状态表及第九节为准。

### `T-01`：`InputThread` 握手通道实例化与 `stop()` 超时防御
- **代码位置**：`src/platform/input.cpp:173-225`
- **现状与隐患**：
  1. `g_channel_mutex`、`g_channel_cv`、`g_queue_ready`、`g_requested_chords` 等为文件级静态全局变量；正式程序为单实例不受影响，但单测或未来并发构造多实例时会互相串扰。
  2. `InputThread::stop()` 在 `g_channel_cv.wait_for(lock, kHandshakeTimeout, ...)` 超时后，若极端高负载下工作线程尚未发布 `thread_id_`，会跳过 `PostThreadMessageW(WM_QUIT)` 而直接执行 `thread_.join()`，存在理论死等风险。
- **建议方案**：将握手与重注册通道字段迁入 `InputThread` 实例成员；`stop()` 若在首轮等待未拿到 `thread_id_` 则继续带短超时重试投递 `WM_QUIT`（或在工作线程启动入口检查 `running_` 立即退出），并用单测覆盖“启动瞬间立即 `stop()`”和双实例并发场景。

> **2026-12-07 复核更正**：(1) “`stop()` 死等风险”被夸大——`thread_id_` 在 `thread_main()` 入口（`src/platform/input.cpp:500`）即已写入，且消息循环在 `GetMessageW` 前先检查 `running_`，而 `stop()` 先将 `running_` 置为 `false`，原仅 `running_.load(std::memory_order_relaxed)` 存在理论内存序隐患；(2) “迁入实例成员”与 `input.cpp` 注释记录的类布局约束冲突，且低层钩子回调依赖静态 `ll_owner_` 与 `g_ll_chords`，双实例并发无法靠迁移通道字段隔离；(3) 本轮采用最小方案 (a)：改由 `g_active_owner` 在 `start()` 强制单实例所有权互斥，并将消息循环条件改为 seq_cst `running_.load()`；`start()` 握手超时仍维持返回 `true`（因 `app_host.cpp:540-543` 将 `start()` 返回 `false` 视为致命启动失败，而握手超时本身属良性降级——`set_hotkeys()` 已在 `mutex_` 下更新 `chords_`，工作线程启动后会读取最新热键表注册）。

### `T-02`：`PaintSurface` 高水位离屏位图缩容策略
- **代码位置**：`src/app/control_window.cpp:353-402`
- **现状与隐患**：`PaintSurface::ensure()` 当前按 64px 向上对齐只增不缩。若用户把设置窗口拉至极大尺寸（如 4K 全屏）再缩回默认大小，该 32bpp DIB 内存（约数 MB 至十余 MB）会维持峰值直到窗口销毁（非内存泄漏，但峰值驻留偏高）。
- **建议方案**：当请求面积长期显著小于已分配容量（例如 `< cap_w * cap_h / 4` 且超过阈值，或设置窗最小化/隐藏至托盘时），在空闲路径或隐藏回调中 `reset()` 释放大表面，兼顾拖拽流畅与后台内存占用。

### `T-03`：两处细微防呆补齐
1. **`GdipFontCache::ensure()` 缓存键纳入字号**（`src/app/control_window.cpp:417-426`）
   - 当前仅比较 `dpi` 与 `th.body_family` 指针；因 3 套主题字号目前相同（`src/app/ui_draw.h:63-65`）所以无 bug，但后续若为某套主题调整 `body_size`/`label_size` 会命中过期缓存。改为同时比对 `body_size` 与 `label_size`。
2. **鼠标 `HoldToPeek` 按下发布失败状态一致**（`src/platform/input.cpp:872-880`）
   - 当前仅松开路径（`HotkeyReleased`）做了事件总线满载重试（`R-02`）；按下路径若在 64+ 槽总线满载的极端瞬间发布 `HotkeyPressed` 失败，`peek_held_` 仍会置为 `true` 导致按住期间无画面、松开才复位。可改为仅在 `publish_payload` 成功时置 `peek_held_ = true`（或同样加入待发重试）。

> **2026-12-07 复核更正**：第 2 项同类写法共有 **3 处**，不止鼠标钩子这一处，还包括 `WM_HOTKEY` 路径（`src/platform/input.cpp:534-541`）与键盘低层钩子路径（`src/platform/input.cpp:812-819`）。此外，鼠标钩子路径的 `DOWN` 总是被吞掉；若按下发布失败时不置 `peek_held_` 而未同步记录吞键，会导致配对 `UP` 漏传前台窗口（例如侧键误触发浏览器前进/后退），因此鼠标路径发布失败时还需将对应按键记入 `swallowed_mouse_mask_`。

---

## 四、P2：已知保留的平台 / 架构边界

以下 2 项在 `v1.4.0` 中已充分评估并保留记录，除非真实用户遇到明显痛点，否则不建议引入高复杂度架构改动。

### `T-04`：`FocusTracker::stop()` 同步 `thread_.join()` 最坏阻塞（原 `R-06`）
- **代码位置**：`src/platform/focus_tracker.cpp:120-132`、`270-325`
- **现状**：已设置 `kAutomationTimeoutMs = 200ms` 并在采样链关键节点检测 `running_` 早退；正常桌面停止耗时在毫秒级。
- **残留风险**：若前台存在卡死/无响应的外部进程，且单次跨进程 UIA COM 调用无视 200ms 超时长期挂起，UI 线程执行 `FocusTracker::stop()` 时会被同步 `join()` 阻塞。
- **可选演进方向**：若后续有实机卡死反馈，可评估将停机改为“带超时等待 + 后台回收/防重入代际标记”，避免阻塞 UI 消息泵（需严格验证不会泄漏 COM 对象或破坏析构顺序）。

> **2026-12-07 复核更正**：原报告漏报了 `src/platform/focus_tracker.cpp:126` 的无超时等待 `init_cv_.wait(lock, ...)`（`stop()` 在 `thread_id_ == 0` 时会无限期等待 `init_complete_`）。本轮已将该处改为 2 秒有界等待 `init_cv_.wait_for(lock, kInitWaitTimeout, ...)`；`thread_.join()` 同步等待阻塞仍保留为架构边界。

### `T-05`：吞键鼠标路径在 UAC / 提权桌面丢 `UP`（原 `OBS-02`）
- **代码位置**：`src/platform/input.cpp:870-912`
- **现状**：受 Windows UIPI 限制，普通权限进程的 `WH_MOUSE_LL` 无法接收安全桌面（UAC）或管理员窗口的鼠标松开事件；同时因吞掉了 `DOWN`，不能开启 `GetAsyncKeyState` 兜底轮询（否则会误判未按下导致秒退）。
- **应对方式**：保留为文档化的平台边界；用户如遇此极少数场景，返回普通桌面后，可再次按下并释放对应鼠标键、重绑热键或退出程序清理输入状态；默认关闭设置窗只隐藏到托盘，不能保证复位。

---

## 五、P3：实机验证、测试稳定性与观测跟踪项

本节保留初始观测和待办背景；O-01～O-03 继续保留，O-04 的正文等待修补与连续 1→19 复验已完成。当前数据和验证边界见第二节及第九节。

### `O-01`：物理鼠标侧键（Mouse4 / Mouse5）长期实机签收
- **现状**：`v1.4.0` 中 Mouse4/Mouse5 录制、冲突检测、Hold-to-Peek 及普通快捷键触发均已通过 `SendInput` 注入与自动化测试，但不同硬件驱动（罗技 G HUB / 雷蛇 Synapse 等）及全屏游戏/反作弊环境下的真实物理按键体验仍待日常使用签收。
- **待办**：在实体带侧键鼠标上重点验证：侧键录键稳定性、按住临时放大松开无粘连、浏览器前进/后退不被误触发。

### `O-02`：隐藏空闲 CPU 与偶发静态 CPU 波动（原 `OBS-01`）
- **现状**：`v1.4.0` 实测 `hidden_idle` 10 秒样本为 `0.16%–0.31%` 单核 CPU（焦点线程与钩子均已归零），极低但未达到严格 `0.00%`；上一轮收口曾出现一次静态 CPU `5.07%` 略超 `<5%` 阈值（复测后为 `3.47%`）。
- **待办**：如后续追求极致低功耗，可借助 ETW / WPR 对隐藏托盘态做一次 30 秒采样，确认残留的 `0.16%–0.31%` 来自系统定时器心跳、消息泵还是桌面环境唤醒。

### `O-03`：历史状态栏第二行单次像素差异（原 `OBS-03`）
- **现状**：在 `607c8935...` 轮次的 `verify_v131` 中曾出现 1 次状态栏第二行 3980 像素差异（后未复现）。本轮已加入 `Impl::set_status_text()` 文本去重消除无变化 `WM_SETTEXT` 擦除重绘，并在 `236d048b...` 上通过 `verify_v131`（56/56 零差异）及 `verify_round6_ui`（312/312 零差异），但原始根因未完全证伪。
- **待办**：后续任何改动 `control_window.cpp` 时，保持 `verify_v131` 与 `verify_status_updates` 作为必跑门禁。

### `O-04`：`verify_hotkey_conflicts` 弹窗采集时序竞态 & 单次 1→19 连续流水线
- **现状**：`236d048b...` 首轮 19 项串行门禁在第 16 项 `verify_hotkey_conflicts` 的 `zh mouse5 duplicate decisions=[False]` 出现 1 次失败——弹窗已正确弹出、点击“否”后状态恢复正常，仅测试端采集弹窗文本时读到 `"是(&Y) | 否(&N)"` 漏了 `STATIC` 正文；补跑第 16–19 项 30/30 全通过。
- **待办**：
  1. 检查 `tests/verify_hotkey_conflicts.py` 抓取 `MessageBox` 子控件文本的轮询逻辑：在弹窗 HWND 出现后等待 `STATIC` 子控件文本非空再读取（注意不要放宽正文内容断言，仅修采集同步时序）。
  2. 下一轮改动发版前，执行一次从第 1 项到第 19 项的单次连续全绿门禁（不拼接补跑）。

---

## 六、明确归档 / 不排期项（备忘）

以下需求已在 `docs/IMPROVEMENT_PLAN.md` 中拍板归档，后续除非产品方向明确调整，否则不纳入排期：

| 编号 | 事项 | 归档原因 |
| --- | --- | --- |
| `B-3` | 中心像素坐标与取色（HEX/RGB 一键复制） | 保持核心放大工具定位精简聚焦 |
| `B-4` | 放大画面直接保存为 PNG（WIC） | 已有 32 位 `CF_DIB` 剪贴板复制满足主流程 |
| `B-5` | HDR 显示器色彩适配（`DuplicateOutput1` + 色调映射） | 复杂度高且非当前核心目标 |
| `B-6` | 色彩滤镜切换全局快捷键 | 暂不扩张热键槽位（索引 `24` 已用于 `HoldToPeek`） |

---

## 七、后续开展工作的交接与回归入口

下次继续迭代（如启动 `v1.4.1`）时，请沿用既有工程红线与标准验证命令：

1. **红线备忘**：
   - 保持 ~1.5 MB 单文件零第三方运行库依赖；`src/core/` 严禁引入 `<windows.h>`。
   - `HotkeyAction` `0..24` 索引不可重排，新热键只能追加在 `24` 之后。
   - 设置窗严禁启用 `WS_EX_COMPOSITED`；所有交互桌面测试必须走隔离 `APPDATA`，绝不污染真实 `%APPDATA%\Magnifier\config.json`。
2. **标准回归入口**：
   ```powershell
   & "C:\Program Files\Git\bin\bash.exe" ./build.sh test
   & "C:\Program Files\Git\bin\bash.exe" ./build.sh package
   python tools/check_resources.py dist/ScreenMagnifier.exe
   $env:PYTHONPATH="tests"; python -m unittest discover -s tests -p "test_*.py" -v
   python tests/verify_round6_ui.py --require-live-desktop
   python tests/verify_status_updates.py
   ```
   发版前再串行执行完整 19 项交互桌面门禁（`verify_package` ～ `hidden_idle`）。

---

## 八、2026-12-07 复核更正与加固记录（首次构建阶段，历史）

本轮已完成代码修复、新增单测、重新编译打包与非交互桌面校验；**版本号未修改（仍为 `1.4.0`），未执行 `git commit` / `git tag`**。

### 1. 代码与测试改动清单
- **`T-01`（`InputThread` 单实例强制与消息序加固）**：
  - `src/platform/input.cpp`：新增文件级原子指针 `g_active_owner`，在 `InputThread::start()` 入口以 CAS 强制同一时刻仅允许一个实例运行并在异常或 `InputThread::stop()` 末尾释放（被拒绝的第二个实例不触碰 `g_channel_*` 全局通道）；将 `InputThread::thread_main()` 消息循环 `while (running_.load())` 升级为顺序一致性读取。
- **`T-02`（`PaintSurface` 高水位缩容与隐藏/最小化释放）**：
  - `src/app/control_window.cpp`：确认 `WM_PAINT`、`slider_paint` 与 `paint_button` 均整帧重绘且不依赖上一帧缓冲后，在 `PaintSurface::ensure()` 中加入滞回缩容策略（已分配面积 `> 1024*1024` 像素即约 4 MB 32bpp，且请求面积 `< cap_area / 4` 时按 64px 对齐重新分配）；在 `ControlWindow::hide()` 与 `WM_SIZE`（`SIZE_MINIMIZED`）释放 `window_surface` 与 `control_surface`（保留 `gdip_fonts` 避免重建开销）。
- **`T-03`（字体缓存键与 `HoldToPeek` 满载防呆）**：
  - `src/app/control_window.cpp`：`GdipFontCache` 增加 `body_size` 与 `label_size` 字段并在 `reset()` 清零、`ensure()` 纳入比对。
  - `src/platform/input.h` / `src/platform/input.cpp`：新增私有方法 `InputThread::begin_peek_hold(bool poll_release) noexcept`，统一 `WM_HOTKEY`、`ll_keyboard_proc` 与 `ll_mouse_proc` 3 处 `HoldToPeek` 按下路径——仅当 `publish_payload` 成功入队后才置 `peek_held_` 并递增 `peek_press_count_`；鼠标钩子路径发布失败时同步记录 `swallowed_mouse_mask_` 以吞掉配对 `UP`。
- **`T-04`（仅补齐无超时初始化等待）**：
  - `src/platform/focus_tracker.cpp`：`FocusTracker::stop()` 的 `init_cv_` 等待改为 2 秒超时 `kInitWaitTimeout`。
- **`O-04`（冲突弹窗采集同步时序）**：
  - `tests/verify_hotkey_conflicts.py`：为 `u.IsWindow` 补齐 ctypes 原型；将 `dialog_body(dialog, timeout=2.0)` 改为轮询 `EnumChildWindows`，等待出现类名为 `Static` 且文本非空的子控件（或超时/窗口关闭）再返回，未放宽任何标题/按键名/归属动作断言。
- **新增单测（`tests/test_input_hotkeys.cpp`，总检查数 `50 → 61`）**：
  - `T-03` 满载按下失败用例：预填满 1 槽 `BoundedEventBus` 后注入 `HoldToPeek` `WM_HOTKEY`，验证 `peek_held_` 未置位、`peek_press_count_` 未递增、未武装释放重试且总线内容未受影响。
  - `T-01` 并发互斥与快速启停用例：验证双 `InputThread` 并发 `start()` 拒绝第二个实例且不干扰运行中的实例、`a.stop()` 后 `b.start()` 恢复正常，以及连续 50 次快速 `start()`/`stop()` 循环全部通过并断言每次小于 1000ms（实现的握手超时为 2 秒）。

### 2. 已实测通过项与产物信息
- `./build.sh test`：`test_core` **`6483/6483`** 通过；`test_input_hotkeys` **`61/61`** 通过（0 failures）。
- `./build.sh package` 与 `python tools/check_resources.py dist/ScreenMagnifier.exe`：通过。
  - 新产物 `dist/ScreenMagnifier.exe`：`1,572,864` 字节，SHA-256 `a076abf99666eaf2f21ead21c12f602f663fd6b0b2e92657eed18ae30b8f1848`（与 `build/magnifier.exe` SHA-256 完全一致）。
  - PE 导入表：共 27 项（16 个 Windows 系统 DLL + 11 个 API-set 契约），0 新增非系统 DLL。
  - `dist/ScreenMagnifier-1.4.0.zip`：`662,696` 字节，SHA-256 `9cfe5eab59c8234413925a2001d49cc205947719c230f4cf07aa2b538618dcbb`（注：本次本地打包已覆盖工作区 `dist/` 中的 zip 压缩包，不再是线上 `v1.4.0` 发布产物字节）。
- Python 单元测试（`$env:PYTHONPATH="tests"; python -m unittest discover -s tests -p "test_*.py" -v`）：**`10/10`** 通过（0.036s）。
- 真实用户配置 `%APPDATA%\Magnifier\config.json`：SHA-256 保持 `3ab9738eff9f23e905a7a4fabd07e7ebe4ed747db57258a7df52ba18a254fbfe` 未变化。
- 桌面复验入口脚本 `build/v141-validation/run_gates.py` 与复制的 `build/v141-validation/measure_hidden_idle.py` 已就绪；`python -m py_compile build/v141-validation/run_gates.py` 通过，且在当前隔离桌面直接运行退码 `2`（仅输出“需要真实交互桌面”提示，未启动任何门禁或创建 run 目录）。

### 3. 当时未执行项与复验入口（现已补齐，见第九节）
- **当时未执行项**：`verify_round6_ui.py`、`verify_status_updates.py`、`verify_v131.py` 及完整 1→19 项连续交互桌面门禁**均未实跑**。
- **当时阻塞原因（现已解除）**：当时命令执行环境位于隔离沙箱桌面 `exebox-...`，`GetCursorPos` 返回 `ERROR_ACCESS_DENIED (5)`、`GetForegroundWindow() == 0` 且 `PIL.ImageGrab.grab(all_screens=True)` 抛出 `OSError: screen grab failed`，无法执行桌面像素抓取与键鼠注入验收。
- **真实桌面一键复验命令**（请在项目根目录 `d:\claude code\magnifier` 的已解锁真实用户桌面会话执行，运行期间勿操作键鼠，预计 20–30 分钟）：
  ```powershell
  python build/v141-validation/run_gates.py
  ```
  脚本将依次执行 3 项前置 UI/滚动专项与第 1→19 项连续门禁，并在 `build/v141-validation/gates-<时间戳>/gate-progress.json` 记录每项日志、耗时、产物 SHA-256 一致性与真实配置哈希校验；全部通过后方可将上述待复验项状态更新为“已修复”。

### 4. 本轮明确未改动项
- **`T-04` `thread_.join()` 最坏阻塞**：属高风险 COM/线程架构边界，保留不改。
- **`T-05` 吞键鼠标切入 UAC/管理员窗口丢 `UP`**：受 Windows UIPI 限制，保持文档记录。
- **`O-01` / `O-02` / `O-03`**：分别为实体硬件签收项与长期观测项（因本轮修改了 `control_window.cpp`，`O-03` 要求的 `verify_v131` 与 `verify_status_updates` 已包含在 `run_gates.py` 前置专项中）。

<!-- maintenance-verification-20261207 -->
## 九、2026-12-07 后续收口与 `v1.4.1` 正式发布结果

- T-01 单活动实例与停止序、T-02 绘图表面缩容/释放、T-03 字号缓存及 Peek 发布防呆、O-04 弹窗正文等待均已补齐桌面复验；T-04 仅初始化等待有 2 秒上限，同步 join 最坏阻塞仍保留。
- 核心 6483/6483、真实输入 61/61、Python 10/10；release、package、资源检查通过。三项前置专项 + 单次连续 1→19 门禁全部退出 0（在版本升号前的同源码二进制 `a076abf9...` 上通过）；UI 2202/2202（312 精确像素零差异）、状态 3/3、v130 320/320、v131 151/151（56 滚动像素零差异）、v140 57/57、冲突 30/30、收口 60/60。
- 最终性能动态 9.77% 单核 CPU / 81.98MB / 55.87fps，7 项原预算通过。10s 隐藏空闲 0.31%（该样本严格零目标未达）；补充 30s 计时观测 0.00%；均无焦点线程/钩子残留。
- 首轮在第 17 项动态 CPU 14.06% 失败，完整保留；随后固定 ABBA 四次均通过，再另起完整流水线，未拼接前缀。历史波动原因未确认，不声称性能始终达标。
- **升版发布前桌面验收产物**：EXE `1,572,864` 字节，SHA-256 `a076abf99666eaf2f21ead21c12f602f663fd6b0b2e92657eed18ae30b8f1848`；ZIP `662,696` 字节，SHA-256 `263c1231aa2cca1128480b43de4338c4eef94b692a0fd4a2d86256c3fd3e0ddc`。
- **`v1.4.1` 最终发布产物**（仅更新 `tools/embed_resources.py` `1.4.0.0 → 1.4.1.0` 与 `tools/make_zip.py` `1.4.0 → 1.4.1`）：
  - `ScreenMagnifier.exe`：`1,572,864` 字节，SHA-256 `5a505ceeecb74e32d2f83797865e50c3cba7fed04e4b7f477fa25544c373c6b5`（`build/dist/ZIP` 内 EXE 逐字节一致）。逐字节比对确认其与 `a076abf9...` 仅在偏移 `1570929` 存在 1 字节差异（`RT_MANIFEST` 版本号 `0 → 1`），代码段与导入表零变化。
  - `ScreenMagnifier-1.4.1.zip`：`662,695` 字节，SHA-256 `415867f0ea1cc82622446aa3c9cf6111739d1f1742fdb493e4b56e348c99f129`。
  - 最终 `1.4.1` 产物已通过 `./build.sh test`（6483+61）、`./build.sh package`、`tools/check_resources.py` 与 Python 单测 10/10；因发版终端处于隔离沙箱桌面，未对 `1.4.1` manifest 二进制重跑 19 项桌面门禁。
- 27 项导入为 16 个系统 DLL + 11 个 API-set，新增 0；87 个构建/测试输入在桌面复验期间哈希不变。测试期间真实配置 SHA-256 `3ab9738eff9f23e905a7a4fabd07e7ebe4ed747db57258a7df52ba18a254fbfe` 前后不变；剪贴板 7 格式恢复校验通过。
- T-04 慢 UIA join、T-05 安全/提权桌面丢 UP、O-01 实体侧键/驱动签收仍未闭环；O-02 CPU 波动及 O-03 历史像素差继续观测。未证明全部提供方、长期无内存增长、全部 GPU 帧或所有过渡帧。
- 已提交至 `main`、打附注 tag `v1.4.1` 并发布至 GitHub Releases；未实施 B-3～B-6。

最终连续门禁目录：`build/v141-validation/gates-20261207T214828`；本地完整收口归档：`build/v141-validation/closeout-20261207T212140+0800/report.md` 及同目录 `final-acceptance.json`。旧发布哈希和首次构建 ZIP 哈希均为历史记录。
