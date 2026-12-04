// core/config.h — persisted user settings and their atomic on-disk store.
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "core/events.h"
#include "core/i18n.h"
#include "core/types.h"

namespace mag {

inline constexpr int kPresetCount = 4;
// Saved selections. Four of them, matching the factor presets, because the two
// rows sit next to each other and a different count would read as an oversight.
inline constexpr int kSelectionSlotCount = 4;

// Sentinel value for AppConfig::target_fps meaning "match the active display's
// refresh rate".
inline constexpr int kTargetFpsAuto = 0;

// How the source pixels are resampled (design doc §3.2).
enum class ScaleFilter {
    Auto = 0,      // point for integer factors, bilinear otherwise
    Point,         // nearest neighbour; cheapest, crisp pixel edges
    Bilinear,      // balanced default while dragging
    Bicubic,       // smoothest text, most expensive
};

// Optional reading / accessibility colour transform applied in the pixel shader.
enum class ColorFilter {
    Normal = 0,
    Invert,
    GrayHighContrast,
};

enum class WheelZoomMode { Direct = 0, CtrlOnly = 1, Disabled = 2 };
enum class UiTheme { SwissLight = 0, FluentLight = 1, FluentDark = 2, System = 3 };

// Returns complete 120-unit notches, keeping high-resolution wheel residue.
// A rejected gesture clears residue so it cannot leak into a later gesture.
int wheel_zoom_steps(WheelZoomMode mode, bool ctrl_down, int delta, int& remainder) noexcept;

struct AppConfig {
    // --- selection ---
    RectPx selection_bounds_px{0, 0, 320, 240};
    SelectionShape selection_shape{SelectionShape::Rectangle};
    Px selection_corner_radius_px{16};

    // Regions the user has kept. Recalling one is what saves re-dragging a
    // region every time the thing being magnified moves.
    std::array<SelectionConfig, kSelectionSlotCount> selection_slots{};
    // Which slot the selection currently in force came from, or -1 when it came
    // from a free-hand pick. Saving writes over that slot.
    int selection_slot{-1};

    // --- magnification ---
    Q16 factor_q16{kQ16One * 4};  // 4x out of the box
    // The shipped window is the shipped region at the shipped factor (320x240
    // at 4x). The window is a viewport at the configured factor, so a size that
    // does not match would show only part of the region the moment the program
    // starts -- the factor box would be right and the picture would not.
    SizePx output_size_px{1280, 960};
    // Keeps the window's own proportions while the size slider is dragged. It no
    // longer selects a fit policy: the scale is the factor either way, so the
    // only thing an extreme window shape can change is how much is in view.
    bool keep_aspect_ratio{true};
    std::array<Q16, kPresetCount> presets{
        kQ16One * 2, kQ16One * 4, kQ16One * 8, kQ16One * 10};

    // Output window position in virtual-desktop physical pixels.
    // `output_position_auto` centres the window on the primary screen, which is
    // what a user means by "the middle of the screen".
    bool output_position_auto{true};
    PointPx output_position_px{100, 100};

    // --- interaction ---
    bool start_in_pass_through{false};
    // Lens mode: keep the output window fixed while centring the sampled
    // source on the live cursor without mutating the stored fixed selection.
    bool follow_cursor{false};
    // Optional Floating Lens sub-mode: when follow_cursor is active, move the
    // output window near the live cursor (flipping away from screen edges) and
    // restore the fixed window position on exit without mutating it.
    bool follow_cursor_floating{false};
    WheelZoomMode overlay_wheel_zoom{WheelZoomMode::Direct};

    // Edge-dwell recovery: park the cursor this close to the magnifier border
    // for this long and the window becomes operable again (requirement 7).
    bool edge_dwell_enabled{true};
    Px edge_dwell_band_px{8};
    int edge_dwell_ms{500};

    // --- startup ---
    // Register in HKCU\...\Run for the current user (no admin rights needed).
    bool launch_at_startup{false};
    // Skip showing the settings window on startup; the tray icon stays ready.
    bool start_minimized_to_tray{false};

    // --- input ---
    // Strict compatibility mode drops the low-level keyboard fallback and
    // keeps only RegisterHotKey (design doc §3.3/§6.5).
    bool strict_compat_mode{false};

    // --- rendering ---
    ScaleFilter scale_filter{ScaleFilter::Auto};
    // 0 (kTargetFpsAuto) follows the active monitor's refresh rate; 15..360
    // sets an explicit cap.
    int target_fps{60};
    // Magnifier window opacity percentage (20..100). Applied in the pixel
    // shader via DirectComposition premultiplied alpha.
    int window_opacity_pct{100};
    ColorFilter color_filter{ColorFilter::Normal};
    // Optional thin dual-tone centre crosshair drawn in the pixel shader.
    bool show_crosshair{false};
    // Ask DWM to exclude the magnifier from capture so it cannot mirror itself.
    bool exclude_self_from_capture{true};
    bool show_border{true};
    // Composite the live Windows cursor into the magnified view (DXGI/GDI
    // desktop frames omit the hardware cursor plane).
    bool show_cursor{true};
    // When show_cursor is on, scale the cursor with the zoom factor (true) or
    // keep its native pixel size while tracking position (false).
    bool scale_cursor{true};

    // --- interface ---
    // Chinese out of the box; switchable at run time from the settings window.
    Language language{Language::Chinese};
    UiTheme ui_theme{UiTheme::SwissLight};

    // --- hotkeys ---
    std::array<HotkeyChord, kHotkeyCount> hotkeys{};

    // Fills in the shipped defaults (Ctrl+Alt chords, requirement 4).
    static AppConfig defaults() noexcept;
};

// Validates and repairs a config that came from disk: every field is clamped
// into its documented range so a hand-edited file can never put the app into
// an undefined state. Returns true when the config is usable.
bool validate(AppConfig& cfg, const RectPx& virtual_desktop_px) noexcept;

// Serialises to a small JSON document.
std::string to_json(const AppConfig& cfg);

// Parses JSON, leaving fields absent from the document at their current value.
// Returns false when the text is not usable JSON at all.
bool from_json(const std::string& text, AppConfig& cfg) noexcept;

// Human-readable chord text such as "Ctrl+Alt+M", and the inverse parse.
std::string describe_chord(const HotkeyChord& chord);
bool parse_chord(const std::string& text, HotkeyChord& out) noexcept;

// Maps a virtual key code to a stable display name.
std::string describe_virtual_key(std::uint32_t vk);

// ---------------------------------------------------------------------------
// ConfigStore — atomic persistence on a background thread.
// ---------------------------------------------------------------------------

class ConfigStore {
public:
    ConfigStore();
    ~ConfigStore();

    ConfigStore(const ConfigStore&) = delete;
    ConfigStore& operator=(const ConfigStore&) = delete;

    // Resolves %APPDATA%\Magnifier\config.json (creating the directory).
    static std::string default_path();

    // Blocking load; used once at startup before any thread starts.
    // Missing file yields `fallback` and returns true.
    bool load_now(const std::string& path, AppConfig& out, const AppConfig& fallback);

    // Queues a save. Coalesces bursts: only the newest config is written.
    void save_async(const AppConfig& cfg);

    // Drains any pending write and joins the worker.
    void flush();

    const std::string& last_error() const noexcept { return last_error_; }

private:
    struct Impl;
    Impl* impl_;
    std::string last_error_;
};

}  // namespace mag
