// core/i18n.h — user-facing text.
//
// Every string is declared once, in one table, with its Chinese and English
// forms side by side. The enumeration and the lookup table are both generated
// from that same list, so a translation cannot be added to one and forgotten in
// the other, and no entry can silently drift out of order.
//
// core/ must stay free of <windows.h>, so the UTF-8 to UTF-16 conversion this
// needs is implemented here rather than borrowed from the platform layer.
#pragma once

#include <cstdint>
#include <string>

#include "core/events.h"

namespace mag {

enum class Language : std::uint32_t { Chinese = 0, English = 1 };

// name, 简体中文, English
#define MAG_STRING_TABLE(X)                                                              \
    X(AppTitle, "屏幕放大镜", "Screen Magnifier")                                        \
    X(LanguageSection, "语言", "Language")                                               \
    X(LanguageChinese, "中文", "中文")                                                   \
    X(LanguageEnglish, "English", "English")                                             \
    /* --- sections --- */                                                               \
    X(SectionZoom, "放大倍率", "Magnification")                                          \
    X(SectionShape, "选区形状", "Selection shape")                                       \
    X(SectionWindow, "放大窗口", "Output window")                                        \
    X(SectionHotkeys, "快捷键", "Hotkeys")                                               \
    X(SectionHotkeysView, "快捷键 · 显示与倍率", "Hotkeys · display and zoom")            \
    X(SectionHotkeysWindow, "快捷键 · 窗口与选区", "Hotkeys · window and regions")         \
    X(SectionInteraction, "交互", "Interaction")                                         \
    X(SectionRendering, "渲染与外观", "Rendering and appearance")                         \
    X(SectionStartup, "启动与兼容", "Startup and compatibility")                          \
    X(PresetValues, "预设倍率 · 1 / 2 / 3 / 4", "Preset values · 1 / 2 / 3 / 4")            \
    X(AdvancedDrawer, "高级设置（渲染、滤镜与启动）", "Advanced (rendering, filters, startup)") \
    X(HotkeysDrawer, "快捷键设置（25 项）", "Hotkeys (25 actions)")                        \
    X(HotkeysShortHint, "点击录键 · Backspace 清空", "Click to record · Backspace clears")  \
    X(UiThemeLabel, "主题", "Theme")                                                      \
    X(UiThemeSwiss, "极简", "Minimal")                                                    \
    X(UiThemeLight, "浅蓝", "Light")                                                      \
    X(UiThemeDark, "深色", "Dark")                                                        \
    X(UiThemeSystem, "跟随", "Auto")                                                      \
    X(TipFollowCursor, "采样中心跟随鼠标；关闭后恢复原固定选区，不改动已保存选区。",           \
      "The sampled centre follows the cursor. Turning this off restores your fixed region without changing saved regions.") \
    X(TipFollowFocus, "跟随键盘焦点或文本插入点；与跟随鼠标同时开启时最近活跃者胜出，不修改固定选区。", \
      "Follows keyboard focus or the caret. With Follow cursor enabled, the most recently active source wins; the fixed region is preserved.") \
    X(TipFloatingLens, "放大窗口靠近鼠标并自动避让屏幕边缘；倍率按当前窗口同比例缩放。穿透时停靠屏幕边缘可唤回操作。", \
      "The lens follows near the cursor and avoids screen edges. Zoom scales its current size proportionally. During click-through, dwell at a screen edge to recover control.") \
    X(TipWheelZoom, "仅在可操作态缩放；穿透态的滚轮直接交给底层应用。可选择直接滚动、Ctrl+滚轮或关闭。", \
      "Zoom applies only while interactive. Click-through forwards the wheel to the app beneath. Choose Direct, Ctrl+wheel, or Off.") \
    X(TipWheelKeepSize, "适用于所有模式：开启后滚轮只改倍率，保持放大窗口宽高不变；关闭则窗口随倍率调整大小。其它缩放方式沿用原规则。", \
      "In all modes, enable to keep window dimensions while wheel zoom changes magnification; disable to resize with zoom. Other zoom controls keep their existing behavior.") \
    X(TipEdgeDwell, "穿透时将鼠标停靠放大窗口边缘（浮窗随动时为屏幕边缘），达到设定毫秒数后亮框，点击即可恢复操作。", \
      "During click-through, dwell at the lens edge (screen edge for a floating lens) for the configured milliseconds. Click the highlighted frame to recover control.") \
    X(TipPresetFormat, "修改预设 %d 的倍率，同时更新对应按钮与当前快捷键 %ls 的跳转值。", \
      "Edit preset %d to update its button and the zoom value used by its current shortcut %ls.") \
    X(TipSlotFormat, "槽位 %d：%d×%d @(%d, %d) · %ls", "Slot %d: %d×%d @(%d, %d) · %ls") \
    X(StatusRecoverKey, " · 按 %ls 解穿透", " · Press %ls to leave click-through")          \
    X(StatusRecoverEdge, " · 停靠边缘可唤回", " · Dwell at an edge to recover")             \
    X(StatusRecoverUnbound, " · 解穿透热键未设置", " · Recovery shortcut is unbound")       \
    X(StatusFrozenHint, " · Shift+拖动浏览周边", " · Shift+drag to browse nearby")           \
    X(SectionActions, "操作", "Actions")                                                 \
    X(SectionStatus, "状态", "Status")                                                   \
    /* --- shapes --- */                                                                 \
    X(ShapeRectangle, "矩形", "Rectangle")                                               \
    X(ShapeCircle, "圆形", "Circle")                                                     \
    X(ShapeEllipse, "椭圆", "Ellipse")                                                   \
    X(ShapeRounded, "圆角矩形", "Rounded")                                               \
    /* --- zoom / output window --- */                                                   \
    X(ZoomFactor, "倍率", "Factor")                                                      \
    X(ZoomFit, "适配选区", "Fit to source")                                              \
    X(Width, "宽", "Width")                                                              \
    X(Height, "高", "Height")                                                            \
    X(Apply, "应用", "Apply")                                                            \
    X(KeepAspect, "保持比例", "Keep aspect")                                       \
    X(CornerRadius, "圆角", "Corner")                                                    \
    X(Opacity, "不透明度", "Opacity")                                                    \
    X(SaveSelection, "保存选区", "Save region")                                    \
    X(SelectionSaved, "已保存到选区 ", "saved to region ")                          \
    X(SelectionSavedMark, "已保存 ✓", "Saved ✓")                                     \
    /* --- hotkey actions --- */                                                         \
    X(HkToggleMagnifier, "显示 / 隐藏放大镜", "Show / hide")              \
    X(HkTogglePassThrough, "切换鼠标穿透", "Click-through")                       \
    X(HkCycleShape, "切换选区形状", "Cycle shape")                             \
    X(HkZoomIn, "放大", "Zoom in")                                                       \
    X(HkZoomOut, "缩小", "Zoom out")                                                     \
    X(HkPreset1, "倍率预设 1", "Preset 1")                                               \
    X(HkPreset2, "倍率预设 2", "Preset 2")                                               \
    X(HkPreset3, "倍率预设 3", "Preset 3")                                               \
    X(HkPreset4, "倍率预设 4", "Preset 4")                                               \
    X(HkGrowWidth, "加宽放大窗口", "Wider")                            \
    X(HkShrinkWidth, "收窄放大窗口", "Narrower")                         \
    X(HkGrowHeight, "增高放大窗口", "Taller")                        \
    X(HkShrinkHeight, "降低放大窗口", "Shorter")                        \
    X(HkResetSelection, "重置选区", "Reset selection")                               \
    X(HkCenterOutput, "放大窗口回到屏幕中央", "Centre the window")                     \
    X(HkQuit, "退出程序", "Quit")                                                        \
    X(HkPickRegion, "框选放大区域", "Pick region")                                       \
    X(HkRecallSlot1, "切换选区 1", "Region slot 1")                                      \
    X(HkRecallSlot2, "切换选区 2", "Region slot 2")                                      \
    X(HkRecallSlot3, "切换选区 3", "Region slot 3")                                      \
    X(HkRecallSlot4, "切换选区 4", "Region slot 4")                                      \
    X(HkToggleFollowCursor, "切换跟随鼠标", "Follow cursor")                             \
    X(HkToggleFreeze, "冻结 / 恢复画面", "Freeze frame")                                 \
    X(HkCopyMagnified, "复制放大画面", "Copy magnified")                                 \
    X(HkHoldToPeek, "按住临时放大", "Hold to peek")                                     \
    X(PressAKey, "请按新的组合键…", "Press a key…")                                      \
    X(Ok, "确定", "OK")                                                                  \
    X(Cancel, "取消", "Cancel")                                                          \
    X(Unbound, "未设置", "unbound")                                                      \
    X(HotkeyHint, "点击输入框按新快捷键；单键会提示冲突风险；Esc 取消，Backspace/Del 清空", \
      "Click a field and press a hotkey. Single keys warn about conflicts; Esc cancels, Backspace/Delete clears.") \
    /* --- interaction --- */                                                            \
    X(PassThroughNow, "切换鼠标穿透", "Toggle pass-through")                              \
    X(PassThroughActive, "已穿透", "Active")                                             \
    X(PassThroughArmed, "已穿透 · 待唤回", "Edge armed")                                 \
    X(PassThroughInactive, "未穿透", "Off")                                              \
    X(StrictCompat, "严格兼容模式", "Strict compat")                                     \
    X(FollowCursor, "跟随鼠标模式", "Follow cursor")                                     \
    X(FollowFocus, "跟随键盘焦点", "Follow keyboard focus")                               \
    X(FloatingLens, "浮窗随动", "Floating lens")                                         \
    X(WheelZoomLabel, "滚轮缩放", "Wheel")                                               \
    X(WheelZoomDirect, "直接", "Direct")                                                 \
    X(WheelZoomCtrl, "Ctrl+滚轮", "Ctrl")                                                \
    X(WheelZoomOff, "关闭", "Off")                                                       \
    X(WheelKeepWindowSize, "滚轮缩放保持窗口大小", "Keep window size on wheel zoom") \
    X(HotkeySingleKeyTitle, "单键快捷键风险提示", "Single-key hotkey warning") \
    X(HotkeyDuplicateTitle, "快捷键冲突", "Hotkey conflict") \
    X(HotkeyDuplicateWarning, "快捷键 %ls 已被「%ls」占用。是否替换为当前功能？（原功能将变为未设置）", \
      "Shortcut %ls is already assigned to \"%ls\". Replace it? (The previous action will become unbound.)") \
    X(HotkeyDuplicateCleared, "配置文件包含重复快捷键，已自动清空重复项", \
      "Duplicate hotkeys in config were cleared") \
    X(HotkeySingleKeyWarning, "单键快捷键会在全局响应，可能与系统或其它应用冲突。仍要绑定吗？", \
      "A single-key hotkey works globally and may conflict with Windows or other apps. Bind it anyway?") \
    X(TrayZoomPresets, "倍率预设", "Zoom presets")                                       \
    X(TrayColorFilter, "色彩滤镜", "Colour filter")                                       \
    X(EdgeDwell, "边缘唤回", "Edge dwell")                                               \
    X(EdgeDwellUnit, "毫秒", "ms")                                                       \
    /* --- startup --- */                                                                \
    X(LaunchAtStartup, "开机自启", "Launch at startup")                                  \
    X(StartMinimized, "启动时最小化到托盘", "Start minimized to tray")                   \
    X(CloseToTray, "关闭窗口时最小化到托盘", "Minimize to tray on close")                  \
    X(TrayMinimizedNotice, "设置窗口已最小化到系统托盘，程序仍在后台运行；单击托盘图标可重新打开。", \
      "Minimized to the system tray and still running in the background. Click the tray icon to reopen settings.") \
    X(StartInPassThrough, "启动即鼠标穿透", "Start click-through")                       \
    X(StartupRegFailed, "无法更新开机自启设置", "could not update startup setting")      \
    /* --- rendering --- */                                                              \
    X(Filter, "缩放", "Filter")                                                          \
    X(FilterAuto, "自动", "Auto")                                                        \
    X(FilterPoint, "邻近", "Point")                                                      \
    X(FilterBilinear, "双线性", "Bilinear")                                              \
    X(FilterBicubic, "双三次", "Bicubic")                                                \
    X(TargetFps, "帧率", "FPS")                                                          \
    X(FpsFollowScreen, "跟随", "Screen")                                                 \
    X(ColorFilterLabel, "滤镜", "Colour")                                                \
    X(ColorNormal, "正常", "Normal")                                                     \
    X(ColorInvert, "反色", "Invert")                                                     \
    X(ColorHighContrast, "高对比", "Contrast")                                           \
    X(ExcludeCapture, "捕获时排除自身", "Exclude from capture")                          \
    X(ShowBorder, "显示边框", "Show border")                                             \
    X(ShowCursor, "显示指针", "Show cursor")                                             \
    X(ScaleCursor, "放大指针", "Scale cursor")                                           \
    X(ShowCrosshair, "中心准星", "Crosshair")                                            \
    /* --- actions --- */                                                                \
    X(PickRegion, "框选区域…", "Pick region...")                                          \
    X(StartMagnifier, "开启放大", "Start magnifier")                                     \
    X(StopMagnifier, "停止放大", "Stop magnifier")                                       \
    X(FreezeFrame, "冻结画面", "Freeze")                                                 \
    X(UnfreezeFrame, "恢复实时", "Unfreeze")                                             \
    X(CopyImage, "复制画面", "Copy")                                                     \
    X(SaveSettings, "保存设置", "Save settings")                                         \
    X(RestoreDefaults, "恢复默认", "Restore defaults")                                   \
    X(RestoreConfirm, "所有设置已恢复为默认值", "all settings restored to their defaults")  \
    X(Quit, "退出", "Quit")                                                              \
    /* --- status --- */                                                                 \
    X(StatusSelection, "选区", "Selection")                                              \
    X(StatusFollowCursor, "跟随鼠标", "Follow")                                          \
    X(StatusFrozen, "已冻结", "Frozen")                                                  \
    X(CopiedToClipboard, "已复制放大画面 ", "Copied view ")                              \
    X(CopyNeedActive, "请先开启放大镜再复制画面", "Start magnifier before copying")      \
    X(FreezeNeedActive, "请先开启放大镜再冻结画面", "Start magnifier before freezing")   \
    X(CopyFailed, "复制放大画面失败", "Failed to copy magnified view")                   \
    X(FreezeFailed, "冻结画面失败，捕获帧未就绪", "Failed to freeze frame: capture unavailable") \
    X(StatusOutput, "输出", "Output")                                                    \
    X(StatusCapture, "捕获", "Capture")                                                  \
    X(StatusRenderer, "渲染器", "Renderer")                                              \
    X(StateOff, "已关闭", "off")                                                         \
    X(StatusOffHint, "（按快捷键，或点下方「开启放大」）",                               \
                     " (use the hotkey, or Start below)")                                \
    X(StateInteractive, "可操作", "interactive")                                         \
    X(StatePassThrough, "鼠标穿透", "click-through")                                     \
    X(StateEdgeArmed, "边缘唤回", "armed")                                               \
    X(StateSuspended, "已暂停", "suspended")                                             \
    X(CaptureDxgi, "DXGI 桌面复制", "DXGI Desktop Duplication")                          \
    X(CaptureGdi, "GDI 兼容模式", "GDI fallback")                                        \
    X(CaptureFallbackNote, "硬件捕获不可用，已切换到兼容模式",                            \
      "hardware capture unavailable, using the fallback")                                \
    X(DisplayChanged, "显示配置已更改", "display configuration changed")                 \
    X(CaptureLost, "捕获丢失，正在尝试恢复", "capture lost, attempting to recover")      \
    X(RendererUnavailable, "渲染器不可用：", "renderer unavailable: ")                   \
    X(SettingsRestored, "配置文件无法使用，已恢复默认", "config unusable, defaults restored") \
    X(ConfigUnreadable, "配置文件无法读取，已恢复默认：",                                  \
      "config file unreadable, defaults restored: ")                                      \
    X(ConfigSaveFailed, "配置保存失败：", "Failed to save config: ")                     \
    X(HotkeyConflict, "部分快捷键已被其他程序占用", "some hotkeys are owned by another app") \
    X(HotkeyTakenOver, "部分快捷键原被其他程序占用，已由本程序接管",                            \
                       "some hotkeys were owned by another app; taken over")              \
    X(HotkeyMouseHooked, "鼠标按键的快捷键由低级钩子生效",                                  \
                         "mouse-button hotkeys are served by the low-level hook")          \
    X(HotkeyMouseRefused, "严格兼容模式下鼠标按键快捷键不可用",                              \
                          "mouse buttons need the low-level hook, which strict mode refuses") \
    X(HotkeyConflictCount, "个快捷键已被其他程序占用", " hotkey(s) are owned by another app") \
    X(SingleInstance, "屏幕放大镜已在运行", "Screen Magnifier is already running")       \
    X(SingleInstanceHint, "请查看任务栏通知区域中的图标。",                            \
      "Look for its icon in the notification area.")                                     \
    X(StartupFailed, "屏幕放大镜无法启动。", "Screen Magnifier could not start.")        \
    X(ExcludeRefused, "系统拒绝将窗口排除出捕获，可能会自镜像",                            \
      "the OS refused capture exclusion; the window may mirror itself")                  \
    /* --- tray --- */                                                                   \
    X(TrayTooltip, "屏幕放大镜", "Screen Magnifier")                                     \
    X(TrayShowHide, "显示 / 隐藏放大镜", "Show or hide magnifier")                       \
    X(TrayPickRegion, "框选区域…", "Pick region...")                                     \
    X(TrayClickThrough, "切换鼠标穿透", "Toggle click-through")                          \
    X(TrayFollowCursor, "跟随鼠标模式", "Follow cursor")                                 \
    X(TrayFreeze, "冻结画面", "Freeze frame")                                            \
    X(TrayCopyImage, "复制放大画面", "Copy magnified image")                             \
    X(TrayCycleShape, "切换选区形状", "Cycle shape")                                     \
    X(TraySettings, "设置…", "Settings...")                                              \
    X(TrayReloadConfig, "重新载入配置", "Reload config")                                 \
    X(TrayQuit, "退出", "Quit")                                                          \
    X(TrayStarted, "已在后台运行，按 Ctrl+Alt+M 开启放大",                                \
      "Running in the background; press Ctrl+Alt+M to magnify")                          \
    /* --- picker --- */                                                                 \
    X(PickerHint, "拖动框选 · 方向键微调 · 1-4 或 Tab 换形状 · Enter 确认 · Esc 取消",    \
      "Drag to select · arrows nudge · 1-4 or Tab for shape · Enter commits · Esc cancels")

enum class Str : int {
#define MAG_STR_ENUM(name, zh, en) name,
    MAG_STRING_TABLE(MAG_STR_ENUM)
#undef MAG_STR_ENUM
    Count,
};

// Localised text. The wide form is cached and stays valid until the language
// changes, which only ever happens on the UI thread.
const wchar_t* tr(Str id) noexcept;
// The same text as UTF-8, for the narrow status strings the app builds.
const char* tr_utf8(Str id) noexcept;

void set_language(Language lang) noexcept;
Language language() noexcept;

// "zh" / "en", and the inverse. Used by the configuration file.
const char* language_code(Language lang) noexcept;
bool language_from_code(const char* code, Language& out) noexcept;

// The localised name of a hotkey action.
Str hotkey_label(HotkeyAction action) noexcept;
// The localised name of an interaction state.
Str state_label(InteractionState state) noexcept;
// The localised name of a selection shape.
Str shape_label(SelectionShape shape) noexcept;

// UTF-8 to UTF-16. Invalid bytes are skipped rather than trapping, so a
// mangled configuration file can never take the UI down.
std::wstring utf8_to_wide(const char* text);
std::wstring utf8_to_wide(const std::string& text);

}  // namespace mag
