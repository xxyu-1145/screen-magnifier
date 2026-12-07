# Screen Magnifier v1.4.0 潜在缺陷与验证缺口报告


_2026-12-06，Asia/Shanghai；基于当前 main 未提交工作区的静态审查及既有本地验收记录。_

---

## 📋 结论与审查边界

<!-- maintenance-verification-20261207 -->
### 2026-12-07 `v1.4.1` 维护加固复验与发布

T-01～T-03、T-04 初始化等待及 O-04 已完成复验并发布 `v1.4.1`：输入 61/61、UI 2202/2202、状态 3/3、连续 19/19（于同源码 `a076abf99666eaf2f21ead21c12f602f663fd6b0b2e92657eed18ae30b8f1848` 通过；最终 `v1.4.1` EXE `5a505ceeecb74e32d2f83797865e50c3cba7fed04e4b7f477fa25544c373c6b5` 仅差 1 字节 `RT_MANIFEST` 版本号）。首轮动态 CPU 14.06% 失败保留，最终动态 9.77%；隐藏空闲 10s 0.31%、30s 0.00%，不能声称稳定零 CPU。T-04 同步 join、T-05/UAC 及实体侧键签收仍未关闭；见 [待处理报告](V140_PENDING_ITEMS_2026-12-06.md) 与本地归档 `build/v141-validation/closeout-20261207T212140+0800/report.md`。后文旧发布验收及 R-01～R-07 初始审查为各自历史快照。

<!-- v140-final-closeout:start -->
### v1.4.0 正式发布收口（2026-12-06，Round 6 UI 优化后）

在上一轮 `607c8935...` 完成 R-01 原子替换与 `CmdReloadConfig` 全子系统同步后，本轮进一步完成设置窗缩放/抽屉展开防花屏与性能优化、复用表面 `g.Clear` 清空、状态栏去重更新（`Impl::set_status_text()` 避免未变化文本触发 `STATIC` 擦除重绘）、`AdjustWindowRectExForDpi` 高 DPI 修正及布局均衡优化。

- **验收（同一未改二进制 `236d048b...`）**：核心 6483/6483 + InputThread 50/50 + Python 单测 10/10 + `check_resources` 通过；新增 `verify_round6_ui` **2202/2202（312 精确像素 0 失败）**、`verify_status_updates` 3/3 通过。19 项交互桌面门禁分两段全部退出 0：首轮 `gates-20261206T211838+0800` 第 1–15 项（含 v130 320/320、v131 151/151、v140 全通过）通过，第 16 项 `verify_hotkey_conflicts` 1/30 失败（中文 Mouse5 取消场景弹窗正文未采到，根因未证实、原失败保留）；随后同一未改产物独立补跑第 16–19 项（`rerun16-19-20261206T223205+0800`）4/4 通过（冲突 UI 30/30、性能 7/7、收口 60/60、隐藏空闲完成）。注意：19 项为同产物 1–15 + 补跑 16–19，非单次连续 1→19。
- **产物**：EXE `1,572,352` 字节，SHA-256 `236d048b1e82a7f289b89eb86e9bec317b554fc3f65b9ce0a06391119ed4ed1e`；ZIP `662,391` 字节，SHA-256 `8720e3d08a180f1f2ef817641cf06236da42d49d9bf0fa12992726e3779db8dd`；build/dist/ZIP 内 EXE 逐字节一致，87 个构建/测试输入冻结。真实配置 SHA-256 `3ab9738eff9f23e905a7a4fabd07e7ebe4ed747db57258a7df52ba18a254fbfe` 前后不变。
- **性能**：动态 7.81% 单核 CPU / 69.62MB / 55.87fps（原 7 项预算通过）；10s 隐藏空闲 CPU 为 0.31%（未达到严格 0.00% 目标），焦点线程=0、焦点钩子=0。
- **边界与历史观察项保留**：R-02 为真实输入总线拒收重试验证；R-07 为退化矩形纯函数覆盖，未证明所有 UIA 提供方；R-06 同步 join 最坏等待未闭环；OBS-01 历史超预算、OBS-02 物理侧键人工签收与 UAC 丢 UP、OBS-03 历史状态栏第二行单次像素差异，以及上一轮 `607c8935...` 的性能/剪贴板夹具/截图补正记录完整保留。
- **证据**：`build/v140-validation/ui-closeout-20261206T202200+0800/`（含 `final-green-ui.log`、`green-status.log`、`serial-gates-after-dpi-fix.log`、`rerun16-19-20261206T223205+0800/report.md`）及上一轮 `build/v140-validation/final-closeout-20261206T173335+0800/report.md`。未实施 B-3～B-6；本次提交并发布 `v1.4.0` tag 与 GitHub Release。
<!-- v140-final-closeout:end -->

初始审查提出了 7 项待验证风险；本次收口状态见下表及最新收口记录。后文 R-01～R-07 的原始代码事实、行号和快照为修补前审查记录，不代表修补后的当前实现；未统计风险发生概率，不把静态判断冒充 7 个真机必现 Bug。

此前已实测的 CPU 波动，以及物理侧键/UAC 的未验证边界，单独记为 OBS-01、OBS-02。它们不与新增风险混计，也不因最后一次门禁通过而自动闭环。

| 对象 | 本次闭环状态与边界 |
| --- | --- |
| R-01 | 核心临时文件/最终替换故障注入；只读、锁定、Unicode 路径真机保存失败与恢复通过。旧目标不删，双语提示即时更新。 |
| R-02 | 真实 InputThread + 1 槽总线拒收/重试/解绑压力检查通过；这是输入事件交付层验证，不冒充 AppHost 队列满载的完整 UI 注入。 |
| R-03 | 连续 2.802011s、164 次事件，最大间隔 22.986200ms；输入期间实际浮窗推进 28 次，最大间隔 138.608100ms。 |
| R-04 | 外部注册占用迫使低级回退；ToggleMagnifier/ToggleFreeze 各 18 次重复 DOWN 均仅维持首次切换，释放重按可再次切换。 |
| R-05 | 普通右键/Mouse4/Mouse5：独立观测窗无 DOWN/UP；未绑定左键每组均收到配对 DOWN/UP。 |
| R-06 | 仅保留 running_ 早退缓解；同步 join 与 COM 调用仍在，未验证慢/失联提供方的最坏停止耗时。200ms 不是整体退出上限。 |
| R-07 | 零宽有高等退化插入点矩形已由纯函数检查覆盖；未新增所有真实 UIA 提供方零宽返回的兼容证明。 |
| 独立审计项 | EdgeArmed 经热键/按钮均返回 Interactive；审查方其他增量保留，重载在常驻与 Peek 两路径通过。 |
| OBS-01 | 本次动态 9.373713% / 55.574131fps；隐藏空闲 10.000189s 为 0.156247%（0.16%），未达到严格 0.00% 目标。历史超预算样本不删除、不归因于未经控制的用户操作。 |
| OBS-02 | 注入/原生消息不等于物理侧键人工签收；吞 DOWN 后 UAC/提权桌面丢 UP 风险仍未消除。 |
| OBS-03 | gates-20261206T190025+0800 的 v131 在深色 125% DPI 出现 1/151 失败，差异仅状态栏第二行 bbox=(20,586,681,605)，3980 像素；同二进制读边界诊断 151/151、56 场景零差异。精确原因未证实，未改产品代码、未屏蔽该区域或放宽阈值；原始图与失败清单保留。 |

排查顺序依据潜在影响和验证收益，不代表发生频率或已确认的缺陷等级。本报告没有新增功能范围，也不改变 B-3～B-6 不实施的约束。

初始审查基线（修补前，保留历史）：

- Git HEAD：`1fb53a3c652dcef86c5681ebf761182832106ef0`。这是未提交工作区的提交基点，不能把 HEAD 当作当前 v1.4.0 完整源码。
- 审查时，80 个源码、测试及构建输入文件的 SHA-256 与[既有冻结清单][source-freeze]一致。
- 既有最终 EXE SHA-256：`b7d5c4d6ca3042802f48409a9db83c42d2ca77aa19cb6513d9ba6b4ea3823887`。
- 既有最终 ZIP SHA-256：`a39a414504ddaf2e61364ff0cd2a6718ad9e76ac6380971f728c4323449bdc9b`。
- 既有[完整验收清单][final-gates]记录同一 EXE/ZIP 的 17 项从头串行门禁退出 0；这是此前的验收结果，本次未重新运行。

初始报告轮次仅生成独立报告：不修改程序、测试脚本、现有状态文档或历史验收清单，不重新构建，不接管桌面，不操作真实用户配置，不执行 commit、push、tag 或线上发布。报告依据均为本地代码和历史实测文件，未把未经查证的外部 API 行为当作事实。

## 💾 配置与关键事件可靠性

### R-01：配置保存失败可能不被用户察觉，替换失败分支可能丢失旧目标文件

**可能表现。** 设置窗口中修改的选项当时有效，重启后却回退；在特定失败序列中，`config.json` 目标文件缺失。临时文件可能仍在，因此不能直接等同于所有配置数据永久不可恢复。

**代码事实与依据。**

- [写入函数][cfg-write]先写入并检查 `.tmp` 文件；第一次 `rename` 失败后，[回退分支][cfg-replace]尝试 `remove(target)`，再执行第二次 `rename`。
- [写入线程][cfg-worker]将错误保存在 `write_error`，到 [flush()][cfg-flush] 才转入 `last_error_`。
- [AppHost 保存入口][app-save]只调用 `save_async(config_)`；本次检索到的 `store_.last_error()` 读取位于[配置加载失败处理][app-load]，没有看到运行期保存失败的即时 UI 反馈路径。

**条件与因果链。** 修改配置 → 后台保存失败 → UI 没有即时获知失败 → 用户继续按“已保存”使用 → 下次启动才发现不一致。另一个更严格的文件丢失条件是：第一次替换失败 → 删除旧目标成功 → 第二次替换仍失败 → 旧目标已被删除，而新目标未就位。

不能把“磁盘满或目录不可写”都说成会删除旧配置：若失败发生在写入临时文件阶段，函数会提前返回。旧目标丢失风险专指上述替换回退序列。

**建议验证，尚未执行。** 在隔离目录分别注入临时文件打开/写入失败、首次替换失败、删除成功后第二次替换失败；检查旧目标、临时文件、错误记录和 UI 反馈。只验证保存函数返回错误，不能证明产品已向用户告知失败。全程不得对真实 APPDATA 做破坏性测试。

### R-02：释放事件投递失败可能让输入线程与应用层的 Peek 状态失步

**可能表现。** 按键已经松开，输入线程也已清除 held 状态，放大镜却仍保持临时开启，需要其他用户操作才能退出。

**代码事实与依据。**

- [有界队列][bus-publish]满载或分配失败时，`publish()` 返回 `false`；[默认容量][bus-capacity]为 1024。
- [输入发布函数][input-publish]未检查投递结果。
- [clear_peek_held()][peek-clear]先将 `peek_held_` 清零，再发布一次 `HotkeyReleased`。清零后不会因为同一次按住状态再次进入释放发布分支。
- [应用事件处理][app-release]收到该释放事件才调用 `end_peek()`；[临时态退出逻辑][app-end-peek]与输入线程的 held 标志属于不同层的状态。

**条件与因果链。** 应用已进入 Peek → 队列在松开时恰好满载，或该次入队分配失败 → 输入线程先清除 held → 释放事件未入队且没有重试 → 应用层没收到退出通知 → 两层状态失步。普通移动事件丢失和结束临时态的事件丢失，后果并不相同。

下图只表示待验证的失败分支，不表示真实桌面已经发生队列满载：

```mermaid
sequenceDiagram
    accTitle: Peek Release Delivery Failure
    accDescr: 输入线程已清除按住状态，但有界队列拒收唯一的释放事件，应用层可能继续保留临时放大状态；该时序尚未端到端复现。
    participant input_thread as 输入线程
    participant event_queue as 有界事件队列
    participant app_host as 应用层
    Note over input_thread,app_host: 前提：应用层已经进入 Peek
    input_thread->>input_thread: 将 held 清零
    input_thread->>event_queue: 发布 HotkeyReleased
    event_queue-->>input_thread: 满载或分配失败，返回 false
    Note over input_thread: 当前发布函数忽略返回值
    Note over app_host: 未收到释放，可能仍为 peek_active
```

**建议验证，尚未执行。** 复用现有事件总线和输入夹具，在已进入 Peek 后制造受控队列满载，再松开主键；同时记录入队返回值、丢弃计数、输入 held、应用临时态与窗口可见性。单独证明“队列会返回 false”不足以完成这一端到端复现。UAC 导致根本收不到 UP 是另一种机制，见 OBS-02。

## 📥 连续输入与鼠标事件

### R-03：持续有效焦点事件可能导致采样饥饿

**可能表现。** 长按方向键、快速连续移动插入点时，放大镜跟得慢，甚至停手后才跳到最终位置。

**代码事实与依据。** [焦点事件循环][focus-debounce]每次收到 `kMsgScheduleFocus` 都取消现有定时器并重设；[防抖间隔][focus-constants]为 35ms，实际 `sample_focus()` 在匹配的定时器分支中调用，没有看到持续事件期间的最长等待约束。

**条件与因果链。** 有效焦点事件持续产生 → 每次处理都重设 35ms 计时 → 采样期限不断后移 → 过程中可能没有新的焦点样本 → 放大画面落后 → 事件停止后才补到末尾。这是对持续有效事件序列的时序推断；并未证明所有应用的键盘重复都会生成这种事件序列。

**现有覆盖与缺口。** [v1.4.0 焦点测试][test-focus]修改一次选区、输入一个字符后等待，再切换按钮焦点；另有对无关光标/桌面事件的过滤断言。它们不能替代“持续有效插入点事件期间仍定期采样”的检查。

**建议验证，尚未执行。** 分别生成间隔 10/20/30/40/60ms 的受控有效事件序列，并在独立文本窗口中长按方向键；在输入持续期间采集事件数、定时器触发数、样本数及实际采样中心。不得仅以停手后最终坐标正确作为通过条件；最长允许延迟应在测试前明确。

### R-04：普通切换型热键在低级钩子回退路径中可能自动连发

**可能表现。** 某个热键平时正常，与其他程序产生占用冲突后，长按它却反复显示/隐藏或冻结/解冻；不同机器和绑定组合的体验不一致。

**代码事实与依据。** [正常注册路径][input-register]传入 `MOD_NOREPEAT`；[低级键盘钩子][keyboard-hook]只对 `HoldToPeek` 检查 `peek_held_`，其余匹配动作每次 `WM_KEYDOWN/WM_SYSKEYDOWN` 都会发布 `HotkeyPressed`。进入回退后，这两条路径的去重语义不同。

**条件与因果链。** 系统注册被拒绝 → 绑定改由低级钩子服务 → 主键保持按下并产生重复 DOWN → 普通动作逐次发布 → 切换型动作反复执行。风险需要“回退路径实际启用”和“收到重复 DOWN”同时成立。

**现有覆盖与缺口。** [输入注册测试][test-input]验证内部重复、注册占用诊断和线程清理，不包含普通切换动作在回退路径下的持续按键行为。

**建议验证，尚未执行。** 用独立夹具占用测试 chord，确认进入回退后，对 `ToggleMagnifier`、`ToggleFreeze` 各长按并记录 DOWN 数、发布数和实际状态转换数，再与正常注册路径对照。连续缩放是否应允许连发属于另一种交互语义，不能未经确认就把所有动作一律去重。

### R-05：普通鼠标热键可能只吞 DOWN，而把配对 UP 交给原应用

**可能表现。** 绑定右键、中键或侧键到普通功能后，本程序动作生效，但原应用仍收到一次没有配对 DOWN 的 UP；是否进一步出现菜单、导航或其他松键副作用，取决于目标应用，尚未实测。

**代码事实与依据。** [鼠标钩子][mouse-hook]对匹配到的 DOWN 返回 `1`；UP 分支只有在 `peek_held_ && peek_vk_ == up_vk` 时返回 `1`。普通动作没有相应的已消费按下记录，因而存在 UP 继续进入后续链的分支。此处不应误写成“所有鼠标 UP 都泄漏”，正常 Peek 配对 UP 已被处理。

**条件与因果链。** 普通鼠标绑定命中 → DOWN 被吞掉并执行动作 → UP 到达时并非 Peek held → 配对拦截条件不成立 → UP 被继续传递 → 原应用可能出现副作用。

**现有覆盖与缺口。** [快捷键冲突专项][test-conflicts]会注入鼠标 DOWN/UP 并检查本程序的替换、持久化和动作恢复；没有以原应用接收的消息流为判据证明“按下与松开均无外泄”。

**建议验证，尚未执行。** 先用独立消息记录窗口观察右键/中键/Mouse4/Mouse5，再在浏览器、资源管理器等实际目标中验证副作用。覆盖先松修饰键、按住期间重绑等顺序；同时确认未绑定输入仍完整放行。只观察放大镜动作成功不足以判定没有事件泄漏。

## 🔍 焦点线程与 UIA 插入点边界

### R-06：停止焦点追踪时，UI 可能同步等待较慢的后台调用

**可能表现。** 取消“跟随键盘焦点”、关闭放大镜或退出时，设置窗口偶发暂时无响应。本报告没有证据认定存在永久死锁。

**代码事实与依据。** [AppHost 生命周期同步][app-focus-sync]会调用 `FocusTracker::stop()`；[stop()][focus-stop]发送 `WM_QUIT` 后同步 `join()`，初始化未完成时另有条件变量等待。[工作线程][focus-init]设置了两个 200ms UIA 超时，但一次[采样路径][focus-sample]可能串行执行多个接口调用；代码中没有整个采样及停止过程的总截止时间。

**条件与因果链。** UI 请求停止 → 工作线程正在初始化或进行较慢的 COM/UIA 调用 → `WM_QUIT` 不能使当前 C++ 调用栈立即结束 → UI 同步等待线程返回 → 控件响应暂时停顿。不能仅凭源码中的“200ms”常量推导“所有停止操作必定在 200ms 内完成”，也不能反过来断言这些 API 一定忽略超时。

**建议验证，尚未执行。** 记录慢响应/异常 UIA 目标下的调用阶段与耗时，在调用进行中取消跟随、关闭和退出，测量 UI 响应及线程回收的最坏耗时；先区分初始化、接口事务和资源释放阶段，再判断真正瓶颈。当前原生文本框、按钮和正常退出测试不能证明所有提供方的耗时上界。

### R-07：UIA 返回零宽插入点矩形时，精确跟随可能被过滤

**可能表现。** 某些编辑器或浏览器只能跟随整个控件，或焦点跟随没有更新；原生文本框测试却仍能通过。

**代码事实与依据。** [range_center()][focus-range]拒绝 `xywh[2] <= 0.0` 或 `xywh[3] <= 0.0`；[采样回退链][focus-sample]在文本范围失败后尝试控件边界，较大的控件又可能被[容器过滤][focus-filter]排除。相比之下，[Win32 caret 路径][focus-native-caret]允许宽为零但高度为正的 `rcCaret`。

**条件与因果链。** 目标应用不走原生 caret 路径 → UIA 提供宽为零、具有高度的插入点矩形 → 文本范围过滤失败 → 回退到控件中心 → 控件太大时再被过滤 → 无精确插入点更新。

该问题依赖提供方返回形态，属于兼容性假设。本轮未证明你的常用软件确实返回零宽矩形，也未断言 UIA 规范要求提供方这样返回。当前测试中的原生 EDIT/caret 与按钮回退，不能替代 TextPattern2/TextPattern 的上述边界验证。

**建议验证，尚未执行。** 在后台采样线程中记录目标应用实际暴露的 pattern、矩形数组和最终命中的探测层，再用已采集到的有效边界值构造回归。若真实提供方未出现该形态，应保留为条件性边界，而不是伪造一个“已确认应用兼容 Bug”。

## 📊 既有测量与已知边界

### OBS-01：已测到的 CPU 样本与稳定性缺口

以下均为历史记录读回，**不是本次新跑的性能测试**。CPU 单位均为一个逻辑核心的百分比。

| 场景 | 实测值 | 已有结论与依据 |
| --- | ---: | --- |
| 最终完整门禁：动态 CPU | 7.030763% | 本次历史门禁样本通过；见[完整性清单][integrity] |
| 最终完整门禁：动态工作集 | 67.0625 MB | 同一动态场景记录 |
| 最终完整门禁：动态呈现 | 55.836511 fps | 通过原 ≥54fps 门槛 |
| 独立隐藏空闲 CPU | 0.156244% | 显示为 0.16%，未达到严格 0.00%；见[测量原始值][hidden-idle] |
| 独立隐藏空闲测量时长 | 10.000398 秒 | 线程 1→0，hooks→0，两个窗口均隐藏 |
| 第二轮完整门禁：动态 CPU | 11.326684% | 超过原 <10% 门槛；见[失败样本][perf-failed] |
| 交错对照：新版冻结 CPU | 4.288931% | 第 2 对新版样本超原 <3% 门槛；见[交错样本][perf-comparison] |
| 交错对照：新版动态 CPU | 10.155941% | 第 3 对新版样本超原 <10% 门槛；见[交错样本][perf-comparison] |

最新一轮 17/17 门禁通过与此前存在失败样本可以同时成立。不能用中位数或最后一次通过覆盖这些失败，也不能在未完成归因前断言它们由用户操作、本轮冲突修复或某个后台进程造成。现有数据不支持“始终零 CPU”“内存零增长”或“所有 GPU 帧均低于 8ms”的结论。

### OBS-02：物理侧键与 UAC 丢失 UP 的边界尚未关闭

[完整性清单][integrity]明确记录 `manual_physical_mouse_hardware_verified=false`、`swallowed_mouse_lost_up_uac_risk_resolved=false`。注入鼠标事件通过，不等于物理设备与安全桌面切换已经签收。

[鼠标 Peek 按下分支][mouse-hook]将 `peek_poll_release_` 设为 `false`，这是避免吞 DOWN 后被异步键态误杀的必要修复；[释放轮询][peek-poll]也因此不会为该路径判定松开。如果系统切换造成 UP 未送达，仍存在依赖输入消息的恢复缺口。R-02 是“事件已生成却投递失败”；这里是“根本未收到对应输入”，不能混为同一根因。

更广 UIA 提供方、90°/180° 旋转、物理多 GPU 等覆盖范围仍以既有验收清单的边界为准，本报告没有新增这些验证。

## 🧪 后续验证顺序与执行原则

| 批次 | 对象 | 最小验证目标 |
| --- | --- | --- |
| 第一批 | R-01 | 写入失败可被感知；替换失败不丢原目标 |
| 第一批 | R-02 | 受控投递失败下，释放后两层状态最终一致 |
| 第一批 | R-03 | 连续有效事件期间仍有有界延迟的采样 |
| 第一批 | R-04 | 正常与回退路径的切换动作长按语义一致 |
| 第二批 | R-05～R-07 | 原应用无非预期 UP 副作用；停机耗时及 UIA 矩形边界可测 |
| 独立记录 | OBS-01、OBS-02 | 保留异常样本；按真实硬件和系统边界分别验收 |

后续若实施，应先用现有测试设施获得与风险描述一致的失败证据，再做最小修复。优先复用 `_test_profile`、现有输入线程测试及 v1.4.0 独立窗口夹具，不预先引入第三方库、自建 UI 控件或重写线程体系。

所有活动桌面验证必须串行且隔离 APPDATA；测试前后核对真实配置哈希，保留失败日志和对应产物。涉及配对输入、队列溢出、慢调用时，应同时观察输入层、事件传递层和用户可见结果。不能仅凭某个内部计数正常就宣布完整链路通过。

初始报告本身不授权或执行修复；后续修补依据用户单独的收口任务，不修改已有门禁阈值，不把排查建议写成已完成工作。

## 🔗 依据与源码快照索引

代码链接对应本报告生成时的工作区行号，后续修改可能使行号漂移。文件身份以以下 SHA-256 及[完整冻结清单][source-freeze]为准；当前基点 HEAD 本身不足以还原未提交改动。

```text
src/core/config.cpp
fb2159776df9e4322a231b69edd6fe2c5edd1f834cf23ce6254419452709883e
src/core/event_bus.cpp
452be1308eb8502fd320a1c92aa78113c50d5e7cb05ac6df3444f9dc1b90b89b
src/core/event_bus.h
7e2cd0b11c7401520fb5f881b12d83017e129f1be560c25bd9237c76c626573c
src/platform/input.cpp
d18b72abaffab22c29bd823520d0313fe5f5869968c64ca78abd615aa1596f02
src/platform/focus_tracker.cpp
319d572b9d21c56582a773a6a5d56629a5fd4f5b8c91ad7a075b202b7df05b18
src/app/app_host.cpp
18d0fee61fcf80873be661c7e84abb6c7cfc4d387043bb414ae056e72cb30505
tests/verify_v140.py
546cfb00b646b83173ba974e7115e0ceb1d0fc473aeedc995c7d142de99b7e0b
tests/test_input_hotkeys.cpp
05cb81d7cd33491706d8c34b173efa5b41d5461bd0519be9896a42e7c2d9d159
```

历史资料：[上一轮完整报告][prior-report]、[最终验收清单][final-gates]、[完整性清单][integrity]、[源码冻结清单][source-freeze]。本报告没有改写这些文件，也不取代原验收报告。

初始报告轮次自查口径（历史）：7 项风险均维持待验证状态；没有新增真机复现、修复或打包声明；性能数值按原始文件读回；本次文档工作不改变当前程序、测试或产物。

[cfg-write]: <D:/claude code/magnifier/src/core/config.cpp:795>
[cfg-replace]: <D:/claude code/magnifier/src/core/config.cpp:820>
[cfg-worker]: <D:/claude code/magnifier/src/core/config.cpp:1387>
[cfg-flush]: <D:/claude code/magnifier/src/core/config.cpp:1495>
[app-save]: <D:/claude code/magnifier/src/app/app_host.cpp:2395>
[app-load]: <D:/claude code/magnifier/src/app/app_host.cpp:783>
[bus-publish]: <D:/claude code/magnifier/src/core/event_bus.cpp:95>
[bus-capacity]: <D:/claude code/magnifier/src/core/event_bus.h:41>
[input-publish]: <D:/claude code/magnifier/src/platform/input.cpp:79>
[peek-clear]: <D:/claude code/magnifier/src/platform/input.cpp:430>
[app-release]: <D:/claude code/magnifier/src/app/app_host.cpp:949>
[app-end-peek]: <D:/claude code/magnifier/src/app/app_host.cpp:1278>
[focus-constants]: <D:/claude code/magnifier/src/platform/focus_tracker.cpp:13>
[focus-debounce]: <D:/claude code/magnifier/src/platform/focus_tracker.cpp:211>
[test-focus]: <D:/claude code/magnifier/tests/verify_v140.py:1026>
[input-register]: <D:/claude code/magnifier/src/platform/input.cpp:356>
[keyboard-hook]: <D:/claude code/magnifier/src/platform/input.cpp:775>
[test-input]: <D:/claude code/magnifier/tests/test_input_hotkeys.cpp:16>
[mouse-hook]: <D:/claude code/magnifier/src/platform/input.cpp:835>
[test-conflicts]: <D:/claude code/magnifier/tests/verify_hotkey_conflicts.py:64>
[app-focus-sync]: <D:/claude code/magnifier/src/app/app_host.cpp:1387>
[focus-stop]: <D:/claude code/magnifier/src/platform/focus_tracker.cpp:141>
[focus-init]: <D:/claude code/magnifier/src/platform/focus_tracker.cpp:171>
[focus-sample]: <D:/claude code/magnifier/src/platform/focus_tracker.cpp:280>
[focus-range]: <D:/claude code/magnifier/src/platform/focus_tracker.cpp:32>
[focus-filter]: <D:/claude code/magnifier/src/core/magnification_controller.cpp:156>
[focus-native-caret]: <D:/claude code/magnifier/src/platform/focus_tracker.cpp:257>
[peek-poll]: <D:/claude code/magnifier/src/platform/input.cpp:710>
[source-freeze]: <D:/claude code/magnifier/build/v140-validation/hotkey-conflicts-20261206T142241+0800/frozen-source-audit.json>
[final-gates]: <D:/claude code/magnifier/build/v140-validation/hotkey-conflicts-20261206T142241+0800/gates-20261206T153627+0800/final-acceptance.json>
[integrity]: <D:/claude code/magnifier/build/v140-validation/hotkey-conflicts-20261206T142241+0800/artifact-integrity.json>
[hidden-idle]: <D:/claude code/magnifier/build/v140-validation/hotkey-conflicts-20261206T142241+0800/hidden-idle/measurement.json>
[perf-failed]: <D:/claude code/magnifier/build/v140-validation/hotkey-conflicts-20261206T142241+0800/gates-20261206T145231+0800/outputs/measure_perf/perf-v140-hotkey-conflicts.json>
[perf-comparison]: <D:/claude code/magnifier/build/v140-validation/hotkey-conflicts-20261206T142241+0800/perf-comparison/samples.json>
[prior-report]: <D:/claude code/magnifier/build/v140-validation/hotkey-conflicts-20261206T142241+0800/report.md>
