# 改进方向与路线图（v1.1.0 → v1.2.0）

后续 v1.2.1 / v1.3.0 的逐项进度与验收见 [IMPROVEMENT_PLAN.md](IMPROVEMENT_PLAN.md)。本文件保留 v1.2.0 的历史记录。

_当前状态：`v1.2.0` 全部 P0 / P1 / P2、审查加固与固定窗跟随缩放/浮窗边缘唤回修复已完成；4051 项核心检查、release/package 构建、资源检查、打包验收以及活动双屏桌面 `verify_v110 --require-live-cursor`、`verify_v120 --require-live-desktop`、`verify_features` 均全部通过且无跳过。_

本路线图围绕“轻量、零依赖、低开销的 Windows 实时放大工具”定位，聚焦消除现有小断点与高/中优先级实用增强，避免功能膨胀。

---

## 一、P0：现有实现中的体验小断点（已完成）

1. **「显示边框」切换热生效** — 已完成
   - `RenderService::set_show_border(bool)` 通过原子标志即时热生效，覆盖设置窗复选框、`restore_defaults()` 与 `CmdReloadConfig`。

2. **快捷键界面支持一键清空解绑（`Unbound`）** — 已完成
   - `ControlWindow::handle_chord_key()` 支持录键框内按裸 `Backspace` / `Delete` 清空为 `Unbound`（`[0, 0]`）并立即释放系统全局热键注册。

3. **已有持久化配置项补齐 UI 入口** — 已完成
   - `target_fps`：在「渲染」卡片提供 `跟随屏幕 (0) / 30 / 60 / 120` 分段按钮（按屏幕实时刷新率 `DEVMODEW.dmDisplayFrequency` 自动匹配）。
   - `selection_corner_radius_px`：在「选区形状」卡片提供圆角半径滑块（仅圆角矩形时启用）。
   - `start_in_pass_through`：在「启动」卡片提供「启动后直接进入鼠标穿透」复选框入口。

4. **刷新文档截图** — 已完成
   - 已在活动桌面重截新版 3 列 8 卡界面并更新 `docs/settings.png`。

---

## 二、P1：高优先级功能增强（已完成）

1. **画面冻结（Freeze Frame）+ 一键复制当前放大画面** — 已完成
   - 冻结时 `RenderService::capture_frozen_snapshot()` 按当前放大源区域校验所有必需屏幕瓦片全部深拷贝成功后再锁定（支持有界重试与失败提示，避免局部透明缺块），并保存光标快照与琥珀色边框提示；追加 `ToggleFreeze = 22` / `CopyMagnified = 23`（默认 `Unbound`），同步接入托盘菜单、右键菜单与设置窗底栏按钮。
   - 复制放大画面通过有效窗口句柄打开剪贴板并校验返回状态，将渲染后缓冲导出为 32-bit `BI_RGB` `CF_DIB`（反预乘不透明度并将透明圆角铺白），零外部依赖。

2. **放大窗口不透明度（Opacity）调节** — 已完成
   - `AppConfig` 新增 `window_opacity_pct`（`20..100`，默认 `100`），HLSL 预乘 Alpha 热生效，设置窗「输出窗口」卡片提供实时滑块。

---

## 三、P2：中优先级功能增强（已完成）

1. **跟随鼠标模式体验增强：中心十字准星 & 浮窗随动模式** — 已完成
   - **中心十字准星**：HLSL 空心双色准星（默认关闭，支持实时热开关）。
   - **浮窗随动子模式（Floating Lens）**：`compute_floating_lens_rect()` 支持边缘自动翻转与负坐标多屏；倍率变化时按选区尺寸调整浮窗，鼠标穿透时继续随动；在当前工作区边缘停留可唤回交互，唤回 / 冻结期间固定浮窗，恢复后继续随动，关闭后无损恢复固定窗口坐标。

2. **无障碍 / 阅读辅助滤镜（反色 / 灰阶高对比度）** — 已完成
   - HLSL 常量分支实现 `正常 / 反色 / 灰阶高对比`（`ColorFilter`），持久化至 `config.json` 并支持热切换。

3. **放大窗口右键快捷菜单（可操作态）** — 已完成
   - 复用 `TrayIcon::show_overlay_menu()` 与 `AppHost::handle_command`（`1001..1010`），穿透态不拦截右键。

4. **窄屏 / 高 DPI 布局访问与采集失败诊断加固（v1.2.0 审查补充）** — 已完成
   - 设置窗补齐 `WM_HSCROLL` / `WM_MOUSEHWHEEL` 横向滚动并放宽 `min_track_w` 下限，窄工作区与高 DPI 下所有控件均可滚动访问且不改变默认 125% DPI 3 列布局。
   - `CaptureGroup` 与 `AppHost::refresh_status()` 在单屏或全屏采集完全失败时透出输出编号与失败原因，不再只显示 `none`。

---

## 四、明确不做的边界

- 不做全屏录屏 / GIF 录制、复杂标注画板、内置 OCR、云同步、自动更新器，守住“轻量、极速、零依赖、~1.3 MB 单文件、空闲 0% CPU”的核心定位。

---

## 五、推进约束（必守红线）

1. **快捷键索引兼容**：v1.2.0 已追加 `ToggleFreeze = 22`、`CopyMagnified = 23`；任何新增 `HotkeyAction` 必须严格追加在 `CopyMagnified = 23` 之后、`Count` 之前，不得重排既有 `0..23`。
2. **生命周期与线程安全**：拓扑重建先 `render_->request_stop()` + `join()` 再 `captures_->rebuild()`；`~RenderService()` 严禁回调 `cfg.captures`。
3. **性能与 UI 红线**：设置窗严禁加回 `WS_EX_COMPOSITED`；隐藏设置窗不触发高频刷新；设置窗外框高度在 `2560×1380`（125% DPI）工作区须保持 `≤ 3/4` 高度（`≤ 1035px`）且中英文均零裁切、零重叠（如需新增多控件，注意同步评估分组/分页或紧凑排布）。
4. **多屏与旋转兼容**：新增所有渲染效果与浮窗逻辑均须兼容非对称多屏负坐标与 `GpuFrame::rotation`（`0° / 90° / 270°`），并确保 `verify_visual.py` / `verify_multimonitor.py` 像素比对脚本不受新默认视觉叠加干扰。
5. **沙箱桌面验证边界**：如终端处于隔离桌面（`exebox-...`），严禁假完成，需将活动桌面像素/光标/视觉测试命令交由用户实测确认。
