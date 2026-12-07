// app/control_window.cpp — the settings and status window.
//
// There is no resource compiler in this toolchain, so every control is created
// in code and the window paints its own chrome. The painting goes through GDI+
// (see ui_draw.h). Native EDITs retain their text input semantics inside
// palette-driven rounded containers; drawers only change child visibility.
//
// Labels are real static controls, so their text goes through the same text
// stack as the rest of the system, and every string comes from core/i18n.h.

#include "app/control_window.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>   // GET_X_LPARAM

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <memory>
#include <span>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

#include "app/ui_draw.h"
#include "core/i18n.h"
#include "platform/app_icon.h"

namespace mag {
namespace {

using namespace Gdiplus;
// The drawing primitives live in mag::ui; the enclosing namespace here is
// mag, so bring them in by name rather than qualifying every call.
using namespace ui;

constexpr wchar_t kWndClass[] = L"MagControlWindow";

// Control ids.
//   100   plain static caption
//   200   language toggles        (kIdLangFirst + Language)
//   1000  shape toggles           (kIdShapeFirst + index into kShapeOrder)
//   1010  factor slider           1012 factor read-out
//   1020  factor presets          (kIdPresetFirst + preset index)
//   1030  output width            1031 output height      1032 apply
//   1033  fit to source           1034 keep aspect
//   1100  hotkey chord edits      (kIdHotkeyFirst + HotkeyAction)
//   1200  pass-through            1201 strict compat      1202 edge dwell on
//   1203  edge dwell ms
//   1210  filter toggles          (kIdFilterFirst + ScaleFilter)
//   1220  exclude capture         1221 show border
//   1300  pick region             1301 start/stop         1302 save   1303 quit
//   1304  restore defaults
//   1400  status line
enum : int {
    kIdLabel = 100,
    kIdLangFirst = 200,
    kIdShapeFirst = 1000,
    kIdFactorSlider = 1010,
    kIdFactorLabel = 1012,
    kIdPresetFirst = 1020,
    kIdPresetEditFirst = 1024,
    kIdOutputWidth = 1030,
    kIdOutputHeight = 1031,
    kIdOutputApply = 1032,
    kIdOutputFit = 1033,
    kIdKeepAspect = 1034,
    kIdSizeSlider = 1035,
    kIdCornerSlider = 1040,
    kIdCornerValue = 1041,
    kIdOpacitySlider = 1042,
    kIdOpacityValue = 1043,
    kIdSelectionSlotFirst = 1050,
    kIdSaveSelection = 1054,
    kIdHotkeyFirst = 1100,
    kIdPassThrough = 1200,
    kIdStrictCompat = 1201,
    kIdEdgeDwellEnable = 1202,
    kIdEdgeDwellMs = 1203,
    kIdFollowCursor = 1204,
    kIdFollowFocus = 1209,
    kIdFloatingLens = 1205,
    kIdWheelFirst = 1206,
    kIdFilterFirst = 1210,
    kIdFpsFirst = 1214,
    kIdExcludeCapture = 1220,
    kIdShowBorder = 1221,
    kIdShowCursor = 1222,
    kIdScaleCursor = 1223,
    kIdShowCrosshair = 1224,
    kIdLaunchAtStartup = 1230,
    kIdStartMinimized = 1231,
    kIdStartInPassThrough = 1232,
    kIdWheelKeepSize = 1233,
    kIdCloseToTray = 1234,
    kIdPassThroughStatus = 1235,
    kIdColorFilterFirst = 1240,
    kIdThemeFirst = 1244,
    kIdToggleAdvanced = 1250,
    kIdToggleHotkeys = 1251,
    kIdPickRegion = 1300,
    kIdStartStop = 1301,
    kIdSaveSettings = 1302,
    kIdQuit = 1303,
    kIdRestoreDefaults = 1304,
    kIdFreezeFrame = 1305,
    kIdCopyImage = 1306,
    kIdStatusLine = 1400,
};

// The slider works in hundredths of the factor: 100 == 1.00x, and the ceiling
// follows kFactorMax so the slider can never offer a factor set_factor() would
// reject.
constexpr int kSliderMin = 100;
constexpr int kSliderMax = static_cast<int>(kFactorMax / (kQ16One / 100));

// Messages between the slider control and this window.
constexpr UINT kMsgSliderSet = WM_APP + 11;    // wparam = position
constexpr UINT kMsgSliderMoved = WM_APP + 12;  // wparam = position
// The two sliders do not share a range: the factor runs in hundredths of 1.00x,
// the window size runs in output pixels and its ceiling is the desktop, which is
// only known once there is a window to ask. The parent owns the range, so the
// control asks for it rather than carrying a copy that can go stale.
constexpr UINT kMsgSliderRange = WM_APP + 13;  // lparam = slider, returns MAKELONG(lo, hi)
constexpr UINT kMsgSizeMoved = WM_APP + 14;    // wparam = output width in pixels
constexpr UINT kMsgCornerMoved = WM_APP + 15;  // wparam = corner radius in pixels
constexpr UINT kMsgOpacityMoved = WM_APP + 16; // wparam = opacity percent (20..100)

// Fires shortly after typing stops in the factor box, so a number takes effect
// without the user having to press anything.
constexpr UINT_PTR kFactorCommitTimer = 0x51;
constexpr UINT kFactorCommitDelayMs = 500;

// Saving a region writes it into whichever numbered button is lit, and that
// button does not change when the region does -- so saving twice in a row
// overwrites the same slot and the screen shows nothing whatsoever, which reads
// as the button being broken. It says so on itself for a moment instead.
constexpr UINT_PTR kSaveConfirmTimer = 0x52;
constexpr UINT kSaveConfirmMs = 1400;

constexpr SelectionShape kShapeOrder[4] = {
    SelectionShape::Rectangle, SelectionShape::Circle, SelectionShape::Ellipse,
    SelectionShape::RoundedRectangle};

const ScaleFilter kFilterOrder[4] = {ScaleFilter::Auto, ScaleFilter::Point,
                                     ScaleFilter::Bilinear, ScaleFilter::Bicubic};

constexpr int kFpsPresets[4] = {kTargetFpsAuto, 30, 60, 120};

const ColorFilter kColorFilterOrder[3] = {ColorFilter::Normal, ColorFilter::Invert,
                                          ColorFilter::GrayHighContrast};

// Display order in the two hotkey cards is decoupled from HotkeyAction's enum
// values so appending actions never renumbers bindings while keeping related
// actions grouped visually (13 + 12 rows).
constexpr HotkeyAction kHk1Order[] = {
    HotkeyAction::ToggleMagnifier,
    HotkeyAction::TogglePassThrough,
    HotkeyAction::ToggleFollowCursor,
    HotkeyAction::ToggleFreeze,
    HotkeyAction::CopyMagnified,
    HotkeyAction::CycleShape,
    HotkeyAction::ZoomIn,
    HotkeyAction::ZoomOut,
    HotkeyAction::Preset1,
    HotkeyAction::Preset2,
    HotkeyAction::Preset3,
    HotkeyAction::Preset4,
    HotkeyAction::HoldToPeek,
};

constexpr HotkeyAction kHk2Order[] = {
    HotkeyAction::PickRegion,
    HotkeyAction::RecallSlot1,
    HotkeyAction::RecallSlot2,
    HotkeyAction::RecallSlot3,
    HotkeyAction::RecallSlot4,
    HotkeyAction::ResetSelection,
    HotkeyAction::GrowWidth,
    HotkeyAction::ShrinkWidth,
    HotkeyAction::GrowHeight,
    HotkeyAction::ShrinkHeight,
    HotkeyAction::CenterOutput,
    HotkeyAction::Quit,
};

static_assert(sizeof(kHk1Order) / sizeof(kHk1Order[0]) +
                      sizeof(kHk2Order) / sizeof(kHk2Order[0]) ==
                  kHotkeyCount,
              "every hotkey action must appear once in the two hotkey cards");

enum class ButtonKind { Primary = 1, Secondary, Segment, Checkbox, Drawer };

int scaled(int value, UINT dpi) { return MulDiv(value, static_cast<int>(dpi), 96); }

UINT dpi_for(HWND hwnd) {
    const UINT dpi = hwnd ? GetDpiForWindow(hwnd) : 0;
    return (dpi >= 48 && dpi <= 768) ? dpi : 96u;
}

void set_text(HWND h, const wchar_t* text) {
    if (h && text) SetWindowTextW(h, text);
}

void set_text_int(HWND h, long long value) {
    if (!h) return;
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%lld", value);
    SetWindowTextW(h, buf);
}

std::wstring format_factor_text(Q16 q) {
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%.2fx", q16_to_double(q));
    return buf;
}

int slider_pos_from_q16(Q16 q) {
    const unsigned long long v = (static_cast<unsigned long long>(q) * 100ull + 32768ull) / kQ16One;
    return static_cast<int>(std::clamp<unsigned long long>(v, kSliderMin, kSliderMax));
}

// Reads what someone would actually type into a factor box: "7", "7.5", "7.5x",
// with either a half-width or a full-width decimal point. Returns false for
// anything else, and clamps a number that is out of range rather than refusing
// it, so typing "99" lands on the ceiling instead of doing nothing.
bool parse_factor_text(const wchar_t* text, Q16& out) {
    if (text == nullptr) return false;
    std::wstring digits;
    for (const wchar_t c : std::wstring(text)) {
        if (c == L'x' || c == L'X' || c == L' ' || c == L'\t' || c == L'+') continue;
        if (c == L',' || c == L'，') {
            digits.push_back(L'.');
            continue;
        }
        digits.push_back(c);
    }
    if (digits.empty()) return false;

    wchar_t* end = nullptr;
    const double typed = std::wcstod(digits.c_str(), &end);
    if (end == digits.c_str() || end == nullptr || *end != L'\0') return false;
    if (!std::isfinite(typed) || typed <= 0.0) return false;

    const double lo = static_cast<double>(kFactorMin) / static_cast<double>(kQ16One);
    const double hi = static_cast<double>(kFactorMax) / static_cast<double>(kQ16One);
    const auto rounded =
        static_cast<Q16>(std::clamp(typed, lo, hi) * static_cast<double>(kQ16One) + 0.5);
    out = rounded < kFactorMin ? kFactorMin : (rounded > kFactorMax ? kFactorMax : rounded);
    return true;
}

Q16 q16_from_slider_pos(int pos) {
    const int clamped = std::clamp(pos, kSliderMin, kSliderMax);
    return static_cast<Q16>((static_cast<unsigned long long>(clamped) * kQ16One + 50ull) / 100ull);
}

// The keys a chord is *made of* rather than the key it ends on. The message for
// Ctrl arrives with Ctrl already down, so committing on it produced a
// "Ctrl+VK_11" binding and ended the capture before the letter was reached.
bool is_modifier_key(UINT vk) noexcept {
    switch (vk) {
        case VK_SHIFT: case VK_CONTROL: case VK_MENU:
        case VK_LSHIFT: case VK_RSHIFT:
        case VK_LCONTROL: case VK_RCONTROL:
        case VK_LMENU: case VK_RMENU:
        case VK_LWIN: case VK_RWIN:
        // What an input method sends for a keystroke it has taken for itself;
        // it carries no key of its own.
        case VK_PROCESSKEY:
            return true;
        default:
            return false;
    }
}

bool face_available(HDC dc, const wchar_t* face) {
    HFONT font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, face);
    if (!font) return false;
    const HGDIOBJ old = SelectObject(dc, font);
    wchar_t actual[LF_FACESIZE] = {};
    const int n = GetTextFaceW(dc, LF_FACESIZE, actual);
    SelectObject(dc, old);
    DeleteObject(font);
    return n > 0 && _wcsicmp(actual, face) == 0;
}

// Fonts for the controls that are still real Windows controls -- the edit
// fields. Everything owner-drawn is painted through GDI+ instead.
HFONT make_font(UINT dpi, int point_size, int weight) {
    static const wchar_t* const kCandidates[] = {L"Microsoft YaHei UI", L"Microsoft YaHei",
                                                 L"Segoe UI", L"Tahoma"};
    HDC dc = GetDC(nullptr);
    const wchar_t* face = nullptr;
    if (dc) {
        for (const wchar_t* candidate : kCandidates) {
            if (face_available(dc, candidate)) {
                face = candidate;
                break;
            }
        }
        ReleaseDC(nullptr, dc);
    }
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(point_size, static_cast<int>(dpi), 72);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    if (face) std::wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    return CreateFontIndirectW(&lf);
}

// ===========================================================================
// The slider
// ===========================================================================
//
// A STATIC control that paints and drives itself. The stock trackbar cannot be
// restyled beyond its channel colour and draws its thumb from the theme, so it
// would be the one control that did not match.

int slider_position(HWND slider) {
    return static_cast<int>(GetWindowLongPtrW(slider, GWLP_USERDATA));
}

struct SliderRange {
    int lo;
    int hi;
};

SliderRange slider_range(HWND slider) {
    const LRESULT packed = SendMessageW(GetParent(slider), kMsgSliderRange, 0,
                                        reinterpret_cast<LPARAM>(slider));
    return SliderRange{LOWORD(packed), HIWORD(packed)};
}

UINT slider_moved_message(HWND slider) {
    switch (GetDlgCtrlID(slider)) {
        case kIdSizeSlider: return kMsgSizeMoved;
        case kIdCornerSlider: return kMsgCornerMoved;
        case kIdOpacitySlider: return kMsgOpacityMoved;
        default: return kMsgSliderMoved;
    }
}

// Reusable top-down 32bpp DIB surface + GDI+ font cache for flicker-free,
// allocation-free repaints during resize, scroll, and drawer expansion.
struct PaintSurface {
    HDC dc{nullptr};
    HBITMAP bmp{nullptr};
    HGDIOBJ old{nullptr};
    int cap_w{0};
    int cap_h{0};

    void reset() noexcept {
        if (dc && old) SelectObject(dc, old);
        if (bmp) DeleteObject(bmp);
        if (dc) DeleteDC(dc);
        dc = nullptr;
        bmp = nullptr;
        old = nullptr;
        cap_w = 0;
        cap_h = 0;
    }

    ~PaintSurface() { reset(); }

    HDC ensure(HDC ref, int w, int h) noexcept {
        if (w <= 0 || h <= 0) return nullptr;
        // Drop high-watermark DIBs once the requested area shrinks below a
        // quarter of the allocated capacity (keeping a ~4 MB floor to avoid thrash).
        constexpr long long kShrinkFloorPx = 1024LL * 1024LL;  // ~4 MB at 32bpp
        const long long cap_area = static_cast<long long>(cap_w) * cap_h;
        const long long want_area = static_cast<long long>(w) * h;
        const bool shrink = dc && cap_area > kShrinkFloorPx && want_area * 4 < cap_area;
        if (!dc || w > cap_w || h > cap_h || shrink) {
            const int aw = ((w + 63) / 64) * 64;
            const int ah = ((h + 63) / 64) * 64;
            const int nw = shrink ? aw : std::max(cap_w, aw);
            const int nh = shrink ? ah : std::max(cap_h, ah);
            reset();
            HDC mem = CreateCompatibleDC(ref);
            if (!mem) return nullptr;
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = nw;
            bmi.bmiHeader.biHeight = -nh;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HBITMAP dib = CreateDIBSection(mem, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (!dib) {
                DeleteDC(mem);
                return nullptr;
            }
            dc = mem;
            bmp = dib;
            old = SelectObject(dc, bmp);
            cap_w = nw;
            cap_h = nh;
        }
        return dc;
    }
};

struct GdipFontCache {
    UINT dpi{0};
    const Gdiplus::FontFamily* family{nullptr};
    float body_size{0.0f};
    float label_size{0.0f};
    std::unique_ptr<Gdiplus::Font> body;
    std::unique_ptr<Gdiplus::Font> label;

    void reset() noexcept {
        body.reset();
        label.reset();
        dpi = 0;
        family = nullptr;
        body_size = 0.0f;
        label_size = 0.0f;
    }

    void ensure(UINT target_dpi, const Theme& th) {
        if (dpi == target_dpi && family == th.body_family && body_size == th.body_size &&
            label_size == th.label_size && body && label) {
            return;
        }
        dpi = target_dpi;
        family = th.body_family;
        body_size = th.body_size;
        label_size = th.label_size;
        const float px_per_pt = static_cast<float>(target_dpi) / 72.0f;
        body = std::make_unique<Gdiplus::Font>(th.body_family, th.body_size * px_per_pt,
                                               FontStyleRegular, UnitPixel);
        label = std::make_unique<Gdiplus::Font>(th.body_family, th.label_size * px_per_pt,
                                                FontStyleRegular, UnitPixel);
    }
};

void slider_paint(HWND slider, PaintSurface* surface) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(slider, &ps);
    RECT rc{};
    GetClientRect(slider, &rc);
    const int w = rc.right;
    const int h = rc.bottom;
    if (w <= 0 || h <= 0) {
        EndPaint(slider, &ps);
        return;
    }

    const bool enabled = IsWindowEnabled(slider) != FALSE;
    const int pos = slider_position(slider);
    const SliderRange range = slider_range(slider);
    const int span = std::max(1, range.hi - range.lo);
    const float t = std::clamp(static_cast<float>(pos - range.lo) / static_cast<float>(span),
                               0.0f, 1.0f);
    const float thumb_r = h * 0.32f;
    const float track_h = std::max(3.0f, h * 0.11f);
    const float track_y = h * 0.5f - track_h * 0.5f;
    const float track_x0 = thumb_r;
    const float track_x1 = static_cast<float>(w) - thumb_r;
    const float thumb_x = track_x0 + (track_x1 - track_x0) * t;

    PaintSurface fallback_surface;
    PaintSurface& surf = surface ? *surface : fallback_surface;
    HDC mem = surf.ensure(dc, w, h);
    if (!mem) {
        EndPaint(slider, &ps);
        return;
    }
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);

        const Theme& th = theme();
        // Reset the reused DIB without antialiased rectangle edges retaining
        // pixels from the previous control/frame.
        g.Clear(th.card);
        fill_round(g, Gdiplus::RectF(track_x0, track_y, track_x1 - track_x0, track_h),
                   track_h * 0.5f, th.field_edge);
        if (thumb_x - track_x0 > 0.5f) {
            fill_round(g, Gdiplus::RectF(track_x0, track_y, thumb_x - track_x0, track_h),
                       track_h * 0.5f, enabled ? th.accent : th.text_disabled);
        }

        const Gdiplus::RectF knob{thumb_x - thumb_r, h * 0.5f - thumb_r, thumb_r * 2.0f,
                                  thumb_r * 2.0f};
        GraphicsPath knob_path;
        knob_path.AddEllipse(knob);
        SolidBrush body(enabled ? th.card : th.field);
        g.FillPath(&body, &knob_path);
        Pen ring_pen(enabled ? th.accent : th.text_disabled,
                     std::max(1.6f, h * 0.075f));
        g.DrawPath(&ring_pen, &knob_path);
    }

    BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    EndPaint(slider, &ps);
}

void slider_set_from_x(HWND slider, int x) {
    RECT rc{};
    GetClientRect(slider, &rc);
    const float thumb_r = rc.bottom * 0.32f;
    const float x0 = thumb_r;
    const float x1 = static_cast<float>(rc.right) - thumb_r;
    if (x1 <= x0) return;
    const float t = std::clamp((static_cast<float>(x) - x0) / (x1 - x0), 0.0f, 1.0f);
    const SliderRange range = slider_range(slider);
    const int pos = range.lo + static_cast<int>((range.hi - range.lo) * t + 0.5f);
    if (pos == slider_position(slider)) return;
    SetWindowLongPtrW(slider, GWLP_USERDATA, pos);
    InvalidateRect(slider, nullptr, FALSE);
    SendMessageW(GetParent(slider), slider_moved_message(slider), static_cast<WPARAM>(pos), 0);
}

LRESULT CALLBACK slider_subclass(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam,
                                 UINT_PTR /*id*/, DWORD_PTR ref) {
    auto* surface = reinterpret_cast<PaintSurface*>(ref);
    switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            slider_paint(hwnd, surface);
            return 0;
        case kMsgSliderSet:
            if (static_cast<int>(wparam) != slider_position(hwnd)) {
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, static_cast<LONG_PTR>(wparam));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (!IsWindowEnabled(hwnd)) return 0;
            SetCapture(hwnd);
            slider_set_from_x(hwnd, GET_X_LPARAM(lparam));
            return 0;
        case WM_MOUSEMOVE:
            if (GetCapture() == hwnd) slider_set_from_x(hwnd, GET_X_LPARAM(lparam));
            return 0;
        case WM_LBUTTONUP:
            if (GetCapture() == hwnd) ReleaseCapture();
            return 0;
        case WM_SETCURSOR:
            if (!IsWindowEnabled(hwnd)) break;
            SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32649)));  // IDC_HAND
            return TRUE;
        case WM_KILLFOCUS:
            if (GetCapture() == hwnd) ReleaseCapture();
            break;
        default:
            break;
    }
    return DefSubclassProc(hwnd, message, wparam, lparam);
}

// ===========================================================================
// Owner-drawn buttons
// ===========================================================================

// The role and the checked state travel with the control as window properties,
// so the painter needs no access to the window's internals.
void button_set_role(HWND button, ButtonKind kind) {
    SetPropW(button, L"MagKind", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(kind)));
}

ButtonKind button_role(HWND button) {
    const HANDLE p = GetPropW(button, L"MagKind");
    return p ? static_cast<ButtonKind>(reinterpret_cast<INT_PTR>(p)) : ButtonKind::Secondary;
}

bool button_checked(HWND button) {
    return GetPropW(button, L"MagChecked") != nullptr;
}

void button_set_checked(HWND button, bool checked) {
    if (!button) return;
    if (button_checked(button) == checked) return;   // nothing to repaint
    SetPropW(button, L"MagChecked", checked ? reinterpret_cast<HANDLE>(1) : nullptr);
    InvalidateRect(button, nullptr, FALSE);
}

// Rounded push buttons, segmented toggles and checkboxes, all from one painter.
//
// `backdrop` is the colour the surface under the control is painted with. The
// control composes into a bitmap and blits it whole, and a bitmap that starts
// transparent leaves whatever was underneath it alone -- which is how switching
// the language came to draw the English label on top of the Chinese one: the
// checkbox only paints a box and some text, so the rest of its rectangle was
// still the previous language. Filling with the colour it is actually sitting
// on also means the anti-aliased edges of a rounded button blend into the card
// or the page rather than into whatever the window last showed there.
void paint_button(const DRAWITEMSTRUCT* dis, ButtonKind kind, bool checked, bool hovered,
                  const Gdiplus::Color& backdrop, PaintSurface& surface, GdipFontCache& fonts) {
    const Theme& th = theme();
    const int width = dis->rcItem.right - dis->rcItem.left;
    const int height = dis->rcItem.bottom - dis->rcItem.top;
    if (width <= 0 || height <= 0) return;
    const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    const bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    const UINT dpi = dpi_for(dis->hwndItem);
    const float scale = static_cast<float>(dpi) / 96.0f;
    const Gdiplus::RectF box(0.5f, 0.5f, width - 1.0f, height - 1.0f);
    wchar_t label[384] = {};
    GetWindowTextW(dis->hwndItem, label, 384);
    HDC mem = surface.ensure(dis->hDC, width, height);
    if (!mem) return;
    fonts.ensure(dpi, th);
    Font& font = kind == ButtonKind::Segment ? *fonts.label : *fonts.body;
    Font& small = *fonts.label;
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.Clear(backdrop);
        if(kind==ButtonKind::Segment) {
            const float inset=2*scale, extent=height+2*inset;
            const bool first=GetPropW(dis->hwndItem,L"MagRailFirst")!=nullptr;
            const bool last=GetPropW(dis->hwndItem,L"MagRailLast")!=nullptr;
            const float left=first ? -inset : -extent;
            const float right=last ? width+inset : width+extent;
            fill_round(g,{left,-inset,right-left,extent},extent*0.5f,th.field);
        }
        const auto text = disabled ? th.text_disabled : th.text;
        if (kind == ButtonKind::Checkbox) {
            const float h = 17.0f * scale;
            const Gdiplus::RectF track{box.X+1, (height-h)*0.5f, 30.0f*scale, h};
            fill_round(g, track, h*0.5f, disabled ? th.field_edge :
                       checked ? (hovered ? th.accent_dark : th.accent) :
                       (hovered ? th.text_muted : th.toggle_off));
            const float inset = 2.0f * scale;
            const float side = h - 2*inset;
            const float x = checked ? track.GetRight()-inset-side : track.X+inset;
            SolidBrush knob(disabled ? th.field : th.on_accent);
            g.FillEllipse(&knob, x, track.Y+inset, side, side);
            draw_text(g, label, {track.GetRight()+8*scale, box.Y,
                box.GetRight()-track.GetRight()-8*scale, box.Height}, font, text, TextVCenter);
        } else if (kind == ButtonKind::Drawer) {
            fill_round(g, box, 8*scale, hovered ? th.field_hover : th.card);
            stroke_round(g, box, 8*scale, th.card_edge, 1.0f);
            std::wstring title = label;
            const auto split = title.find(L'\t');
            const std::wstring summary = split == std::wstring::npos ? L"" : title.substr(split+1);
            if (split != std::wstring::npos) title.resize(split);
            const float sw = measure(g, summary.c_str(), small).Width;
            draw_text(g, title.c_str(), {12*scale, box.Y, box.Width-sw-32*scale, box.Height},
                      font, th.text, TextVCenter);
            draw_text(g, summary.c_str(), {box.Width-sw-12*scale, box.Y, sw, box.Height},
                      small, th.text_muted, TextRight | TextVCenter);
        } else {
            const bool accent = kind == ButtonKind::Primary || checked;
            const auto fill = disabled ? th.field : accent ?
                ((hovered || pressed) ? th.accent_dark : th.accent) :
                hovered ? th.field_hover : kind == ButtonKind::Segment ? th.field : th.control;
            const float radius = kind == ButtonKind::Segment ? box.Height*0.5f : 7*scale;
            fill_round(g, box, radius, fill);
            if (kind != ButtonKind::Segment)
                stroke_round(g, box, radius, accent ? fill : hovered ? th.accent : th.control_edge, 1.0f);
            const float padding=(kind==ButtonKind::Segment?3:6)*scale;
            draw_text(g, label, {box.X+padding, box.Y, box.Width-2*padding, box.Height}, font,
                      disabled ? th.text_disabled : accent ? th.on_accent : th.text,
                      TextCenter | TextVCenter);
        }
        if ((dis->itemState & ODS_FOCUS) && !disabled)
            stroke_round(g, {2.5f, 2.5f, width-5.0f, height-5.0f},
                         6*scale, checked ? th.on_accent : th.text_muted, 1.0f);
    }
    BitBlt(dis->hDC, static_cast<int>(dis->rcItem.left), static_cast<int>(dis->rcItem.top),
           width, height, mem, 0, 0, SRCCOPY);
}

// ===========================================================================
// Subclasses
// ===========================================================================

LRESULT CALLBACK button_subclass(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam,
                                 UINT_PTR /*id*/, DWORD_PTR ref) {
    auto* self = reinterpret_cast<ControlWindow*>(ref);
    switch (message) {
        case WM_MOUSEMOVE:
            if (self) {
                const HWND previous = self->hovered();
                if (previous != hwnd) {
                    self->set_hovered(hwnd);
                    if (previous) InvalidateRect(previous, nullptr, FALSE);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            {
                TRACKMOUSEEVENT track{};
                track.cbSize = sizeof(track);
                track.dwFlags = TME_LEAVE;
                track.hwndTrack = hwnd;
                TrackMouseEvent(&track);
            }
            break;
        case WM_MOUSELEAVE:
            if (self && self->hovered() == hwnd) {
                self->set_hovered(nullptr);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            break;
        case WM_LBUTTONDOWN:
            // Clicking anything ends a pending chord capture, so it can never
            // latch and swallow every later keystroke.
            if (self && (GetDlgCtrlID(hwnd) < kIdHotkeyFirst ||
                         GetDlgCtrlID(hwnd) >= kIdHotkeyFirst+static_cast<int>(kHotkeyCount)))
                self->cancel_chord_capture();
            break;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            InvalidateRect(GetParent(hwnd), nullptr, FALSE);
            break;
        default:
            break;
    }
    return DefSubclassProc(hwnd, message, wparam, lparam);
}

LRESULT CALLBACK chord_edit_subclass(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam,
                                     UINT_PTR /*id*/, DWORD_PTR ref) {
    auto* self = reinterpret_cast<ControlWindow*>(ref);
    if (!self) return DefSubclassProc(hwnd, message, wparam, lparam);
    switch (message) {
        case WM_GETDLGCODE:
            return DLGC_WANTALLKEYS;
        case WM_LBUTTONDOWN:
            self->begin_chord_capture(hwnd);
            return 0;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            self->handle_chord_key(static_cast<UINT>(wparam));
            return 0;
        // Retain direct SendMessage capture as well as the whole-window queue
        // route. The left button arms the field rather than becoming a chord.
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
        case WM_XBUTTONDOWN:
        case WM_XBUTTONDBLCLK:
            self->handle_chord_mouse_button(message, wparam);
            return (message == WM_XBUTTONDOWN || message == WM_XBUTTONDBLCLK) ? TRUE : 0;
        case WM_CHAR:
        case WM_SYSCHAR:
            return 0;
        case WM_KILLFOCUS:
            // Only the field that is actually armed may end the capture: focus
            // often moves *to* another chord field, and cancelling on behalf of
            // the one being left behind would disarm the one being entered.
            if (self->is_armed_field(hwnd) && !self->chord_warning_active())
                self->cancel_chord_capture();
            break;
        default:
            break;
    }
    return DefSubclassProc(hwnd, message, wparam, lparam);
}

struct FontPass {
    HFONT font;
};

Gdiplus::Color mix_colour(const Gdiplus::Color& a, const Gdiplus::Color& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const auto mix = [t](BYTE x, BYTE y) {
        return static_cast<BYTE>(static_cast<float>(x) +
                                 (static_cast<float>(y) - static_cast<float>(x)) * t + 0.5f);
    };
    return Gdiplus::Color(255, mix(a.GetR(), b.GetR()), mix(a.GetG(), b.GetG()),
                          mix(a.GetB(), b.GetB()));
}

// What the parent paints on the surface underneath a control: flat white inside
// a card or the header row, and the page's own vertical gradient everywhere
// else. An owner-drawn control that composes into a bitmap has to fill its
// rectangle with this before it draws, or the bitmap's untouched pixels blit as
// "leave what was there" and the previous contents stay on screen.
Gdiplus::Color backdrop_under(HWND hwnd, const RECT* cards, int card_count, const RECT& header,
                              const RECT& item) {
    const Theme& th = theme();
    for (int i = 0; i < card_count; ++i) {
        const RECT& c = cards[i];
        if (item.left >= c.left && item.right <= c.right && item.top >= c.top &&
            item.bottom <= c.bottom) {
            return th.card;
        }
    }
    if (item.bottom <= header.bottom) return th.card;

    RECT client{};
    GetClientRect(hwnd, &client);
    if (client.bottom <= 0) return th.page_top;
    const float middle = static_cast<float>(item.top + item.bottom) * 0.5f;
    return mix_colour(th.page_top, th.page_bottom,
                      middle / static_cast<float>(client.bottom));
}

BOOL CALLBACK apply_font_to_child(HWND child, LPARAM param) {
    const auto* pass = reinterpret_cast<const FontPass*>(param);
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(pass->font), TRUE);
    return TRUE;
}

}  // namespace

// ===========================================================================
// Impl
// ===========================================================================

struct ControlWindow::Impl {
    HWND title{nullptr};
    HWND lang[2]{};

    HWND zoom_caption{nullptr};
    HWND zoom_value{nullptr};
    HWND slider{nullptr};
    HWND preset[kPresetCount]{};
    // One editable factor under each preset button: the button jumps there, the
    // field says what "there" is.
    HWND preset_edit[kPresetCount]{};
    HWND preset_caption{nullptr};

    HWND shape_caption{nullptr};
    HWND shape[4]{};
    // Keep-region buttons and the button that stores the current one.
    HWND slot[kSelectionSlotCount]{};
    HWND save_selection{nullptr};
    HWND corner_caption{nullptr};
    HWND corner_slider{nullptr};
    HWND corner_value{nullptr};

    HWND out_caption{nullptr};
    HWND out_w_label{nullptr};
    HWND out_h_label{nullptr};
    HWND out_w{nullptr};
    HWND out_h{nullptr};
    HWND out_apply{nullptr};
    HWND out_fit{nullptr};
    HWND out_keep{nullptr};
    // Drags the window size, keeping the window's middle where it is.
    HWND out_size_slider{nullptr};
    HWND opacity_caption{nullptr};
    HWND opacity_slider{nullptr};
    HWND opacity_value{nullptr};

    HWND hk_caption{nullptr};
    HWND hk_caption2{nullptr};
    HWND hk_label[kHotkeyCount]{};
    HWND hk_edit[kHotkeyCount]{};

    HWND act_caption{nullptr};
    HWND pass_through{nullptr};
    HWND pass_through_status{nullptr};
    HWND strict{nullptr};
    HWND follow_cursor{nullptr};
    HWND follow_focus{nullptr};
    HWND floating_lens{nullptr};
    HWND wheel_caption{nullptr};
    HWND wheel_btn[3]{};
    HWND wheel_keep_size{nullptr};
    HWND dwell_check{nullptr};
    HWND dwell_ms{nullptr};
    HWND dwell_unit{nullptr};

    HWND rnd_caption{nullptr};
    HWND filter_caption{nullptr};
    HWND filter[4]{};
    HWND fps_caption{nullptr};
    HWND fps_btn[4]{};
    HWND cfilter_caption{nullptr};
    HWND cfilter_btn[3]{};
    HWND theme_caption{nullptr};
    HWND theme_btn[4]{};
    HWND advanced_toggle{nullptr};
    HWND hotkeys_toggle{nullptr};
    HWND hotkeys_hint{nullptr};
    bool advanced_open{false};
    bool hotkeys_open{false};
    std::vector<HWND> advanced_controls;
    std::vector<HWND> hotkey_controls;
    struct Field { HWND edit; RECT rect; };
    std::vector<Field> fields;
    std::vector<RECT> rails;
    HBRUSH card_brush{nullptr};
    HBRUSH field_brush{nullptr};
    HBRUSH page_brush{nullptr};
    HWND tooltip{nullptr};
    std::vector<HWND> tooltip_controls;
    std::wstring tooltip_buffer;
    bool laying_out{false};
    HWND exclude{nullptr};
    HWND border{nullptr};
    HWND show_cursor{nullptr};
    HWND scale_cursor{nullptr};
    HWND show_crosshair{nullptr};

    HWND startup_caption{nullptr};
    HWND launch_startup{nullptr};
    HWND start_minimized{nullptr};
    HWND close_to_tray{nullptr};
    HWND start_pass_through{nullptr};

    HWND status_text{nullptr};
    std::wstring last_status_text;

    void set_status_text(const wchar_t* text) {
        // STATIC erases/repaints on WM_SETTEXT even when the content is equal.
        // Keep periodic runtime refreshes from blanking an unchanged status.
        if (status_text && text && last_status_text != text &&
            SetWindowTextW(status_text, text)) {
            last_status_text = text;
        }
    }

    HWND pick{nullptr};
    HWND startstop{nullptr};
    HWND freeze_btn{nullptr};
    HWND copy_btn{nullptr};
    HWND save{nullptr};
    HWND quit{nullptr};
    HWND restore{nullptr};

    HFONT body_font{nullptr};
    HFONT title_font{nullptr};
    HICON icon_large{nullptr};
    HICON icon_small{nullptr};
    PaintSurface window_surface;
    PaintSurface control_surface;
    GdipFontCache gdip_fonts;
    UINT metrics_dpi{0};
    int body_text_h{16};
    int title_text_h{24};
    int cached_hk_label_w{0};
    bool hk_label_w_dirty{true};

    RECT cards[10]{};
    int card_count{0};
    RECT header{};
    int content_height{0};
    int content_width{0};
    // The smallest frame the current layout still fits in, recomputed by every
    // layout and enforced through WM_GETMINMAXINFO so a resize can never clip a
    // control out of reach.
    int min_track_w{0};
    int min_track_h{0};
    // Vertical and horizontal scroll positions of the whole layout, header
    // included. Nonzero only while the client is smaller than the content --
    // see layout_controls(), which owns the arithmetic.
    int scroll_x{0};
    int scroll_y{0};
    int wheel_remainder_x{0};
    int wheel_remainder_y{0};
    // True while the factor box owns the keyboard. The window syncs several
    // times a second, which would otherwise overwrite the number as it is typed.
    bool factor_editing{false};
    // True while this window is the one writing the factor box, so its own
    // writes are not mistaken for the user typing.
    bool writing_factor{false};
    // The size slider works in output pixels, so it needs the window's current
    // size to scale from and the desktop's to stop at.
    SizePx last_output{};
    SizePx desktop{};
    // Which preset field owns the keyboard, or -1. Only one can be edited at a
    // time, so the periodic sync has to leave exactly that one alone.
    int preset_editing{-1};

    HWND hover{nullptr};
    bool have_synced{false};
    int last_out_w{-1};
    int last_out_h{-1};
    int corner_max{120};
    bool last_frozen{false};
    InteractionState last_state{InteractionState::Off};
    std::unordered_map<int, bool> checks;

    bool check_of(int id) const {
        const auto it = checks.find(id);
        return it != checks.end() && it->second;
    }
};

// ===========================================================================
// Construction
// ===========================================================================

ControlWindow::ControlWindow() : impl_(new Impl()) {}

ControlWindow::~ControlWindow() {
    destroy();
    delete impl_;
}

LRESULT CALLBACK ControlWindow::wnd_proc_thunk(HWND hwnd, UINT message, WPARAM wparam,
                                               LPARAM lparam) {
    ControlWindow* self = reinterpret_cast<ControlWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<ControlWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self) self->hwnd_ = hwnd;
    }
    if (self) return self->wnd_proc(hwnd, message, wparam, lparam);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void ControlWindow::create(HINSTANCE instance, Callbacks callbacks,
                           const std::function<void()>& on_closed) {
    instance_ = instance;
    callbacks_ = std::move(callbacks);
    on_closed_ = on_closed;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &ControlWindow::wnd_proc_thunk;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW
    wc.hbrBackground = nullptr;  // the window paints its own page
    wc.lpszClassName = kWndClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                "RegisterClassExW failed for the settings window");
    }

    // No WS_EX_COMPOSITED: it makes the system recomposite the whole window and
    // every child on any invalidation, which measured at ~8% of a core just for
    // having the window on screen. The window already double-buffers its own
    // painting and clips children, which is what actually stops the flicker.
    hwnd_ = CreateWindowExW(0, kWndClass, tr(Str::AppTitle),
                            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX |
                                WS_THICKFRAME | WS_MAXIMIZEBOX | WS_CLIPCHILDREN | WS_HSCROLL |
                                WS_VSCROLL,
                            CW_USEDEFAULT, CW_USEDEFAULT, 900, 620, nullptr, nullptr, instance,
                            this);
    if (!hwnd_) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                "CreateWindowExW failed for the settings window");
    }

    // The icon is drawn rather than loaded from a resource, because there is no
    // resource compiler here to embed one with.
    impl_->icon_large = make_app_icon(GetSystemMetrics(SM_CXICON));
    impl_->icon_small = make_app_icon(GetSystemMetrics(SM_CXSMICON));
    if (impl_->icon_large) {
        SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(impl_->icon_large));
    }
    if (impl_->icon_small) {
        SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(impl_->icon_small));
    }

    build_controls();
    apply_font();
    apply_theme();
    layout_controls(0, 0, true);
}

void ControlWindow::destroy() noexcept {
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (impl_) {
        if (impl_->body_font) DeleteObject(impl_->body_font);
        if (impl_->title_font) DeleteObject(impl_->title_font);
        if (impl_->icon_large) DestroyIcon(impl_->icon_large);
        if (impl_->icon_small) DestroyIcon(impl_->icon_small);
        if (impl_->tooltip) DestroyWindow(impl_->tooltip);
        if (impl_->card_brush) DeleteObject(impl_->card_brush);
        if (impl_->field_brush) DeleteObject(impl_->field_brush);
        if (impl_->page_brush) DeleteObject(impl_->page_brush);
        impl_->window_surface.reset();
        impl_->control_surface.reset();
        impl_->gdip_fonts.reset();
        impl_->tooltip = nullptr;
        impl_->card_brush = impl_->field_brush = impl_->page_brush = nullptr;
        impl_->body_font = nullptr;
        impl_->title_font = nullptr;
        impl_->icon_large = nullptr;
        impl_->icon_small = nullptr;
        impl_->hover = nullptr;
    }
    if (instance_) {
        UnregisterClassW(kWndClass, instance_);
        instance_ = nullptr;
    }
}

void ControlWindow::build_controls() {
    auto& s = *impl_;
    const DWORD base = SS_LEFT | SS_CENTERIMAGE;
    const DWORD edit = ES_LEFT | WS_TABSTOP | ES_AUTOHSCROLL;
    const DWORD edit_ex = 0;

    auto make = [&](const wchar_t* cls, const wchar_t* text, DWORD style, DWORD ex, int id) {
        return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd_,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_,
                               nullptr);
    };
    auto ownerdraw = [&](const wchar_t* text, int id, ButtonKind kind) {
        HWND h = make(L"BUTTON", text, BS_OWNERDRAW | WS_TABSTOP, 0, id);
        button_set_role(h, kind);
        return h;
    };

    s.title = make(L"STATIC", tr(Str::AppTitle), base, 0, kIdLabel);
    s.lang[0] = ownerdraw(tr(Str::LanguageChinese), kIdLangFirst, ButtonKind::Segment);
    s.lang[1] = ownerdraw(tr(Str::LanguageEnglish), kIdLangFirst + 1, ButtonKind::Segment);

    // --- magnification ---
    s.zoom_caption = make(L"STATIC", tr(Str::SectionZoom), base, 0, kIdLabel);
    s.preset_caption = make(L"STATIC", tr(Str::PresetValues), base, 0, kIdLabel);
    // Editable as well as slidable: the slider is fine for a nudge, but typing
    // the number is how anyone reaches the factor they actually have in mind.
    // It keeps the read-out's id and shows the same "4.00x" text.
    s.zoom_value = make(L"EDIT", L"4.00x", edit | ES_RIGHT, edit_ex, kIdFactorLabel);
    s.slider = make(L"STATIC", L"", SS_NOTIFY, 0, kIdFactorSlider);
    SetWindowLongPtrW(s.slider, GWLP_USERDATA, kSliderMin);
    SetWindowSubclass(s.slider, &slider_subclass, 1,
                      reinterpret_cast<DWORD_PTR>(&s.control_surface));
    for (int i = 0; i < kPresetCount; ++i) {
        s.preset[i] = ownerdraw(L"", kIdPresetFirst + i, ButtonKind::Segment);
        s.preset_edit[i] = make(L"EDIT", L"", edit | ES_RIGHT | ES_CENTER, edit_ex,
                                kIdPresetEditFirst + i);
    }

    // --- shape ---
    s.shape_caption = make(L"STATIC", tr(Str::SectionShape), base, 0, kIdLabel);
    for (int i = 0; i < 4; ++i) {
        s.shape[i] = ownerdraw(tr(shape_label(kShapeOrder[i])), kIdShapeFirst + i,
                               ButtonKind::Segment);
    }
    for (int i = 0; i < kSelectionSlotCount; ++i) {
        wchar_t label[8];
        std::swprintf(label, 8, L"%d", i + 1);
        s.slot[i] = ownerdraw(label, kIdSelectionSlotFirst + i, ButtonKind::Segment);
    }
    s.save_selection = ownerdraw(tr(Str::SaveSelection), kIdSaveSelection, ButtonKind::Secondary);
    s.corner_caption = make(L"STATIC", tr(Str::CornerRadius), base, 0, kIdLabel);
    s.corner_slider = make(L"STATIC", L"", SS_NOTIFY, 0, kIdCornerSlider);
    SetWindowLongPtrW(s.corner_slider, GWLP_USERDATA, 16);
    SetWindowSubclass(s.corner_slider, &slider_subclass, 1,
                      reinterpret_cast<DWORD_PTR>(&s.control_surface));
    s.corner_value = make(L"STATIC", L"16px", SS_RIGHT | SS_CENTERIMAGE, 0, kIdCornerValue);

    // --- output window ---
    s.out_caption = make(L"STATIC", tr(Str::SectionWindow), base, 0, kIdLabel);
    s.out_w_label = make(L"STATIC", tr(Str::Width), base, 0, kIdLabel);
    s.out_h_label = make(L"STATIC", tr(Str::Height), base, 0, kIdLabel);
    s.out_w = make(L"EDIT", L"640", edit | ES_NUMBER, edit_ex, kIdOutputWidth);
    s.out_h = make(L"EDIT", L"480", edit | ES_NUMBER, edit_ex, kIdOutputHeight);
    s.out_apply = ownerdraw(tr(Str::Apply), kIdOutputApply, ButtonKind::Secondary);
    s.out_fit = ownerdraw(tr(Str::ZoomFit), kIdOutputFit, ButtonKind::Secondary);
    s.out_keep = ownerdraw(tr(Str::KeepAspect), kIdKeepAspect, ButtonKind::Checkbox);
    // Same self-painting slider as the zoom control; it differs only in the
    // range it maps to, which the window answers for.
    s.out_size_slider = make(L"STATIC", L"", SS_NOTIFY, 0, kIdSizeSlider);
    SetWindowLongPtrW(s.out_size_slider, GWLP_USERDATA, kMinOutputEdgePx);
    SetWindowSubclass(s.out_size_slider, &slider_subclass, 1,
                      reinterpret_cast<DWORD_PTR>(&s.control_surface));
    s.opacity_caption = make(L"STATIC", tr(Str::Opacity), base, 0, kIdLabel);
    s.opacity_slider = make(L"STATIC", L"", SS_NOTIFY, 0, kIdOpacitySlider);
    SetWindowLongPtrW(s.opacity_slider, GWLP_USERDATA, 100);
    SetWindowSubclass(s.opacity_slider, &slider_subclass, 1,
                      reinterpret_cast<DWORD_PTR>(&s.control_surface));
    s.opacity_value = make(L"STATIC", L"100%", SS_RIGHT | SS_CENTERIMAGE, 0, kIdOpacityValue);

    // --- hotkeys ---
    s.hk_caption = make(L"STATIC", tr(Str::SectionHotkeysView), base, 0, kIdLabel);
    s.hk_caption2 = make(L"STATIC", tr(Str::SectionHotkeysWindow), base, 0, kIdLabel);
    for (std::size_t i = 0; i < kHotkeyCount; ++i) {
        const auto action = static_cast<HotkeyAction>(i);
        const int id = kIdHotkeyFirst + static_cast<int>(i);
        s.hk_label[i] = make(L"STATIC", tr(hotkey_label(action)), base, 0, kIdLabel);
        s.hk_edit[i] = make(L"EDIT", L"", edit | ES_READONLY | ES_CENTER, edit_ex, id);
    }

    // --- interaction ---
    s.act_caption = make(L"STATIC", tr(Str::SectionInteraction), base, 0, kIdLabel);
    s.pass_through = ownerdraw(tr(Str::PassThroughNow), kIdPassThrough, ButtonKind::Secondary);
    s.pass_through_status = make(L"STATIC", tr(Str::PassThroughInactive),
                                 SS_RIGHT | SS_CENTERIMAGE, 0, kIdPassThroughStatus);
    s.strict = ownerdraw(tr(Str::StrictCompat), kIdStrictCompat, ButtonKind::Checkbox);
    s.follow_cursor = ownerdraw(tr(Str::FollowCursor), kIdFollowCursor, ButtonKind::Checkbox);
    s.follow_focus = ownerdraw(tr(Str::FollowFocus), kIdFollowFocus, ButtonKind::Checkbox);
    s.floating_lens = ownerdraw(tr(Str::FloatingLens), kIdFloatingLens, ButtonKind::Checkbox);
    s.wheel_caption = make(L"STATIC", tr(Str::WheelZoomLabel), base, 0, kIdLabel);
    const Str wheel_labels[] = {Str::WheelZoomDirect, Str::WheelZoomCtrl, Str::WheelZoomOff};
    for (int i = 0; i < 3; ++i)
        s.wheel_btn[i] = ownerdraw(tr(wheel_labels[i]), kIdWheelFirst+i, ButtonKind::Segment);
    s.wheel_keep_size = ownerdraw(tr(Str::WheelKeepWindowSize), kIdWheelKeepSize,
                                  ButtonKind::Checkbox);
    s.dwell_check = ownerdraw(tr(Str::EdgeDwell), kIdEdgeDwellEnable, ButtonKind::Checkbox);
    s.dwell_ms = make(L"EDIT", L"500", edit | ES_NUMBER | ES_CENTER, edit_ex, kIdEdgeDwellMs);
    s.dwell_unit = make(L"STATIC", tr(Str::EdgeDwellUnit), SS_RIGHT | SS_CENTERIMAGE, 0, kIdLabel);

    // --- rendering ---
    s.rnd_caption = make(L"STATIC", tr(Str::SectionRendering), base, 0, kIdLabel);
    s.filter_caption = make(L"STATIC", tr(Str::Filter), base, 0, kIdLabel);
    for (int i = 0; i < 4; ++i) {
        s.filter[i] = ownerdraw(L"", kIdFilterFirst + i, ButtonKind::Segment);
    }
    s.fps_caption = make(L"STATIC", tr(Str::TargetFps), base, 0, kIdLabel);
    s.fps_btn[0] = ownerdraw(tr(Str::FpsFollowScreen), kIdFpsFirst, ButtonKind::Segment);
    s.fps_btn[1] = ownerdraw(L"30", kIdFpsFirst + 1, ButtonKind::Segment);
    s.fps_btn[2] = ownerdraw(L"60", kIdFpsFirst + 2, ButtonKind::Segment);
    s.fps_btn[3] = ownerdraw(L"120", kIdFpsFirst + 3, ButtonKind::Segment);
    s.cfilter_caption = make(L"STATIC", tr(Str::ColorFilterLabel), base, 0, kIdLabel);
    s.cfilter_btn[0] = ownerdraw(tr(Str::ColorNormal), kIdColorFilterFirst, ButtonKind::Segment);
    s.cfilter_btn[1] =
        ownerdraw(tr(Str::ColorInvert), kIdColorFilterFirst + 1, ButtonKind::Segment);
    s.cfilter_btn[2] =
        ownerdraw(tr(Str::ColorHighContrast), kIdColorFilterFirst + 2, ButtonKind::Segment);
    s.exclude = ownerdraw(tr(Str::ExcludeCapture), kIdExcludeCapture, ButtonKind::Checkbox);
    s.border = ownerdraw(tr(Str::ShowBorder), kIdShowBorder, ButtonKind::Checkbox);
    s.show_cursor = ownerdraw(tr(Str::ShowCursor), kIdShowCursor, ButtonKind::Checkbox);
    s.scale_cursor = ownerdraw(tr(Str::ScaleCursor), kIdScaleCursor, ButtonKind::Checkbox);
    s.show_crosshair = ownerdraw(tr(Str::ShowCrosshair), kIdShowCrosshair, ButtonKind::Checkbox);

    // --- startup ---
    s.startup_caption = make(L"STATIC", tr(Str::SectionStartup), base, 0, kIdLabel);
    s.launch_startup = ownerdraw(tr(Str::LaunchAtStartup), kIdLaunchAtStartup, ButtonKind::Checkbox);
    s.start_pass_through =
        ownerdraw(tr(Str::StartInPassThrough), kIdStartInPassThrough, ButtonKind::Checkbox);
    s.start_minimized =
        ownerdraw(tr(Str::StartMinimized), kIdStartMinimized, ButtonKind::Checkbox);
    s.close_to_tray = ownerdraw(tr(Str::CloseToTray), kIdCloseToTray, ButtonKind::Checkbox);
    s.theme_caption = make(L"STATIC", tr(Str::UiThemeLabel), base, 0, kIdLabel);
    const Str theme_labels[] = {Str::UiThemeSwiss, Str::UiThemeLight, Str::UiThemeDark, Str::UiThemeSystem};
    for (int i = 0; i < 4; ++i)
        s.theme_btn[i] = ownerdraw(tr(theme_labels[i]), kIdThemeFirst+i, ButtonKind::Segment);
    s.advanced_toggle = ownerdraw(L"", kIdToggleAdvanced, ButtonKind::Drawer);
    s.hotkeys_toggle = ownerdraw(L"", kIdToggleHotkeys, ButtonKind::Drawer);
    s.hotkeys_hint = make(L"STATIC", tr(Str::HotkeyHint), base, 0, kIdLabel);

    s.advanced_controls = {s.rnd_caption, s.filter_caption, s.fps_caption, s.cfilter_caption,
        s.theme_caption, s.exclude, s.border, s.show_cursor, s.scale_cursor, s.show_crosshair,
        s.startup_caption, s.launch_startup, s.start_pass_through, s.start_minimized, s.close_to_tray, s.strict};
    for (HWND h : s.filter) s.advanced_controls.push_back(h);
    for (HWND h : s.fps_btn) s.advanced_controls.push_back(h);
    for (HWND h : s.cfilter_btn) s.advanced_controls.push_back(h);
    for (HWND h : s.theme_btn) s.advanced_controls.push_back(h);
    s.hotkey_controls = {s.hk_caption, s.hk_caption2, s.hotkeys_hint};
    for (HWND h : s.hk_label) s.hotkey_controls.push_back(h);
    for (HWND h : s.hk_edit) s.hotkey_controls.push_back(h);
    for (HWND h : s.advanced_controls) ShowWindow(h, SW_HIDE);
    for (HWND h : s.hotkey_controls) ShowWindow(h, SW_HIDE);

    // --- status and actions ---
    s.status_text =
        make(L"STATIC", L"", SS_LEFT, 0, kIdStatusLine);
    s.pick = ownerdraw(tr(Str::PickRegion), kIdPickRegion, ButtonKind::Secondary);
    s.startstop = ownerdraw(tr(Str::StartMagnifier), kIdStartStop, ButtonKind::Primary);
    s.freeze_btn = ownerdraw(tr(Str::FreezeFrame), kIdFreezeFrame, ButtonKind::Secondary);
    s.copy_btn = ownerdraw(tr(Str::CopyImage), kIdCopyImage, ButtonKind::Secondary);
    s.save = ownerdraw(tr(Str::SaveSettings), kIdSaveSettings, ButtonKind::Secondary);
    s.quit = ownerdraw(tr(Str::Quit), kIdQuit, ButtonKind::Secondary);
    s.restore = ownerdraw(tr(Str::RestoreDefaults), kIdRestoreDefaults, ButtonKind::Secondary);

    HWND buttons[] = {s.lang[0],          s.lang[1],          s.out_apply,         s.out_fit,
                      s.pass_through,     s.follow_cursor,    s.follow_focus,       s.floating_lens,     s.pick,
                      s.startstop,        s.freeze_btn,       s.copy_btn,          s.save,
                      s.quit,             s.restore,          s.save_selection,    s.exclude,
                      s.border,           s.show_cursor,      s.scale_cursor,      s.show_crosshair,
                      s.strict,           s.dwell_check,      s.wheel_keep_size,   s.out_keep,
                      s.launch_startup,
                      s.start_minimized,  s.start_pass_through, s.close_to_tray};
    for (HWND h : buttons) {
        if (h) SetWindowSubclass(h, &button_subclass, 1, reinterpret_cast<DWORD_PTR>(this));
    }
    for (int i = 0; i < kPresetCount; ++i) {
        if (s.preset[i]) {
            SetWindowSubclass(s.preset[i], &button_subclass, 1, reinterpret_cast<DWORD_PTR>(this));
        }
    }
    for (int i = 0; i < kSelectionSlotCount; ++i) {
        if (s.slot[i]) {
            SetWindowSubclass(s.slot[i], &button_subclass, 1, reinterpret_cast<DWORD_PTR>(this));
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (s.shape[i]) {
            SetWindowSubclass(s.shape[i], &button_subclass, 1, reinterpret_cast<DWORD_PTR>(this));
        }
        if (s.filter[i]) {
            SetWindowSubclass(s.filter[i], &button_subclass, 1, reinterpret_cast<DWORD_PTR>(this));
        }
        if (s.fps_btn[i]) {
            SetWindowSubclass(s.fps_btn[i], &button_subclass, 1, reinterpret_cast<DWORD_PTR>(this));
        }
    }
    for (int i = 0; i < 3; ++i) {
        SetWindowSubclass(s.wheel_btn[i], &button_subclass, 1, reinterpret_cast<DWORD_PTR>(this));
        if (s.cfilter_btn[i]) {
            SetWindowSubclass(s.cfilter_btn[i], &button_subclass, 1,
                              reinterpret_cast<DWORD_PTR>(this));
        }
    }
    for (std::size_t i = 0; i < kHotkeyCount; ++i) {
        if (s.hk_edit[i]) {
            SetWindowSubclass(s.hk_edit[i], &chord_edit_subclass, 1,
                              reinterpret_cast<DWORD_PTR>(this));
        }
    }

    for (HWND h : {s.advanced_toggle, s.hotkeys_toggle})
        SetWindowSubclass(h, &button_subclass, 1, reinterpret_cast<DWORD_PTR>(this));
    for (HWND h : s.theme_btn)
        SetWindowSubclass(h, &button_subclass, 1, reinterpret_cast<DWORD_PTR>(this));
    for (HWND h : {s.zoom_value, s.out_w, s.out_h, s.dwell_ms})
        SetWindowSubclass(h, &button_subclass, 2, reinterpret_cast<DWORD_PTR>(this));
    for (HWND h : s.preset_edit)
        SetWindowSubclass(h, &button_subclass, 2, reinterpret_cast<DWORD_PTR>(this));
    for (HWND h : s.hk_edit)
        SetWindowSubclass(h, &button_subclass, 2, reinterpret_cast<DWORD_PTR>(this));

    s.tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
        CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, instance_, nullptr);
    if (s.tooltip) {
        SendMessageW(s.tooltip, TTM_SETMAXTIPWIDTH, 0, scaled(360, dpi_for(hwnd_)));
        SendMessageW(s.tooltip, TTM_SETDELAYTIME, TTDT_INITIAL, 500);
        SendMessageW(s.tooltip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 15000);
        s.tooltip_controls = {s.follow_cursor, s.follow_focus, s.floating_lens, s.wheel_keep_size,
                              s.dwell_check, s.dwell_ms};
        for (HWND h : s.wheel_btn) s.tooltip_controls.push_back(h);
        for (HWND h : s.slot) s.tooltip_controls.push_back(h);
        for (HWND h : s.preset_edit) s.tooltip_controls.push_back(h);
        for (HWND h : s.tooltip_controls) {
            TOOLINFOW ti{sizeof(ti)};
            ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            ti.hwnd = hwnd_;
            ti.uId = reinterpret_cast<UINT_PTR>(h);
            ti.lpszText = LPSTR_TEXTCALLBACKW;
            SendMessageW(s.tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }

    refresh_preset_labels();
    refresh_filter_labels();
    refresh_drawer_labels();
}

void ControlWindow::apply_font() {
    auto& s = *impl_;
    const UINT dpi = dpi_for(hwnd_);

    if (s.body_font) DeleteObject(s.body_font);
    if (s.title_font) DeleteObject(s.title_font);
    s.body_font = make_font(dpi, 10, FW_NORMAL);
    s.title_font = make_font(dpi, 15, FW_SEMIBOLD);
    s.gdip_fonts.reset();
    s.metrics_dpi = dpi;
    s.hk_label_w_dirty = true;

    FontPass pass{s.body_font};
    EnumChildWindows(hwnd_, &apply_font_to_child, reinterpret_cast<LPARAM>(&pass));

    // The window title and the zoom read-out carry the larger face; the pass
    // above gave everything else the body face.
    if (s.title) SendMessageW(s.title, WM_SETFONT, reinterpret_cast<WPARAM>(s.title_font), TRUE);
    if (s.zoom_value) {
        SendMessageW(s.zoom_value, WM_SETFONT, reinterpret_cast<WPARAM>(s.title_font), TRUE);
    }

    if (HDC dc = GetDC(hwnd_)) {
        TEXTMETRICW tm{};
        if (s.body_font) {
            const auto old = SelectObject(dc, s.body_font);
            if (GetTextMetricsW(dc, &tm)) s.body_text_h = static_cast<int>(tm.tmHeight);
            SelectObject(dc, old);
        }
        if (s.title_font) {
            const auto old = SelectObject(dc, s.title_font);
            if (GetTextMetricsW(dc, &tm)) s.title_text_h = static_cast<int>(tm.tmHeight);
            SelectObject(dc, old);
        }
        ReleaseDC(hwnd_, dc);
    }

    for (HWND h : {s.zoom_value, s.out_w, s.out_h, s.dwell_ms}) {
        if (h) SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    }
    for (HWND h : s.preset_edit) {
        if (h) SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    }
    for (HWND h : s.hk_edit) {
        if (h) SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    }
}

// ===========================================================================
// Layout
// ===========================================================================

void ControlWindow::layout_controls(int client_w, int client_h, bool resize_window,
                                    bool immediate_paint) {
    auto& s = *impl_;
    if (s.laying_out) return;
    s.laying_out = true;
    const UINT dpi = dpi_for(hwnd_);
    const auto px = [dpi](int value) { return scaled(value, dpi); };
    RECT live{};
    GetClientRect(hwnd_, &live);
    if (client_w <= 0) client_w = live.right;
    if (client_h <= 0) client_h = live.bottom;
    const int pad = px(16), cp = px(12), gap = px(6), cg = px(12);
    const int row = px(24), title_h = px(22), field_h = px(26);
    const int slider_h = px(22), segment_h = px(30), header_h = px(52);
    const int drawer_h = px(34), status_h = px(60), button_h = px(32);
    const int hk_row = px(29), chord_w = px(140);
    if (s.hk_label_w_dirty || s.metrics_dpi != dpi || s.cached_hk_label_w <= 0) {
        int measured = px(160);
        HDC dc = GetDC(hwnd_);
        if (dc && s.body_font) {
            const auto previous = SelectObject(dc, s.body_font);
            for (HWND h : s.hk_label) {
                wchar_t label[160]{};
                GetWindowTextW(h, label, 160);
                SIZE extent{};
                GetTextExtentPoint32W(dc, label, static_cast<int>(std::wcslen(label)), &extent);
                measured = std::max(measured, static_cast<int>(extent.cx) + px(8));
            }
            SelectObject(dc, previous);
        }
        if (dc) ReleaseDC(hwnd_, dc);
        s.cached_hk_label_w = measured;
        s.metrics_dpi = dpi;
        s.hk_label_w_dirty = false;
    }
    const int label_w = s.cached_hk_label_w;
    // Common settings determine the two-column floor. The chord labels still
    // measure their real font, and horizontal scrolling keeps that floor usable
    // on narrow/high-DPI monitors instead of truncating the captions.
    const int col_min = std::max(px(336), label_w + gap + chord_w + 2 * cp);
    const int natural = 2 * col_min + cg + 2 * pad;
    const int h_zoom = field_h + slider_h + gap + segment_h + px(18) + field_h + 2 * cp;
    const int h_shape = title_h + segment_h + gap + row + gap + slider_h + 2 * cp;
    const int h_output = title_h + 2 * row + 2 * slider_h + 3 * gap + 2 * cp;
    const int h_act = title_h + 6 * row + 5 * gap + 2 * cp;
    const int common_h = std::max(h_zoom + gap + h_shape, h_output + gap + h_act);
    const int shape_card_h = common_h - h_zoom - gap;
    const int act_card_h = common_h - h_output - gap;
    const int h_render = title_h + 8 * row + 7 * gap + 2 * cp;
    const int h_start = title_h + 5 * row + 4 * gap + 2 * cp;
    const int adv_h = std::max(h_render, h_start);
    const int h_hotkeys = title_h + 13 * hk_row + 2 * cp;
    const int footer_h = gap + status_h + gap + button_h + pad;
    const int natural_h = header_h + gap + common_h + gap + drawer_h + gap +
        (s.advanced_open ? adv_h + gap : 0) + drawer_h + gap +
        (s.hotkeys_open ? px(24) + h_hotkeys + gap : 0) + footer_h;

    MONITORINFO monitor{sizeof(monitor)};
    RECT work{};
    if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor))
        work = monitor.rcWork;
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int work_w = work.right - work.left, work_h = work.bottom - work.top;
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
    const DWORD ex = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
    RECT frame{0, 0, 0, 0};
    AdjustWindowRectExForDpi(&frame, style & ~(WS_HSCROLL | WS_VSCROLL), FALSE, ex, dpi);
    const int frame_w = frame.right - frame.left, frame_h = frame.bottom - frame.top;
    s.min_track_w = std::min(work_w, px(420) + frame_w);
    s.min_track_h = std::min(work_h, px(340) + frame_h);
    if (resize_window) {
        const bool first = !sized_once_;
        sized_once_ = true;
        RECT current{};
        GetWindowRect(hwnd_, &current);
        // Reserve one vertical scrollbar's width up front: opening a long
        // drawer must not also introduce a horizontal scrollbar on a wide screen.
        const int w = first ? std::min(work_w - 40, natural + frame_w +
            GetSystemMetricsForDpi(SM_CXVSCROLL, dpi)) : current.right - current.left;
        const int max_h = std::max(1, work_h - 40);
        const int vbar_w = GetSystemMetricsForDpi(SM_CXVSCROLL, dpi);
        const int hbar_h = GetSystemMetricsForDpi(SM_CYHSCROLL, dpi);
        bool need_v = natural_h + frame_h > max_h;
        bool need_h = natural > w - frame_w - (need_v ? vbar_w : 0);
        need_v = natural_h + frame_h + (need_h ? hbar_h : 0) > max_h;
        need_h = natural > w - frame_w - (need_v ? vbar_w : 0);
        const int h = std::min(natural_h + frame_h + (need_h ? hbar_h : 0), max_h);
        const int x = std::clamp<int>(first ? work.left + (work_w - w) / 2 : current.left,
                                static_cast<int>(work.left), std::max<int>(work.left, work.right - w));
        const int y = std::clamp<int>(first ? work.top + (work_h - h) / 2 : current.top,
                                static_cast<int>(work.top), std::max<int>(work.top, work.bottom - 20 - h));
        // Resize with SWP_NOREDRAW so the newly exposed area is never flushed
        // to DWM before children are positioned and repainted in one pass below.
        SetWindowPos(hwnd_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
        s.laying_out = false;
        GetClientRect(hwnd_, &live);
        layout_controls(live.right, live.bottom, false, true);
        return;
    }

    // Converge scrollbar visibility BEFORE positioning children so crossing a
    // scrollbar threshold never forces a second full child layout/repaint pass.
    for (int pass = 0; pass < 2; ++pass) {
        const bool need_v = client_h > 0 && natural_h > client_h;
        const bool need_h = client_w > 0 && natural > client_w;
        LONG_PTR cur_style = GetWindowLongPtrW(hwnd_, GWL_STYLE);
        LONG_PTR next_style = cur_style;
        next_style = need_v ? (next_style | WS_VSCROLL) : (next_style & ~WS_VSCROLL);
        next_style = need_h ? (next_style | WS_HSCROLL) : (next_style & ~WS_HSCROLL);
        if (next_style != cur_style) {
            SetWindowLongPtrW(hwnd_, GWL_STYLE, next_style);
            SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                             SWP_FRAMECHANGED | SWP_NOREDRAW);
        }
        ShowScrollBar(hwnd_, SB_VERT, need_v);
        ShowScrollBar(hwnd_, SB_HORZ, need_h);
        GetClientRect(hwnd_, &live);
        if (live.right == client_w && live.bottom == client_h) break;
        client_w = live.right;
        client_h = live.bottom;
    }

    const int width = std::max(natural, client_w);
    const int col_w = (width - 2 * pad - cg) / 2;
    s.content_width = width;
    s.content_height = natural_h;
    s.scroll_x = std::clamp(s.scroll_x, 0, std::max(0, natural - client_w));
    s.scroll_y = std::clamp(s.scroll_y, 0, std::max(0, natural_h - client_h));
    if (natural <= client_w) s.wheel_remainder_x = 0;
    if (natural_h <= client_h) s.wheel_remainder_y = 0;
    if (client_h > 0 && natural_h > client_h) {
        SCROLLINFO si{};
        si.cbSize = sizeof(si);
        si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        si.nMin = 0;
        si.nMax = std::max(0, natural_h - 1);
        si.nPage = static_cast<UINT>(std::max(1, client_h));
        si.nPos = s.scroll_y;
        SetScrollInfo(hwnd_, SB_VERT, &si, FALSE);
    }
    if (client_w > 0 && natural > client_w) {
        SCROLLINFO si{};
        si.cbSize = sizeof(si);
        si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        si.nMin = 0;
        si.nMax = std::max(0, natural - 1);
        si.nPage = static_cast<UINT>(std::max(1, client_w));
        si.nPos = s.scroll_x;
        SetScrollInfo(hwnd_, SB_HORZ, &si, FALSE);
    }

    const int dx = -s.scroll_x, dy = -s.scroll_y;
    s.fields.clear();
    s.rails.clear();
    s.card_count = 0;
    std::vector<std::pair<HWND, RECT>> positions;
    positions.reserve(160);
    auto is_edit_control = [&](HWND h) {
        if (h == s.zoom_value || h == s.out_w || h == s.out_h || h == s.dwell_ms) return true;
        for (HWND e : s.preset_edit) if (h == e) return true;
        for (HWND e : s.hk_edit) if (h == e) return true;
        return false;
    };
    auto place = [&](HWND h, int x, int y, int w, int height) {
        if (!h) return;
        if (is_edit_control(h)) {
            s.fields.push_back({h, {x, y, x + w, y + height}});
            const int tm_h = (h == s.zoom_value) ? s.title_text_h : s.body_text_h;
            const int text_h = std::min(height - px(4), tm_h + px(2));
            x += px(8);
            y += (height - text_h) / 2;
            w = std::max(1, w - px(16));
            height = text_h;
        }
        positions.push_back({h, {x, y, x + std::max(1, w), y + std::max(1, height)}});
    };
    auto segments = [&](HWND* buttons, int count, int x, int y, int w, int height) {
        const int inset = px(2), step_gap = px(2);
        s.rails.push_back({x, y, x + w, y + height});
        const int cell = (w - 2 * inset - (count - 1) * step_gap) / count;
        for (int i = 0; i < count; ++i) {
            SetPropW(buttons[i], L"MagRailFirst", i == 0 ? reinterpret_cast<HANDLE>(1) : nullptr);
            SetPropW(buttons[i], L"MagRailLast", i == count - 1 ? reinterpret_cast<HANDLE>(1) : nullptr);
            place(buttons[i], x + inset + i * (cell + step_gap), y + inset, cell, height - 2 * inset);
        }
    };
    auto card = [&](int column, int y, int height) {
        const int x = dx + pad + column * (col_w + cg);
        s.cards[s.card_count++] = {x, y, x + col_w, y + height};
        return RECT{x + cp, y + cp, x + col_w - cp, y + height - cp};
    };
    s.header = {dx, dy, dx + width, dy + header_h};
    const int lang_w = px(144), restore_w = px(136);
    const int right = dx + width - pad;
    place(s.title, dx + pad, dy, right - lang_w - restore_w - 3 * gap - dx - pad, header_h - 1);
    place(s.restore, right - lang_w - gap - restore_w, dy + px(11), restore_w, px(30));
    segments(s.lang, 2, right - lang_w, dy + px(11), lang_w, px(30));
    int y = dy + header_h + gap;
    {
        const RECT in = card(0, y, h_zoom);
        const int iw = in.right - in.left;
        int cy = in.top;
        place(s.zoom_caption, in.left, cy, iw - px(106) - gap, field_h);
        place(s.zoom_value, in.right - px(106), cy, px(106), field_h);
        cy += field_h;
        place(s.slider, in.left, cy, iw, slider_h);
        cy += slider_h + gap;
        segments(s.preset, 4, in.left, cy, iw, segment_h);
        cy += segment_h;
        place(s.preset_caption, in.left, cy, iw, px(18));
        cy += px(18);
        const int cell = (iw - 3 * gap) / 4;
        for (int i = 0; i < 4; ++i) place(s.preset_edit[i], in.left + i * (cell + gap), cy, cell, field_h);
    }
    {
        // Match the bottom edge of the left and right top-section cards and
        // gently distribute surplus height into comfortable row rhythm.
        const RECT in = card(0, y + h_zoom + gap, shape_card_h);
        const int iw = in.right - in.left;
        const int extra_gap = std::clamp((shape_card_h - h_shape) / 3, 0, px(16));
        int cy = in.top;
        place(s.shape_caption, in.left, cy, iw, title_h); cy += title_h + extra_gap;
        segments(s.shape, 4, in.left, cy, iw, segment_h); cy += segment_h + gap + extra_gap;
        const int save_w = px(104);
        segments(s.slot, 4, in.left, cy, iw - save_w - gap, row);
        place(s.save_selection, in.right - save_w, cy, save_w, row); cy += row + gap + extra_gap;
        place(s.corner_caption, in.left, cy, px(50), slider_h);
        place(s.corner_slider, in.left + px(50) + gap, cy, iw - px(94) - 2 * gap, slider_h);
        place(s.corner_value, in.right - px(44), cy, px(44), slider_h);
    }
    {
        const RECT in = card(1, y, h_output);
        const int iw = in.right - in.left;
        int cy = in.top;
        place(s.out_caption, in.left, cy, iw, title_h); cy += title_h;
        int x = in.left;
        const int w_lbl = px(42), h_lbl = px(46), size_edit = px(60);
        place(s.out_w_label, x, cy, w_lbl, row); x += w_lbl;
        place(s.out_w, x, cy, size_edit, row); x += size_edit + gap;
        place(s.out_h_label, x, cy, h_lbl, row); x += h_lbl;
        place(s.out_h, x, cy, size_edit, row); x += size_edit + gap;
        place(s.out_apply, x, cy, in.right - x, row); cy += row + gap;
        place(s.out_size_slider, in.left, cy, iw, slider_h); cy += slider_h + gap;
        const int half = (iw - gap) / 2;
        place(s.out_fit, in.left, cy, half, row);
        place(s.out_keep, in.left + half + gap, cy, half, row); cy += row + gap;
        place(s.opacity_caption, in.left, cy, px(64), slider_h);
        place(s.opacity_slider, in.left + px(64) + gap, cy, iw - px(108) - 2 * gap, slider_h);
        place(s.opacity_value, in.right - px(44), cy, px(44), slider_h);
    }
    {
        const RECT in = card(1, y + h_output + gap, act_card_h);
        const int iw = in.right - in.left;
        int cy = in.top;
        place(s.act_caption, in.left, cy, iw, title_h); cy += title_h;
        const int pass_w = (iw - gap) * 58 / 100;
        place(s.pass_through, in.left, cy, pass_w, row);
        place(s.pass_through_status, in.left + pass_w + gap, cy, iw - pass_w - gap, row); cy += row + gap;
        const int half = (iw - gap) / 2;
        place(s.follow_cursor, in.left, cy, half, row);
        place(s.floating_lens, in.left + half + gap, cy, half, row); cy += row + gap;
        place(s.follow_focus, in.left, cy, iw, row); cy += row + gap;
        place(s.wheel_caption, in.left, cy, px(64), row);
        segments(s.wheel_btn, 3, in.left + px(64) + gap, cy, iw - px(64) - gap, row); cy += row + gap;
        place(s.wheel_keep_size, in.left, cy, iw, row); cy += row + gap;
        const int unit_w = px(34), ms_w = px(64);
        place(s.dwell_check, in.left, cy, iw - ms_w - unit_w - 2 * gap, row);
        place(s.dwell_ms, in.right - unit_w - gap - ms_w, cy, ms_w, row);
        place(s.dwell_unit, in.right - unit_w, cy, unit_w, row);
    }
    y += common_h + gap;
    place(s.advanced_toggle, dx + pad, y, width - 2 * pad, drawer_h); y += drawer_h + gap;
    if (s.advanced_open) {
        const RECT in = card(0, y, adv_h);
        const int iw = in.right - in.left, lx = px(46);
        int cy = in.top;
        place(s.rnd_caption, in.left, cy, iw, title_h); cy += title_h;
        for (auto pair : {std::pair<HWND, HWND*>{s.filter_caption, s.filter},
                         {s.fps_caption, s.fps_btn}, {s.cfilter_caption, s.cfilter_btn},
                         {s.theme_caption, s.theme_btn}}) {
            const int count = pair.first == s.cfilter_caption ? 3 : 4;
            place(pair.first, in.left, cy, lx, row);
            segments(pair.second, count, in.left + lx + gap, cy, iw - lx - gap, row); cy += row + gap;
        }
        place(s.exclude, in.left, cy, iw, row); cy += row + gap;
        place(s.border, in.left, cy, iw, row); cy += row + gap;
        const int half = (iw - gap) / 2;
        place(s.show_cursor, in.left, cy, half, row);
        place(s.scale_cursor, in.left + half + gap, cy, half, row); cy += row + gap;
        place(s.show_crosshair, in.left, cy, iw, row);
        const RECT st = card(1, y, adv_h);
        cy = st.top;
        place(s.startup_caption, st.left, cy, iw, title_h); cy += title_h;
        for (HWND h : {s.launch_startup, s.start_pass_through, s.start_minimized, s.close_to_tray, s.strict}) {
            place(h, st.left, cy, iw, row); cy += row + gap;
        }
        y += adv_h + gap;
    }
    place(s.hotkeys_toggle, dx + pad, y, width - 2 * pad, drawer_h); y += drawer_h + gap;
    if (s.hotkeys_open) {
        place(s.hotkeys_hint, dx + pad, y, width - 2 * pad, px(24)); y += px(24);
        for (int column = 0; column < 2; ++column) {
            const RECT in = card(column, y, h_hotkeys);
            place(column == 0 ? s.hk_caption : s.hk_caption2, in.left, in.top, in.right - in.left, title_h);
            const auto& order = column == 0 ? std::span<const HotkeyAction>(kHk1Order) :
                                              std::span<const HotkeyAction>(kHk2Order);
            for (std::size_t i = 0; i < order.size(); ++i) {
                const auto index = static_cast<std::size_t>(order[i]);
                place(s.hk_label[index], in.left, in.top + title_h + i * hk_row, label_w, hk_row - px(3));
                place(s.hk_edit[index], in.left + label_w + gap, in.top + title_h + i * hk_row,
                      in.right - in.left - label_w - gap, hk_row - px(3));
            }
        }
        y += h_hotkeys + gap;
    }
    y = std::max(y, client_h - footer_h);
    place(s.status_text, dx + pad, y + gap, width - 2 * pad, status_h);
    y += gap + status_h + gap;

    // Balanced full-width footer: primary magnification workflow on the left,
    // persistence & exit anchored cleanly to the right card edge.
    const int left_widths[] = {px(126), px(108), px(88), px(88)};
    const HWND left_actions[] = {s.startstop, s.pick, s.freeze_btn, s.copy_btn};
    int lx = dx + pad;
    for (int i = 0; i < 4; ++i) {
        place(left_actions[i], lx, y, left_widths[i], button_h);
        lx += left_widths[i] + gap;
    }
    const int save_w = px(104), quit_w = px(74);
    const int right_start = std::max(lx, dx + width - pad - save_w - gap - quit_w);
    place(s.save, right_start, y, save_w, button_h);
    place(s.quit, right_start + save_w + gap, y, quit_w, button_h);

    // Never copy pixels between overlapping old/new child positions. Defer
    // every move (and newly expanded drawer SWP_SHOWWINDOW) without painting,
    // then repaint the complete tree once below.
    constexpr UINT base_flags =
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_NOREDRAW;
    HDWP batch = BeginDeferWindowPos(static_cast<int>(positions.size()));
    for (const auto& [control, rect] : positions) {
        if (!batch) break;
        const bool hidden = (GetWindowLongPtrW(control, GWL_STYLE) & WS_VISIBLE) == 0;
        const UINT flags = hidden ? (base_flags | SWP_SHOWWINDOW) : base_flags;
        batch = DeferWindowPos(batch, control, nullptr, rect.left, rect.top,
                               rect.right - rect.left, rect.bottom - rect.top, flags);
    }
    if (!batch || !EndDeferWindowPos(batch)) {
        // A failed DeferWindowPos invalidates the entire batch; do not end it
        // or lose earlier queued moves. Replay all positions without copying.
        for (const auto& [control, rect] : positions) {
            const bool hidden = (GetWindowLongPtrW(control, GWL_STYLE) & WS_VISIBLE) == 0;
            const UINT flags = hidden ? (base_flags | SWP_SHOWWINDOW) : base_flags;
            SetWindowPos(control, nullptr, rect.left, rect.top,
                         rect.right - rect.left, rect.bottom - rect.top, flags);
        }
    }

    s.laying_out = false;
    const UINT redraw_flags = RDW_INVALIDATE | RDW_ALLCHILDREN |
                              (immediate_paint && IsWindowVisible(hwnd_)
                                   ? (RDW_UPDATENOW | RDW_FRAME)
                                   : 0);
    RedrawWindow(hwnd_, nullptr, nullptr, redraw_flags);
}

// ===========================================================================
// Painting
// ===========================================================================

LRESULT CALLBACK ControlWindow::wnd_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    auto& s = *impl_;

    switch (message) {
        case WM_LBUTTONDOWN: {
            const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            for (const auto& field : s.fields) {
                if (PtInRect(&field.rect, point) &&
                    std::find(std::begin(s.hk_edit), std::end(s.hk_edit), field.edit) != std::end(s.hk_edit)) {
                    begin_chord_capture(field.edit);
                    return 0;
                }
            }
            if (capturing_chord() && !chord_warning_active()) cancel_chord_capture();
            break;
        }
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
        case WM_XBUTTONDOWN:
        case WM_XBUTTONDBLCLK:
            if (capturing_chord() && !chord_warning_active()) {
                handle_chord_mouse_button(message, wparam);
                return (message == WM_XBUTTONDOWN || message == WM_XBUTTONDBLCLK) ? TRUE : 0;
            }
            break;
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            RECT client{};
            GetClientRect(hwnd, &client);
            const int w = client.right;
            const int h = client.bottom;
            if (w <= 0 || h <= 0) {
                EndPaint(hwnd, &ps);
                return 0;
            }

            const Theme& th = theme();
            // Compose into a reusable DIB section and BitBlt once so resizing
            // never allocates a multi-megabyte GDI+ bitmap per frame.
            HDC mem = s.window_surface.ensure(dc, w, h);
            if (!mem) {
                EndPaint(hwnd, &ps);
                return 0;
            }
            {
                Graphics g(mem);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(PixelOffsetModeHighQuality);

                if (th.page_top.GetValue() == th.page_bottom.GetValue()) {
                    SolidBrush page(th.page_top);
                    g.FillRectangle(&page, 0, 0, w, h);
                } else {
                    LinearGradientBrush page(
                        Gdiplus::RectF(0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h)),
                        th.page_top, th.page_bottom, 90.0f);
                    g.FillRectangle(&page, 0, 0, w, h);
                }

                SolidBrush header_brush(th.card);
                // Scrolled, the header's top can sit above the client; clamp
                // the band to what is actually visible.
                const int header_top = std::max<LONG>(0, s.header.top);
                const int header_bottom =
                    std::min<LONG>(static_cast<LONG>(h), s.header.bottom);
                if (header_bottom > header_top) {
                    g.FillRectangle(&header_brush, 0, header_top, w,
                                    header_bottom - header_top);
                    SolidBrush rule(th.separator);
                    g.FillRectangle(&rule, 0, header_bottom - 1, w, 1);
                }

                for (int i = 0; i < s.card_count; ++i) {
                    const RECT& c = s.cards[i];
                    if (c.bottom <= 0 || c.top >= h || c.right <= 0 || c.left >= w) continue;
                    const Gdiplus::RectF card(
                        static_cast<float>(c.left), static_cast<float>(c.top),
                        static_cast<float>(c.right - c.left),
                        static_cast<float>(c.bottom - c.top));
                    fill_round(g, card, 14.0f, th.card);
                    stroke_round(g,
                                 Gdiplus::RectF(card.X + 0.5f, card.Y + 0.5f, card.Width - 1.0f,
                                                card.Height - 1.0f),
                                 14.0f, th.card_edge, 1.0f);
                }
                for (const RECT& r : s.rails) {
                    if (r.bottom <= 0 || r.top >= h || r.right <= 0 || r.left >= w) continue;
                    fill_round(g, {static_cast<float>(r.left), static_cast<float>(r.top),
                        static_cast<float>(r.right - r.left), static_cast<float>(r.bottom - r.top)},
                        (r.bottom - r.top) * 0.5f, th.field);
                }
                for (const auto& field : s.fields) {
                    if (!(GetWindowLongPtrW(field.edit, GWL_STYLE) & WS_VISIBLE)) continue;
                    const RECT& r = field.rect;
                    if (r.bottom <= 0 || r.top >= h || r.right <= 0 || r.left >= w) continue;
                    const Gdiplus::RectF box{r.left + 0.5f, r.top + 0.5f,
                        r.right - r.left - 1.0f, r.bottom - r.top - 1.0f};
                    fill_round(g, box, 7.0f, th.field);
                    stroke_round(g, box, 7.0f, GetFocus() == field.edit ? th.accent :
                                 s.hover == field.edit ? th.text_muted : th.field_edge, 1.0f);
                }
            }

            BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lparam);
            if (dis->CtlType != ODT_BUTTON) break;
            const int id = static_cast<int>(dis->CtlID);
            const HWND control = dis->hwndItem;
            const ButtonKind kind = button_role(control);
            bool checked = button_checked(control);

            // A segmented control states its selection in the window's state,
            // not in its own property: several of them can be selected at once
            // only if the owner decides which.
            if (kind == ButtonKind::Segment) {
                if (id >= kIdShapeFirst && id < kIdShapeFirst + 4) {
                    checked = cfg_.selection_shape == kShapeOrder[id - kIdShapeFirst];
                } else if (id >= kIdPresetFirst && id < kIdPresetFirst + kPresetCount) {
                    checked = cfg_.factor_q16 == cfg_.presets[id - kIdPresetFirst];
                } else if (id >= kIdFilterFirst && id < kIdFilterFirst + 4) {
                    checked = cfg_.scale_filter == kFilterOrder[id - kIdFilterFirst];
                } else if (id >= kIdFpsFirst && id < kIdFpsFirst + 4) {
                    checked = cfg_.target_fps == kFpsPresets[id - kIdFpsFirst];
                } else if (id >= kIdWheelFirst && id < kIdWheelFirst+3) {
                    checked = static_cast<int>(cfg_.overlay_wheel_zoom) == id-kIdWheelFirst;
                } else if (id >= kIdColorFilterFirst && id < kIdColorFilterFirst + 3) {
                    checked = cfg_.color_filter == kColorFilterOrder[id - kIdColorFilterFirst];
                } else if (id >= kIdThemeFirst && id < kIdThemeFirst+4) {
                    checked = static_cast<int>(cfg_.ui_theme)==id-kIdThemeFirst;
                } else if (id >= kIdLangFirst && id < kIdLangFirst + 2) {
                    checked = (id == kIdLangFirst && cfg_.language == Language::Chinese) ||
                              (id == kIdLangFirst + 1 && cfg_.language == Language::English);
                }
            }
            RECT surface{};
            GetWindowRect(control,&surface);
            MapWindowPoints(nullptr,hwnd,reinterpret_cast<POINT*>(&surface),2);
            paint_button(dis, kind, checked, s.hover == control,
                         backdrop_under(hwnd, s.cards, s.card_count, s.header, surface),
                         s.control_surface, s.gdip_fonts);
            return TRUE;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(wparam);
            const HWND control = reinterpret_cast<HWND>(lparam);
            const Theme& th=theme();
            wchar_t cls[16]{};
            GetClassNameW(control,cls,16);
            if (_wcsicmp(cls,L"EDIT")==0) {
                SetBkMode(dc,OPAQUE);
                SetBkColor(dc,colour_ref(th.field));
                SetTextColor(dc,colour_ref(IsWindowEnabled(control)?th.text:th.text_disabled));
                return reinterpret_cast<LRESULT>(s.field_brush);
            }
            const bool muted=control==s.preset_caption || control==s.hotkeys_hint ||
                control==s.filter_caption || control==s.fps_caption || control==s.cfilter_caption ||
                control==s.theme_caption || control==s.wheel_caption || control==s.corner_caption ||
                control==s.corner_value || control==s.opacity_caption || control==s.opacity_value ||
                control==s.dwell_unit || control==s.status_text;
            if (control == s.pass_through_status) {
                const bool active = s.last_state == InteractionState::PassThrough ||
                                    s.last_state == InteractionState::EdgeArmed;
                SetTextColor(dc, colour_ref(active ? th.accent : th.text_muted));
            } else {
                SetTextColor(dc,colour_ref(muted?th.text_muted:th.text));
            }
            SetBkMode(dc,OPAQUE);
            const bool page=control==s.status_text || control==s.hotkeys_hint;
            SetBkColor(dc,colour_ref(page?th.page_top:th.card));
            return reinterpret_cast<LRESULT>(page?s.page_brush:s.card_brush);
        }

        case WM_SETTINGCHANGE:
            if (cfg_.ui_theme==UiTheme::System &&
                (!lparam || std::wcscmp(reinterpret_cast<const wchar_t*>(lparam),L"ImmersiveColorSet")==0))
                apply_theme();
            break;
        case WM_NOTIFY: {
            auto* notification=reinterpret_cast<NMHDR*>(lparam);
            if(notification && notification->hwndFrom==s.tooltip && notification->code==TTN_GETDISPINFOW) {
                auto* info=reinterpret_cast<NMTTDISPINFOW*>(lparam);
                s.tooltip_buffer=tooltip_text(reinterpret_cast<HWND>(info->hdr.idFrom));
                info->lpszText=s.tooltip_buffer.data();
                return 0;
            }
            break;
        }

        case kMsgSliderMoved: {
            const Q16 factor = q16_from_slider_pos(static_cast<int>(wparam));
            set_text(s.zoom_value, format_factor_text(factor).c_str());
            if (callbacks_.on_factor_changed) callbacks_.on_factor_changed(factor);
            return 0;
        }

        case kMsgSliderRange: {
            const HWND which = reinterpret_cast<HWND>(lparam);
            int lo = kSliderMin;
            int hi = kSliderMax;
            const int cid = GetDlgCtrlID(which);
            if (cid == kIdSizeSlider) {
                // Anywhere from the smallest window the controller will accept
                // up to the full width of the desktop.
                lo = kMinOutputEdgePx;
                hi = std::max<int>(lo + 1, s.desktop.width);
            } else if (cid == kIdCornerSlider) {
                lo = 0;
                hi = std::max<int>(1, s.corner_max);
            } else if (cid == kIdOpacitySlider) {
                lo = 20;
                hi = 100;
            }
            return MAKELONG(lo, hi);
        }

        case kMsgSizeMoved:
            apply_size_slider(static_cast<Px>(static_cast<int>(wparam)));
            return 0;

        case kMsgCornerMoved: {
            const Px radius = static_cast<Px>(std::clamp(static_cast<int>(wparam), 0, s.corner_max));
            wchar_t buf[24];
            std::swprintf(buf, 24, L"%dpx", static_cast<int>(radius));
            set_text(s.corner_value, buf);
            if (callbacks_.on_corner_radius_changed) callbacks_.on_corner_radius_changed(radius);
            return 0;
        }

        case kMsgOpacityMoved: {
            const int pct = std::clamp(static_cast<int>(wparam), 20, 100);
            wchar_t buf[24];
            std::swprintf(buf, 24, L"%d%%", pct);
            set_text(s.opacity_value, buf);
            if (callbacks_.on_opacity_changed) callbacks_.on_opacity_changed(pct);
            return 0;
        }

        case WM_COMMAND:
            on_command(LOWORD(wparam), HIWORD(wparam));
            return 0;

        case WM_TIMER:
            if (wparam == kFactorCommitTimer) {
                KillTimer(hwnd, kFactorCommitTimer);
                commit_factor_edit(false);
                if (s.preset_editing >= 0) commit_preset_edit(s.preset_editing, false);
                return 0;
            }
            if (wparam == kSaveConfirmTimer) {
                KillTimer(hwnd, kSaveConfirmTimer);
                set_text(s.save_selection, tr(Str::SaveSelection));
                return 0;
            }
            break;

        case WM_VSCROLL: {
            s.wheel_remainder_y = 0;
            RECT rc{};
            GetClientRect(hwnd, &rc);
            const int line = scaled(26, dpi_for(hwnd));
            const int page = std::max(line, static_cast<int>(rc.bottom) - 1);
            SCROLLINFO si{};
            si.cbSize = sizeof(si);
            si.fMask = SIF_ALL;
            GetScrollInfo(hwnd, SB_VERT, &si);
            int target = s.scroll_y;
            switch (LOWORD(wparam)) {
                case SB_LINEUP: target -= line; break;
                case SB_LINEDOWN: target += line; break;
                case SB_PAGEUP: target -= page; break;
                case SB_PAGEDOWN: target += page; break;
                case SB_TOP: target = 0; break;
                case SB_BOTTOM: target = static_cast<int>(si.nMax); break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: target = static_cast<int>(si.nTrackPos); break;
                default: break;
            }
            const int max_y =
                std::max(0, static_cast<int>(si.nMax) - static_cast<int>(si.nPage) + 1);
            target = std::clamp(target, 0, max_y);
            if (target == s.scroll_y) return 0;
            s.scroll_y = target;
            layout_controls(static_cast<int>(rc.right), static_cast<int>(rc.bottom), false);
            return 0;
        }

        case WM_HSCROLL: {
            s.wheel_remainder_x = 0;
            RECT rc{};
            GetClientRect(hwnd, &rc);
            const int line = scaled(36, dpi_for(hwnd));
            const int page = std::max(line, static_cast<int>(rc.right) - 1);
            SCROLLINFO si{};
            si.cbSize = sizeof(si);
            si.fMask = SIF_ALL;
            GetScrollInfo(hwnd, SB_HORZ, &si);
            int target = s.scroll_x;
            switch (LOWORD(wparam)) {
                case SB_LINELEFT: target -= line; break;
                case SB_LINERIGHT: target += line; break;
                case SB_PAGELEFT: target -= page; break;
                case SB_PAGERIGHT: target += page; break;
                case SB_LEFT: target = 0; break;
                case SB_RIGHT: target = static_cast<int>(si.nMax); break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: target = static_cast<int>(si.nTrackPos); break;
                default: break;
            }
            const int max_x =
                std::max(0, static_cast<int>(si.nMax) - static_cast<int>(si.nPage) + 1);
            target = std::clamp(target, 0, max_x);
            if (target == s.scroll_x) return 0;
            s.scroll_x = target;
            layout_controls(static_cast<int>(rc.right), static_cast<int>(rc.bottom), false);
            return 0;
        }

        case WM_MOUSEHWHEEL:
        case WM_MOUSEWHEEL: {
            // The wheel reaches the focused window; scroll vertically by
            // default, or horizontally when Shift is held or only horizontal
            // scrolling is active.
            const bool shift_held = (LOWORD(wparam) & MK_SHIFT) != 0;
            SCROLLINFO vsi{};
            vsi.cbSize = sizeof(vsi);
            vsi.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
            GetScrollInfo(hwnd, SB_VERT, &vsi);
            const auto style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            const int v_max = (style & WS_VSCROLL) ?
                std::max(0, static_cast<int>(vsi.nMax) - static_cast<int>(vsi.nPage) + 1) : 0;

            SCROLLINFO hsi{};
            hsi.cbSize = sizeof(hsi);
            hsi.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
            GetScrollInfo(hwnd, SB_HORZ, &hsi);
            const int h_max = (style & WS_HSCROLL) ?
                std::max(0, static_cast<int>(hsi.nMax) - static_cast<int>(hsi.nPage) + 1) : 0;
            const bool native_horizontal = message == WM_MOUSEHWHEEL;
            const bool horizontal = native_horizontal ||
                ((shift_held || v_max <= 0) && h_max > 0);
            int& remainder = horizontal ? s.wheel_remainder_x : s.wheel_remainder_y;
            (horizontal ? s.wheel_remainder_y : s.wheel_remainder_x) = 0;
            int& position = horizontal ? s.scroll_x : s.scroll_y;
            const int limit = horizontal ? h_max : v_max;
            // Normalise both wheel messages to positive = right/down, so an
            // axis/gesture change cannot reuse a residual in the wrong direction.
            const int delta = static_cast<short>(HIWORD(wparam)) * (native_horizontal ? 1 : -1);
            if (limit <= 0 || (delta < 0 && position <= 0) ||
                (delta > 0 && position >= limit)) {
                remainder = 0;
                return 0;
            }
            if ((delta < 0 && remainder > 0) || (delta > 0 && remainder < 0)) remainder = 0;
            const int ticks = wheel_zoom_steps(WheelZoomMode::Direct, false, delta, remainder);
            if (!ticks) return 0;
            const int step = scaled(horizontal ? 36 : 26, dpi_for(hwnd)) * 3;
            const int next = std::clamp(position + ticks * step, 0, limit);
            if (next == 0 || next == limit) remainder = 0;
            if (next == position) return 0;
            position = next;
            RECT rc{};
            GetClientRect(hwnd, &rc);
            layout_controls(static_cast<int>(rc.right), static_cast<int>(rc.bottom), false);
            return 0;
        }

        case WM_SIZE:
            if (wparam == SIZE_MINIMIZED) {
                s.window_surface.reset();
                s.control_surface.reset();
            } else {
                layout_controls(LOWORD(lparam), HIWORD(lparam), false, false);
            }
            return 0;

        case WM_DPICHANGED: {
            apply_font();
            const auto* suggested = reinterpret_cast<const RECT*>(lparam);
            SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            layout_controls(static_cast<int>(rc.right), static_cast<int>(rc.bottom), false);
            return 0;
        }

        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lparam);
            // Whatever the current layout actually needs, so a resize cannot
            // shrink a control out of reach. Computed by layout_controls().
            if (s.min_track_w > 0 && s.min_track_h > 0) {
                mmi->ptMinTrackSize.x = s.min_track_w;
                mmi->ptMinTrackSize.y = s.min_track_h;
            }
            return 0;
        }

        case WM_CLOSE:
            cancel_chord_capture();
            if (on_closed_) on_closed_();
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

// ===========================================================================
// Commands
// ===========================================================================

int ControlWindow::read_dwell_ms() const {
    wchar_t buf[32] = {};
    GetWindowTextW(impl_->dwell_ms, buf, 32);
    return std::clamp(static_cast<int>(_wtoi(buf)), 100, 5000);
}

void ControlWindow::commit_size_edits() {
    auto& s = *impl_;
    // Oversized values clamp to the desktop, the same contract the typed
    // factor has: a value the controller would reject used to leave Apply
    // silently doing nothing at all.
    const Px max_w = std::max<Px>(kMinOutputEdgePx, s.desktop.width);
    const Px max_h = std::max<Px>(kMinOutputEdgePx, s.desktop.height);
    wchar_t buf[32] = {};
    GetWindowTextW(s.out_w, buf, 32);
    const Px w = std::clamp<Px>(static_cast<Px>(_wtoi(buf)), kMinOutputEdgePx, max_w);
    GetWindowTextW(s.out_h, buf, 32);
    const Px h = std::clamp<Px>(static_cast<Px>(_wtoi(buf)), kMinOutputEdgePx, max_h);
    set_text_int(s.out_w, w);
    set_text_int(s.out_h, h);
    if (callbacks_.on_output_size_changed) callbacks_.on_output_size_changed(SizePx{w, h});
}

void ControlWindow::apply_size_slider(Px width) {
    auto& s = *impl_;
    const Px cur_w = std::max<Px>(1, s.last_output.width);
    const Px cur_h = std::max<Px>(1, s.last_output.height);
    const Px max_w = std::max<Px>(kMinOutputEdgePx, s.desktop.width);
    const Px max_h = std::max<Px>(kMinOutputEdgePx, s.desktop.height);

    Px w = std::clamp<Px>(width, kMinOutputEdgePx, max_w);
    Px h = std::clamp<Px>(cur_h, kMinOutputEdgePx, max_h);
    if (cfg_.keep_aspect_ratio) {
        // The slider scales the window's own shape rather than its width alone,
        // so dragging it changes how much screen the window covers without
        // changing how much of the selection it is showing.
        h = std::clamp<Px>(static_cast<Px>(static_cast<long long>(w) * cur_h / cur_w),
                           kMinOutputEdgePx, max_h);
        w = std::clamp<Px>(static_cast<Px>(static_cast<long long>(h) * cur_w / cur_h),
                           kMinOutputEdgePx, max_w);
    }
    if (w == s.last_output.width && h == s.last_output.height) return;
    if (callbacks_.on_output_size_changed) callbacks_.on_output_size_changed(SizePx{w, h});
}

void ControlWindow::on_command(int control_id, int notify_code) {
    auto& s = *impl_;

    if (control_id==kIdToggleAdvanced || control_id==kIdToggleHotkeys) {
        toggle_drawer(control_id==kIdToggleHotkeys);
        return;
    }
    // A collapsed child cannot execute a queued/synthetic click after hiding.
    const HWND source=GetDlgItem(hwnd_,control_id);
    if (source && !(GetWindowLongPtrW(source,GWL_STYLE)&WS_VISIBLE) &&
        (notify_code==BN_CLICKED || notify_code==EN_SETFOCUS)) return;
    if (control_id>=kIdThemeFirst && control_id<kIdThemeFirst+4) {
        cfg_.ui_theme=static_cast<UiTheme>(control_id-kIdThemeFirst);
        apply_theme();
        if(callbacks_.on_ui_theme_changed) callbacks_.on_ui_theme_changed(cfg_.ui_theme);
        return;
    }

    // An owner-drawn checkbox does not toggle itself, so the state lives here
    // and is flipped on the click before the callback runs.
    auto toggle_check = [&](int id, HWND control, const std::function<void(bool)>& fn) {
        const bool now = !s.check_of(id);
        if (fn) fn(now);
        s.checks[id] = now;
        button_set_checked(control, now);
    };

    if (control_id >= kIdLangFirst && control_id < kIdLangFirst + 2) {
        const Language lang = control_id == kIdLangFirst ? Language::Chinese : Language::English;
        if (cfg_.language != lang) {
            cfg_.language = lang;
            set_language(lang);
            retranslate();
            if (callbacks_.on_language_changed) callbacks_.on_language_changed(lang);
        }
        return;
    }

    if (control_id >= kIdSelectionSlotFirst &&
        control_id < kIdSelectionSlotFirst + kSelectionSlotCount) {
        if (callbacks_.on_selection_slot) {
            callbacks_.on_selection_slot(control_id - kIdSelectionSlotFirst);
        }
        return;
    }

    if (control_id >= kIdPresetEditFirst && control_id < kIdPresetEditFirst + kPresetCount) {
        const int index = control_id - kIdPresetEditFirst;
        if (notify_code == EN_SETFOCUS) {
            s.preset_editing = index;
            return;
        }
        if (notify_code == EN_KILLFOCUS) {
            commit_preset_edit(index, true);
            if (s.preset_editing == index) s.preset_editing = -1;
            return;
        }
        if (notify_code == EN_CHANGE) {
            // Same debounce as the factor box, for the same reason: a number
            // should take effect once typing pauses, and the window's own
            // writes raise this too.
            if (s.writing_factor) return;
            s.preset_editing = index;
            KillTimer(hwnd_, kFactorCommitTimer);
            SetTimer(hwnd_, kFactorCommitTimer, kFactorCommitDelayMs, nullptr);
            return;
        }
        return;
    }

    if (control_id >= kIdShapeFirst && control_id < kIdShapeFirst + 4) {
        if (callbacks_.on_shape_changed) {
            callbacks_.on_shape_changed(kShapeOrder[control_id - kIdShapeFirst]);
        }
        return;
    }

    if (control_id >= kIdPresetFirst && control_id < kIdPresetFirst + kPresetCount) {
        if (callbacks_.on_factor_changed) {
            callbacks_.on_factor_changed(cfg_.presets[control_id - kIdPresetFirst]);
        }
        return;
    }

    if (control_id >= kIdFilterFirst && control_id < kIdFilterFirst + 4) {
        if (callbacks_.on_filter_changed) {
            callbacks_.on_filter_changed(kFilterOrder[control_id - kIdFilterFirst]);
        }
        return;
    }

    if (control_id >= kIdWheelFirst && control_id < kIdWheelFirst+3) {
        if (callbacks_.on_wheel_zoom_changed)
            callbacks_.on_wheel_zoom_changed(static_cast<WheelZoomMode>(control_id-kIdWheelFirst));
        return;
    }
    if (control_id == kIdWheelKeepSize) {
        toggle_check(kIdWheelKeepSize, s.wheel_keep_size,
                     callbacks_.on_wheel_zoom_keep_size_changed);
        return;
    }

    if (control_id >= kIdFpsFirst && control_id < kIdFpsFirst + 4) {
        if (callbacks_.on_target_fps_changed) {
            callbacks_.on_target_fps_changed(kFpsPresets[control_id - kIdFpsFirst]);
        }
        return;
    }

    if (control_id >= kIdColorFilterFirst && control_id < kIdColorFilterFirst + 3) {
        if (callbacks_.on_color_filter_changed) {
            callbacks_.on_color_filter_changed(kColorFilterOrder[control_id - kIdColorFilterFirst]);
        }
        return;
    }

    if (control_id >= kIdHotkeyFirst &&
        control_id < kIdHotkeyFirst + static_cast<int>(kHotkeyCount)) {
        return;  // the edit's subclass owns this
    }

    switch (control_id) {
        case kIdOutputApply:
            commit_size_edits();
            return;
        case kIdOutputFit:
            // An empty size means "the region at the current factor", which is
            // the window shape that shows all of it and nothing else.
            if (callbacks_.on_output_size_changed) callbacks_.on_output_size_changed(SizePx{0, 0});
            return;
        case kIdKeepAspect:
            toggle_check(kIdKeepAspect, s.out_keep, callbacks_.on_keep_aspect_changed);
            return;
        case kIdPassThrough:
            if (callbacks_.on_toggle_pass_through) callbacks_.on_toggle_pass_through();
            return;
        case kIdStrictCompat:
            toggle_check(kIdStrictCompat, s.strict, callbacks_.on_strict_compat_changed);
            return;
        case kIdFollowCursor:
            toggle_check(kIdFollowCursor, s.follow_cursor, callbacks_.on_follow_cursor_changed);
            if (s.floating_lens) {
                EnableWindow(s.floating_lens, s.check_of(kIdFollowCursor) ||
                                                  s.check_of(kIdFollowFocus));
                InvalidateRect(s.floating_lens, nullptr, FALSE);
            }
            return;
        case kIdFollowFocus:
            toggle_check(kIdFollowFocus, s.follow_focus, callbacks_.on_follow_focus_changed);
            if (s.floating_lens) {
                EnableWindow(s.floating_lens, s.check_of(kIdFollowCursor) ||
                                                  s.check_of(kIdFollowFocus));
                InvalidateRect(s.floating_lens, nullptr, FALSE);
            }
            return;
        case kIdFloatingLens:
            toggle_check(kIdFloatingLens, s.floating_lens,
                         callbacks_.on_follow_cursor_floating_changed);
            return;
        case kIdLaunchAtStartup:
            toggle_check(kIdLaunchAtStartup, s.launch_startup,
                         callbacks_.on_launch_at_startup_changed);
            return;
        case kIdStartMinimized:
            toggle_check(kIdStartMinimized, s.start_minimized,
                         callbacks_.on_start_minimized_changed);
            return;
        case kIdCloseToTray:
            toggle_check(kIdCloseToTray, s.close_to_tray, callbacks_.on_close_to_tray_changed);
            return;
        case kIdStartInPassThrough:
            toggle_check(kIdStartInPassThrough, s.start_pass_through,
                         callbacks_.on_start_in_pass_through_changed);
            return;
        case kIdEdgeDwellEnable:
            toggle_check(kIdEdgeDwellEnable, s.dwell_check, nullptr);
            if (callbacks_.on_edge_dwell_changed) {
                callbacks_.on_edge_dwell_changed(cfg_.edge_dwell_band_px, read_dwell_ms(),
                                                 s.check_of(kIdEdgeDwellEnable));
            }
            return;
        case kIdEdgeDwellMs:
            // Only when the user is finished. SetWindowText on this field also
            // raises EN_UPDATE and EN_CHANGE, so reacting to those would call
            // back into itself until the stack ran out.
            if (notify_code != EN_KILLFOCUS) return;
            if (callbacks_.on_edge_dwell_changed) {
                const int ms = read_dwell_ms();
                if (ms != cfg_.edge_dwell_ms) set_text_int(s.dwell_ms, ms);
                callbacks_.on_edge_dwell_changed(cfg_.edge_dwell_band_px, ms,
                                                 s.check_of(kIdEdgeDwellEnable));
            }
            return;
        case kIdFactorLabel:
            // The factor box is the one field that applies while it is being
            // used rather than only when it is left: typing a number and having
            // it take effect is the whole point of having the box at all.
            if (notify_code == EN_SETFOCUS) {
                s.factor_editing = true;
                return;
            }
            if (notify_code == EN_KILLFOCUS) {
                s.factor_editing = false;
                KillTimer(hwnd_, kFactorCommitTimer);
                commit_factor_edit(true);
                return;
            }
            if (notify_code == EN_CHANGE) {
                // Writing the box raises this too, and the window syncs several
                // times a second, so without this the timer below would be
                // killed and re-armed by our own writes and never once fire.
                if (s.writing_factor) return;
                // Restarted on every keystroke, so typing "10" applies 10 and
                // never pauses long enough to apply 1 on the way.
                KillTimer(hwnd_, kFactorCommitTimer);
                SetTimer(hwnd_, kFactorCommitTimer, kFactorCommitDelayMs, nullptr);
                return;
            }
            return;
        case kIdSaveSelection:
            if (callbacks_.on_save_selection) callbacks_.on_save_selection();
            // Confirmed on the button itself, not only in the status line: the
            // write target is the lit number and it does not move when the
            // region does, so a second save with everything already in place
            // used to change nothing on screen at all.
            set_text(s.save_selection, tr(Str::SelectionSavedMark));
            SetTimer(hwnd_, kSaveConfirmTimer, kSaveConfirmMs, nullptr);
            return;
        case kIdExcludeCapture:
            toggle_check(kIdExcludeCapture, s.exclude, callbacks_.on_exclude_from_capture_changed);
            return;
        case kIdShowBorder:
            toggle_check(kIdShowBorder, s.border, callbacks_.on_show_border_changed);
            return;
        case kIdShowCursor:
            toggle_check(kIdShowCursor, s.show_cursor, callbacks_.on_show_cursor_changed);
            if (s.scale_cursor) EnableWindow(s.scale_cursor, s.check_of(kIdShowCursor));
            return;
        case kIdScaleCursor:
            toggle_check(kIdScaleCursor, s.scale_cursor, callbacks_.on_scale_cursor_changed);
            return;
        case kIdShowCrosshair:
            toggle_check(kIdShowCrosshair, s.show_crosshair, callbacks_.on_show_crosshair_changed);
            return;
        case kIdPickRegion:
            if (callbacks_.on_pick_region) callbacks_.on_pick_region();
            return;
        case kIdStartStop:
            if (callbacks_.on_toggle_magnifier) callbacks_.on_toggle_magnifier();
            return;
        case kIdFreezeFrame:
            if (callbacks_.on_toggle_freeze) callbacks_.on_toggle_freeze();
            return;
        case kIdCopyImage:
            if (callbacks_.on_copy_magnified) callbacks_.on_copy_magnified();
            return;
        case kIdSaveSettings:
            commit_size_edits();
            if (callbacks_.on_save_config) callbacks_.on_save_config();
            return;
        case kIdRestoreDefaults:
            if (callbacks_.on_restore_defaults) callbacks_.on_restore_defaults();
            return;
        case kIdQuit:
            if (callbacks_.on_quit) callbacks_.on_quit();
            return;
        default:
            break;
    }
}

// ===========================================================================
// Chord capture
// ===========================================================================

void ControlWindow::begin_chord_capture(HWND edit) {
    if (!(GetWindowLongPtrW(edit,GWL_STYLE)&WS_VISIBLE)) return;
    auto& s = *impl_;
    int index = -1;
    for (std::size_t i = 0; i < kHotkeyCount; ++i) {
        if (s.hk_edit[i] == edit) {
            index = static_cast<int>(i);
            break;
        }
    }
    if (index < 0) return;

    // The focus move comes first, and the arming after it. SetFocus() delivers
    // WM_KILLFOCUS *synchronously* to whatever had the keyboard -- and if that
    // was another chord field, its handler cancels the capture, which resets
    // chord_capture_index_ to -1. Arming before the move therefore left the new
    // field showing "press a key" while nothing was armed at all, so every key
    // after it was ignored: changing one hotkey and then clicking the next
    // field made the second one dead.
    SetFocus(edit);
    chord_capture_index_ = index;
    SetWindowTextW(edit, tr(Str::PressAKey));
    // Every chord the program owns has to stop being registered while the user
    // is typing one: RegisterHotKey consumes its own chords, so pressing the one
    // that is already taken -- which is exactly what someone reassigning a
    // hotkey does -- fired the action and the field never saw the key at all.
    if (callbacks_.on_chord_capture) callbacks_.on_chord_capture(true);
}

bool ControlWindow::is_armed_field(HWND edit) const noexcept {
    if (chord_capture_index_ < 0) return false;
    const auto& s = *impl_;
    return s.hk_edit[static_cast<std::size_t>(chord_capture_index_)] == edit;
}

void ControlWindow::cancel_chord_capture() {
    if (chord_capture_index_ < 0) return;
    chord_capture_index_ = -1;
    if (callbacks_.on_chord_capture) callbacks_.on_chord_capture(false);
    refresh_hotkey_labels();
}

void ControlWindow::handle_chord_key(UINT vk) {
    if (chord_capture_index_ < 0) return;
    if (vk == VK_ESCAPE || vk == VK_TAB) {
        cancel_chord_capture();
        return;
    }
    if (is_modifier_key(vk)) return;   // wait for the key the chord ends on

    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool win = ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) != 0;

    // Bare Backspace or Delete clears the binding to Unbound and releases its
    // global hotkey registration. With a modifier (e.g. Ctrl+Alt+Backspace) it
    // still binds normally.
    if (!ctrl && !alt && !shift && !win && (vk == VK_BACK || vk == VK_DELETE)) {
        std::array<HotkeyChord, kHotkeyCount> next = cfg_.hotkeys;
        const std::size_t index = static_cast<std::size_t>(chord_capture_index_);
        next[index] = HotkeyChord{};
        chord_capture_index_ = -1;
        if (callbacks_.on_chord_capture) callbacks_.on_chord_capture(false);
        if (callbacks_.on_hotkeys_changed) {
            callbacks_.on_hotkeys_changed(next);
        } else {
            cfg_.hotkeys = next;
            refresh_hotkey_labels();
        }
        return;
    }

    commit_captured_chord(vk);
}

void ControlWindow::handle_chord_mouse_button(UINT message, WPARAM wparam) {
    if (chord_capture_index_ < 0 || chord_warning_active_) return;

    // Mouse buttons can be bound directly. A single keyboard key is also
    // allowed; commit_captured_chord() warns before saving it.
    switch (message) {
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
            commit_captured_chord(VK_RBUTTON);
            return;
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
            commit_captured_chord(VK_MBUTTON);
            return;
        case WM_XBUTTONDOWN:
        case WM_XBUTTONDBLCLK:
            if (HIWORD(wparam) == XBUTTON1) {
                commit_captured_chord(VK_XBUTTON1);
            } else if (HIWORD(wparam) == XBUTTON2) {
                commit_captured_chord(VK_XBUTTON2);
            }
            return;
        default:
            return;
    }
}

bool ControlWindow::handle_capture_message(const MSG& msg) {
    if (!capturing_chord() || chord_warning_active() || !hwnd_ ||
        (msg.hwnd != hwnd_ && !IsChild(hwnd_, msg.hwnd))) return false;
    switch (msg.message) {
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
        case WM_XBUTTONDOWN:
        case WM_XBUTTONDBLCLK:
            handle_chord_mouse_button(msg.message, msg.wParam);
            return true;
        default:
            return false;
    }
}

void ControlWindow::commit_captured_chord(UINT vk) {
    if (chord_capture_index_ < 0 ||
        static_cast<std::size_t>(chord_capture_index_) >= kHotkeyCount) return;
    const auto index = static_cast<std::size_t>(chord_capture_index_);
    const auto target = static_cast<HotkeyAction>(index);
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool win = ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) != 0;

    HotkeyChord chord{};
    if (ctrl) chord.modifiers |= 0x0002;   // MOD_CONTROL
    if (alt) chord.modifiers |= 0x0001;    // MOD_ALT
    if (shift) chord.modifiers |= 0x0004;  // MOD_SHIFT
    if (win) chord.modifiers |= 0x0008;    // MOD_WIN
    chord.virtual_key = vk;

    if (cfg_.hotkeys[index] == chord) {
        cancel_chord_capture();
        return;
    }
    if (const auto other = find_hotkey_conflict(cfg_.hotkeys, target, chord)) {
        const auto chord_name = utf8_to_wide(describe_chord(chord));
        wchar_t message[768]{};
        std::swprintf(message, sizeof(message) / sizeof(message[0]),
                      tr(Str::HotkeyDuplicateWarning), chord_name.c_str(), tr(hotkey_label(*other)));
        chord_warning_active_ = true;
        const int answer = MessageBoxW(hwnd_, message, tr(Str::HotkeyDuplicateTitle),
                                      MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        chord_warning_active_ = false;
        if (chord_capture_index_ < 0) return;
        if (answer != IDYES) {
            cancel_chord_capture();
            return;
        }
    }
    if (hotkey_needs_conflict_warning(chord)) {
        chord_warning_active_ = true;
        const int answer = MessageBoxW(hwnd_, tr(Str::HotkeySingleKeyWarning),
                                       tr(Str::HotkeySingleKeyTitle),
                                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        chord_warning_active_ = false;
        if (chord_capture_index_ < 0) return;
        if (answer != IDYES) {
            cancel_chord_capture();
            return;
        }
    }

    std::array<HotkeyChord, kHotkeyCount> next = cfg_.hotkeys;
    if (!assign_hotkey_with_conflict_resolution(next, target, chord, true)) {
        cancel_chord_capture();
        return;
    }
    chord_capture_index_ = -1;

    // Registration comes back before the new table goes in, so the chords are
    // never left released if the rebind callback does nothing.
    if (callbacks_.on_chord_capture) callbacks_.on_chord_capture(false);
    if (callbacks_.on_hotkeys_changed) {
        callbacks_.on_hotkeys_changed(next);
    } else {
        cfg_.hotkeys = next;
        refresh_hotkey_labels();
    }
}

void ControlWindow::refresh_hotkey_labels() {
    auto& s = *impl_;
    for (std::size_t i = 0; i < kHotkeyCount; ++i) {
        if (!s.hk_edit[i]) continue;
        std::wstring text;
        if (chord_capture_index_ == static_cast<int>(i)) {
            text = tr(Str::PressAKey);
        } else if (chord_is_bound(cfg_.hotkeys[i])) {
            text = utf8_to_wide(describe_chord(cfg_.hotkeys[i]));
        } else {
            text = tr(Str::Unbound);
        }
        SetWindowTextW(s.hk_edit[i], text.c_str());
    }
}

void ControlWindow::refresh_preset_labels() {
    auto& s = *impl_;
    for (int i = 0; i < kPresetCount; ++i) {
        if (!s.preset[i]) continue;
        const double factor = q16_to_double(cfg_.presets[i]);
        wchar_t buf[32];
        if (factor == static_cast<double>(static_cast<long long>(factor))) {
            std::swprintf(buf, 32, L"%lldx", static_cast<long long>(factor));
        } else {
            std::swprintf(buf, 32, L"%.2gx", factor);
        }
        SetWindowTextW(s.preset[i], buf);
    }
}

void ControlWindow::refresh_filter_labels() {
    auto& s = *impl_;
    static const Str kNames[4] = {Str::FilterAuto, Str::FilterPoint, Str::FilterBilinear,
                                  Str::FilterBicubic};
    for (int i = 0; i < 4; ++i) set_text(s.filter[i], tr(kNames[i]));
}

void ControlWindow::write_factor_text() {
    auto& s = *impl_;
    if (!s.zoom_value) return;
    // Flagged so the EN_CHANGE this raises is not taken for the user typing.
    s.writing_factor = true;
    set_text(s.zoom_value, format_factor_text(cfg_.factor_q16).c_str());
    s.writing_factor = false;
}

void ControlWindow::write_preset_text(int index) {
    auto& s = *impl_;
    if (index < 0 || index >= kPresetCount || !s.preset_edit[index]) return;
    s.writing_factor = true;
    set_text(s.preset_edit[index], format_factor_text(cfg_.presets[index]).c_str());
    s.writing_factor = false;
}

void ControlWindow::commit_preset_edit(int index, bool rewrite) {
    auto& s = *impl_;
    if (index < 0 || index >= kPresetCount || !s.preset_edit[index]) return;
    wchar_t buf[64] = {};
    GetWindowTextW(s.preset_edit[index], buf, 64);
    Q16 parsed = cfg_.presets[index];
    const bool ok = parse_factor_text(buf, parsed);
    if (!ok) {
        // Nothing usable in the field: put the preset back, but only once the
        // user has finished with it, or the caret would be moved mid-number.
        if (rewrite) write_preset_text(index);
        return;
    }
    const Q16 previous = cfg_.presets[index];
    cfg_.presets[index] = parsed;
    if (rewrite) write_preset_text(index);
    if (cfg_.presets[index] != previous) {
        // Refreshed here rather than left to sync(): cfg_ was already updated
        // above, so the sync that follows sees no change and would leave the
        // button still showing the old value.
        refresh_preset_labels();
        if (callbacks_.on_presets_changed) callbacks_.on_presets_changed(cfg_.presets);
    }
}

void ControlWindow::refresh_factor_label() {
    auto& s = *impl_;
    // Never overwrite the box while it owns the keyboard: the window syncs
    // several times a second and would eat the number as it is typed.
    if (!s.factor_editing) write_factor_text();
    if (s.slider) {
        SendMessageW(s.slider, kMsgSliderSet,
                     static_cast<WPARAM>(slider_pos_from_q16(cfg_.factor_q16)), 0);
    }
}

void ControlWindow::commit_factor_edit(bool rewrite) {
    auto& s = *impl_;
    if (!s.zoom_value) return;

    wchar_t buf[64] = {};
    GetWindowTextW(s.zoom_value, buf, 64);
    Q16 applied = cfg_.factor_q16;
    const bool parsed = parse_factor_text(buf, applied);

    const Q16 previous = cfg_.factor_q16;
    if (parsed) cfg_.factor_q16 = applied;
    if (cfg_.factor_q16 != previous && callbacks_.on_factor_changed) {
        callbacks_.on_factor_changed(cfg_.factor_q16);
    }
    // Written after the callback, which round-trips through the app and pushes a
    // snapshot straight back through sync(); drawing the box first would leave
    // the last word to that round trip. Half-typed input is left alone until the
    // field is done with, so the caret is never moved mid-number.
    if (parsed || rewrite) write_factor_text();
    if (s.slider) {
        SendMessageW(s.slider, kMsgSliderSet,
                     static_cast<WPARAM>(slider_pos_from_q16(cfg_.factor_q16)), 0);
    }
}

void ControlWindow::apply_theme() {
    auto& s=*impl_;
    UiTheme effective=cfg_.ui_theme;
    if(effective==UiTheme::System) {
        DWORD light=1,size=sizeof(light);
        if(RegGetValueW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&size)!=ERROR_SUCCESS) light=1;
        effective=light?UiTheme::SwissLight:UiTheme::FluentDark;
    }
    ui::set_theme(effective);
    const auto& th=theme();
    for(HBRUSH* brush : {&s.card_brush,&s.field_brush,&s.page_brush}) {
        if(*brush) DeleteObject(*brush);
        *brush=nullptr;
    }
    s.card_brush=CreateSolidBrush(colour_ref(th.card));
    s.field_brush=CreateSolidBrush(colour_ref(th.field));
    s.page_brush=CreateSolidBrush(colour_ref(th.page_top));
    const BOOL dark=th.dark?TRUE:FALSE;
    // Attribute 20 is DWMWA_USE_IMMERSIVE_DARK_MODE on supported Windows 10/11.
    // Failure on older systems leaves a readable OS title bar without failing UI.
    DwmSetWindowAttribute(hwnd_,20,&dark,sizeof(dark));
    if(s.tooltip) {
        SendMessageW(s.tooltip,TTM_SETTIPBKCOLOR,colour_ref(th.card),0);
        SendMessageW(s.tooltip,TTM_SETTIPTEXTCOLOR,colour_ref(th.text),0);
    }
    RedrawWindow(hwnd_,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME);
}

void ControlWindow::refresh_drawer_labels() {
    auto& s=*impl_;
    wchar_t rate[32]{};
    if(cfg_.target_fps==kTargetFpsAuto) std::swprintf(rate,32,L"%ls",tr(Str::FpsFollowScreen));
    else std::swprintf(rate,32,L"%dfps",cfg_.target_fps);
    const Str filters[]={Str::FilterAuto,Str::FilterPoint,Str::FilterBilinear,Str::FilterBicubic};
    const Str colors[]={Str::ColorNormal,Str::ColorInvert,Str::ColorHighContrast};
    std::wstring advanced=s.advanced_open?L"▾ ":L"▸ ";
    advanced+=tr(Str::AdvancedDrawer);
    advanced+=L"\t";
    advanced+=tr(filters[static_cast<unsigned>(cfg_.scale_filter)<4?static_cast<unsigned>(cfg_.scale_filter):0]);
    advanced+=L" · "; advanced+=rate; advanced+=L" · ";
    advanced+=tr(colors[static_cast<unsigned>(cfg_.color_filter)<3?static_cast<unsigned>(cfg_.color_filter):0]);
    set_text(s.advanced_toggle,advanced.c_str());
    std::wstring hotkeys=s.hotkeys_open?L"▾ ":L"▸ ";
    hotkeys+=tr(Str::HotkeysDrawer); hotkeys+=L"\t"; hotkeys+=tr(Str::HotkeysShortHint);
    set_text(s.hotkeys_toggle,hotkeys.c_str());
}

void ControlWindow::toggle_drawer(bool hotkeys) {
    auto& s = *impl_;
    bool& open = hotkeys ? s.hotkeys_open : s.advanced_open;
    const auto& controls = hotkeys ? s.hotkey_controls : s.advanced_controls;
    const HWND toggle = hotkeys ? s.hotkeys_toggle : s.advanced_toggle;
    if (open) {
        cancel_chord_capture();
        for (HWND h : controls) if (GetFocus() == h) { SetFocus(toggle); break; }
    }
    open = !open;
    if (!open) {
        // Hide collapsed controls without painting before resizing the window.
        constexpr UINT kHideFlags =
            SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW;
        HDWP batch = BeginDeferWindowPos(static_cast<int>(controls.size()));
        for (HWND h : controls) {
            if (!h || !batch) break;
            batch = DeferWindowPos(batch, h, nullptr, 0, 0, 0, 0, kHideFlags);
        }
        if (!batch || !EndDeferWindowPos(batch)) {
            for (HWND h : controls) if (h) SetWindowPos(h, nullptr, 0, 0, 0, 0, kHideFlags);
        }
    }
    refresh_drawer_labels();
    refresh_tooltips();
    // Keep the window's WS_VISIBLE untouched (avoiding WM_SETREDRAW(FALSE) which
    // exposes unpainted DWM redirection pixels when resizing). layout_controls()
    // resizes with SWP_NOREDRAW, positions & shows newly opened controls in one
    // DeferWindowPos batch, and performs a single synchronous RDW_UPDATENOW pass.
    layout_controls(0, 0, true, true);
}

std::wstring ControlWindow::tooltip_text(HWND control) const {
    const int id=GetDlgCtrlID(control);
    if(id==kIdFollowCursor) return tr(Str::TipFollowCursor);
    if(id==kIdFollowFocus) return tr(Str::TipFollowFocus);
    if(id==kIdFloatingLens) return tr(Str::TipFloatingLens);
    if(id>=kIdWheelFirst && id<kIdWheelFirst+3) return tr(Str::TipWheelZoom);
    if(id==kIdWheelKeepSize) return tr(Str::TipWheelKeepSize);
    if(id==kIdEdgeDwellEnable || id==kIdEdgeDwellMs) return tr(Str::TipEdgeDwell);
    wchar_t text[512]{};
    if(id>=kIdSelectionSlotFirst && id<kIdSelectionSlotFirst+4) {
        const auto& slot=cfg_.selection_slots[id-kIdSelectionSlotFirst];
        std::swprintf(text,512,tr(Str::TipSlotFormat),id-kIdSelectionSlotFirst+1,
            width_of(slot.bounds_px),height_of(slot.bounds_px),slot.bounds_px.left,
            slot.bounds_px.top,tr(shape_label(slot.shape)));
    } else if(id>=kIdPresetEditFirst && id<kIdPresetEditFirst+4) {
        const int index=id-kIdPresetEditFirst;
        const auto& chord=cfg_.hotkeys[static_cast<int>(HotkeyAction::Preset1)+index];
        const auto shortcut=chord.virtual_key?utf8_to_wide(describe_chord(chord)):std::wstring(tr(Str::Unbound));
        std::swprintf(text,512,tr(Str::TipPresetFormat),index+1,shortcut.c_str());
    }
    return text;
}

void ControlWindow::refresh_tooltips() {
    // Callback text always uses the current config/language. Pop an already
    // visible tooltip so a language/slot change cannot leave stale text shown.
    if(impl_->tooltip) SendMessageW(impl_->tooltip,TTM_POP,0,0);
}

void ControlWindow::retranslate() {
    auto& s = *impl_;
    s.hk_label_w_dirty = true;
    SetWindowTextW(hwnd_, tr(Str::AppTitle));
    set_text(s.title, tr(Str::AppTitle));
    set_text(s.lang[0], tr(Str::LanguageChinese));
    set_text(s.lang[1], tr(Str::LanguageEnglish));
    set_text(s.zoom_caption, tr(Str::SectionZoom));
    set_text(s.preset_caption, tr(Str::PresetValues));
    set_text(s.theme_caption, tr(Str::UiThemeLabel));
    const Str theme_labels[]={Str::UiThemeSwiss,Str::UiThemeLight,Str::UiThemeDark,Str::UiThemeSystem};
    for(int i=0;i<4;++i) set_text(s.theme_btn[i],tr(theme_labels[i]));
    set_text(s.hotkeys_hint,tr(Str::HotkeyHint));
    refresh_drawer_labels();
    refresh_tooltips();
    set_text(s.shape_caption, tr(Str::SectionShape));
    set_text(s.out_caption, tr(Str::SectionWindow));
    set_text(s.hk_caption, tr(Str::SectionHotkeysView));
    set_text(s.hk_caption2, tr(Str::SectionHotkeysWindow));
    set_text(s.act_caption, tr(Str::SectionInteraction));
    set_text(s.rnd_caption, tr(Str::SectionRendering));
    set_text(s.startup_caption, tr(Str::SectionStartup));
    set_text(s.out_w_label, tr(Str::Width));
    set_text(s.out_h_label, tr(Str::Height));
    set_text(s.out_apply, tr(Str::Apply));
    set_text(s.out_fit, tr(Str::ZoomFit));
    set_text(s.out_keep, tr(Str::KeepAspect));
    set_text(s.corner_caption, tr(Str::CornerRadius));
    set_text(s.opacity_caption, tr(Str::Opacity));
    set_text(s.pass_through, tr(Str::PassThroughNow));
    refresh_pass_through_state();
    set_text(s.strict, tr(Str::StrictCompat));
    set_text(s.follow_cursor, tr(Str::FollowCursor));
    set_text(s.follow_focus, tr(Str::FollowFocus));
    set_text(s.floating_lens, tr(Str::FloatingLens));
    set_text(s.wheel_caption, tr(Str::WheelZoomLabel));
    set_text(s.wheel_btn[0], tr(Str::WheelZoomDirect));
    set_text(s.wheel_btn[1], tr(Str::WheelZoomCtrl));
    set_text(s.wheel_btn[2], tr(Str::WheelZoomOff));
    set_text(s.wheel_keep_size, tr(Str::WheelKeepWindowSize));
    set_text(s.dwell_check, tr(Str::EdgeDwell));
    set_text(s.dwell_unit, tr(Str::EdgeDwellUnit));
    set_text(s.filter_caption, tr(Str::Filter));
    set_text(s.fps_caption, tr(Str::TargetFps));
    set_text(s.fps_btn[0], tr(Str::FpsFollowScreen));
    set_text(s.cfilter_caption, tr(Str::ColorFilterLabel));
    set_text(s.cfilter_btn[0], tr(Str::ColorNormal));
    set_text(s.cfilter_btn[1], tr(Str::ColorInvert));
    set_text(s.cfilter_btn[2], tr(Str::ColorHighContrast));
    set_text(s.exclude, tr(Str::ExcludeCapture));
    set_text(s.border, tr(Str::ShowBorder));
    set_text(s.show_cursor, tr(Str::ShowCursor));
    set_text(s.scale_cursor, tr(Str::ScaleCursor));
    set_text(s.show_crosshair, tr(Str::ShowCrosshair));
    set_text(s.launch_startup, tr(Str::LaunchAtStartup));
    set_text(s.start_minimized, tr(Str::StartMinimized));
    set_text(s.close_to_tray, tr(Str::CloseToTray));
    set_text(s.start_pass_through, tr(Str::StartInPassThrough));
    set_text(s.pick, tr(Str::PickRegion));
    set_text(s.freeze_btn, tr(s.last_frozen ? Str::UnfreezeFrame : Str::FreezeFrame));
    set_text(s.copy_btn, tr(Str::CopyImage));
    set_text(s.save, tr(Str::SaveSettings));
    set_text(s.quit, tr(Str::Quit));
    set_text(s.restore, tr(Str::RestoreDefaults));
    set_text(s.save_selection, tr(Str::SaveSelection));
    // The start/stop button carries the state as well as the language, and sync()
    // only rewrites it when the state changes -- so a switch of language left it
    // in the one it was labelled in.
    set_text(s.startstop, tr(s.last_state == InteractionState::Off ? Str::StartMagnifier
                                                                   : Str::StopMagnifier));

    for (int i = 0; i < 4; ++i) set_text(s.shape[i], tr(shape_label(kShapeOrder[i])));
    for (std::size_t i = 0; i < kHotkeyCount; ++i) {
        set_text(s.hk_label[i], tr(hotkey_label(static_cast<HotkeyAction>(i))));
    }
    refresh_hotkey_labels();
    refresh_filter_labels();

    // The labels changed width, so the layout has to be recomputed from them.
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    layout_controls(rc.right > 0 ? static_cast<int>(rc.right) : s.content_width,
                    static_cast<int>(rc.bottom), false);
}

// ===========================================================================
// Public state
// ===========================================================================

HWND ControlWindow::hovered() const noexcept {
    return impl_ ? impl_->hover : nullptr;
}

void ControlWindow::set_hovered(HWND control) noexcept {
    if (impl_) {
        impl_->hover = control;
        InvalidateRect(hwnd_,nullptr,FALSE);
    }
}

void ControlWindow::show() {
    if (hwnd_) ShowWindow(hwnd_, SW_SHOWNORMAL);
}

void ControlWindow::hide() {
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
    if (impl_) {
        impl_->window_surface.reset();
        impl_->control_surface.reset();
    }
}

void ControlWindow::bring_to_front() {
    if (!hwnd_) return;
    ShowWindow(hwnd_, SW_RESTORE);
    SetForegroundWindow(hwnd_);
}

void ControlWindow::set_status(const std::string& status) {
    impl_->set_status_text(utf8_to_wide(status).c_str());
}

void ControlWindow::set_capture_state(const std::string& backend, bool fallback, bool suspended) {
    auto& s = *impl_;
    std::wstring text =
        backend.empty() ? std::wstring(tr(Str::CaptureDxgi)) : utf8_to_wide(backend);
    if (fallback) {
        text += L"  (";
        text += tr(Str::CaptureFallbackNote);
        text += L")";
    }
    if (suspended) {
        text += L"  [";
        text += tr(Str::StateSuspended);
        text += L"]";
    }
    s.set_status_text(text.c_str());
}

void ControlWindow::refresh_pass_through_state() {
    auto& s = *impl_;
    const bool active = s.last_state == InteractionState::PassThrough ||
                        s.last_state == InteractionState::EdgeArmed;
    button_set_checked(s.pass_through, active);
    set_text(s.pass_through_status, tr(s.last_state == InteractionState::EdgeArmed ?
        Str::PassThroughArmed : active ? Str::PassThroughActive : Str::PassThroughInactive));
    InvalidateRect(s.pass_through_status, nullptr, FALSE);
}

void ControlWindow::sync(const AppConfig& cfg, InteractionState state, const RenderStats& stats,
                         const RectPx& selection_px, const RectPx& output_px,
                         const std::string& status, const std::string& capture_backend,
                         bool capture_fallback, bool frozen) {
    if (!hwnd_) return;
    auto& s = *impl_;

    // This runs on every event and the zoom slider publishes one per tick, so
    // each widget is only touched when its value actually changed.
    const AppConfig previous = cfg_;
    const bool have_previous = s.have_synced;
    cfg_ = cfg;
    s.have_synced = true;
    if (!have_previous || previous.ui_theme!=cfg_.ui_theme) apply_theme();
    if (!have_previous || previous.scale_filter!=cfg_.scale_filter ||
        previous.target_fps!=cfg_.target_fps || previous.color_filter!=cfg_.color_filter ||
        previous.language!=cfg_.language) refresh_drawer_labels();
    if (!have_previous || previous.selection_slots!=cfg_.selection_slots ||
        previous.hotkeys!=cfg_.hotkeys || previous.language!=cfg_.language) refresh_tooltips();

    refresh_factor_label();

    if (!have_previous || previous.presets != cfg_.presets) {
        refresh_preset_labels();
        for (int i = 0; i < kPresetCount; ++i) {
            // Never over the field being typed into.
            if (i != s.preset_editing) write_preset_text(i);
        }
    }
    if (!have_previous || previous.selection_slot != cfg_.selection_slot) {
        for (int i = 0; i < kSelectionSlotCount; ++i) {
            button_set_checked(s.slot[i], i == cfg_.selection_slot);
        }
    }
    if (!have_previous || previous.hotkeys != cfg_.hotkeys) refresh_hotkey_labels();

    s.checks[kIdKeepAspect] = cfg_.keep_aspect_ratio;
    s.checks[kIdStrictCompat] = cfg_.strict_compat_mode;
    s.checks[kIdFollowCursor] = cfg_.follow_cursor;
    s.checks[kIdFollowFocus] = cfg_.follow_focus;
    s.checks[kIdWheelKeepSize] = cfg_.wheel_zoom_keep_window_size;
    s.checks[kIdFloatingLens] = cfg_.follow_cursor_floating;
    s.checks[kIdEdgeDwellEnable] = cfg_.edge_dwell_enabled;
    s.checks[kIdExcludeCapture] = cfg_.exclude_self_from_capture;
    s.checks[kIdShowBorder] = cfg_.show_border;
    s.checks[kIdShowCursor] = cfg_.show_cursor;
    s.checks[kIdScaleCursor] = cfg_.scale_cursor;
    s.checks[kIdShowCrosshair] = cfg_.show_crosshair;
    s.checks[kIdLaunchAtStartup] = cfg_.launch_at_startup;
    s.checks[kIdStartMinimized] = cfg_.start_minimized_to_tray;
    s.checks[kIdCloseToTray] = cfg_.close_to_tray;
    s.checks[kIdStartInPassThrough] = cfg_.start_in_pass_through;
    button_set_checked(s.out_keep, cfg_.keep_aspect_ratio);
    button_set_checked(s.strict, cfg_.strict_compat_mode);
    button_set_checked(s.follow_cursor, cfg_.follow_cursor);
    button_set_checked(s.follow_focus, cfg_.follow_focus);
    button_set_checked(s.wheel_keep_size, cfg_.wheel_zoom_keep_window_size);
    button_set_checked(s.floating_lens, cfg_.follow_cursor_floating);
    if (s.floating_lens) {
        const BOOL want_enabled = (cfg_.follow_cursor || cfg_.follow_focus) ? TRUE : FALSE;
        if (IsWindowEnabled(s.floating_lens) != want_enabled) {
            EnableWindow(s.floating_lens, want_enabled);
            InvalidateRect(s.floating_lens, nullptr, FALSE);
        }
    }
    button_set_checked(s.dwell_check, cfg_.edge_dwell_enabled);
    button_set_checked(s.exclude, cfg_.exclude_self_from_capture);
    button_set_checked(s.border, cfg_.show_border);
    button_set_checked(s.show_cursor, cfg_.show_cursor);
    button_set_checked(s.scale_cursor, cfg_.scale_cursor);
    if (s.scale_cursor) {
        const BOOL want_enabled = cfg_.show_cursor ? TRUE : FALSE;
        if (IsWindowEnabled(s.scale_cursor) != want_enabled) {
            EnableWindow(s.scale_cursor, want_enabled);
            InvalidateRect(s.scale_cursor, nullptr, FALSE);
        }
    }
    button_set_checked(s.show_crosshair, cfg_.show_crosshair);
    button_set_checked(s.launch_startup, cfg_.launch_at_startup);
    button_set_checked(s.start_minimized, cfg_.start_minimized_to_tray);
    button_set_checked(s.close_to_tray, cfg_.close_to_tray);
    button_set_checked(s.start_pass_through, cfg_.start_in_pass_through);

    // Corner radius slider is enabled only for RoundedRectangle.
    const int new_corner_max =
        std::max<int>(16, std::min(width_of(selection_px), height_of(selection_px)) / 2);
    if (new_corner_max != s.corner_max) {
        s.corner_max = new_corner_max;
        if (s.corner_slider) InvalidateRect(s.corner_slider, nullptr, FALSE);
    }
    if (s.corner_slider) {
        const BOOL want_corner =
            cfg_.selection_shape == SelectionShape::RoundedRectangle ? TRUE : FALSE;
        if (IsWindowEnabled(s.corner_slider) != want_corner) {
            EnableWindow(s.corner_slider, want_corner);
            InvalidateRect(s.corner_slider, nullptr, FALSE);
        }
        SendMessageW(s.corner_slider, kMsgSliderSet,
                     static_cast<WPARAM>(std::clamp<int>(cfg_.selection_corner_radius_px, 0,
                                                         s.corner_max)),
                     0);
    }
    if (!have_previous || previous.selection_corner_radius_px != cfg_.selection_corner_radius_px) {
        wchar_t cbuf[24];
        std::swprintf(cbuf, 24, L"%dpx", static_cast<int>(cfg_.selection_corner_radius_px));
        set_text(s.corner_value, cbuf);
    }

    if (s.opacity_slider) {
        SendMessageW(s.opacity_slider, kMsgSliderSet,
                     static_cast<WPARAM>(std::clamp(cfg_.window_opacity_pct, 20, 100)), 0);
    }
    if (!have_previous || previous.window_opacity_pct != cfg_.window_opacity_pct) {
        wchar_t obuf[24];
        std::swprintf(obuf, 24, L"%d%%", std::clamp(cfg_.window_opacity_pct, 20, 100));
        set_text(s.opacity_value, obuf);
    }

    if (!have_previous || previous.selection_shape != cfg_.selection_shape) {
        for (int i = 0; i < 4; ++i) InvalidateRect(s.shape[i], nullptr, FALSE);
    }
    if (!have_previous || previous.factor_q16 != cfg_.factor_q16 ||
        previous.presets != cfg_.presets) {
        for (int i = 0; i < kPresetCount; ++i) InvalidateRect(s.preset[i], nullptr, FALSE);
    }
    if (!have_previous || previous.scale_filter != cfg_.scale_filter) {
        for (int i = 0; i < 4; ++i) InvalidateRect(s.filter[i], nullptr, FALSE);
    }
    if (!have_previous || previous.target_fps != cfg_.target_fps) {
        for (int i = 0; i < 4; ++i) InvalidateRect(s.fps_btn[i], nullptr, FALSE);
    }
    if (!have_previous || previous.overlay_wheel_zoom != cfg_.overlay_wheel_zoom) {
        for (HWND button : s.wheel_btn) InvalidateRect(button, nullptr, FALSE);
    }
    if (!have_previous || previous.color_filter != cfg_.color_filter) {
        for (int i = 0; i < 3; ++i) InvalidateRect(s.cfilter_btn[i], nullptr, FALSE);
    }
    if (!have_previous || previous.language != cfg_.language) {
        InvalidateRect(s.lang[0], nullptr, FALSE);
        InvalidateRect(s.lang[1], nullptr, FALSE);
    }

    const int out_w = width_of(output_px);
    const int out_h = height_of(output_px);
    if (!have_previous || s.last_out_w != out_w) {
        s.last_out_w = out_w;
        set_text_int(s.out_w, out_w);
    }
    if (!have_previous || s.last_out_h != out_h) {
        s.last_out_h = out_h;
        set_text_int(s.out_h, out_h);
    }
    // The size slider reads the same number the boxes do, so the three controls
    // can never disagree about how big the window is.
    s.last_output = SizePx{out_w, out_h};
    s.desktop = SizePx{GetSystemMetrics(SM_CXVIRTUALSCREEN),
                       GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    if (s.out_size_slider) {
        SendMessageW(s.out_size_slider, kMsgSliderSet, static_cast<WPARAM>(out_w), 0);
    }
    if (!have_previous || previous.edge_dwell_ms != cfg_.edge_dwell_ms) {
        set_text_int(s.dwell_ms, cfg_.edge_dwell_ms);
    }

    if (!have_previous || s.last_state != state) {
        s.last_state = state;
        refresh_pass_through_state();
        set_text(s.startstop,
                 tr(state == InteractionState::Off ? Str::StartMagnifier : Str::StopMagnifier));
        EnableWindow(s.freeze_btn, state != InteractionState::Off);
        EnableWindow(s.copy_btn, state != InteractionState::Off);
        InvalidateRect(s.freeze_btn, nullptr, FALSE);
        InvalidateRect(s.copy_btn, nullptr, FALSE);
    }
    if (!have_previous || s.last_frozen != frozen) {
        s.last_frozen = frozen;
        set_text(s.freeze_btn, tr(frozen ? Str::UnfreezeFrame : Str::FreezeFrame));
        button_set_checked(s.freeze_btn, frozen);
    }

    // With the magnifier off the line has to say how to turn it on: the program
    // opens with no magnified window and no explanation of what to press, which
    // is the first thing a new user meets and the first place to conclude that
    // it does not work.
    wchar_t line[512];
    std::wstring tags;
    if (cfg_.follow_cursor) {
        tags += L" [";
        tags += tr(Str::StatusFollowCursor);
        tags += L"]";
    }
    if (frozen) {
        tags += L" [";
        tags += tr(Str::StatusFrozen);
        tags += L"]";
    }
    std::wstring hint;
    if (state==InteractionState::PassThrough || state==InteractionState::EdgeArmed) {
        const auto& chord=cfg_.hotkeys[static_cast<std::size_t>(HotkeyAction::TogglePassThrough)];
        if (chord.virtual_key) {
            wchar_t text[160]{};
            std::swprintf(text,160,tr(Str::StatusRecoverKey),utf8_to_wide(describe_chord(chord)).c_str());
            hint+=text;
        } else hint+=tr(Str::StatusRecoverUnbound);
        if (cfg_.edge_dwell_enabled) hint+=tr(Str::StatusRecoverEdge);
    }
    if (frozen) hint+=tr(Str::StatusFrozenHint);
    std::swprintf(line, 512, L"%ls%ls%ls\r\n%ls %dx%d @ (%d, %d)%ls   %ls %dx%d   %.0f fps   %ls: %ls%ls",
                  tr(state_label(state)),
                  state == InteractionState::Off ? tr(Str::StatusOffHint) : L"",
                  hint.c_str(),
                  tr(Str::StatusSelection), width_of(selection_px),
                  height_of(selection_px), selection_px.left, selection_px.top,
                  tags.c_str(),
                  tr(Str::StatusOutput), width_of(output_px), height_of(output_px),
                  stats.present_fps, tr(Str::StatusCapture),
                  capture_backend.empty() ? tr(Str::CaptureDxgi)
                                          : utf8_to_wide(capture_backend).c_str(),
                  capture_fallback ? tr(Str::CaptureGdi) : L"");

    if (!status.empty()) {
        std::wstring full = line;
        full += L"   -- ";
        full += utf8_to_wide(status);
        s.set_status_text(full.c_str());
        return;
    }
    s.set_status_text(line);
}

}  // namespace mag
