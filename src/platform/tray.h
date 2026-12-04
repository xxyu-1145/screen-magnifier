// platform/tray.h — notification-area icon and its context menu.
#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>

#include <functional>
#include <string>
#include "core/config.h"

namespace mag {

class TrayIcon {
public:
    // Menu command ids, also delivered through the owner window's WM_COMMAND.
    enum Command : unsigned {
        CmdToggle = 1001,
        CmdPickRegion,
        CmdTogglePassThrough,
        CmdCycleShape,
        CmdSettings,
        CmdReloadConfig,
        CmdQuit,
        CmdToggleFollowCursor,
        CmdToggleFreeze,
        CmdCopyMagnified,
        CmdToggleFloating,
        CmdPreset1, CmdPreset2, CmdPreset3, CmdPreset4,
        CmdColorNormal, CmdColorInvert, CmdColorContrast,
        CmdLast = CmdColorContrast,
    };

    TrayIcon();
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    // Adds the icon. Returns false when Shell_NotifyIcon refuses.
    bool create(HWND owner, HINSTANCE instance, const std::wstring& tooltip);

    void destroy() noexcept;

    void set_tooltip(const std::wstring& text);
    void set_visible(bool visible);
    // Explorer forgets icons when its taskbar is recreated.
    void restore();
    void set_follow_cursor_checked(bool checked) noexcept { follow_cursor_checked_ = checked; }
    void set_frozen_checked(bool checked) noexcept { frozen_checked_ = checked; }
    void set_pass_through_checked(bool checked) noexcept { pass_through_checked_ = checked; }
    void set_overlay_options(const AppConfig& cfg) noexcept {
        floating_checked_ = cfg.follow_cursor && cfg.follow_cursor_floating;
        presets_ = cfg.presets;
        factor_ = cfg.factor_q16;
        color_filter_ = cfg.color_filter;
    }

    // Shows the lightweight context menu for the interactive magnifier window,
    // reusing the same command ids as the tray menu. Returns 0 when cancelled.
    unsigned show_overlay_menu(int screen_x, int screen_y);

    // Shows a balloon notification, e.g. when capture becomes unavailable.
    void notify(const std::wstring& title, const std::wstring& text) const;

    // Call from the owner's window procedure. Returns true when the message
    // was a tray callback (in which case *out_command may be set).
    bool handle_message(UINT message, WPARAM wparam, LPARAM lparam, unsigned& out_command);

    static constexpr UINT kCallbackMessage = WM_APP + 42;
    static constexpr UINT kIconId = 1;

private:
    void show_context_menu();

    HWND owner_{nullptr};
    HINSTANCE instance_{nullptr};
    NOTIFYICONDATAW nid_{};
    bool created_{false};
    bool visible_{false};
    bool follow_cursor_checked_{false};
    bool frozen_checked_{false};
    bool pass_through_checked_{false};
    bool floating_checked_{false};
    std::array<Q16, kPresetCount> presets_{};
    Q16 factor_{kQ16One};
    ColorFilter color_filter_{ColorFilter::Normal};
    std::wstring tooltip_;
};

}  // namespace mag
