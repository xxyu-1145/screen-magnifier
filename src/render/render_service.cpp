// render/render_service.cpp — D3D11 + DirectComposition presentation.
//
// Pipeline per frame: for every monitor that intersects the visible part of
// the source region, draw one quad that maps that monitor's sub-rectangle onto
// the right place in the output window, sampling that monitor's captured
// texture. The pixel shader then applies the selection mask and writes
// premultiplied alpha, which DirectComposition blends over the desktop.
//
// Drawing one quad per monitor (rather than one quad for the window) is what
// makes a selection that spans several screens work without any CPU-side
// stitching: each screen contributes its own tile, and the tiles abut exactly
// because adjacent edges are derived from the same integer source coordinate.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "render/render_service.h"

#include <dcomp.h>
#include <dxgi1_2.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

#include "core/hit_test.h"
#include "core/magnification_controller.h"


#include <cstdio>
namespace mag {

// Older Windows SDK headers predate this value; the OS itself has supported it
// since Windows 10 2004 and returns an error on anything earlier.
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

// ---------------------------------------------------------------------------
// Runtime shader compilation.
//
// The zig toolchain ships no d3dcompiler import library, and d3dcompiler_47.dll
// is present on every Windows 10/11 system, so resolve the entry point at
// runtime instead of linking it.
// ---------------------------------------------------------------------------

namespace {

using D3DCompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const void*, void*, LPCSTR, LPCSTR,
                                      UINT, UINT, ID3DBlob**, ID3DBlob**);

D3DCompileFn g_d3d_compile = nullptr;

}  // namespace

bool load_d3dcompiler() noexcept {
    if (g_d3d_compile) return true;
    HMODULE mod = ::LoadLibraryW(L"d3dcompiler_47.dll");
    if (!mod) mod = ::LoadLibraryW(L"d3dcompiler.dll");
    if (!mod) return false;
    g_d3d_compile = reinterpret_cast<D3DCompileFn>(::GetProcAddress(mod, "D3DCompile"));
    if (!g_d3d_compile) {
        ::FreeLibrary(mod);
        return false;
    }
    return true;
}

namespace shaders {

// Shape type ids shared with the C++ side.
constexpr float kShapeRectangle = 0.0f;
constexpr float kShapeCircle = 1.0f;
constexpr float kShapeEllipse = 2.0f;
constexpr float kShapeRounded = 3.0f;

const char* magnifier_hlsl() noexcept {
    return R"HLSL(
// b0: geometry for a single monitor tile plus the global mask description.
cbuffer Params : register(b0)
{
    float4 dest_rect;     // tile destination in client pixels: l, t, r, b
    // UV of the tile's top-left corner (xy) and its change per destination
    // pixel in x (zw). A rotated display makes u advance with the destination's
    // y, which a single min/max UV rectangle cannot express.
    float4 uv_origin;
    float4 uv_dy;         // change in UV per destination pixel in y (xy)
    float4 mask_rect;     // mask (shape bounds) in client pixels: l, t, r, b
    float4 shape_params;  // x=shape id, y=corner radius px, z=border px, w=bicubic flag
    float4 viewport_size; // x=client width, y=client height
    float4 style;         // rgb=border colour, a=border enabled
    float4 effects;       // x=opacity (0.2..1.0), y=color filter (0/1/2), z=crosshair (0/1), w=unused
};

Texture2D    g_source : register(t0);
SamplerState g_sampler : register(s0);

struct VSOut
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

// A single quad expanded from SV_VertexID, so no vertex buffer is needed.
VSOut VS(uint id : SV_VertexID)
{
    float2 corner = float2((float)(id & 1u), (float)((id >> 1u) & 1u));
    float2 px = lerp(dest_rect.xy, dest_rect.zw, corner);

    VSOut o;
    o.pos = float4(px.x / viewport_size.x * 2.0 - 1.0,
                   1.0 - px.y / viewport_size.y * 2.0,
                   0.0, 1.0);
    o.uv = uv_origin.xy + corner.x * uv_origin.zw + corner.y * uv_dy.xy;
    return o;
}

// Signed distance in client pixels, negative inside. One distance drives both
// the antialiased silhouette and its DPI-scaled inner border.
float ShapeDistance(float2 p, float4 r, float4 sp)
{
    float2 centre = (r.xy + r.zw) * 0.5;
    // Not named `half`: that is a built-in HLSL type keyword.
    float2 ext    = max((r.zw - r.xy) * 0.5, float2(0.5, 0.5));
    float2 d      = abs(p - centre);
    float  type   = sp.x;
    if (type < 0.5)                       // rectangle
        return max(d.x - ext.x, d.y - ext.y);

    if (type < 1.5)                       // circle: min(w,h) diameter, centred
    {
        float radius = min(ext.x, ext.y);
        return length(d) - radius;
    }

    if (type < 2.5)                       // ellipse
    {
        // First-order Euclidean distance near the ellipse, exact on its axes.
        // Normalising by the gradient keeps border thickness in client pixels.
        float k0 = length(d / ext);
        float k1 = length(d / (ext * ext));
        return k1 > 0.000001 ? k0 * (k0 - 1.0) / k1 : -min(ext.x, ext.y);
    }

    // Rounded rectangle: straight bands plus four corner quadrants.
    float radius = clamp(sp.y, 0.0, min(ext.x, ext.y));
    float2 q = d - (ext - radius);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

// Separable Catmull-Rom, tension 0.5: the actual 4x4 reconstruction kernel.
float4 CubicWeights(float t)
{
    float t2 = t*t, t3 = t2*t;
    return float4(-0.5*t+t2-0.5*t3, 1.0-2.5*t2+1.5*t3,
                   0.5*t+2.0*t2-1.5*t3, -0.5*t2+0.5*t3);
}

float3 SampleBicubic(float2 uv)
{
    uint width, height;
    g_source.GetDimensions(width, height);
    float2 size = float2(width, height);
    float2 lo = 0.5/size, hi = 1.0-lo;
    float2 p = clamp(uv, lo, hi)*size-0.5;
    float2 base = floor(p), f = p-base;
    float4 wx = CubicWeights(f.x), wy = CubicWeights(f.y);
    float3 value = 0.0;
    [unroll] for (int y = 0; y < 4; ++y)
        [unroll] for (int x = 0; x < 4; ++x)
        {
            float2 tap = clamp((base+float2(x-1, y-1)+0.5)/size, lo, hi);
            value += g_source.SampleLevel(g_sampler, tap, 0).rgb*wx[x]*wy[y];
        }
    // Cubic negative lobes must not escape the displayable colour range.
    return saturate(value);
}

float4 PS(VSOut i) : SV_Target
{
    float distance = ShapeDistance(i.pos.xy, mask_rect, shape_params);
    // Axis-aligned rectangle edges already coincide with pixel boundaries.
    float coverage = shape_params.x < 0.5 ? step(distance, 0.0)
                                         : 1.0 - smoothstep(-1.0, 0.0, distance);
    if (coverage <= 0.0005)
        discard;

    // Cursor overlay pass (shape_params.w > 1.5): g_source holds a premultiplied
    // BGRA cursor bitmap, masked cleanly by the window aperture.
    if (shape_params.w > 1.5)
    {
        float4 cur = g_source.Sample(g_sampler, i.uv);
        return cur * (coverage * effects.x);
    }

    float3 rgb = g_source.Sample(g_sampler, i.uv).rgb;
    if (shape_params.w > 0.5)
        rgb = SampleBicubic(i.uv);

    // Optional reading / accessibility colour filter (applied before crosshair
    // and border so UI guides remain readable).
    if (effects.y > 0.5 && effects.y < 1.5)
    {
        rgb = 1.0 - rgb;
    }
    else if (effects.y >= 1.5)
    {
        float luma = dot(rgb, float3(0.2126, 0.7152, 0.0722));
        luma = saturate((luma - 0.5) * 1.8 + 0.5);
        rgb = float3(luma, luma, luma);
    }

    // Optional thin dual-tone centre crosshair with a hollow core so the exact
    // target pixel at the middle is never obscured.
    if (effects.z > 0.5)
    {
        float2 centre = (mask_rect.xy + mask_rect.zw) * 0.5;
        float2 dp = abs(i.pos.xy - centre);
        bool on_core = (dp.x < 0.75 && dp.y >= 2.5 && dp.y <= 12.5) ||
                       (dp.y < 0.75 && dp.x >= 2.5 && dp.x <= 12.5);
        bool on_outline = !on_core &&
                          ((dp.x < 1.75 && dp.y >= 1.5 && dp.y <= 13.5) ||
                           (dp.y < 1.75 && dp.x >= 1.5 && dp.x <= 13.5));
        if (on_core)
            rgb = float3(0.08, 0.08, 0.08);
        else if (on_outline)
            rgb = float3(0.96, 0.96, 0.96);
    }

    // A thin accent outline traces the mask edge so the user can see where the
    // magnified region ends. It is only visible when borders are enabled.
    if (style.a > 0.5 && shape_params.z > 0.0)
    {
        float edge = smoothstep(-shape_params.z - 0.5, -shape_params.z + 0.5, distance);
        rgb = lerp(rgb, style.rgb, edge);
    }

    // Premultiplied alpha, matching DXGI_ALPHA_MODE_PREMULTIPLIED.
    float alpha = coverage * effects.x;
    return float4(rgb * alpha, alpha);
}
)HLSL";
}

}  // namespace shaders

// ---------------------------------------------------------------------------
// Implementation
// ---------------------------------------------------------------------------

namespace {

// cbuffer layout; must match the HLSL declaration byte for byte.
struct alignas(16) ShaderParams {
    float dest_rect[4];
    float uv_origin[4];
    float uv_dy[4];
    float mask_rect[4];
    float shape_params[4];
    float viewport_size[4];
    float style[4];
    float effects[4];
};

// D3DCompile's own words, which is the only way a shader error is actionable.
std::string blob_text(ID3DBlob* blob) {
    if (!blob || !blob->GetBufferPointer()) return {};
    return std::string(static_cast<const char*>(blob->GetBufferPointer()), blob->GetBufferSize());
}

// Desktop pixel -> texture UV.
//
// Desktop Duplication returns the surface in the display's native orientation,
// so on a pivoted monitor the texture's axes are swapped relative to the
// desktop. Without this the magnifier would sample a rotated copy of the screen
// and show the wrong region entirely -- a defect that is invisible on a
// landscape display and total on a portrait one.
void desktop_to_uv(const RectPx& monitor, int rotation, Px dx, Px dy, float& u, float& v) noexcept {
    const float nx = static_cast<float>(dx - monitor.left) /
                     static_cast<float>(std::max(1, width_of(monitor)));
    const float ny = static_cast<float>(dy - monitor.top) /
                     static_cast<float>(std::max(1, height_of(monitor)));
    switch (rotation) {
        case 90:
            u = ny;
            v = 1.0f - nx;
            break;
        case 180:
            u = 1.0f - nx;
            v = 1.0f - ny;
            break;
        case 270:
            u = 1.0f - ny;
            v = nx;
            break;
        default:
            u = nx;
            v = ny;
            break;
    }
}

// Rounds a rational pixel mapping the same way on both sides of a shared edge,
// which is what keeps adjacent monitor tiles seam-free.
inline Px map_edge(Px src, Px src_origin, Px src_span, Px dst_origin, Px dst_span) noexcept {
    if (src_span <= 0) return dst_origin;
    const std::int64_t num = static_cast<std::int64_t>(src - src_origin) * dst_span;
    return dst_origin + static_cast<Px>((num + src_span / 2) / src_span);
}

}  // namespace

struct RenderService::Impl {
    Config cfg{};
    SnapshotMailbox* mailbox{nullptr};

    std::atomic<bool> stop_requested{false};
    std::atomic<int> pending_client_w{0};
    std::atomic<int> pending_client_h{0};
    std::atomic<int> target_fps{60};
    std::atomic<int> filter{static_cast<int>(ScaleFilter::Auto)};
    std::atomic<bool> show_border{true};
    std::atomic<int> opacity_pct{100};
    std::atomic<int> color_filter{static_cast<int>(ColorFilter::Normal)};
    std::atomic<bool> show_crosshair{false};
    std::atomic<bool> show_cursor{true};
    std::atomic<bool> scale_cursor{true};
    std::atomic<bool> freeze_requested{false};
    std::atomic<bool> redraw_requested{true};
    bool frame_dirty{true};  // render-thread owned
    CURSORINFO last_cursor{};
    bool have_last_cursor{false};
    std::mutex copy_mutex;
    using CopyCallback = std::function<void(bool, int, int)>;
    std::vector<CopyCallback> copy_callbacks;
    bool accepting_copy_requests{true};  // guarded by copy_mutex

    std::vector<CopyCallback> take_copy_callbacks(bool stop_accepting = false) {
        std::lock_guard<std::mutex> lock(copy_mutex);
        if (stop_accepting) accepting_copy_requests = false;
        std::vector<CopyCallback> callbacks;
        callbacks.swap(copy_callbacks);
        return callbacks;
    }

    static void complete_copy_callbacks(std::vector<CopyCallback> callbacks, bool ok,
                                        int width, int height) noexcept {
        for (auto& callback : callbacks) {
            if (!callback) continue;
            try {
                callback(ok, width, height);
            } catch (...) {
                // A client callback must not take down the render thread or
                // prevent other requests in the same batch from completing.
            }
        }
    }

    // D3D objects. All touched only by the render thread.
    ID3D11Device* device{nullptr};
    ID3D11DeviceContext* context{nullptr};
    IDXGISwapChain1* swapchain{nullptr};
    IDCompositionDevice* dcomp_device{nullptr};
    IDCompositionTarget* dcomp_target{nullptr};
    IDCompositionVisual* dcomp_visual{nullptr};
    ID3D11RenderTargetView* rtv{nullptr};
    ID3D11VertexShader* vs{nullptr};
    ID3D11PixelShader* ps_point{nullptr};
    ID3D11PixelShader* ps_bilinear{nullptr};
    ID3D11SamplerState* sampler_point{nullptr};
    ID3D11SamplerState* sampler_linear{nullptr};
    ID3D11Buffer* cbuffer{nullptr};
    ID3D11RasterizerState* raster{nullptr};
    ID3D11BlendState* blend{nullptr};

    // Cached rasterised Windows cursor texture (rebuilt only when HCURSOR changes).
    HCURSOR cached_cursor_handle{nullptr};
    ID3D11Texture2D* cursor_tex{nullptr};
    ID3D11ShaderResourceView* cursor_srv{nullptr};
    SizePx cursor_size_px{};
    PointPx cursor_hotspot_px{};

    // GPU timing, so the reported figure is a measurement rather than a guess.
    ID3D11Query* disjoint_query{nullptr};
    ID3D11Query* ts_begin{nullptr};
    ID3D11Query* ts_end{nullptr};
    bool query_pending{false};
    bool timer_open{false};
    int over_budget_frames{0};
    std::chrono::steady_clock::time_point last_pace_{};

    // Reads back the previous frame's GPU time and degrades the filter when the
    // budget is persistently exceeded (design doc §3.2).
    void poll_gpu_time() {
        if (!query_pending || !disjoint_query || !context) return;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
        if (context->GetData(disjoint_query, &disjoint, sizeof(disjoint), 0) != S_OK) return;
        query_pending = false;
        if (disjoint.Disjoint || disjoint.Frequency == 0) return;

        UINT64 t0 = 0;
        UINT64 t1 = 0;
        if (context->GetData(ts_begin, &t0, sizeof(t0), 0) != S_OK) return;
        if (context->GetData(ts_end, &t1, sizeof(t1), 0) != S_OK) return;
        if (t1 <= t0) return;

        stats.gpu_frame_ms =
            static_cast<double>(t1 - t0) * 1000.0 / static_cast<double>(disjoint.Frequency);

        if (stats.gpu_frame_ms > 8.0) {
            if (++over_budget_frames >= 3) {
                over_budget_frames = 0;
                const int current = filter.load();
                if (current == static_cast<int>(ScaleFilter::Auto) ||
                    current == static_cast<int>(ScaleFilter::Bicubic)) {
                    filter.store(static_cast<int>(ScaleFilter::Bilinear));
                    stats.filter_downgraded = true;
                }
            }
        } else {
            over_budget_frames = 0;
        }
    }

    void begin_gpu_timer() {
        if (query_pending || !disjoint_query || !ts_begin || !ts_end) return;
        context->Begin(disjoint_query);
        context->End(ts_begin);
        query_pending = true;
        timer_open = true;
    }

    void end_gpu_timer() {
        // Only close a region this frame actually opened: a stray End() would
        // be matched against the next frame's Begin() and corrupt the reading.
        if (!query_pending) return;
        if (!timer_open) return;
        context->End(ts_end);
        context->End(disjoint_query);
        timer_open = false;
    }

    UINT swap_w{0};
    UINT swap_h{0};
    UINT client_w{0};
    UINT client_h{0};

    // Set when the composition target has been rebuilt and the window's display
    // affinity still has to be re-asserted once a frame has gone out. See the
    // comment in create_composition().
    bool reassert_affinity{false};

    // Frame bookkeeping.
    //
    // A texture handed out by resolve_texture() stays owned by the capture
    // backend's cache; the renderer only holds a borrowed pointer. Releasing it
    // here would drop a reference the cache still believes it owns and the next
    // cache flush would double-free it.
    std::vector<ID3D11Texture2D*> tile_textures;   // borrowed, never released
    std::vector<IDXGIKeyedMutex*> tile_mutexes;    // borrowed from the texture
    std::vector<std::uint64_t> tile_tokens;
    std::vector<RectPx> tile_rects;
    std::vector<int> tile_rotations;
    std::vector<ICaptureBackend*> tile_owners;

    // Owned deep copies of each monitor tile captured at the moment Freeze is
    // engaged. Capture backends overwrite their 3-slot shared rings as the
    // desktop updates, so skipping acquire() alone is not enough to hold a
    // still frame.
    static constexpr int kMaxFreezeRetries = 12;
    bool frozen_active{false};
    int freeze_retry_count{0};
    std::vector<ID3D11Texture2D*> frozen_textures;  // owned, released on unfreeze/teardown
    std::vector<RectPx> frozen_rects;
    std::vector<int> frozen_rotations;
    bool frozen_has_cursor{false};
    PointPx frozen_cursor_pos{};
    HCURSOR frozen_cursor_handle{nullptr};

    void invalidate_cursor_texture() noexcept {
        if (cursor_srv) {
            cursor_srv->Release();
            cursor_srv = nullptr;
        }
        if (cursor_tex) {
            cursor_tex->Release();
            cursor_tex = nullptr;
        }
        cached_cursor_handle = nullptr;
        cursor_size_px = SizePx{};
        cursor_hotspot_px = PointPx{};
    }

    void release_frozen_cursor() noexcept {
        if (!frozen_cursor_handle) return;
        // The cursor texture is cached by HCURSOR. Drop that key before the
        // owned handle is destroyed so Windows cannot reuse its value for a
        // different cursor and accidentally hit stale pixels.
        if (cached_cursor_handle == frozen_cursor_handle) invalidate_cursor_texture();
        ::DestroyCursor(frozen_cursor_handle);
        frozen_cursor_handle = nullptr;
    }

    void release_frozen_textures() noexcept {
        {
            std::lock_guard<std::mutex> lock(stats_mutex);
            published_frozen_rects.clear();
        }
        for (auto* tex : frozen_textures) {
            if (tex) tex->Release();
        }
        frozen_textures.clear();
        frozen_rects.clear();
        frozen_rotations.clear();
        frozen_active = false;
        frozen_has_cursor = false;
        frozen_cursor_pos = PointPx{};
        release_frozen_cursor();
    }

    bool capture_frozen_snapshot(const RenderSnapshot& snap) {
        if (!device || !context) return false;
        const auto vp_mapping = compute_viewport(snap.selection, snap.magnification);
        if (!vp_mapping.valid) return false;

        const RectPx sel = snap.selection.bounds_px;
        const RectPx visible_src{
            sel.left + vp_mapping.src_sub_rect_px.left,
            sel.top + vp_mapping.src_sub_rect_px.top,
            sel.left + vp_mapping.src_sub_rect_px.right,
            sel.top + vp_mapping.src_sub_rect_px.bottom,
        };
        if (is_empty(visible_src)) return false;

        std::vector<std::uint32_t> required_ids;
        if (!cfg.expected_outputs.empty()) {
            required_ids = required_outputs_for_region(visible_src, cfg.expected_outputs);
        } else {
            for (std::size_t i = 0; i < tile_textures.size(); ++i) {
                if (tile_textures[i] != nullptr && i < tile_rects.size() &&
                    !is_empty(intersect(visible_src, normalize(tile_rects[i])))) {
                    required_ids.push_back(static_cast<std::uint32_t>(i));
                }
            }
        }
        if (required_ids.empty()) return false;

        // Every monitor overlapping the current magnified region must already
        // have a live tile texture; otherwise we retry on the next frame rather
        // than freezing with a missing/transparent seam.
        for (std::uint32_t id : required_ids) {
            if (id >= tile_textures.size() || tile_textures[id] == nullptr) {
                return false;
            }
        }

        const std::size_t n = tile_textures.size();
        std::vector<ID3D11Texture2D*> new_textures(n, nullptr);
        auto release_new = [&]() {
            for (auto* tex : new_textures) {
                if (tex) tex->Release();
            }
            new_textures.clear();
        };

        for (std::size_t i = 0; i < n; ++i) {
            ID3D11Texture2D* src = tile_textures[i];
            if (!src) continue;
            IDXGIKeyedMutex* mutex = (i < tile_mutexes.size()) ? tile_mutexes[i] : nullptr;
            if (mutex && mutex->AcquireSync(0, 50) != S_OK) continue;

            D3D11_TEXTURE2D_DESC desc{};
            src->GetDesc(&desc);
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            desc.CPUAccessFlags = 0;
            desc.MiscFlags = 0;

            ID3D11Texture2D* copy = nullptr;
            if (SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &copy)) && copy != nullptr) {
                context->CopyResource(copy, src);
                new_textures[i] = copy;
            }
            if (mutex) mutex->ReleaseSync(0);
        }

        // Reject partial snapshots: every required output tile must have been
        // copied cleanly before entering frozen_active.
        for (std::uint32_t id : required_ids) {
            if (id >= new_textures.size() || new_textures[id] == nullptr) {
                release_new();
                return false;
            }
        }

        release_frozen_textures();
        frozen_textures = std::move(new_textures);
        frozen_rects = tile_rects;
        frozen_rotations = tile_rotations;

        CURSORINFO ci{};
        ci.cbSize = sizeof(ci);
        if (::GetCursorInfo(&ci) != FALSE && (ci.flags & CURSOR_SHOWING) != 0 && ci.hCursor) {
            // CURSORINFO returns a borrowed handle that can become invalid as
            // soon as the system cursor changes. Keep an owned copy for the
            // lifetime of the frozen frame.
            frozen_cursor_handle = CopyCursor(ci.hCursor);
            frozen_has_cursor = frozen_cursor_handle != nullptr;
            if (frozen_has_cursor) {
                frozen_cursor_pos = PointPx{ci.ptScreenPos.x, ci.ptScreenPos.y};
            }
        }
        frozen_active = true;
        {
            std::lock_guard<std::mutex> lock(stats_mutex);
            for (std::size_t i = 0; i < frozen_textures.size(); ++i)
                if (frozen_textures[i]) published_frozen_rects.push_back(frozen_rects[i]);
        }
        return true;
    }

    // Copies the freshly rendered swap-chain backbuffer to the Windows
    // clipboard as a 32-bit bottom-up CF_DIB. Premultiplied opacity is undone
    // and transparent aperture corners (circle / rounded rect) are composited
    // over opaque white so pasted images stay full-brightness in any viewer.
    bool copy_backbuffer_to_clipboard(float opacity, int& out_w, int& out_h) {
        out_w = 0;
        out_h = 0;
        if (!swapchain || !device || !context || swap_w == 0 || swap_h == 0) return false;

        ID3D11Texture2D* back = nullptr;
        if (FAILED(swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                        reinterpret_cast<void**>(&back))) ||
            !back) {
            return false;
        }

        D3D11_TEXTURE2D_DESC desc{};
        back->GetDesc(&desc);
        D3D11_TEXTURE2D_DESC sdesc = desc;
        sdesc.Usage = D3D11_USAGE_STAGING;
        sdesc.BindFlags = 0;
        sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        sdesc.MiscFlags = 0;

        ID3D11Texture2D* staging = nullptr;
        if (FAILED(device->CreateTexture2D(&sdesc, nullptr, &staging)) || !staging) {
            back->Release();
            return false;
        }

        context->CopyResource(staging, back);
        back->Release();

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
            staging->Release();
            return false;
        }

        const int w = static_cast<int>(desc.Width);
        const int h = static_cast<int>(desc.Height);
        const std::size_t row_bytes = static_cast<std::size_t>(w) * 4u;
        const std::size_t img_bytes = row_bytes * static_cast<std::size_t>(h);
        const std::size_t total_bytes = sizeof(BITMAPINFOHEADER) + img_bytes;

        HGLOBAL hmem = ::GlobalAlloc(GMEM_MOVEABLE, total_bytes);
        if (!hmem) {
            context->Unmap(staging, 0);
            staging->Release();
            return false;
        }

        auto* dst_base = static_cast<std::uint8_t*>(::GlobalLock(hmem));
        if (!dst_base) {
            ::GlobalFree(hmem);
            context->Unmap(staging, 0);
            staging->Release();
            return false;
        }

        BITMAPINFOHEADER bih{};
        bih.biSize = sizeof(BITMAPINFOHEADER);
        bih.biWidth = w;
        bih.biHeight = h;  // bottom-up for broadest clipboard compatibility
        bih.biPlanes = 1;
        bih.biBitCount = 32;
        bih.biCompression = BI_RGB;
        bih.biSizeImage = static_cast<DWORD>(img_bytes);
        std::memcpy(dst_base, &bih, sizeof(bih));

        auto* dst_pixels = dst_base + sizeof(BITMAPINFOHEADER);
        const auto* src_pixels = static_cast<const std::uint8_t*>(mapped.pData);
        const float op = std::clamp(opacity, 0.05f, 1.0f);

        for (int y = 0; y < h; ++y) {
            const std::uint8_t* srow =
                src_pixels + static_cast<std::size_t>(y) * mapped.RowPitch;
            std::uint8_t* drow =
                dst_pixels + static_cast<std::size_t>(h - 1 - y) * row_bytes;
            for (int x = 0; x < w; ++x) {
                const std::uint8_t pb = srow[x * 4 + 0];
                const std::uint8_t pg = srow[x * 4 + 1];
                const std::uint8_t pr = srow[x * 4 + 2];
                const std::uint8_t pa = srow[x * 4 + 3];
                if (pa == 0) {
                    drow[x * 4 + 0] = 255;
                    drow[x * 4 + 1] = 255;
                    drow[x * 4 + 2] = 255;
                    drow[x * 4 + 3] = 255;
                } else {
                    const float a_f = static_cast<float>(pa) / 255.0f;
                    const float shape_cov = std::min(1.0f, a_f / op);
                    const auto restore = [&](std::uint8_t premul) -> std::uint8_t {
                        const float straight =
                            std::min(255.0f, static_cast<float>(premul) / a_f);
                        const float over_white =
                            straight * shape_cov + 255.0f * (1.0f - shape_cov);
                        return static_cast<std::uint8_t>(std::clamp(over_white + 0.5f, 0.0f, 255.0f));
                    };
                    drow[x * 4 + 0] = restore(pb);
                    drow[x * 4 + 1] = restore(pg);
                    drow[x * 4 + 2] = restore(pr);
                    drow[x * 4 + 3] = 255;
                }
            }
        }

        ::GlobalUnlock(hmem);
        context->Unmap(staging, 0);
        staging->Release();

        // Win32 contract: EmptyClipboard() after OpenClipboard(nullptr) sets
        // the clipboard owner to NULL, which causes SetClipboardData() to fail.
        // Always open with our valid window handle and check every step.
        HWND clip_owner = cfg.hwnd;
        if (!clip_owner || !::IsWindow(clip_owner)) {
            ::GlobalFree(hmem);
            return false;
        }

        bool opened = false;
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (::OpenClipboard(clip_owner) != FALSE) {
                opened = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (!opened) {
            ::GlobalFree(hmem);
            return false;
        }
        if (::EmptyClipboard() == FALSE) {
            ::CloseClipboard();
            ::GlobalFree(hmem);
            return false;
        }
        if (::SetClipboardData(CF_DIB, hmem) == nullptr) {
            ::CloseClipboard();
            ::GlobalFree(hmem);
            return false;
        }
        // Clipboard now owns hmem.
        ::CloseClipboard();
        out_w = w;
        out_h = h;
        return true;
    }

    // `stats` is owned by the render thread and written freely. `published`
    // is the copy the UI thread reads, refreshed once per loop iteration under
    // the mutex -- so the reader never observes a half-updated struct and the
    // writer never pays for a lock per counter.
    mutable std::mutex stats_mutex;
    std::vector<RectPx> published_frozen_rects;
    RenderStats stats{};
    RenderStats published{};
    std::string adapter_desc;

    void publish_stats() noexcept {
        std::lock_guard<std::mutex> lock(stats_mutex);
        published = stats;
    }
    std::string last_shader_error;
    std::chrono::steady_clock::time_point fps_window_start{};
    std::uint64_t fps_window_frames{0};

    // --- lifecycle ---------------------------------------------------------

    HRESULT create_device() {
        frame_dirty = true;
        const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
        // BGRA support is mandatory for DirectComposition.
        const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        HRESULT hr = E_FAIL;

        // Prefer the hardware adapter that owns the primary desktop output (or
        // the first attached output) so DirectComposition and Desktop
        // Duplication share the same GPU on hybrid-graphics laptops without
        // needing a cross-adapter copy.
        IDXGIFactory1* factory = nullptr;
        if (SUCCEEDED(::CreateDXGIFactory1(__uuidof(IDXGIFactory1),
                                           reinterpret_cast<void**>(&factory))) &&
            factory != nullptr) {
            IDXGIAdapter1* preferred = nullptr;
            IDXGIAdapter1* first_attached = nullptr;
            IDXGIAdapter1* adapter = nullptr;
            for (UINT a = 0; factory->EnumAdapters1(a, &adapter) == S_OK; ++a) {
                DXGI_ADAPTER_DESC1 adesc{};
                const bool is_software =
                    SUCCEEDED(adapter->GetDesc1(&adesc)) &&
                    (adesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
                if (is_software) {
                    adapter->Release();
                    continue;
                }
                bool owns_primary = false;
                bool has_attached = false;
                IDXGIOutput* output = nullptr;
                for (UINT o = 0; adapter->EnumOutputs(o, &output) == S_OK; ++o) {
                    DXGI_OUTPUT_DESC odesc{};
                    if (SUCCEEDED(output->GetDesc(&odesc)) && odesc.AttachedToDesktop) {
                        has_attached = true;
                        const RECT& r = odesc.DesktopCoordinates;
                        if (r.left <= 0 && r.right > 0 && r.top <= 0 && r.bottom > 0) {
                            owns_primary = true;
                        }
                    }
                    output->Release();
                    if (owns_primary) break;
                }
                if (owns_primary && !preferred) {
                    preferred = adapter;
                    preferred->AddRef();
                }
                if (has_attached && !first_attached) {
                    first_attached = adapter;
                    first_attached->AddRef();
                }
                adapter->Release();
                if (preferred) break;
            }
            IDXGIAdapter1* chosen = preferred ? preferred : first_attached;
            if (chosen) {
                hr = ::D3D11CreateDevice(chosen, D3D_DRIVER_TYPE_UNKNOWN, nullptr, flags, levels, 2,
                                         D3D11_SDK_VERSION, &device, nullptr, &context);
            }
            if (preferred) preferred->Release();
            if (first_attached) first_attached->Release();
            factory->Release();
        }

        if (FAILED(hr)) {
            hr = ::D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2,
                                     D3D11_SDK_VERSION, &device, nullptr, &context);
        }
        if (FAILED(hr)) {
            // A machine with no usable GPU still gets a working magnifier, just
            // a slower one; the status bar reports the adapter either way.
            hr = ::D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, 2,
                                     D3D11_SDK_VERSION, &device, nullptr, &context);
        }
        if (FAILED(hr)) return hr;

        // Record the adapter name for the settings window.
        IDXGIDevice* dxgi_device = nullptr;
        if (SUCCEEDED(device->QueryInterface(__uuidof(IDXGIDevice),
                                             reinterpret_cast<void**>(&dxgi_device)))) {
            IDXGIAdapter* adapter = nullptr;
            if (SUCCEEDED(dxgi_device->GetAdapter(&adapter))) {
                DXGI_ADAPTER_DESC desc{};
                if (SUCCEEDED(adapter->GetDesc(&desc))) {
                    char narrow[256]{};
                    ::WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, narrow,
                                          sizeof(narrow) - 1, nullptr, nullptr);
                    adapter_desc = narrow;
                    const double mb = static_cast<double>(desc.DedicatedVideoMemory) / (1024.0 * 1024.0);
                    char suffix[64];
                    std::snprintf(suffix, sizeof(suffix), " (%.0f MB VRAM)", mb);
                    adapter_desc += suffix;
                }
                adapter->Release();
            }
            dxgi_device->Release();
        }
        return S_OK;
    }

    HRESULT create_pipeline() {
        HRESULT hr = S_OK;

        ID3DBlob* vs_blob = nullptr;
        ID3DBlob* ps_blob = nullptr;
        ID3DBlob* error_blob = nullptr;
        if (!g_d3d_compile) return E_FAIL;

        hr = g_d3d_compile(shaders::magnifier_hlsl(), std::strlen(shaders::magnifier_hlsl()),
                           "magnifier.hlsl", nullptr, nullptr, "VS", "vs_4_0", 0, 0, &vs_blob,
                           &error_blob);
        if (FAILED(hr)) {
            last_shader_error = "vertex shader: " + blob_text(error_blob);
            if (error_blob) error_blob->Release();
            return hr;
        }
        hr = g_d3d_compile(shaders::magnifier_hlsl(), std::strlen(shaders::magnifier_hlsl()),
                           "magnifier.hlsl", nullptr, nullptr, "PS", "ps_4_0", 0, 0, &ps_blob,
                           &error_blob);
        if (FAILED(hr)) {
            last_shader_error = "pixel shader: " + blob_text(error_blob);
            vs_blob->Release();
            if (error_blob) error_blob->Release();
            return hr;
        }

        device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr,
                                   &vs);
        device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr,
                                  &ps_point);
        // Smoothing is selected by a flag in the constant buffer rather than by
        // a second shader object, so one pixel shader serves all three filters.
        device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr,
                                  &ps_bilinear);

        vs_blob->Release();
        ps_blob->Release();
        if (error_blob) error_blob->Release();

        D3D11_SAMPLER_DESC sd{};
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        device->CreateSamplerState(&sd, &sampler_point);
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        device->CreateSamplerState(&sd, &sampler_linear);

        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sizeof(ShaderParams);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        device->CreateBuffer(&bd, nullptr, &cbuffer);

        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;
        rd.DepthClipEnable = TRUE;
        device->CreateRasterizerState(&rd, &raster);

        D3D11_BLEND_DESC bld{};
        bld.RenderTarget[0].BlendEnable = TRUE;
        // DirectComposition expects premultiplied source colour.
        bld.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        bld.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bld.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bld.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bld.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        bld.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        device->CreateBlendState(&bld, &blend);

        D3D11_QUERY_DESC qd{};
        qd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
        device->CreateQuery(&qd, &disjoint_query);
        qd.Query = D3D11_QUERY_TIMESTAMP;
        device->CreateQuery(&qd, &ts_begin);
        device->CreateQuery(&qd, &ts_end);

        return (vs && ps_bilinear && cbuffer && sampler_linear) ? S_OK : E_FAIL;
    }

    HRESULT create_composition() {
        IDXGIDevice* dxgi_device = nullptr;
        HRESULT hr = device->QueryInterface(__uuidof(IDXGIDevice),
                                            reinterpret_cast<void**>(&dxgi_device));
        if (FAILED(hr)) return hr;

        IDXGIAdapter* adapter = nullptr;
        hr = dxgi_device->GetAdapter(&adapter);
        if (FAILED(hr)) {
            dxgi_device->Release();
            return hr;
        }
        IDXGIFactory2* factory = nullptr;
        hr = adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&factory));
        adapter->Release();
        if (FAILED(hr)) {
            dxgi_device->Release();
            return hr;
        }

        DXGI_SWAP_CHAIN_DESC1 scd{};
        scd.Width = client_w;
        scd.Height = client_h;
        scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        scd.Stereo = FALSE;
        scd.SampleDesc.Count = 1;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        // Three buffers: two is enough for correctness, but with a flip model
        // the third is what stops Present from throttling the loop to every
        // other vblank while the compositor still holds the front buffer.
        scd.BufferCount = 3;
        scd.Scaling = DXGI_SCALING_STRETCH;
        // FLIP_SEQUENTIAL is the only flip model a composition swap chain
        // accepts, and it is what lets the desktop compositor blend our alpha.
        scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        scd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

        hr = factory->CreateSwapChainForComposition(device, &scd, nullptr, &swapchain);
        factory->Release();
        if (FAILED(hr)) {
            dxgi_device->Release();
            return hr;
        }

        // DCompositionCreateDevice needs the DXGI device alive; releasing it
        // first would hand the compositor a dangling pointer.
        hr = ::DCompositionCreateDevice(dxgi_device, __uuidof(IDCompositionDevice),
                                        reinterpret_cast<void**>(&dcomp_device));
        dxgi_device->Release();
        if (FAILED(hr)) return hr;

        hr = dcomp_device->CreateTargetForHwnd(cfg.hwnd, TRUE, &dcomp_target);
        if (FAILED(hr)) return hr;
        hr = dcomp_device->CreateVisual(&dcomp_visual);
        if (FAILED(hr)) return hr;
        hr = dcomp_visual->SetContent(swapchain);
        if (FAILED(hr)) return hr;
        hr = dcomp_target->SetRoot(dcomp_visual);
        if (FAILED(hr)) return hr;

        // A window's display affinity does not survive a teardown of its
        // composition target. The renderer drops the target and swap chain when
        // the magnifier is switched off, so on the way back the window still
        // reads as WDA_EXCLUDEFROMCAPTURE from GetWindowDisplayAffinity yet
        // composites opaque black and is no longer excluded from capture, and
        // it stays that way until the affinity changes again -- re-applying the
        // same value does nothing, because DWM only reacts to a transition.
        // Clearing it here and letting the loop re-assert the configured value
        // once a frame has gone out is that transition.
        //
        // Only when the exclusion is actually in use: touching the affinity of a
        // window that never had one is not free, and setting WDA_NONE on a
        // composition window that was never excluded is itself enough to leave
        // it not compositing.
        if (cfg.exclude_from_capture) {
            SetWindowDisplayAffinity(cfg.hwnd, WDA_NONE);
            reassert_affinity = true;
        }
        swap_w = client_w;
        swap_h = client_h;
        return create_render_target();
    }

    HRESULT create_render_target() {
        if (rtv) {
            rtv->Release();
            rtv = nullptr;
        }
        ID3D11Texture2D* back = nullptr;
        HRESULT hr = swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                          reinterpret_cast<void**>(&back));
        if (FAILED(hr)) return hr;
        hr = device->CreateRenderTargetView(back, nullptr, &rtv);
        back->Release();
        return hr;
    }

    void release_all(bool retire_backends = true) noexcept {
        // Hand the textures back through their owner before dropping the
        // device, so the backend's cache never outlives the device that opened
        // it. The texture pointers themselves are borrowed and must not be
        // released here. Destruction passes false: by the time the service is
        // destroyed its capture group may already have been rebuilt out from
        // under it (a live display-mode change), so cfg.captures can be
        // dangling -- and a backend drops its own cache when it is destroyed,
        // so nothing is lost by skipping.
        if (retire_backends) {
            for (auto* backend : cfg.captures) {
                if (backend) backend->release_all_textures();
            }
        }
        for (auto* mutex : tile_mutexes) {
            if (mutex) mutex->Release();
        }
        tile_mutexes.clear();
        tile_textures.clear();
        tile_tokens.clear();
        tile_rects.clear();
        tile_rotations.clear();
        tile_owners.clear();
        release_frozen_textures();

        auto rel = [](auto*& p) {
            if (p) {
                p->Release();
                p = nullptr;
            }
        };
        rel(rtv);
        invalidate_cursor_texture();
        rel(blend);
        rel(raster);
        rel(cbuffer);
        rel(disjoint_query);
        rel(ts_begin);
        rel(ts_end);
        query_pending = false;
        rel(sampler_linear);
        rel(sampler_point);
        rel(ps_bilinear);
        rel(ps_point);
        rel(vs);
        rel(dcomp_visual);
        rel(dcomp_target);
        rel(dcomp_device);
        rel(swapchain);
        rel(context);
        rel(device);
    }

    // --- per-frame ---------------------------------------------------------

    void apply_pending_resize() {
        const int w = pending_client_w.exchange(0);
        const int h = pending_client_h.exchange(0);
        if (w > 0 && h > 0) {
            if (client_w != static_cast<UINT>(w) || client_h != static_cast<UINT>(h)) frame_dirty = true;
            // Record the size even when there is no swap chain yet: the window
            // may have been resized while the magnifier was off, and the next
            // create_composition() has to use the current size, not the one
            // captured at startup.
            client_w = static_cast<UINT>(w);
            client_h = static_cast<UINT>(h);
        }
        if (!swapchain || client_w == 0 || client_h == 0) return;
        if (client_w == swap_w && client_h == swap_h) return;

        if (rtv) {
            rtv->Release();
            rtv = nullptr;
        }
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->Flush();

        const HRESULT hr = swapchain->ResizeBuffers(0, client_w, client_h,
                                                    DXGI_FORMAT_UNKNOWN, 0);
        if (SUCCEEDED(hr) && SUCCEEDED(create_render_target())) {
            swap_w = client_w;
            swap_h = client_h;
        } else {
            // Leaving swap_w/swap_h stale makes the next frame retry the resize
            // instead of rendering into a target that was never created.
            stats.device_resets++;
        }
    }

    ID3D11PixelShader* pick_pixel_shader(Q16 factor, bool& bicubic) const {
        bicubic = false;
        switch (static_cast<ScaleFilter>(filter.load())) {
            case ScaleFilter::Point:
                return ps_point;
            case ScaleFilter::Bilinear:
                return ps_bilinear;
            case ScaleFilter::Bicubic:
                bicubic = true;
                return ps_bilinear;
            case ScaleFilter::Auto:
            default:
                // Integer factors land exactly on texel centres, so nearest
                // neighbour is both crisp and cheapest; everything else gets
                // bilinear. This is the rule from the design document.
                if (factor != 0 && (factor % kQ16One) == 0) return ps_point;
                return ps_bilinear;
        }
    }

    ID3D11SamplerState* pick_sampler(Q16 factor) const {
        switch (static_cast<ScaleFilter>(filter.load())) {
            case ScaleFilter::Point:
                return sampler_point;
            case ScaleFilter::Bilinear:
            case ScaleFilter::Bicubic:
                return sampler_linear;
            case ScaleFilter::Auto:
            default:
                if (factor != 0 && (factor % kQ16One) == 0) return sampler_point;
                return sampler_linear;
        }
    }

    // Rasterises `hcursor` into a premultiplied BGRA D3D11 texture using a
    // dual black/white backdrop pass so alpha-blended colour cursors AND
    // monochrome XOR cursors (such as the I-beam text cursor) both render
    // cleanly without relying on DXGI pointer shapes or GDI desktop capture.
    bool ensure_cursor_texture(HCURSOR hcursor) {
        if (!device || !hcursor) return false;
        if (hcursor == cached_cursor_handle && cursor_srv != nullptr) return true;

        if (cursor_srv) {
            cursor_srv->Release();
            cursor_srv = nullptr;
        }
        if (cursor_tex) {
            cursor_tex->Release();
            cursor_tex = nullptr;
        }
        cached_cursor_handle = nullptr;
        cursor_size_px = SizePx{};
        cursor_hotspot_px = PointPx{};

        ICONINFO ii{};
        if (::GetIconInfo(hcursor, &ii) == FALSE) return false;

        int w = ::GetSystemMetrics(SM_CXCURSOR);
        int h = ::GetSystemMetrics(SM_CYCURSOR);
        BITMAP bm{};
        if (ii.hbmColor && ::GetObjectW(ii.hbmColor, sizeof(bm), &bm) > 0 && bm.bmWidth > 0 &&
            bm.bmHeight != 0) {
            w = bm.bmWidth;
            h = bm.bmHeight < 0 ? -bm.bmHeight : bm.bmHeight;
        } else if (ii.hbmMask && ::GetObjectW(ii.hbmMask, sizeof(bm), &bm) > 0 && bm.bmWidth > 0 &&
                   bm.bmHeight != 0) {
            w = bm.bmWidth;
            const int mh = bm.bmHeight < 0 ? -bm.bmHeight : bm.bmHeight;
            h = std::max(1, mh / 2);
        }
        const PointPx hotspot{static_cast<Px>(ii.xHotspot), static_cast<Px>(ii.yHotspot)};
        if (ii.hbmMask) ::DeleteObject(ii.hbmMask);
        if (ii.hbmColor) ::DeleteObject(ii.hbmColor);

        w = std::clamp(w, 1, 256);
        h = std::clamp(h, 1, 256);

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;  // top-down
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        HDC screen_dc = ::GetDC(nullptr);
        HDC mem_dc = ::CreateCompatibleDC(screen_dc);
        if (screen_dc) ::ReleaseDC(nullptr, screen_dc);
        if (!mem_dc) return false;

        void* bits_black_raw = nullptr;
        void* bits_white_raw = nullptr;
        HBITMAP dib_black = ::CreateDIBSection(mem_dc, &bmi, DIB_RGB_COLORS, &bits_black_raw,
                                               nullptr, 0);
        HBITMAP dib_white = ::CreateDIBSection(mem_dc, &bmi, DIB_RGB_COLORS, &bits_white_raw,
                                               nullptr, 0);
        if (!dib_black || !dib_white || !bits_black_raw || !bits_white_raw) {
            if (dib_black) ::DeleteObject(dib_black);
            if (dib_white) ::DeleteObject(dib_white);
            ::DeleteDC(mem_dc);
            return false;
        }

        const std::size_t count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
        auto* black_px = static_cast<std::uint32_t*>(bits_black_raw);
        auto* white_px = static_cast<std::uint32_t*>(bits_white_raw);
        std::fill_n(black_px, count, 0x00000000u);
        std::fill_n(white_px, count, 0x00FFFFFFu);

        HGDIOBJ old = ::SelectObject(mem_dc, dib_black);
        ::DrawIconEx(mem_dc, 0, 0, hcursor, w, h, 0, nullptr, DI_NORMAL);
        ::SelectObject(mem_dc, dib_white);
        ::DrawIconEx(mem_dc, 0, 0, hcursor, w, h, 0, nullptr, DI_NORMAL);
        ::SelectObject(mem_dc, old);

        std::vector<std::uint32_t> out(count, 0u);
        std::vector<std::uint8_t> xor_mask(count, 0u);
        bool any_xor = false;

        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t cb = black_px[i];
            const std::uint32_t cw = white_px[i];
            const int bb = static_cast<int>(cb & 0xFFu);
            const int bg = static_cast<int>((cb >> 8) & 0xFFu);
            const int br = static_cast<int>((cb >> 16) & 0xFFu);
            const int wb = static_cast<int>(cw & 0xFFu);
            const int wg = static_cast<int>((cw >> 8) & 0xFFu);
            const int wr = static_cast<int>((cw >> 16) & 0xFFu);

            if (wb >= bb && wg >= bg && wr >= br) {
                const int diff = std::max({wb - bb, wg - bg, wr - br});
                const int a = std::clamp(255 - diff, 0, 255);
                if (a == 0) {
                    out[i] = 0u;
                } else {
                    const std::uint32_t pb = static_cast<std::uint32_t>(std::min(bb, a));
                    const std::uint32_t pg = static_cast<std::uint32_t>(std::min(bg, a));
                    const std::uint32_t pr = static_cast<std::uint32_t>(std::min(br, a));
                    out[i] = pb | (pg << 8) | (pr << 16) | (static_cast<std::uint32_t>(a) << 24);
                }
            } else {
                // Monochrome XOR pixel (e.g. I-beam): draw high-contrast dark core.
                out[i] = 0xFF141414u;
                xor_mask[i] = 1u;
                any_xor = true;
            }
        }

        // Give XOR-only cursors (like I-beam) a crisp 1-px light halo on
        // adjacent transparent pixels so they stay readable over dark themes.
        if (any_xor) {
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    const std::size_t idx = static_cast<std::size_t>(y) * w + x;
                    if (out[idx] != 0u) continue;
                    const bool near_xor =
                        (x > 0 && xor_mask[idx - 1]) || (x + 1 < w && xor_mask[idx + 1]) ||
                        (y > 0 && xor_mask[idx - w]) || (y + 1 < h && xor_mask[idx + w]);
                    if (near_xor) out[idx] = 0xDCE8E8E8u;  // premul ~86% white halo
                }
            }
        }

        ::DeleteObject(dib_black);
        ::DeleteObject(dib_white);
        ::DeleteDC(mem_dc);

        D3D11_TEXTURE2D_DESC td{};
        td.Width = static_cast<UINT>(w);
        td.Height = static_cast<UINT>(h);
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem = out.data();
        init.SysMemPitch = static_cast<UINT>(w * 4);

        if (FAILED(device->CreateTexture2D(&td, &init, &cursor_tex)) || !cursor_tex) {
            return false;
        }
        if (FAILED(device->CreateShaderResourceView(cursor_tex, nullptr, &cursor_srv)) ||
            !cursor_srv) {
            cursor_tex->Release();
            cursor_tex = nullptr;
            return false;
        }
        cached_cursor_handle = hcursor;
        cursor_size_px = SizePx{w, h};
        cursor_hotspot_px = hotspot;
        return true;
    }

    void draw_cursor_overlay(const RectPx& visible_src, const RectPx& dest, const RectPx& mask_rect,
                             float shape_id, float corner_px, float opacity) {
        if (!show_cursor.load(std::memory_order_relaxed)) return;
        PointPx cur_pos{};
        HCURSOR cur_handle = nullptr;
        if (frozen_active) {
            if (!frozen_has_cursor || !frozen_cursor_handle) return;
            cur_pos = frozen_cursor_pos;
            cur_handle = frozen_cursor_handle;
        } else {
            CURSORINFO ci{};
            ci.cbSize = sizeof(ci);
            if (::GetCursorInfo(&ci) == FALSE || (ci.flags & CURSOR_SHOWING) == 0 || !ci.hCursor) {
                return;
            }
            cur_pos = PointPx{ci.ptScreenPos.x, ci.ptScreenPos.y};
            cur_handle = ci.hCursor;
        }
        if (!ensure_cursor_texture(cur_handle)) return;

        const bool scaled = scale_cursor.load(std::memory_order_relaxed);
        const RectPx cur_dest = compute_cursor_dest_rect(
            cur_pos, cursor_hotspot_px, cursor_size_px, visible_src, dest, scaled);
        if (is_empty(cur_dest)) return;

        ShaderParams params{};
        params.dest_rect[0] = static_cast<float>(cur_dest.left);
        params.dest_rect[1] = static_cast<float>(cur_dest.top);
        params.dest_rect[2] = static_cast<float>(cur_dest.right);
        params.dest_rect[3] = static_cast<float>(cur_dest.bottom);
        params.uv_origin[0] = 0.0f;
        params.uv_origin[1] = 0.0f;
        params.uv_origin[2] = 1.0f;
        params.uv_origin[3] = 0.0f;
        params.uv_dy[0] = 0.0f;
        params.uv_dy[1] = 1.0f;
        params.mask_rect[0] = static_cast<float>(mask_rect.left);
        params.mask_rect[1] = static_cast<float>(mask_rect.top);
        params.mask_rect[2] = static_cast<float>(mask_rect.right);
        params.mask_rect[3] = static_cast<float>(mask_rect.bottom);
        params.shape_params[0] = shape_id;
        params.shape_params[1] = corner_px;
        params.shape_params[2] = 0.0f;
        params.shape_params[3] = 2.0f;  // cursor overlay mode in PS
        params.viewport_size[0] = static_cast<float>(client_w);
        params.viewport_size[1] = static_cast<float>(client_h);
        params.viewport_size[2] = 1.0f / static_cast<float>(client_w);
        params.viewport_size[3] = 1.0f / static_cast<float>(client_h);
        params.effects[0] = opacity;

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(context->Map(cbuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, &params, sizeof(params));
            context->Unmap(cbuffer, 0);
        }

        // Unscaled cursor renders pixel-exact with point sampling; magnified
        // cursor uses bilinear sampling for smooth edges.
        ID3D11SamplerState* cur_sampler = scaled ? sampler_linear : sampler_point;
        context->PSSetSamplers(0, 1, &cur_sampler);
        context->PSSetShaderResources(0, 1, &cursor_srv);
        context->Draw(4, 0);
        ID3D11ShaderResourceView* none = nullptr;
        context->PSSetShaderResources(0, 1, &none);
    }

    bool render_frame(const RenderSnapshot& snap) {
        if (!rtv || client_w == 0 || client_h == 0) return false;
        poll_gpu_time();

        D3D11_VIEWPORT vp{};
        vp.Width = static_cast<float>(client_w);
        vp.Height = static_cast<float>(client_h);
        vp.MaxDepth = 1.0f;
        context->RSSetViewports(1, &vp);

        const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        context->ClearRenderTargetView(rtv, clear);
        context->OMSetRenderTargets(1, &rtv, nullptr);
        begin_gpu_timer();

        const auto vp_mapping = compute_viewport(snap.selection, snap.magnification);
        if (!vp_mapping.valid) {
            context->Flush();
            return false;
        }

        // The visible source region in virtual-desktop coordinates.
        const RectPx sel = snap.selection.bounds_px;
        const RectPx visible_src{
            sel.left + vp_mapping.src_sub_rect_px.left,
            sel.top + vp_mapping.src_sub_rect_px.top,
            sel.left + vp_mapping.src_sub_rect_px.right,
            sel.top + vp_mapping.src_sub_rect_px.bottom,
        };
        const RectPx dest = vp_mapping.dest_rect_px;
        if (is_empty(visible_src) || is_empty(dest)) return false;

        const Q16 scale = vp_mapping.applied_scale_q16;
        const RectPx mask_rect = dest;

        bool bicubic = false;
        ID3D11PixelShader* ps = pick_pixel_shader(snap.magnification.factor_q16, bicubic);
        ID3D11SamplerState* sampler = pick_sampler(snap.magnification.factor_q16);
        if (!ps || !sampler) return false;

        float shape_id = shaders::kShapeRectangle;
        switch (snap.selection.shape) {
            case SelectionShape::Rectangle: shape_id = shaders::kShapeRectangle; break;
            case SelectionShape::Circle: shape_id = shaders::kShapeCircle; break;
            case SelectionShape::Ellipse: shape_id = shaders::kShapeEllipse; break;
            case SelectionShape::RoundedRectangle: shape_id = shaders::kShapeRounded; break;
        }
        const float corner_px = static_cast<float>(scale_px(snap.selection.corner_radius_px, scale));
        const bool border_on = show_border.load(std::memory_order_relaxed);
        const float opacity =
            static_cast<float>(std::clamp(opacity_pct.load(std::memory_order_relaxed), 20, 100)) /
            100.0f;
        const float cfilter_val =
            static_cast<float>(color_filter.load(std::memory_order_relaxed));
        const float crosshair_val = show_crosshair.load(std::memory_order_relaxed) ? 1.0f : 0.0f;

        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        context->VSSetShader(vs, nullptr, 0);
        context->PSSetShader(ps, nullptr, 0);
        context->PSSetSamplers(0, 1, &sampler);
        context->RSSetState(raster);
        const float blend_factor[4] = {0, 0, 0, 0};
        context->OMSetBlendState(blend, blend_factor, 0xffffffff);
        context->VSSetConstantBuffers(0, 1, &cbuffer);
        context->PSSetConstantBuffers(0, 1, &cbuffer);

        const bool interactive = snap.interaction_state != InteractionState::Off;
        const auto& src_textures = frozen_active ? frozen_textures : tile_textures;
        const auto& src_rects = frozen_active ? frozen_rects : tile_rects;
        const auto& src_rotations = frozen_active ? frozen_rotations : tile_rotations;

        std::size_t drawn = 0;
        for (std::size_t i = 0; i < src_rects.size(); ++i) {
            if (i >= src_textures.size() || !src_textures[i]) continue;

            // Skip rather than wait: a frame that is still being copied is not
            // worth stalling the render loop for, and the next iteration will
            // pick it up. Frozen copies are owned exclusively by the render
            // thread and carry no keyed mutex.
            IDXGIKeyedMutex* mutex =
                (!frozen_active && i < tile_mutexes.size()) ? tile_mutexes[i] : nullptr;
            if (mutex && mutex->AcquireSync(0, 0) != S_OK) continue;

            const RectPx over = intersect(visible_src, src_rects[i]);
            if (is_empty(over)) {
                if (mutex) mutex->ReleaseSync(0);
                continue;
            }

            // Map the monitor's overlapping part into both client space and UV.
            const RectPx tile_dest{
                map_edge(over.left, visible_src.left, width_of(visible_src), dest.left,
                         width_of(dest)),
                map_edge(over.top, visible_src.top, height_of(visible_src), dest.top,
                         height_of(dest)),
                map_edge(over.right, visible_src.left, width_of(visible_src), dest.left,
                         width_of(dest)),
                map_edge(over.bottom, visible_src.top, height_of(visible_src), dest.top,
                         height_of(dest)),
            };
            if (is_empty(tile_dest)) {
                if (mutex) mutex->ReleaseSync(0);
                continue;
            }

            const RectPx mon = src_rects[i];
            if (width_of(mon) <= 0 || height_of(mon) <= 0) {
                if (mutex) mutex->ReleaseSync(0);
                continue;
            }
            const int rotation = (i < src_rotations.size()) ? src_rotations[i] : 0;
            float u0 = 0.0f;
            float v0 = 0.0f;
            float ux = 0.0f;
            float vx = 0.0f;
            float uy = 0.0f;
            float vy = 0.0f;
            desktop_to_uv(mon, rotation, over.left, over.top, u0, v0);
            desktop_to_uv(mon, rotation, over.right, over.top, ux, vx);
            desktop_to_uv(mon, rotation, over.left, over.bottom, uy, vy);

            ShaderParams params{};
            params.dest_rect[0] = static_cast<float>(tile_dest.left);
            params.dest_rect[1] = static_cast<float>(tile_dest.top);
            params.dest_rect[2] = static_cast<float>(tile_dest.right);
            params.dest_rect[3] = static_cast<float>(tile_dest.bottom);
            params.uv_origin[0] = u0;
            params.uv_origin[1] = v0;
            params.uv_origin[2] = ux - u0;
            params.uv_origin[3] = vx - v0;
            params.uv_dy[0] = uy - u0;
            params.uv_dy[1] = vy - v0;
            params.mask_rect[0] = static_cast<float>(mask_rect.left);
            params.mask_rect[1] = static_cast<float>(mask_rect.top);
            params.mask_rect[2] = static_cast<float>(mask_rect.right);
            params.mask_rect[3] = static_cast<float>(mask_rect.bottom);
            params.shape_params[0] = shape_id;
            params.shape_params[1] = corner_px;
            // The border is a feel constant: 2 px at 100 % scaling, scaled
            // with the monitor the window sits on.
            params.shape_params[2] =
                border_on
                    ? static_cast<float>(::MulDiv(2, ::GetDpiForWindow(cfg.hwnd), 96))
                    : 0.0f;
            params.shape_params[3] = bicubic ? 1.0f : 0.0f;
            params.viewport_size[0] = static_cast<float>(client_w);
            params.viewport_size[1] = static_cast<float>(client_h);
            params.viewport_size[2] = 1.0f / static_cast<float>(client_w);
            params.viewport_size[3] = 1.0f / static_cast<float>(client_h);
            // Subtle amber border when frozen so the user can tell at a glance
            // that the frame is paused; normal accent blue otherwise.
            if (frozen_active) {
                params.style[0] = 0.96f;
                params.style[1] = 0.62f;
                params.style[2] = 0.14f;
            } else {
                params.style[0] = 0.18f;
                params.style[1] = 0.62f;
                params.style[2] = 1.00f;
            }
            params.style[3] = (border_on && interactive) ? 1.0f : 0.0f;
            params.effects[0] = opacity;
            params.effects[1] = cfilter_val;
            params.effects[2] = crosshair_val;
            params.effects[3] = 0.0f;

            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (SUCCEEDED(context->Map(cbuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
                std::memcpy(mapped.pData, &params, sizeof(params));
                context->Unmap(cbuffer, 0);
            }

            ID3D11ShaderResourceView* srv = nullptr;
            if (SUCCEEDED(device->CreateShaderResourceView(src_textures[i], nullptr, &srv))) {
                context->PSSetShaderResources(0, 1, &srv);
                context->Draw(4, 0);
                ID3D11ShaderResourceView* none = nullptr;
                context->PSSetShaderResources(0, 1, &none);
                srv->Release();
            }
            if (mutex) mutex->ReleaseSync(0);
            ++drawn;
        }
        if (drawn > 0) {
            stats.active_filter = bicubic ? ScaleFilter::Bicubic
                                         : (sampler == sampler_point ? ScaleFilter::Point
                                                                     : ScaleFilter::Bilinear);
            draw_cursor_overlay(visible_src, dest, mask_rect, shape_id, corner_px, opacity);
        }
        end_gpu_timer();
        if (drawn == 0) stats.frames_skipped++;
        return drawn > 0;
    }

    void present() {
        if (!swapchain) return;
        // Do not wait on vsync here: the loop paces itself, and blocking in
        // Present on a composition swap chain costs a whole extra vblank, which
        // is what halves the achievable frame rate.
        const HRESULT hr = swapchain->Present(0, 0);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            stats.device_resets++;
            throw DeviceRemoved("swap chain device removed");
        }
        if (hr == DXGI_STATUS_OCCLUDED) {
            // Completely covered: nothing to show, so stop burning frames.
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return;
        }
        stats.frames_presented++;
    }

    void update_fps(bool presented = true) {
        const auto now = std::chrono::steady_clock::now();
        if (presented) ++fps_window_frames;
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 now - fps_window_start)
                                 .count();
        if (elapsed >= 500) {
            stats.present_fps = static_cast<double>(fps_window_frames) * 1000.0 /
                                static_cast<double>(elapsed);
            fps_window_frames = 0;
            fps_window_start = now;
        }
    }

    void pace() {
        const int fps = std::max(15, target_fps.load());
        const auto frame_budget = std::chrono::microseconds(1000000 / fps);
        const auto now = std::chrono::steady_clock::now();
        if (last_pace_.time_since_epoch().count() != 0) {
            const auto spent = now - last_pace_;
            const auto remaining = frame_budget - spent;
            // Sleeping for a sliver is counter-productive: the scheduler
            // overshoots a sub-millisecond request by milliseconds, which costs
            // more frames than the sleep could ever save.
            if (remaining > std::chrono::microseconds(1500))
                std::this_thread::sleep_for(remaining);
        }
        last_pace_ = std::chrono::steady_clock::now();
    }
};

RenderService::RenderService(const Config& cfg, SnapshotMailbox& mailbox)
    : impl_(std::make_unique<Impl>()) {
    impl_->cfg = cfg;
    impl_->mailbox = &mailbox;
    impl_->target_fps = cfg.target_fps;
    impl_->filter = static_cast<int>(cfg.filter);
    impl_->show_border = cfg.show_border;
    impl_->opacity_pct = std::clamp(cfg.window_opacity_pct, 20, 100);
    impl_->color_filter = static_cast<int>(cfg.color_filter);
    impl_->show_crosshair = cfg.show_crosshair;
    impl_->show_cursor = cfg.show_cursor;
    impl_->scale_cursor = cfg.scale_cursor;
    impl_->fps_window_start = std::chrono::steady_clock::now();
}

RenderService::~RenderService() {
    Impl::complete_copy_callbacks(impl_->take_copy_callbacks(true), false, 0, 0);
    impl_->release_all(false);
}

void RenderService::submit_snapshot(const RenderSnapshot& snapshot) noexcept {
    impl_->mailbox->submit(snapshot);
}

void RenderService::request_stop() noexcept {
    impl_->stop_requested = true;
}

void RenderService::notify_client_size(SizePx size_px) noexcept {
    impl_->pending_client_w = size_px.width;
    impl_->pending_client_h = size_px.height;
}

void RenderService::set_target_fps(int fps) noexcept {
    impl_->target_fps = fps;
}

void RenderService::set_filter(ScaleFilter filter) noexcept {
    if (impl_->filter.exchange(static_cast<int>(filter)) != static_cast<int>(filter))
        impl_->redraw_requested.store(true, std::memory_order_release);
}

void RenderService::set_exclude_from_capture(bool enable) noexcept {
    impl_->cfg.exclude_from_capture = enable;
    // Also apply it now, so flipping the setting is visible immediately rather
    // than only at the next time the composition is rebuilt.
    if (impl_->cfg.hwnd != nullptr) {
        SetWindowDisplayAffinity(impl_->cfg.hwnd,
                                 enable ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
    }
}

void RenderService::set_show_border(bool enable) noexcept {
    if (impl_->show_border.exchange(enable) != enable) impl_->redraw_requested.store(true, std::memory_order_release);
}

void RenderService::set_opacity_pct(int pct) noexcept {
    const int clamped = std::clamp(pct, 20, 100);
    if (impl_->opacity_pct.exchange(clamped) != clamped) impl_->redraw_requested.store(true, std::memory_order_release);
}

void RenderService::set_color_filter(ColorFilter filter) noexcept {
    if (impl_->color_filter.exchange(static_cast<int>(filter)) != static_cast<int>(filter))
        impl_->redraw_requested.store(true, std::memory_order_release);
}

void RenderService::set_show_crosshair(bool enable) noexcept {
    if (impl_->show_crosshair.exchange(enable) != enable) impl_->redraw_requested.store(true, std::memory_order_release);
}

void RenderService::set_show_cursor(bool enable) noexcept {
    if (impl_->show_cursor.exchange(enable) != enable) impl_->redraw_requested.store(true, std::memory_order_release);
}

void RenderService::set_scale_cursor(bool enable) noexcept {
    if (impl_->scale_cursor.exchange(enable) != enable) impl_->redraw_requested.store(true, std::memory_order_release);
}

void RenderService::set_frozen(bool frozen) noexcept {
    if (impl_->freeze_requested.exchange(frozen) != frozen) impl_->redraw_requested.store(true, std::memory_order_release);
}

bool RenderService::is_frozen() const noexcept {
    return impl_->freeze_requested.load(std::memory_order_acquire);
}

std::vector<RectPx> RenderService::frozen_monitor_rects() const {
    std::lock_guard<std::mutex> lock(impl_->stats_mutex);
    return impl_->published_frozen_rects;
}

void RenderService::request_copy_to_clipboard(std::function<void(bool ok, int width, int height)> on_done) {
    bool accepted = false;
    {
        std::lock_guard<std::mutex> lock(impl_->copy_mutex);
        if (impl_->accepting_copy_requests) {
            impl_->copy_callbacks.push_back(std::move(on_done));
            accepted = true;
        }
    }
    if (!accepted) {
        Impl::complete_copy_callbacks({std::move(on_done)}, false, 0, 0);
    }
}

RenderStats RenderService::stats() const noexcept {
    std::lock_guard<std::mutex> lock(impl_->stats_mutex);
    return impl_->published;
}

std::string RenderService::adapter_description() const {
    return impl_->adapter_desc;
}

RenderExitReason RenderService::run(std::stop_token stop_token) {
    struct FailPendingCopiesOnExit {
        Impl* impl;
        ~FailPendingCopiesOnExit() {
            Impl::complete_copy_callbacks(impl->take_copy_callbacks(true), false, 0, 0);
        }
    } fail_pending_copies{impl_.get()};

    if (!g_d3d_compile) load_d3dcompiler();

    RECT client{};
    ::GetClientRect(impl_->cfg.hwnd, &client);
    impl_->client_w = static_cast<UINT>(std::max<LONG>(1, client.right - client.left));
    impl_->client_h = static_cast<UINT>(std::max<LONG>(1, client.bottom - client.top));

    // The device is created on the first frame that actually needs it, and torn
    // down again whenever the magnifier is switched off. Holding a D3D11 device
    // and a composition swap chain while idle would cost tens of megabytes of
    // driver working set for nothing, which is exactly the idle budget the
    // design sets (and its own Off transition says "stop presenting and release
    // the session").
    auto ensure_initialized = [this]() -> const char* {
        if (impl_->device) return nullptr;
        if (!g_d3d_compile && !load_d3dcompiler()) {
            return "d3dcompiler_47.dll or its D3DCompile entry point is unavailable";
        }
        if (FAILED(impl_->create_device())) return "D3D11CreateDevice failed";
        if (FAILED(impl_->create_pipeline())) {
            static std::string detail;
            detail = impl_->last_shader_error.empty() ? std::string("no compiler diagnostic")
                                                      : impl_->last_shader_error;
            impl_->release_all();
            static std::string message;
            message = "shader compilation failed: " + detail;
            return message.c_str();
        }
        if (FAILED(impl_->create_composition())) {
            impl_->release_all();
            return "DirectComposition setup failed";
        }
        impl_->dcomp_device->Commit();
        return nullptr;
    };

    // The capture backends publish an opaque token per output. Resolve each
    // token once per output and keep the texture for reuse.
    std::uint64_t last_seq = 0;
    RenderSnapshot snap{};
    bool have_snapshot = false;
    int consecutive_failures = 0;

    while (!stop_token.stop_requested() && !impl_->stop_requested.load()) {
        try {
            ++impl_->stats.loop_ticks;
            impl_->frame_dirty |= impl_->redraw_requested.exchange(false, std::memory_order_acquire);
            SnapshotMailbox::Entry entry{};
            if (impl_->mailbox->take_latest(entry, last_seq)) {
                snap = entry.snapshot;
                ++impl_->stats.snapshot_updates;
                impl_->frame_dirty = true;
                have_snapshot = true;
                impl_->stats.consumed_sequence = entry.sequence;
                impl_->stats.consumed_state =
                    static_cast<std::uint32_t>(snap.interaction_state);
            }

            impl_->apply_pending_resize();

            // Nothing to show while the magnifier is off: release the whole GPU
            // session and idle at a low rate, so the process costs effectively
            // no memory or CPU when it is not in use.
            if (!have_snapshot || snap.interaction_state == InteractionState::Off) {
                impl_->freeze_requested.store(false, std::memory_order_relaxed);
                impl_->freeze_retry_count = 0;
                Impl::complete_copy_callbacks(impl_->take_copy_callbacks(), false, 0, 0);
                if (impl_->device) impl_->release_all();
                impl_->stats.stage = RenderStats::StageIdle;
                impl_->stats.present_fps = 0;
                impl_->fps_window_frames = 0;
                impl_->fps_window_start = std::chrono::steady_clock::now();
                impl_->publish_stats();
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const bool was_initialized = impl_->device != nullptr;
            if (const char* failure = ensure_initialized()) {
                impl_->release_all();
                impl_->stats.stage = RenderStats::StageInitFailed;
                throw RenderInitError(failure);
            }
            if (!was_initialized) impl_->stats.stage = RenderStats::StageInitialized;

            const bool want_freeze = impl_->freeze_requested.load(std::memory_order_acquire);
            if (!want_freeze) {
                impl_->freeze_retry_count = 0;
                if (impl_->frozen_active) impl_->release_frozen_textures();
            }

            // Pull the newest frame from every configured capture backend
            // unless we already hold a frozen GPU snapshot.
            if (!impl_->frozen_active) {
                for (auto* backend : impl_->cfg.captures) {
                    if (!backend) continue;
                    std::optional<GpuFrame> frame;
                    try {
                        // Zero timeout: never stall the render loop waiting for
                        // a desktop that is not changing.
                        frame = backend->acquire(0);
                    } catch (const DeviceRemoved&) {
                        continue;
                    } catch (const std::exception&) {
                        // A session that has been stopped or is still being
                        // rebuilt rejects the call outright. The render thread
                        // must survive that: ending it here would leave the
                        // magnifier permanently blank after one hide.
                        impl_->stats.capture_timeouts++;
                        continue;
                    }
                    if (!frame || !frame->valid) {
                        impl_->stats.capture_timeouts++;
                        continue;
                    }
                    const std::uint32_t idx = frame->output_id;
                    if (idx >= impl_->tile_textures.size()) {
                        impl_->tile_textures.resize(idx + 1, nullptr);
                        impl_->tile_mutexes.resize(idx + 1, nullptr);
                        impl_->tile_tokens.resize(idx + 1, kInvalidToken);
                        impl_->tile_rects.resize(idx + 1, RectPx{});
                        impl_->tile_rotations.resize(idx + 1, 0);
                        impl_->tile_owners.resize(idx + 1, nullptr);
                    }
                    if (impl_->tile_tokens[idx] != frame->texture_token) {
                        ++impl_->stats.capture_updates;
                        const auto view = compute_viewport(snap.selection, snap.magnification).src_sub_rect_px;
                        const auto sel = snap.selection.bounds_px;
                        // Two source pixels cover the entire bicubic footprint.
                        const RectPx visible{sel.left+view.left-2, sel.top+view.top-2,
                                              sel.left+view.right+2, sel.top+view.bottom+2};
                        const RectPx damage = frame->damage_known ? frame->damage_rect_px : frame->desktop_rect_px;
                        impl_->stats.last_damage_px = damage;
                        impl_->stats.last_damage_known = frame->damage_known;
                        impl_->frame_dirty |= !impl_->tile_textures[idx] || intersects(visible, damage);
                        // Retire through the owner: the backend's cache may
                        // still be holding this token's texture.
                        if (impl_->tile_owners[idx] &&
                            impl_->tile_tokens[idx] != kInvalidToken) {
                            impl_->tile_owners[idx]->retire_texture(impl_->tile_tokens[idx]);
                        }
                        if (impl_->tile_mutexes[idx]) {
                            impl_->tile_mutexes[idx]->Release();
                            impl_->tile_mutexes[idx] = nullptr;
                        }
                        impl_->tile_textures[idx] =
                            backend->resolve_texture(frame->texture_token, impl_->device);
                        impl_->tile_tokens[idx] = frame->texture_token;
                        impl_->tile_rects[idx] = frame->desktop_rect_px;
                        impl_->tile_rotations[idx] = frame->rotation;
                        impl_->tile_owners[idx] = backend;
                        if (impl_->tile_textures[idx]) {
                            // The capture side writes through a keyed mutex, so
                            // the renderer has to observe it too or it would be
                            // sampling a texture mid-copy.
                            IDXGIKeyedMutex* mutex = nullptr;
                            if (SUCCEEDED(impl_->tile_textures[idx]->QueryInterface(
                                    __uuidof(IDXGIKeyedMutex),
                                    reinterpret_cast<void**>(&mutex)))) {
                                impl_->tile_mutexes[idx] = mutex;
                            }
                        }
                    }
                }
                if (want_freeze) {
                    impl_->frame_dirty = true;
                    if (impl_->capture_frozen_snapshot(snap)) {
                        impl_->freeze_retry_count = 0;
                    } else if (++impl_->freeze_retry_count >= RenderService::Impl::kMaxFreezeRetries) {
                        impl_->freeze_retry_count = 0;
                        impl_->freeze_requested.store(false, std::memory_order_release);
                        if (impl_->cfg.on_freeze_failed) impl_->cfg.on_freeze_failed();
                    }
                }
            }

            // Desktop duplication omits pointer-only updates. A live cursor
            // can therefore dirty the composed view without a new tile token.
            if (impl_->show_cursor.load() && !impl_->frozen_active) {
                CURSORINFO ci{};
                ci.cbSize = sizeof(ci);
                const bool have = ::GetCursorInfo(&ci) != FALSE;
                if (have != impl_->have_last_cursor || (have &&
                    (ci.flags != impl_->last_cursor.flags || ci.hCursor != impl_->last_cursor.hCursor ||
                     ci.ptScreenPos.x != impl_->last_cursor.ptScreenPos.x ||
                     ci.ptScreenPos.y != impl_->last_cursor.ptScreenPos.y))) {
                    impl_->frame_dirty = true;
                    ++impl_->stats.cursor_updates;
                }
                impl_->have_last_cursor = have;
                impl_->last_cursor = ci;
            }
            {
                std::lock_guard<std::mutex> lock(impl_->copy_mutex);
                impl_->frame_dirty |= !impl_->copy_callbacks.empty();
            }
            impl_->frame_dirty |= impl_->reassert_affinity;
            if (!impl_->frame_dirty) {
                ++impl_->stats.frames_skipped;
                impl_->poll_gpu_time();
                impl_->update_fps(false);
                impl_->publish_stats();
                const int fps = std::max(15, impl_->target_fps.load());
                // Leave headroom within a 60Hz frame for capture publication
                // and composition; a full-frame idle sleep can miss that slot.
                const auto sleep_us = impl_->frozen_active ? 20000 : std::min(1000000/fps, 8000);
                std::this_thread::sleep_for(std::chrono::microseconds(sleep_us));
                continue;
            }
            impl_->stats.stage = RenderStats::StageCaptured;
            const bool rendered = impl_->render_frame(snap);
            impl_->frame_dirty = !rendered;
            impl_->stats.stage = RenderStats::StageRendered;
            auto copy_callbacks = rendered ? impl_->take_copy_callbacks()
                                           : std::vector<Impl::CopyCallback>{};
            if (!copy_callbacks.empty()) {
                const float op =
                    static_cast<float>(std::clamp(impl_->opacity_pct.load(std::memory_order_relaxed),
                                                  20, 100)) /
                    100.0f;
                int cw = 0;
                int ch = 0;
                const bool copied = impl_->copy_backbuffer_to_clipboard(op, cw, ch);
                Impl::complete_copy_callbacks(std::move(copy_callbacks), copied, cw, ch);
            }
            const auto frames_before = impl_->stats.frames_presented;
            impl_->present();
            impl_->stats.stage = RenderStats::StagePresented;
            // Second half of the affinity transition described in
            // create_composition(): restore the configured value now that the
            // rebuilt target is actually presenting a frame.
            if (impl_->reassert_affinity) {
                impl_->reassert_affinity = false;
                SetWindowDisplayAffinity(
                    impl_->cfg.hwnd,
                    impl_->cfg.exclude_from_capture ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
            }
            impl_->update_fps(impl_->stats.frames_presented != frames_before);
            impl_->pace();
            impl_->publish_stats();
            consecutive_failures = 0;
        } catch (const DeviceRemoved&) {
            impl_->stats.device_resets++;
            ++consecutive_failures;
            if (consecutive_failures > 3) {
                impl_->release_all();
                return RenderExitReason::DeviceRemoved;
            }
            impl_->release_all();
            if (FAILED(impl_->create_device()) || FAILED(impl_->create_pipeline()) ||
                FAILED(impl_->create_composition())) {
                impl_->release_all();
                return RenderExitReason::DeviceRemoved;
            }
            impl_->dcomp_device->Commit();
        }
    }

    impl_->release_all();
    return RenderExitReason::StopRequested;
}

}  // namespace mag
