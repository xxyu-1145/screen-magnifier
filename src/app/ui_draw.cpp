// app/ui_draw.cpp — the GDI+ drawing layer.

#include "app/ui_draw.h"

#include <algorithm>
#include <cmath>

namespace mag::ui {
namespace {

// One family for text and one for symbols; resolved by asking GDI+ whether the
// family exists rather than assuming a Windows version has it.
Gdiplus::FontFamily* pick_family(const wchar_t* const* candidates, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        auto* family = new Gdiplus::FontFamily(candidates[i]);
        if (family->IsAvailable()) return family;
        delete family;
    }
    return nullptr;
}

UiTheme active_theme = UiTheme::SwissLight;

Theme build_theme(UiTheme which) {
    Theme t;
    // D-4 tokens: one skeleton, three palettes. No per-control theme branches.
    struct Palette {
        unsigned page, card, edge, accent, hover, on_accent, field, field_edge;
        unsigned text, muted, disabled, field_hover, toggle_off;
    };
    static constexpr Palette palettes[] = {
        {0xF6F5F3, 0xFFFFFF, 0xE4E4E7, 0x18181B, 0x27272A, 0xFFFFFF,
         0xF4F4F5, 0xE4E4E7, 0x18181B, 0x71717A, 0xA1A1AA, 0xEBEBED, 0xD4D4D8},
        {0xF3F5F8, 0xFFFFFF, 0xE5E7EB, 0x0067C0, 0x005A9E, 0xFFFFFF,
         0xF8FAFC, 0xD1D5DB, 0x111827, 0x6B7280, 0x9CA3AF, 0xEFF3F8, 0xCBD5E1},
        {0x1B1D22, 0x252830, 0x353945, 0x2563EB, 0x3B82F6, 0xFFFFFF,
         0x181A1F, 0x3B4252, 0xF3F4F6, 0x9CA3AF, 0x6B7280, 0x303541, 0x4B5262},
    };
    const auto& p = palettes[static_cast<unsigned>(which) < 3 ? static_cast<unsigned>(which) : 0];
    const auto c = [](unsigned rgb) { return Gdiplus::Color(0xFF000000u | rgb); };
    t.page_top = t.page_bottom = c(p.page);
    t.card = t.control = c(p.card);
    t.card_edge = t.separator = t.control_edge = c(p.edge);
    t.accent = c(p.accent);
    t.accent_dark = c(p.hover);
    t.on_accent = c(p.on_accent);
    t.field = c(p.field);
    t.field_edge = c(p.field_edge);
    t.text = c(p.text);
    t.text_muted = c(p.muted);
    t.text_disabled = c(p.disabled);
    t.accent_soft = t.field_hover = c(p.field_hover);
    t.toggle_off = c(p.toggle_off);
    t.dark = which == UiTheme::FluentDark;

    static const wchar_t* const kText[] = {L"Microsoft YaHei UI", L"Microsoft YaHei",
                                           L"Segoe UI", L"Tahoma"};
    static const wchar_t* const kSymbol[] = {L"Segoe UI Symbol", L"Segoe UI", L"Tahoma"};
    static auto* body = pick_family(kText, std::size(kText));
    static auto* symbols = pick_family(kSymbol, std::size(kSymbol));
    t.body_family = body;
    t.symbol_family = symbols;
    return t;
}

}  // namespace

GdiPlusScope::GdiPlusScope() {
    Gdiplus::GdiplusStartupInput input;
    started_ = Gdiplus::GdiplusStartup(&token_, &input, nullptr) == Gdiplus::Ok;
}

GdiPlusScope::~GdiPlusScope() {
    if (started_) Gdiplus::GdiplusShutdown(token_);
}

const Theme& theme() {
    static const Theme instances[] = {build_theme(UiTheme::SwissLight),
        build_theme(UiTheme::FluentLight), build_theme(UiTheme::FluentDark)};
    return instances[static_cast<unsigned>(active_theme)];
}

void set_theme(UiTheme effective) {
    active_theme = static_cast<unsigned>(effective) < 3 ? effective : UiTheme::SwissLight;
}

void round_rect_path(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r,
                     float radius) noexcept {
    const float max_radius = std::min(r.Width, r.Height) * 0.5f;
    const float rad = std::max(0.0f, std::min(radius, max_radius));
    if (rad <= 0.01f) {
        path.AddRectangle(r);
        return;
    }
    const float d = rad * 2.0f;
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.GetRight() - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.GetBottom() - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void fill_round(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                const Gdiplus::Color& colour) {
    Gdiplus::GraphicsPath path;
    round_rect_path(path, r, radius);
    Gdiplus::SolidBrush brush(colour);
    g.FillPath(&brush, &path);
}

void fill_round_vertical(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                         const Gdiplus::Color& top, const Gdiplus::Color& bottom) {
    Gdiplus::GraphicsPath path;
    round_rect_path(path, r, radius);
    Gdiplus::LinearGradientBrush brush(r, top, bottom, 90.0f);
    g.FillPath(&brush, &path);
}

void stroke_round(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                  const Gdiplus::Color& colour, float width) {
    Gdiplus::GraphicsPath path;
    round_rect_path(path, r, radius);
    Gdiplus::Pen pen(colour, width);
    g.DrawPath(&pen, &path);
}

void drop_shadow(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float spread,
                 BYTE alpha) {
    // Concentric rings of decreasing alpha. A real Gaussian blur would need an
    // offscreen bitmap and a convolution; this reads the same at these sizes.
    const int steps = 4;
    for (int i = steps; i >= 1; --i) {
        const float grow = spread * static_cast<float>(i) / static_cast<float>(steps);
        const BYTE a = static_cast<BYTE>(
            alpha * (1.0f - static_cast<float>(i) / static_cast<float>(steps + 1)) / steps * 2.4f);
        if (a == 0) continue;
        const Gdiplus::RectF ring{r.X - grow, r.Y - grow + 1.0f, r.Width + 2 * grow,
                                  r.Height + 2 * grow};
        Gdiplus::GraphicsPath path;
        round_rect_path(path, ring, radius + grow);
        Gdiplus::SolidBrush brush(Gdiplus::Color(a, 0x1B, 0x24, 0x38));
        g.FillPath(&brush, &path);
    }
}

void draw_text(Gdiplus::Graphics& g, const wchar_t* text, const Gdiplus::RectF& r,
               Gdiplus::Font& font, const Gdiplus::Color& colour, unsigned flags) {
    Gdiplus::StringFormat format;
    format.SetFormatFlags((flags & TextWrap) ? 0 : Gdiplus::StringFormatFlagsNoWrap);
    format.SetTrimming((flags & TextEllipsis) ? Gdiplus::StringTrimmingEllipsisCharacter
                                             : Gdiplus::StringTrimmingNone);
    format.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);

    if (flags & TextCenter) {
        format.SetAlignment(Gdiplus::StringAlignmentCenter);
    } else if (flags & TextRight) {
        format.SetAlignment(Gdiplus::StringAlignmentFar);
    } else {
        format.SetAlignment(Gdiplus::StringAlignmentNear);
    }
    if (flags & TextVCenter) {
        format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    } else {
        format.SetLineAlignment(Gdiplus::StringAlignmentNear);
    }

    Gdiplus::SolidBrush brush(colour);
    g.DrawString(text, -1, &font, r, &format, &brush);
}

void draw_check(Gdiplus::Graphics& g, const Gdiplus::RectF& box, const Gdiplus::Color& colour,
                float width) {
    Gdiplus::Pen pen(colour, width);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::PointF points[3] = {
        {box.X + box.Width * 0.22f, box.Y + box.Height * 0.52f},
        {box.X + box.Width * 0.42f, box.Y + box.Height * 0.72f},
        {box.X + box.Width * 0.80f, box.Y + box.Height * 0.28f},
    };
    g.DrawLines(&pen, points, 3);
}

Gdiplus::SizeF measure(Gdiplus::Graphics& g, const wchar_t* text, Gdiplus::Font& font) {
    Gdiplus::RectF bounds;
    g.MeasureString(text, -1, &font, Gdiplus::PointF(0.0f, 0.0f), &bounds);
    return Gdiplus::SizeF(bounds.Width, bounds.Height);
}

}  // namespace mag::ui
