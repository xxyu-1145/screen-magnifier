// core/types.h — fundamental value types.
//
// Contract (design doc §4 "全局技术约束"):
//   * Every coordinate, size, offset and rect bound is a physical-pixel int32.
//   * Rectangles are left-closed / right-open: [left, right) x [top, bottom).
//   * Magnification is a Q16.16 fixed-point integer, never a float.
//   * Nothing in core/ may include a Windows header.
#pragma once

#include <cstdint>
#include <algorithm>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace mag {

using Px = std::int32_t;

// Q16.16 fixed point. kOne == 1.0x exactly, so 2x is exactly kOne * 2.
using Q16 = std::uint32_t;
inline constexpr Q16 kQ16One = 65536u;
inline constexpr Q16 kFactorMin = 65536u;    // 1.0x
inline constexpr Q16 kFactorMax = 655360u;   // 10.0x

// Minimum edge length of the output window, per design doc §5.4.
inline constexpr Px kMinOutputEdgePx = 120;

struct PointPx {
    Px x{0};
    Px y{0};

    friend constexpr bool operator==(const PointPx&, const PointPx&) = default;
};

struct SizePx {
    Px width{0};
    Px height{0};

    friend constexpr bool operator==(const SizePx&, const SizePx&) = default;
};

// Half-open in both axes: right is one past the last column, bottom one past
// the last row. width() == right - left without a +1.
struct RectPx {
    Px left{0};
    Px top{0};
    Px right{0};
    Px bottom{0};

    friend constexpr bool operator==(const RectPx&, const RectPx&) = default;
    friend constexpr bool operator!=(const RectPx&, const RectPx&) = default;
};

constexpr Px width_of(const RectPx& r) noexcept { return r.right - r.left; }
constexpr Px height_of(const RectPx& r) noexcept { return r.bottom - r.top; }
constexpr bool is_empty(const RectPx& r) noexcept {
    return r.right <= r.left || r.bottom <= r.top;
}
constexpr Px area_of(const RectPx& r) noexcept {
    return is_empty(r) ? 0 : width_of(r) * height_of(r);
}
constexpr SizePx size_of(const RectPx& r) noexcept {
    return SizePx{width_of(r), height_of(r)};
}

// Forces left <= right and top <= bottom without moving any edge value.
constexpr RectPx normalize(const RectPx& r) noexcept {
    RectPx out = r;
    if (out.left > out.right) {
        const Px t = out.left;
        out.left = out.right;
        out.right = t;
    }
    if (out.top > out.bottom) {
        const Px t = out.top;
        out.top = out.bottom;
        out.bottom = t;
    }
    return out;
}

// Rect built from two opposite corners in any order.
constexpr RectPx rect_from_corners(PointPx a, PointPx b) noexcept {
    return normalize(RectPx{a.x, a.y, b.x, b.y});
}

constexpr bool contains(const RectPx& r, PointPx p) noexcept {
    return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom;
}

// Empty when the rectangles only touch.
constexpr RectPx intersect(const RectPx& a, const RectPx& b) noexcept {
    RectPx out;
    out.left = a.left > b.left ? a.left : b.left;
    out.top = a.top > b.top ? a.top : b.top;
    out.right = a.right < b.right ? a.right : b.right;
    out.bottom = a.bottom < b.bottom ? a.bottom : b.bottom;
    if (out.right < out.left) out.right = out.left;
    if (out.bottom < out.top) out.bottom = out.top;
    return out;
}

constexpr bool intersects(const RectPx& a, const RectPx& b) noexcept {
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

// Smallest rectangle containing both.
constexpr RectPx unite(const RectPx& a, const RectPx& b) noexcept {
    if (is_empty(a)) return b;
    if (is_empty(b)) return a;
    RectPx out;
    out.left = a.left < b.left ? a.left : b.left;
    out.top = a.top < b.top ? a.top : b.top;
    out.right = a.right > b.right ? a.right : b.right;
    out.bottom = a.bottom > b.bottom ? a.bottom : b.bottom;
    return out;
}

// Slides r back inside bounds without resizing; a rect larger than bounds is
// aligned to the origin edge so the result stays as visible as possible.
constexpr RectPx clamp_into(const RectPx& r, const RectPx& bounds) noexcept {
    RectPx out = r;
    const Px w = width_of(out);
    const Px h = height_of(out);
    const Px bound_w = width_of(bounds);
    const Px bound_h = height_of(bounds);

    if (w >= bound_w) {
        out.left = bounds.left;
    } else if (out.left < bounds.left) {
        out.left = bounds.left;
    } else if (out.right > bounds.right) {
        out.left = bounds.right - w;
    }
    if (h >= bound_h) {
        out.top = bounds.top;
    } else if (out.top < bounds.top) {
        out.top = bounds.top;
    } else if (out.bottom > bounds.bottom) {
        out.top = bounds.bottom - h;
    }
    out.right = out.left + w;
    out.bottom = out.top + h;
    return out;
}

// Ensures a rectangle sits on at least one physical monitor in a potentially
// non-rectangular multi-monitor layout (e.g. mixed resolutions / vertical
// offsets that create dead zones inside virtual_desktop_px).
//
// Cross-monitor rectangles are preserved whenever their visible overlap across
// the monitor set meets `min_visible_edge_px` in both axes and area. Otherwise
// the rectangle is slid intact onto the nearest monitor (Chebyshev distance
// from the rectangle's centre) so it can never be stranded in a dead zone.
constexpr RectPx ensure_rect_on_monitors(const RectPx& r, std::span<const RectPx> monitors,
                                         Px min_visible_edge_px = 1) noexcept {
    const RectPx rect = normalize(r);
    if (is_empty(rect) || monitors.empty()) return rect;

    const Px w = width_of(rect);
    const Px h = height_of(rect);
    const Px edge = min_visible_edge_px < 1 ? 1 : min_visible_edge_px;
    const Px need_w = w < edge ? w : edge;
    const Px need_h = h < edge ? h : edge;
    const std::int64_t need_area =
        static_cast<std::int64_t>(need_w) * static_cast<std::int64_t>(need_h);

    RectPx visible_box{};
    std::int64_t visible_area = 0;
    for (const RectPx& raw : monitors) {
        const RectPx m = normalize(raw);
        if (is_empty(m)) continue;
        const RectPx over = intersect(rect, m);
        if (is_empty(over)) continue;
        visible_box = unite(visible_box, over);
        visible_area += static_cast<std::int64_t>(width_of(over)) *
                        static_cast<std::int64_t>(height_of(over));
    }
    if (visible_area >= need_area && !is_empty(visible_box) &&
        width_of(visible_box) >= need_w && height_of(visible_box) >= need_h) {
        return rect;
    }

    const PointPx center{rect.left + w / 2, rect.top + h / 2};
    const auto axis_gap = [](Px lo, Px hi, Px v) noexcept -> std::int64_t {
        const std::int64_t lo64 = lo;
        const std::int64_t hi64 = hi;
        const std::int64_t v64 = v;
        if (v64 < lo64) return lo64 - v64;
        const std::int64_t last = hi64 - 1;
        return v64 > last ? v64 - last : 0;
    };

    const RectPx* best = nullptr;
    std::int64_t best_gap = 0;
    for (const RectPx& raw : monitors) {
        if (is_empty(normalize(raw))) continue;
        const RectPx m = normalize(raw);
        const std::int64_t dx = axis_gap(m.left, m.right, center.x);
        const std::int64_t dy = axis_gap(m.top, m.bottom, center.y);
        const std::int64_t gap = dx > dy ? dx : dy;
        if (best == nullptr || gap < best_gap) {
            best = &raw;
            best_gap = gap;
        }
    }
    if (best == nullptr) return rect;
    return clamp_into(rect, normalize(*best));
}

// Resolve each drag from its original screen displacement, retaining subpixel
// motion without cumulative integer rounding. Grab right -> sample left.
constexpr PointPx source_pan_delta(PointPx drag, Q16 factor) noexcept {
    const std::int64_t d = factor ? factor : kQ16One;
    const auto axis = [d](Px v) -> Px {
        const std::int64_t n = -static_cast<std::int64_t>(v) * kQ16One;
        const std::int64_t r = n >= 0 ? (n + d/2)/d : -((-n + d/2)/d);
        return static_cast<Px>(std::clamp<std::int64_t>(r, INT32_MIN, INT32_MAX));
    };
    return {axis(drag.x), axis(drag.y)};
}

inline RectPx pan_source_rect(RectPx origin, PointPx drag, Q16 factor,
                               std::span<const RectPx> monitors) noexcept {
    const PointPx delta = source_pan_delta(drag, factor);
    const Px w = width_of(origin), h = height_of(origin);
    const Px l = static_cast<Px>(std::clamp<std::int64_t>(
        static_cast<std::int64_t>(origin.left) + delta.x, INT32_MIN, static_cast<std::int64_t>(INT32_MAX)-w));
    const Px t = static_cast<Px>(std::clamp<std::int64_t>(
        static_cast<std::int64_t>(origin.top) + delta.y, INT32_MIN, static_cast<std::int64_t>(INT32_MAX)-h));
    return ensure_rect_on_monitors({l, t, l+w, t+h}, monitors, std::max(w, h));
}

struct OutputRectPx {
    std::uint32_t id{0};
    RectPx rect_px{};

    friend constexpr bool operator==(const OutputRectPx&, const OutputRectPx&) = default;
};

// Returns the output IDs from `outputs` whose desktop rectangles intersect
// `region_px`. Used by Freeze Frame to verify that every monitor covering the
// magnified region is captured before locking the frozen snapshot.
inline std::vector<std::uint32_t> required_outputs_for_region(
    RectPx region_px, const std::vector<OutputRectPx>& outputs) {
    std::vector<std::uint32_t> required;
    const RectPx region = normalize(region_px);
    if (is_empty(region)) return required;
    for (const auto& out : outputs) {
        if (!is_empty(intersect(region, normalize(out.rect_px)))) {
            required.push_back(out.id);
        }
    }
    return required;
}

// Builds a rectangle of `size` centred on `center`, using int64 arithmetic so
// negative multi-monitor coordinates or extreme values cannot overflow Px.
constexpr RectPx center_rect_on(SizePx size, PointPx center) noexcept {
    const Px w = size.width > 0 ? size.width : 0;
    const Px h = size.height > 0 ? size.height : 0;
    constexpr std::int64_t kLo = -2147483647LL - 1LL;
    constexpr std::int64_t kHi = 2147483647LL;
    const auto clamp_px = [](std::int64_t v) noexcept -> Px {
        return static_cast<Px>(v < kLo ? kLo : (v > kHi ? kHi : v));
    };
    const std::int64_t left = static_cast<std::int64_t>(center.x) - static_cast<std::int64_t>(w) / 2;
    const std::int64_t top = static_cast<std::int64_t>(center.y) - static_cast<std::int64_t>(h) / 2;
    const Px l = clamp_px(left);
    const Px t = clamp_px(top);
    return RectPx{l, t, clamp_px(static_cast<std::int64_t>(l) + w),
                  clamp_px(static_cast<std::int64_t>(t) + h)};
}

// Integer-only resize of every edge by a delta, then normalize.
// handle uses the ResizeHandle bit values below so callers can pass a mask.
enum class SelectionShape { Rectangle, Circle, Ellipse, RoundedRectangle };

enum class ResizeHandle : std::uint32_t {
    None = 0,
    Left = 1u << 0,
    Top = 1u << 1,
    Right = 1u << 2,
    Bottom = 1u << 3,
    TopLeft = Left | Top,
    TopRight = Right | Top,
    BottomLeft = Left | Bottom,
    BottomRight = Right | Bottom,
    Move = 1u << 4,
};

constexpr std::uint32_t handle_bits(ResizeHandle h) noexcept {
    return static_cast<std::uint32_t>(h);
}
constexpr bool handle_has(ResizeHandle h, ResizeHandle part) noexcept {
    return (handle_bits(h) & handle_bits(part)) != 0;
}
constexpr bool is_move_handle(ResizeHandle h) noexcept {
    return handle_bits(h) == handle_bits(ResizeHandle::Move);
}

enum class InteractionState { Off, Interactive, PassThrough, EdgeArmed, Suspended };

constexpr const char* to_string(InteractionState s) noexcept {
    switch (s) {
        case InteractionState::Off: return "Off";
        case InteractionState::Interactive: return "Interactive";
        case InteractionState::PassThrough: return "PassThrough";
        case InteractionState::EdgeArmed: return "EdgeArmed";
        case InteractionState::Suspended: return "Suspended";
    }
    return "?";
}

constexpr const char* to_string(SelectionShape s) noexcept {
    switch (s) {
        case SelectionShape::Rectangle: return "Rectangle";
        case SelectionShape::Circle: return "Circle";
        case SelectionShape::Ellipse: return "Ellipse";
        case SelectionShape::RoundedRectangle: return "RoundedRectangle";
    }
    return "?";
}

struct SelectionConfig {
    RectPx bounds_px{};
    SelectionShape shape{SelectionShape::Rectangle};
    // Clamped to [0, min(width,height)/2] by every mutation path.
    Px corner_radius_px{0};

    friend constexpr bool operator==(const SelectionConfig&, const SelectionConfig&) = default;
};

// Derives a transient cursor-centred selection for Follow Cursor (Lens) mode
// without mutating the user's stored fixed selection or saved slots.
constexpr SelectionConfig follow_cursor_selection(const SelectionConfig& base,
                                                  PointPx cursor_px) noexcept {
    SelectionConfig out = base;
    out.bounds_px = center_rect_on(size_of(normalize(base.bounds_px)), cursor_px);
    return out;
}

// Computes the output-window rectangle for Floating Lens mode so the window
// tracks near `cursor_px` without covering the pointer. Prefers bottom-right of
// the cursor, flips horizontally/vertically when close to the monitor work-area
// edges, and clamps intact inside `work_rect_px` (supports negative multi-screen
// coordinates without int32 overflow).
constexpr RectPx compute_floating_lens_rect(PointPx cursor_px, SizePx window_size_px,
                                            RectPx work_rect_px, Px offset_px) noexcept {
    const RectPx work = normalize(work_rect_px);
    const Px w = window_size_px.width > 0 ? window_size_px.width : 0;
    const Px h = window_size_px.height > 0 ? window_size_px.height : 0;
    if (w <= 0 || h <= 0 || is_empty(work)) {
        return RectPx{cursor_px.x, cursor_px.y, cursor_px.x + w, cursor_px.y + h};
    }
    const std::int64_t off = offset_px > 0 ? static_cast<std::int64_t>(offset_px) : 0;
    const std::int64_t cx = cursor_px.x;
    const std::int64_t cy = cursor_px.y;
    const std::int64_t w64 = w;
    const std::int64_t h64 = h;

    std::int64_t left = cx + off;
    if (left + w64 > work.right) {
        const std::int64_t alt_left = cx - off - w64;
        // Flip to the left side when it fits cleanly or leaves less overflow
        // than staying on the right.
        const std::int64_t right_over = (left + w64) - work.right;
        const std::int64_t left_over = alt_left < work.left ? (work.left - alt_left) : 0;
        if (left_over <= right_over) left = alt_left;
    }

    std::int64_t top = cy + off;
    if (top + h64 > work.bottom) {
        const std::int64_t alt_top = cy - off - h64;
        const std::int64_t bottom_over = (top + h64) - work.bottom;
        const std::int64_t top_over = alt_top < work.top ? (work.top - alt_top) : 0;
        if (top_over <= bottom_over) top = alt_top;
    }

    constexpr std::int64_t kLo = -2147483647LL - 1LL;
    constexpr std::int64_t kHi = 2147483647LL;
    const auto clamp_px = [](std::int64_t v) noexcept -> Px {
        return static_cast<Px>(v < kLo ? kLo : (v > kHi ? kHi : v));
    };
    const Px l = clamp_px(left);
    const Px t = clamp_px(top);
    const RectPx candidate{l, t, clamp_px(static_cast<std::int64_t>(l) + w64),
                           clamp_px(static_cast<std::int64_t>(t) + h64)};
    return clamp_into(candidate, work);
}

// Docks the Floating Lens around a parked cursor for edge-dwell recovery.
// Unlike compute_floating_lens_rect(), this must contain the pointer so a
// click at the recovery point is delivered to the window (Win32 rects are
// half-open). Clamping keeps the window in the active monitor work area.
constexpr RectPx compute_floating_lens_docked_rect(PointPx cursor_px, SizePx window_size_px,
                                                    RectPx work_rect_px) noexcept {
    const RectPx centred = center_rect_on(window_size_px, cursor_px);
    const RectPx work = normalize(work_rect_px);
    return is_empty(work) ? centred : clamp_into(centred, work);
}

// Maps a system cursor at `cursor_screen_px` (with hotspot `hotspot_px` inside
// a `cursor_size_px` bitmap) into client-space destination pixels of the
// magnifier window.
//
// When `scale_with_zoom` is true, the cursor scales 1:1 with the magnified
// desktop pixels. When false, the cursor keeps its native pixel size with its
// hotspot aligned to the centre of the magnified desktop pixel under it.
// Returns an empty rect when the cursor is outside the visible source region.
constexpr RectPx compute_cursor_dest_rect(PointPx cursor_screen_px, PointPx hotspot_px,
                                          SizePx cursor_size_px, RectPx visible_src_px,
                                          RectPx dest_px, bool scale_with_zoom) noexcept {
    const RectPx src = normalize(visible_src_px);
    const RectPx dst = normalize(dest_px);
    const Px src_w = width_of(src);
    const Px src_h = height_of(src);
    const Px dst_w = width_of(dst);
    const Px dst_h = height_of(dst);
    if (src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) return RectPx{};
    if (cursor_size_px.width <= 0 || cursor_size_px.height <= 0) return RectPx{};

    const auto map_edge_i64 = [](std::int64_t v, Px src0, Px src_span, Px dst0,
                                 Px dst_span) noexcept -> Px {
        const std::int64_t num = (v - static_cast<std::int64_t>(src0)) *
                                 static_cast<std::int64_t>(dst_span);
        const std::int64_t half = static_cast<std::int64_t>(src_span) / 2;
        const std::int64_t rounded = num >= 0 ? (num + half) / src_span : (num - half) / src_span;
        return dst0 + static_cast<Px>(rounded);
    };

    if (scale_with_zoom) {
        const std::int64_t cur_l = static_cast<std::int64_t>(cursor_screen_px.x) - hotspot_px.x;
        const std::int64_t cur_t = static_cast<std::int64_t>(cursor_screen_px.y) - hotspot_px.y;
        const std::int64_t cur_r = cur_l + cursor_size_px.width;
        const std::int64_t cur_b = cur_t + cursor_size_px.height;
        if (cur_r <= src.left || cur_l >= src.right || cur_b <= src.top || cur_t >= src.bottom) {
            return RectPx{};
        }
        return RectPx{
            map_edge_i64(cur_l, src.left, src_w, dst.left, dst_w),
            map_edge_i64(cur_t, src.top, src_h, dst.top, dst_h),
            map_edge_i64(cur_r, src.left, src_w, dst.left, dst_w),
            map_edge_i64(cur_b, src.top, src_h, dst.top, dst_h),
        };
    }

    if (!contains(src, cursor_screen_px)) return RectPx{};
    const std::int64_t hot_x =
        dst.left + ((2 * (static_cast<std::int64_t>(cursor_screen_px.x) - src.left) + 1) * dst_w) /
                       (2 * static_cast<std::int64_t>(src_w));
    const std::int64_t hot_y =
        dst.top + ((2 * (static_cast<std::int64_t>(cursor_screen_px.y) - src.top) + 1) * dst_h) /
                      (2 * static_cast<std::int64_t>(src_h));
    const Px dst_l = static_cast<Px>(hot_x - hotspot_px.x);
    const Px dst_t = static_cast<Px>(hot_y - hotspot_px.y);
    return RectPx{dst_l, dst_t, dst_l + cursor_size_px.width, dst_t + cursor_size_px.height};
}

struct MagnificationConfig {
    Q16 factor_q16{kQ16One};
    SizePx output_size_px{320, 240};
    // Keeps the window's proportions when the size slider is dragged. The scale
    // itself is always the factor -- see compute_viewport() -- so this no longer
    // decides how the source is fitted.
    bool keep_aspect_ratio{true};

    friend constexpr bool operator==(const MagnificationConfig&, const MagnificationConfig&) = default;
};

struct RenderSnapshot {
    SelectionConfig selection{};
    MagnificationConfig magnification{};
    InteractionState interaction_state{InteractionState::Off};
    std::uint64_t revision{0};

    friend constexpr bool operator==(const RenderSnapshot&, const RenderSnapshot&) = default;
};

// ---------------------------------------------------------------------------
// Fixed-point helpers. All integer math; no float ever touches a coordinate.
// ---------------------------------------------------------------------------

// Exact for every value in the supported range; used for display and presets.
constexpr double q16_to_double(Q16 q) noexcept {
    return static_cast<double>(q) / 65536.0;
}

// Nearest Q16.16 for a decimal factor, e.g. 2.5 -> 163840.
constexpr Q16 q16_from_double(double v) noexcept {
    return static_cast<Q16>(v * 65536.0 + 0.5);
}

// Multiplies a pixel count by a Q16.16 factor with round-half-up, using int64
// so a 20x factor times a 16384-px edge cannot overflow.
constexpr Px scale_px(Px value, Q16 factor) noexcept {
    const std::int64_t prod = static_cast<std::int64_t>(value) * static_cast<std::int64_t>(factor);
    return static_cast<Px>((prod + 32768) / 65536);
}

// ---------------------------------------------------------------------------
// Exceptions (design doc §5.1). These are part of the contract: boundary layers
// convert them to error events but must not swallow them.
// ---------------------------------------------------------------------------

struct CaptureUnavailable : std::runtime_error {
    using std::runtime_error::runtime_error;
};
struct DeviceRemoved : std::runtime_error {
    using std::runtime_error::runtime_error;
};
struct RenderInitError : std::runtime_error {
    using std::runtime_error::runtime_error;
};
struct TopologyQueryError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

enum class RenderExitReason { StopRequested, DeviceRemoved, FatalError };

}  // namespace mag
