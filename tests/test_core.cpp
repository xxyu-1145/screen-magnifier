// tests/test_core.cpp — self-contained unit tests for the core domain layer.
//
// No test framework: the acceptance criteria are about exact integer geometry,
// so a tiny check macro plus a fixed seed keeps this buildable with the same
// zig/clang invocation as the app.
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

#include "core/config.h"
#include "core/event_bus.h"
#include "core/hit_test.h"
#include "core/interaction_state_machine.h"
#include "core/magnification_controller.h"
#include "core/selection_controller.h"
#include "core/types.h"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool ok, const char* expr, int line) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL line %d: %s\n", line, expr);
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

#define CHECK_THROWS(expr, extype)                                                        \
    do {                                                                                  \
        bool threw = false;                                                               \
        try {                                                                             \
            (void)(expr);                                                                 \
        } catch (const extype&) {                                                         \
            threw = true;                                                                 \
        } catch (...) {                                                                   \
        }                                                                                 \
        ++g_checks;                                                                       \
        if (!threw) {                                                                     \
            ++g_failures;                                                                 \
            std::printf("FAIL line %d: %s did not throw %s\n", __LINE__, #expr, #extype); \
        }                                                                                 \
    } while (false)

using mag::Px;
using mag::Q16;
using mag::RectPx;

RectPx mk(Px l, Px t, Px r, Px b) { return RectPx{l, t, r, b}; }

bool same_rect(const RectPx& r, Px l, Px t, Px rr, Px b) {
    return r.left == l && r.top == t && r.right == rr && r.bottom == b;
}

// ---------------------------------------------------------------------------
// Test doubles
// ---------------------------------------------------------------------------

class RecordingBus final : public mag::IEventBus {
public:
    bool publish(const mag::AppEvent& event) noexcept override {
        events.push_back(event.payload);
        return true;
    }
    std::size_t drain(std::size_t) override { return 0; }

    std::vector<mag::Payload> events;
};

template <typename T>
std::size_t count_of(const std::vector<mag::Payload>& events) {
    std::size_t n = 0;
    for (const mag::Payload& p : events) {
        if (std::holds_alternative<T>(p)) ++n;
    }
    return n;
}

bool last_selection(const RecordingBus& bus, mag::SelectionConfig& out) {
    for (auto it = bus.events.rbegin(); it != bus.events.rend(); ++it) {
        if (const auto* sc = std::get_if<mag::SelectionChanged>(&*it)) {
            out = sc->value;
            return true;
        }
    }
    return false;
}

struct HandlerProbe {
    int count{0};
    int first_index{-1};
    int last_index{-1};
    std::uint32_t last_id{0};
};

void count_handler(void* ctx, const mag::AppEvent& event) {
    auto* probe = static_cast<HandlerProbe*>(ctx);
    if (probe->count == 0) probe->first_index = static_cast<int>(event.payload.index());
    probe->last_index = static_cast<int>(event.payload.index());
    if (const auto* hk = std::get_if<mag::HotkeyPressed>(&event.payload)) probe->last_id = hk->id;
    ++probe->count;
}

class FakeOverlay final : public mag::IOverlayWindow {
public:
    void show() noexcept override { shown = true; }
    void hide() noexcept override { shown = false; }
    void set_hit_test_transparent(bool transparent) override { hit_transparent = transparent; }
    void show_edge_hint() noexcept override { hint = true; }
    void hide_edge_hint() noexcept override { hint = false; }

    bool shown{false};
    bool hit_transparent{false};
    bool hint{false};
};

class FakeCapture final : public mag::ICaptureControl {
public:
    void start() noexcept override { ++starts; }
    void stop() noexcept override { ++stops; }
    void recover_async() noexcept override { ++recovers; }

    int starts{0};
    int stops{0};
    int recovers{0};
};

// ---------------------------------------------------------------------------
// §3.1 shape membership
// ---------------------------------------------------------------------------

void test_shapes() {
    const mag::SelectionConfig rect{mk(0, 0, 10, 10), mag::SelectionShape::Rectangle, 0};
    CHECK(mag::point_in_shape(rect, {0, 0}));
    CHECK(mag::point_in_shape(rect, {9, 9}));
    CHECK(!mag::point_in_shape(rect, {10, 10}));  // half-open
    CHECK(!mag::point_in_shape(rect, {-1, 0}));
    CHECK(!mag::point_in_shape(rect, {5, 10}));

    // Circle: squared to min(w,h) and centred, so a wide rect hits only the
    // middle band.
    const mag::SelectionConfig circle{mk(0, 0, 20, 10), mag::SelectionShape::Circle, 0};
    CHECK(same_rect(mag::shape_bounds(circle), 5, 0, 15, 10));
    CHECK(mag::point_in_shape(circle, {10, 5}));
    CHECK(mag::point_in_shape(circle, {5, 5}));
    CHECK(!mag::point_in_shape(circle, {0, 5}));   // outside the squared box
    CHECK(!mag::point_in_shape(circle, {19, 5}));
    CHECK(mag::point_in_shape(circle, {10, 0}));   // on the boundary at the top
    CHECK(!mag::point_in_shape(circle, {15, 0}));  // corner of the squared box
    CHECK(!mag::point_in_shape(circle, {5, 0}));

    const mag::SelectionConfig square_circle{mk(0, 0, 10, 10), mag::SelectionShape::Circle, 0};
    CHECK(same_rect(mag::shape_bounds(square_circle), 0, 0, 10, 10));
    CHECK(mag::point_in_shape(square_circle, {5, 5}));
    CHECK(mag::point_in_shape(square_circle, {0, 5}));
    CHECK(!mag::point_in_shape(square_circle, {0, 0}));

    // Ellipse: independent half-axes.
    const mag::SelectionConfig ellipse{mk(0, 0, 20, 10), mag::SelectionShape::Ellipse, 0};
    CHECK(mag::point_in_shape(ellipse, {10, 5}));
    CHECK(mag::point_in_shape(ellipse, {0, 5}));
    CHECK(mag::point_in_shape(ellipse, {19, 5}));
    CHECK(mag::point_in_shape(ellipse, {10, 0}));
    CHECK(!mag::point_in_shape(ellipse, {0, 0}));
    CHECK(!mag::point_in_shape(ellipse, {19, 9}));

    // Rounded rectangle: centre bands plus the four corner quadrants.
    const mag::SelectionConfig rounded{mk(0, 0, 20, 20), mag::SelectionShape::RoundedRectangle, 5};
    CHECK(mag::point_in_shape(rounded, {0, 10}));
    CHECK(mag::point_in_shape(rounded, {10, 0}));
    CHECK(mag::point_in_shape(rounded, {5, 5}));
    CHECK(mag::point_in_shape(rounded, {2, 2}));
    CHECK(!mag::point_in_shape(rounded, {1, 1}));
    CHECK(!mag::point_in_shape(rounded, {0, 0}));
    CHECK(!mag::point_in_shape(rounded, {19, 0}));
    CHECK(!mag::point_in_shape(rounded, {0, 19}));
    CHECK(!mag::point_in_shape(rounded, {25, 10}));

    // A zero radius degenerates to the plain rectangle.
    const mag::SelectionConfig sharp{mk(0, 0, 20, 20), mag::SelectionShape::RoundedRectangle, 0};
    CHECK(mag::point_in_shape(sharp, {0, 0}));
    CHECK(mag::point_in_shape(sharp, {19, 19}));
    CHECK(!mag::point_in_shape(sharp, {20, 19}));

    // Empty geometry never claims a pixel.
    const mag::SelectionConfig empty{mk(5, 5, 5, 20), mag::SelectionShape::Rectangle, 0};
    CHECK(!mag::point_in_shape(empty, {5, 5}));

    // Far larger than any real virtual desktop: every intermediate product
    // still fits in int64, so the result stays exact.
    const mag::SelectionConfig huge{mk(-40000, -40000, 40000, 40000),
                                    mag::SelectionShape::Ellipse, 0};
    CHECK(mag::point_in_shape(huge, {0, 0}));
    CHECK(mag::point_in_shape(huge, {0, 39999}));
    CHECK(!mag::point_in_shape(huge, {39999, 39999}));
}

void test_handles() {
    const mag::SelectionConfig sel{mk(0, 0, 100, 100), mag::SelectionShape::Rectangle, 0};
    CHECK(mag::handle_at(sel, {0, 0}) == mag::ResizeHandle::TopLeft);
    CHECK(mag::handle_at(sel, {99, 99}) == mag::ResizeHandle::BottomRight);
    CHECK(mag::handle_at(sel, {99, 0}) == mag::ResizeHandle::TopRight);
    CHECK(mag::handle_at(sel, {0, 99}) == mag::ResizeHandle::BottomLeft);
    CHECK(mag::handle_at(sel, {0, 50}) == mag::ResizeHandle::Left);
    CHECK(mag::handle_at(sel, {99, 50}) == mag::ResizeHandle::Right);
    CHECK(mag::handle_at(sel, {50, 0}) == mag::ResizeHandle::Top);
    CHECK(mag::handle_at(sel, {50, 99}) == mag::ResizeHandle::Bottom);
    CHECK(mag::handle_at(sel, {50, 50}) == mag::ResizeHandle::Move);
    CHECK(mag::handle_at(sel, {4, 50}) == mag::ResizeHandle::Left);
    CHECK(mag::handle_at(sel, {5, 50}) == mag::ResizeHandle::Move);
    CHECK(mag::handle_at(sel, {-1, 50}) == mag::ResizeHandle::None);
    CHECK(mag::handle_at(sel, {150, 50}) == mag::ResizeHandle::None);
    CHECK(mag::handle_at(sel, {50, 500}) == mag::ResizeHandle::None);
    CHECK(mag::handle_at(sel, {50, 50}, 0) == mag::ResizeHandle::Move);

    // A corner of the bounding rect is outside the circle.
    const mag::SelectionConfig circle{mk(0, 0, 100, 100), mag::SelectionShape::Circle, 0};
    CHECK(mag::handle_at(circle, {0, 0}) == mag::ResizeHandle::None);
    CHECK(mag::handle_at(circle, {3, 50}) == mag::ResizeHandle::Left);
}

void test_corner_radius_and_conform() {
    CHECK(mag::clamp_corner_radius(100, mk(0, 0, 20, 10)) == 5);
    CHECK(mag::clamp_corner_radius(3, mk(0, 0, 20, 10)) == 3);
    CHECK(mag::clamp_corner_radius(0, mk(0, 0, 20, 10)) == 0);
    CHECK(mag::clamp_corner_radius(-4, mk(0, 0, 20, 10)) == 0);
    CHECK(mag::clamp_corner_radius(7, mk(0, 0, 0, 0)) == 0);

    const mag::SelectionConfig circle{mk(0, 0, 20, 10), mag::SelectionShape::Circle, 9};
    const mag::SelectionConfig conformed = mag::conform_to_shape(circle);
    CHECK(same_rect(conformed.bounds_px, 5, 0, 15, 10));
    CHECK(conformed.corner_radius_px == 5);

    const mag::SelectionConfig rounded{mk(0, 0, 20, 10), mag::SelectionShape::RoundedRectangle, 99};
    const mag::SelectionConfig rounded_ok = mag::conform_to_shape(rounded);
    CHECK(same_rect(rounded_ok.bounds_px, 0, 0, 20, 10));
    CHECK(rounded_ok.corner_radius_px == 5);

    const mag::SelectionConfig rect{mk(0, 0, 20, 10), mag::SelectionShape::Rectangle, 7};
    const mag::SelectionConfig rect_ok = mag::conform_to_shape(rect);
    // A rectangle ignores the corner radius but must not discard it: zeroing it
    // here meant switching to Rounded and back silently produced a plain
    // rectangle, because the radius the user chose had been thrown away.
    CHECK(rect_ok.corner_radius_px == 5);
    CHECK(same_rect(rect_ok.bounds_px, 0, 0, 20, 10));
}

// ---------------------------------------------------------------------------
// §5.4 fixed-point exactness
// ---------------------------------------------------------------------------

void test_fixed_point() {
    const Q16 factors[] = {mag::kQ16One, mag::kQ16One * 2, mag::kQ16One * 4, mag::kQ16One * 8,
                           mag::kFactorMax};
    for (Q16 f : factors) {
        CHECK(mag::scale_px(0, f) == 0);
        CHECK(mag::scale_px(1, f) == static_cast<Px>(f / mag::kQ16One));
        CHECK(mag::scale_px(320, f) == static_cast<Px>(320 * (f / mag::kQ16One)));
    }
    CHECK(mag::scale_px(320, mag::kQ16One) == 320);
    CHECK(mag::scale_px(320, mag::kQ16One * 2) == 640);
    CHECK(mag::scale_px(320, mag::kQ16One * 4) == 1280);
    CHECK(mag::scale_px(320, mag::kQ16One * 8) == 2560);
    CHECK(mag::scale_px(320, mag::kFactorMax) == 3200);
    CHECK(mag::scale_px(120, mag::kFactorMax) == 1200);
    CHECK(mag::scale_px(1, mag::kQ16One + mag::kQ16One / 2) == 2);  // half rounds up
    CHECK(mag::scale_px(3, mag::kQ16One / 2) == 2);                 // 1.5 -> 2
    CHECK(mag::scale_px(16384, mag::kFactorMax) == 163840);         // 10x, no overflow
    CHECK(mag::q16_to_double(mag::kQ16One * 4) == 4.0);
    CHECK(mag::q16_from_double(2.5) == 163840u);
}

// ---------------------------------------------------------------------------
// Event bus and snapshot mailbox
// ---------------------------------------------------------------------------

void test_event_bus() {
    {
        mag::BoundedEventBus bus(2);
        CHECK(bus.size() == 0);
        CHECK(bus.dropped_count() == 0);
        CHECK(bus.publish(mag::make_event(mag::StateChanged{mag::InteractionState::Off})));
        CHECK(bus.publish(mag::make_event(mag::StateChanged{mag::InteractionState::Interactive})));
        CHECK(bus.size() == 2);
        CHECK(!bus.publish(mag::make_event(mag::StateChanged{mag::InteractionState::Off})));
        CHECK(bus.dropped_count() == 1);
        CHECK(bus.size() == 2);
        CHECK(bus.drain(1) == 1);
        CHECK(bus.size() == 1);
        CHECK(bus.drain(5) == 1);
        CHECK(bus.drain(5) == 0);
        CHECK_THROWS(bus.drain(0), std::invalid_argument);
    }
    {
        const int hotkey_index = static_cast<int>(mag::Payload{mag::HotkeyPressed{}}.index());
        const int quit_index = static_cast<int>(mag::Payload{mag::QuitRequested{}}.index());

        mag::BoundedEventBus bus(8);
        HandlerProbe probe;
        bus.set_handler(&count_handler, &probe);
        CHECK(bus.publish(mag::make_event(mag::HotkeyPressed{3})));
        CHECK(bus.publish(mag::make_event(mag::QuitRequested{})));
        CHECK(bus.publish(mag::make_event(mag::HotkeyPressed{4})));
        CHECK(bus.drain(2) == 2);
        CHECK(probe.count == 2);
        CHECK(probe.first_index == hotkey_index);
        CHECK(probe.last_index == quit_index);
        CHECK(bus.size() == 1);
        CHECK(bus.drain(10) == 1);
        CHECK(probe.count == 3);
        CHECK(probe.last_index == hotkey_index);
        CHECK(probe.last_id == 4u);
    }
    {
        // Timestamp and source thread survive the round trip.
        const mag::AppEvent meta = mag::make_event(mag::QuitRequested{}, 12345, 7);
        CHECK(meta.timestamp_qpc == 12345u);
        CHECK(meta.source_thread == 7u);
        CHECK(std::holds_alternative<mag::QuitRequested>(meta.payload));
    }
    {
        mag::SnapshotMailbox box;
        mag::SnapshotMailbox::Entry entry;
        mag::RenderSnapshot snap;
        std::uint64_t last = 0;
        CHECK(!box.take_latest(entry, last));
        CHECK(!box.peek(snap));
        CHECK(box.sequence() == 0);

        mag::RenderSnapshot s;
        s.revision = 42;
        s.magnification.factor_q16 = mag::kQ16One * 2;
        box.submit(s);
        CHECK(box.sequence() == 1);
        CHECK(box.peek(snap));
        CHECK(snap == s);
        CHECK(box.take_latest(entry, last));
        CHECK(entry.sequence == 1);
        CHECK(last == 1);
        CHECK(entry.snapshot == s);
        CHECK(!box.take_latest(entry, last));  // nothing newer
        box.submit(s);
        CHECK(box.sequence() == 2);
        CHECK(box.take_latest(entry, last));
        CHECK(entry.sequence == 2);
        CHECK(last == 2);
    }
    {
        mag::HotkeyAction out{};
        CHECK(std::strcmp(mag::hotkey_action_name(mag::HotkeyAction::ToggleMagnifier),
                          "ToggleMagnifier") == 0);
        CHECK(std::strcmp(mag::hotkey_action_name(mag::HotkeyAction::TogglePassThrough),
                          "TogglePassThrough") == 0);
        CHECK(std::strcmp(mag::hotkey_action_name(mag::HotkeyAction::Preset3), "Preset3") == 0);
        CHECK(std::strcmp(mag::hotkey_action_name(mag::HotkeyAction::ShrinkHeight),
                          "ShrinkHeight") == 0);
        CHECK(std::strcmp(mag::hotkey_action_name(mag::HotkeyAction::Quit), "Quit") == 0);
        for (std::size_t i = 0; i < mag::kHotkeyCount; ++i) {
            const auto action = static_cast<mag::HotkeyAction>(i);
            const char* name = mag::hotkey_action_name(action);
            CHECK(name != nullptr);
            CHECK(mag::hotkey_action_from_name(name, out));
            CHECK(out == action);
            CHECK(static_cast<std::size_t>(out) == i);
        }
        CHECK(!mag::hotkey_action_from_name(nullptr, out));
        CHECK(!mag::hotkey_action_from_name("", out));
        CHECK(!mag::hotkey_action_from_name("toggleMagnifier", out));
        CHECK(!mag::hotkey_action_from_name("Bogus", out));
    }
}

// ---------------------------------------------------------------------------
// §5.3 selection controller
// ---------------------------------------------------------------------------

void test_selection_controller() {
    const RectPx vb = mk(0, 0, 800, 600);

    RecordingBus bus;
    CHECK_THROWS(mag::SelectionController(bus, mk(5, 5, 5, 60)), std::invalid_argument);
    CHECK_THROWS(mag::SelectionController(bus, mk(0, 0, 0, 0)), std::invalid_argument);

    mag::SelectionController c(bus, vb);
    CHECK(c.virtual_bounds() == vb);
    CHECK(!c.dragging());

    c.set({mk(100, 100, 300, 200), mag::SelectionShape::Rectangle, 0});
    CHECK(same_rect(c.current().bounds_px, 100, 100, 300, 200));
    CHECK(count_of<mag::SelectionChanged>(bus.events) == 1);
    CHECK_THROWS(c.set({mk(10, 10, 10, 40), mag::SelectionShape::Rectangle, 0}),
                 std::invalid_argument);
    CHECK(same_rect(c.current().bounds_px, 100, 100, 300, 200));

    // A config rect larger than the desktop is clipped into it.
    c.set({mk(-50, -50, 5000, 5000), mag::SelectionShape::Rectangle, 0});
    CHECK(same_rect(c.current().bounds_px, 0, 0, 800, 600));

    // transform touches only the edges the handle names.
    c.set({mk(100, 100, 300, 200), mag::SelectionShape::Rectangle, 0});
    c.transform(mag::ResizeHandle::Left, {10, 0});
    CHECK(same_rect(c.current().bounds_px, 110, 100, 300, 200));
    c.transform(mag::ResizeHandle::Left, {-10, 0});
    CHECK(same_rect(c.current().bounds_px, 100, 100, 300, 200));
    c.transform(mag::ResizeHandle::BottomRight, {10, 20});
    CHECK(same_rect(c.current().bounds_px, 100, 100, 310, 220));
    c.transform(mag::ResizeHandle::Move, {-10, -20});
    CHECK(same_rect(c.current().bounds_px, 90, 80, 300, 200));
    CHECK_THROWS(c.transform(mag::ResizeHandle::Left, {210, 0}), std::invalid_argument);
    CHECK(same_rect(c.current().bounds_px, 90, 80, 300, 200));
    // Overshooting an edge flips the rect and normalizes it, per §5.3.
    c.transform(mag::ResizeHandle::Left, {250, 0});
    CHECK(same_rect(c.current().bounds_px, 300, 80, 340, 200));

    // A resize stops at the desktop edge instead of dragging the far edge in.
    mag::SelectionController edge(bus, mk(0, 0, 500, 500));
    edge.set({mk(100, 100, 200, 200), mag::SelectionShape::Rectangle, 0});
    edge.transform(mag::ResizeHandle::Right, {1000, 0});
    CHECK(same_rect(edge.current().bounds_px, 100, 100, 500, 200));
    edge.transform(mag::ResizeHandle::Bottom, {0, 1000});
    CHECK(same_rect(edge.current().bounds_px, 100, 100, 500, 500));
    // A move keeps its size and slides back inside the desktop.
    edge.transform(mag::ResizeHandle::Move, {1000, 1000});
    CHECK(same_rect(edge.current().bounds_px, 100, 100, 500, 500));
    edge.move_to({2000, 2000});
    CHECK(same_rect(edge.current().bounds_px, 100, 100, 500, 500));
    edge.move_to({0, 0});
    CHECK(same_rect(edge.current().bounds_px, 0, 0, 400, 400));

    // nudge moves whole pixels and refuses to leave the desktop.
    mag::SelectionController n(bus, mk(0, 0, 500, 600));
    n.set({mk(100, 100, 200, 200), mag::SelectionShape::Rectangle, 0});
    n.nudge(1, 0);
    CHECK(same_rect(n.current().bounds_px, 101, 100, 201, 200));
    n.nudge(-1, 0);
    n.nudge(0, 0);
    CHECK(same_rect(n.current().bounds_px, 100, 100, 200, 200));
    n.set({mk(0, 0, 50, 50), mag::SelectionShape::Rectangle, 0});
    CHECK_THROWS(n.nudge(-1, 0), std::out_of_range);
    CHECK_THROWS(n.nudge(0, -1), std::out_of_range);
    CHECK(same_rect(n.current().bounds_px, 0, 0, 50, 50));
    n.set({mk(450, 550, 500, 600), mag::SelectionShape::Rectangle, 0});
    CHECK_THROWS(n.nudge(1, 0), std::out_of_range);
    CHECK_THROWS(n.nudge(0, 1), std::out_of_range);
    CHECK(same_rect(n.current().bounds_px, 450, 550, 500, 600));

    // grow/shrink every edge, clipped to the desktop.
    mag::SelectionController g(bus, mk(0, 0, 500, 500));
    g.set({mk(100, 100, 200, 200), mag::SelectionShape::Rectangle, 0});
    g.grow(10, 5);
    CHECK(same_rect(g.current().bounds_px, 90, 95, 210, 205));
    g.grow(-10, -5);
    CHECK(same_rect(g.current().bounds_px, 100, 100, 200, 200));
    CHECK_THROWS(g.grow(-1000, 0), std::invalid_argument);
    CHECK_THROWS(g.grow(0, -1000), std::invalid_argument);
    CHECK(same_rect(g.current().bounds_px, 100, 100, 200, 200));
    CHECK_THROWS(g.grow(-100, -100), std::invalid_argument);  // exactly collapses

    // Shapes: a circle equalises its axes, a rectangle clears the radius.
    mag::SelectionController s(bus, mk(0, 0, 1000, 1000));
    s.set({mk(0, 0, 100, 50), mag::SelectionShape::Rectangle, 0});
    s.set_shape(mag::SelectionShape::Circle);
    CHECK(s.current().shape == mag::SelectionShape::Circle);
    CHECK(same_rect(s.current().bounds_px, 25, 0, 75, 50));
    s.set_shape(mag::SelectionShape::RoundedRectangle);
    CHECK(same_rect(s.current().bounds_px, 25, 0, 75, 50));
    s.set_corner_radius(9999);
    CHECK(s.current().corner_radius_px == 25);
    s.set_corner_radius(-5);
    CHECK(s.current().corner_radius_px == 0);
    s.set_corner_radius(10);
    CHECK(s.current().corner_radius_px == 10);
    s.set_shape(mag::SelectionShape::Rectangle);
    // The radius survives a trip through Rectangle, so Round -> Rect -> Round
    // keeps the shape the user configured instead of flattening it.
    CHECK(s.current().corner_radius_px == 10);
    s.set_shape(mag::SelectionShape::RoundedRectangle);
    CHECK(s.current().corner_radius_px == 10);

    // Monitor topology change: keep the size, slide back into view.
    s.set({mk(25, 0, 75, 50), mag::SelectionShape::Rectangle, 0});
    s.set_virtual_bounds(mk(0, 0, 60, 60));
    CHECK(s.virtual_bounds() == mk(0, 0, 60, 60));
    CHECK(same_rect(s.current().bounds_px, 10, 0, 60, 50));
    CHECK_THROWS(s.set_virtual_bounds(mk(0, 0, 0, 0)), std::invalid_argument);
    CHECK(s.virtual_bounds() == mk(0, 0, 60, 60));

    // republish re-emits the current value without changing it.
    const std::size_t before = count_of<mag::SelectionChanged>(bus.events);
    s.republish();
    CHECK(count_of<mag::SelectionChanged>(bus.events) == before + 1);
    mag::SelectionConfig published;
    CHECK(last_selection(bus, published));
    CHECK(published == s.current());
}

void test_selection_drag() {
    RecordingBus bus;
    mag::SelectionController c(bus, mk(0, 0, 800, 600));
    c.set({mk(50, 50, 150, 150), mag::SelectionShape::Rectangle, 0});

    CHECK_THROWS(c.update({1, 1}), std::logic_error);
    CHECK(c.commit() == c.current());  // commit with no drag is a no-op

    c.begin({200, 200});
    CHECK(c.dragging());
    CHECK_THROWS(c.begin({10, 10}), std::logic_error);
    c.update({260, 240});
    CHECK(same_rect(c.current().bounds_px, 200, 200, 260, 240));
    const mag::SizePx size = mag::size_of(c.current().bounds_px);
    CHECK(size.width == 60);
    CHECK(size.height == 40);
    const mag::SelectionConfig committed = c.commit();
    CHECK(!c.dragging());
    CHECK(committed == c.current());
    CHECK(same_rect(committed.bounds_px, 200, 200, 260, 240));
    CHECK_THROWS(c.update({1, 1}), std::logic_error);

    // Dragging in any direction normalizes the rect.
    c.begin({400, 400});
    c.update({350, 300});
    CHECK(same_rect(c.current().bounds_px, 350, 300, 400, 400));
    c.commit();

    // A click without movement keeps the previous selection.
    c.begin({500, 500});
    c.update({500, 500});
    CHECK(same_rect(c.current().bounds_px, 350, 300, 400, 400));
    const mag::SelectionConfig click = c.commit();
    CHECK(same_rect(click.bounds_px, 350, 300, 400, 400));
    CHECK(click == c.current());

    // A drag runs into the desktop edge and is clipped there.
    c.begin({10, 10});
    c.update({5000, 5000});
    CHECK(same_rect(c.current().bounds_px, 10, 10, 800, 600));
    CHECK(c.commit().bounds_px == mk(10, 10, 800, 600));

    // A drag that never reaches a pixel keeps the selection it started from.
    c.begin({600, 500});
    CHECK(c.commit().bounds_px == mk(10, 10, 800, 600));
}

void test_random_round_trips() {
    std::mt19937 rng(20260918u);
    RecordingBus bus;
    mag::SelectionController c(bus, mk(-100, -50, 1820, 1030));

    const mag::ResizeHandle handles[] = {
        mag::ResizeHandle::Move,     mag::ResizeHandle::Left,       mag::ResizeHandle::Right,
        mag::ResizeHandle::Top,      mag::ResizeHandle::Bottom,     mag::ResizeHandle::TopLeft,
        mag::ResizeHandle::TopRight, mag::ResizeHandle::BottomLeft, mag::ResizeHandle::BottomRight};

    for (int i = 0; i < 100; ++i) {
        const Px w = 20 + static_cast<Px>(rng() % 300);
        const Px h = 20 + static_cast<Px>(rng() % 300);
        const Px l = 100 + static_cast<Px>(rng() % 400);
        const Px t = 100 + static_cast<Px>(rng() % 300);
        // Radius 2 survives every +/-15 edge move below, so the geometry can be
        // compared exactly instead of being masked by a radius re-clamp.
        c.set({mk(l, t, l + w, t + h), mag::SelectionShape::RoundedRectangle, 2});
        const RectPx start = c.current().bounds_px;
        CHECK(c.current().corner_radius_px == 2);

        const Px dx = static_cast<Px>(rng() % 31) - 15;
        const Px dy = static_cast<Px>(rng() % 31) - 15;

        for (mag::ResizeHandle handle : handles) {
            c.transform(handle, {dx, dy});
            c.transform(handle, {-dx, -dy});
            CHECK(c.current().bounds_px == start);  // zero physical-pixel drift
            CHECK(c.current().corner_radius_px == 2);
        }

        const Px nx = static_cast<Px>(rng() % 3) - 1;
        const Px ny = static_cast<Px>(rng() % 3) - 1;
        c.nudge(nx, ny);
        CHECK(same_rect(c.current().bounds_px, start.left + nx, start.top + ny, start.right + nx,
                        start.bottom + ny));
        c.nudge(-nx, -ny);
        CHECK(c.current().bounds_px == start);

        c.grow(5, 3);
        c.grow(-5, -3);
        CHECK(c.current().bounds_px == start);
        CHECK(c.current().corner_radius_px == 2);

        // Resizing never lets an edge cross the opposite one.
        c.transform(mag::ResizeHandle::Left, {w - 1, 0});
        CHECK(same_rect(c.current().bounds_px, start.right - 1, start.top, start.right,
                        start.bottom));
        c.transform(mag::ResizeHandle::Left, {-(w - 1), 0});
        CHECK(c.current().bounds_px == start);
    }
}

// ---------------------------------------------------------------------------
// §5.4 magnification controller
// ---------------------------------------------------------------------------

void test_magnification_controller() {
    RecordingBus bus;
    CHECK_THROWS(mag::MagnificationController(bus, mk(0, 0, 0, 0)), std::invalid_argument);

    mag::MagnificationController m(bus, mk(0, 0, 1920, 1080));
    CHECK_THROWS(m.set_factor(0), std::out_of_range);
    CHECK_THROWS(m.set_factor(mag::kFactorMin - 1), std::out_of_range);
    CHECK_THROWS(m.set_factor(mag::kFactorMax + 1), std::out_of_range);
    m.set_factor(mag::kQ16One * 2);
    CHECK(m.current().factor_q16 == mag::kQ16One * 2);

    // An axis the caller moves out of range is refused. The ratio lock derives
    // the *other* axis -- which is then legal by construction -- so a pair that
    // moves both is judged on the width, the one the rule treats as
    // authoritative; the height-only case below is judged on the height.
    CHECK_THROWS(m.resize_output(mag::SizePx{119, 500}), std::out_of_range);
    CHECK_THROWS(m.resize_output(mag::SizePx{320, mag::kMinOutputEdgePx - 1}), std::out_of_range);
    CHECK_THROWS(m.resize_output(mag::SizePx{2000, 500}), std::out_of_range);
    m.resize_output(mag::SizePx{640, 480});
    CHECK(m.current().output_size_px == (mag::SizePx{640, 480}));

    // Resizing holds the window's middle where it is. Growing from a corner --
    // which is what leaving the position alone amounts to -- walks the window
    // across the screen, and the size slider would drag it away from whatever
    // the user was looking at.
    m.center_on(mk(0, 0, 1920, 1080));
    m.resize_output(mag::SizePx{640, 480});
    const mag::RectPx before_grow = m.output_rect();
    m.resize_output(mag::SizePx{800, 600});
    const mag::RectPx grown = m.output_rect();
    CHECK(mag::width_of(grown) == 800);
    CHECK(mag::height_of(grown) == 600);
    CHECK(grown.left + mag::width_of(grown) / 2 ==
          before_grow.left + mag::width_of(before_grow) / 2);
    CHECK(grown.top + mag::height_of(grown) / 2 ==
          before_grow.top + mag::height_of(before_grow) / 2);

    // The stepped resize the arrow keys drive behaves the same way.
    const mag::RectPx before_step = m.output_rect();
    m.step_output_size(64, 0);
    const mag::RectPx stepped = m.output_rect();
    CHECK(mag::width_of(stepped) == mag::width_of(before_step) + 64);
    CHECK(stepped.left + mag::width_of(stepped) / 2 ==
          before_step.left + mag::width_of(before_step) / 2);

    // Shrinking too, and back to where it started.
    m.step_output_size(-64, 0);
    const mag::RectPx shrunk = m.output_rect();
    CHECK(mag::width_of(shrunk) == mag::width_of(before_step));
    CHECK(shrunk.left == before_step.left);

    // The zoom ladder is monotone in both directions.
    Q16 f = mag::kQ16One;
    for (int i = 0; i < 5; ++i) {
        const Q16 next = mag::ladder_step(f, 1);
        CHECK(next > f);
        f = next;
    }
    for (int i = 0; i < 5; ++i) {
        const Q16 next = mag::ladder_step(f, -1);
        CHECK(next < f);
        f = next;
    }
}

// ---------------------------------------------------------------------------
// §3.3 interaction state machine
// ---------------------------------------------------------------------------

void test_interaction_state_machine() {
    RecordingBus bus;
    FakeOverlay overlay;
    FakeCapture capture;
    mag::InteractionStateMachine sm(bus, overlay, capture);

    CHECK(sm.state() == mag::InteractionState::Off);
    CHECK(sm.request_toggle() == mag::InteractionState::Interactive);
    CHECK(overlay.shown);
    CHECK(capture.starts >= 1);
    CHECK(!overlay.hit_transparent);
    CHECK(sm.wants_hit_test());

    CHECK(sm.request_pass_through(true) == mag::InteractionState::PassThrough);
    CHECK(overlay.hit_transparent);
    CHECK(!sm.wants_hit_test());
    CHECK(sm.request_pass_through(false) == mag::InteractionState::Interactive);
    CHECK(!overlay.hit_transparent);

    CHECK(sm.on_capture_lost() == mag::InteractionState::Suspended);
    CHECK(sm.resume_state() == mag::InteractionState::Interactive);
    CHECK(sm.on_capture_recovered() == mag::InteractionState::Interactive);

    CHECK(sm.request_close() == mag::InteractionState::Off);
    CHECK(!overlay.shown);
    CHECK(capture.stops >= 1);
}

// ---------------------------------------------------------------------------
// Saved selections
// ---------------------------------------------------------------------------

void test_selection_slots() {
    const mag::RectPx desktop = mk(0, 0, 1920, 1080);
    mag::AppConfig cfg = mag::AppConfig::defaults();

    // Every slot starts empty, and validate() fills them from the selection in
    // force rather than leaving a rectangle in the corner.
    for (const mag::SelectionConfig& slot : cfg.selection_slots) {
        CHECK(slot.bounds_px == (mag::RectPx{0, 0, 0, 0}));
    }
    cfg.selection_bounds_px = mk(400, 300, 800, 600);
    cfg.selection_shape = mag::SelectionShape::Circle;
    cfg.selection_corner_radius_px = 24;
    CHECK(mag::validate(cfg, desktop));
    for (const mag::SelectionConfig& slot : cfg.selection_slots) {
        CHECK(slot.bounds_px == (mag::RectPx{400, 300, 800, 600}));
        CHECK(slot.shape == mag::SelectionShape::Circle);
        CHECK(slot.corner_radius_px == 24);
    }

    // A slot off the desktop is pulled back onto it, exactly as the selection is.
    cfg.selection_slots[1].bounds_px = mk(1800, 1000, 2200, 1200);
    CHECK(mag::validate(cfg, desktop));
    CHECK(cfg.selection_slots[1].bounds_px.right <= 1920);
    CHECK(cfg.selection_slots[1].bounds_px.bottom <= 1080);

    // The corner radius never exceeds what the slot's own bounds allow.
    cfg.selection_slots[2].bounds_px = mk(0, 0, 20, 20);
    cfg.selection_slots[2].corner_radius_px = 500;
    CHECK(mag::validate(cfg, desktop));
    CHECK(cfg.selection_slots[2].corner_radius_px <= 10);

    // An index outside the table is not a slot, and says so.
    cfg.selection_slot = 9;
    CHECK(mag::validate(cfg, desktop));
    CHECK(cfg.selection_slot == -1);

    // Round trip: what is written is what comes back.
    cfg.selection_slot = 2;
    cfg.selection_slots[3] = mag::SelectionConfig{mk(10, 20, 330, 260),
                                                  mag::SelectionShape::Ellipse, 12};
    const std::string text = mag::to_json(cfg);
    mag::AppConfig back = mag::AppConfig::defaults();
    CHECK(mag::from_json(text, back));
    CHECK(back.selection_slot == 2);
    CHECK(back.selection_slots[3].bounds_px == (mag::RectPx{10, 20, 330, 260}));
    CHECK(back.selection_slots[3].shape == mag::SelectionShape::Ellipse);
    CHECK(back.selection_slots[3].corner_radius_px == 12);
    CHECK(back.selection_slots[0].bounds_px == cfg.selection_slots[0].bounds_px);

    // A file written before the slots existed still loads, and the slots come
    // back filled from the selection rather than empty.
    mag::AppConfig older = mag::AppConfig::defaults();
    CHECK(mag::from_json(
        "{\"version\":1,\"selection_bounds_px\":[100,100,420,340],"
        "\"selection_shape\":\"Ellipse\",\"factor_q16\":262144}",
        older));
    CHECK(older.selection_bounds_px == (mag::RectPx{100, 100, 420, 340}));
    CHECK(older.selection_slot == -1);
    for (const mag::SelectionConfig& slot : older.selection_slots) {
        CHECK(mag::is_empty(mag::normalize(slot.bounds_px)));
    }
    CHECK(mag::validate(older, desktop));
    CHECK(older.selection_slots[0].bounds_px == (mag::RectPx{100, 100, 420, 340}));
    CHECK(older.selection_slots[0].shape == mag::SelectionShape::Ellipse);
}

// ---------------------------------------------------------------------------
// §5.4 the viewport: the factor is the magnification, the window is a window
// ---------------------------------------------------------------------------

void test_viewport() {
    const mag::SelectionConfig sel{mk(100, 200, 420, 440),  // 320x240
                                   mag::SelectionShape::Rectangle, 0};
    mag::MagnificationConfig cfg;
    cfg.factor_q16 = mag::kQ16One * 4;

    // At the size the factor asks for, the viewport is exactly the selection:
    // nothing is cropped and nothing outside it is shown.
    cfg.output_size_px = mag::SizePx{1280, 960};
    mag::ViewportMapping vp = mag::compute_viewport(sel, cfg);
    CHECK(vp.valid);
    CHECK(vp.applied_scale_q16 == mag::kQ16One * 4);
    CHECK(vp.dest_rect_px == (mag::RectPx{0, 0, 1280, 960}));
    CHECK(vp.src_sub_rect_px == (mag::RectPx{0, 0, 320, 240}));

    // A window twice that shape shows twice the desktop, still at 4x. This is
    // the whole point: the picture does not grow with the window, so the factor
    // box cannot be contradicted by a resize.
    cfg.output_size_px = mag::SizePx{2560, 1920};
    vp = mag::compute_viewport(sel, cfg);
    CHECK(vp.applied_scale_q16 == mag::kQ16One * 4);
    CHECK(mag::width_of(vp.src_sub_rect_px) == 640);
    CHECK(mag::height_of(vp.src_sub_rect_px) == 480);
    // Centred on the selection: 160 source pixels of desktop on either side.
    CHECK(vp.src_sub_rect_px.left == -160);
    CHECK(vp.src_sub_rect_px.top == -120);

    // A window smaller than the region crops it, and still does not zoom it.
    cfg.output_size_px = mag::SizePx{640, 480};
    vp = mag::compute_viewport(sel, cfg);
    CHECK(vp.applied_scale_q16 == mag::kQ16One * 4);
    CHECK(vp.src_sub_rect_px == (mag::RectPx{80, 60, 240, 180}));

    // A window one pixel over an exact multiple still magnifies by the factor:
    // the visible extent is floored, so the extra pixel is trimmed rather than
    // changing the scale.
    cfg.output_size_px = mag::SizePx{1281, 961};
    vp = mag::compute_viewport(sel, cfg);
    CHECK(vp.applied_scale_q16 == mag::kQ16One * 4);
    CHECK(mag::width_of(vp.src_sub_rect_px) == 320);
    CHECK(mag::height_of(vp.src_sub_rect_px) == 240);

    // The scale is the factor for every window size, a non-integer factor
    // included, and the visible extent is always what fills the window.
    const Q16 factors[] = {mag::kQ16One, mag::q16_from_double(1.25),
                           mag::kQ16One * 2, mag::q16_from_double(3.5),
                           mag::kFactorMax};
    const mag::SizePx windows[] = {mag::SizePx{120, 120}, mag::SizePx{640, 480},
                                   mag::SizePx{1280, 960}, mag::SizePx{1920, 1080},
                                   mag::SizePx{1000, 400}};
    for (const Q16 factor : factors) {
        cfg.factor_q16 = factor;
        for (const mag::SizePx& size : windows) {
            cfg.output_size_px = size;
            vp = mag::compute_viewport(sel, cfg);
            CHECK(vp.applied_scale_q16 == factor);
            // The visible source, scaled back up, covers the window to within
            // the rounding of one source pixel.
            const Px covered_w = mag::scale_px(mag::width_of(vp.src_sub_rect_px), factor);
            const Px covered_h = mag::scale_px(mag::height_of(vp.src_sub_rect_px), factor);
            CHECK(covered_w <= size.width);
            CHECK(covered_h <= size.height);
            CHECK(covered_w + mag::scale_px(1, factor) > size.width);
            CHECK(covered_h + mag::scale_px(1, factor) > size.height);
            // And it stays centred on the region, whatever the window is doing.
            const Px centre_x = 2 * vp.src_sub_rect_px.left + mag::width_of(vp.src_sub_rect_px);
            const Px centre_y = 2 * vp.src_sub_rect_px.top + mag::height_of(vp.src_sub_rect_px);
            CHECK(centre_x == 320 || centre_x == 319);
            CHECK(centre_y == 240 || centre_y == 239);
        }
    }

    // A factor outside the supported range is clamped rather than thrown on:
    // compute_viewport() is noexcept and must answer with something drawable.
    cfg.factor_q16 = mag::kFactorMax + mag::kQ16One;
    cfg.output_size_px = mag::SizePx{640, 480};
    vp = mag::compute_viewport(sel, cfg);
    CHECK(vp.valid);
    CHECK(vp.applied_scale_q16 == mag::kFactorMax);

    // Degenerate input is reported rather than divided by.
    mag::MagnificationConfig empty_size;
    empty_size.output_size_px = mag::SizePx{0, 0};
    CHECK(!mag::compute_viewport(sel, empty_size).valid);
    mag::SelectionConfig empty_sel{mk(10, 10, 10, 10), mag::SelectionShape::Rectangle, 0};
    cfg.output_size_px = mag::SizePx{640, 480};
    CHECK(!mag::compute_viewport(empty_sel, cfg).valid);
}

// ---------------------------------------------------------------------------
// §3.3 hotkey text: describe and parse are inverses, for every chord
// ---------------------------------------------------------------------------

void test_hotkey_text() {
    // Every shipped chord has to survive a round trip through its own text:
    // the field shows what describe_chord() says, and the file it writes is
    // that same text, so a name that cannot be parsed back is a hotkey that
    // disappears on the next load.
    const mag::AppConfig defaults = mag::AppConfig::defaults();
    for (std::size_t i = 0; i < static_cast<std::size_t>(mag::HotkeyAction::Count); ++i) {
        const mag::HotkeyChord& chord = defaults.hotkeys[i];
        // Indices 0..21 ship with default bindings; optional v1.2.0 actions
        // appended at 22+ may intentionally ship unbound.
        if (i <= static_cast<std::size_t>(mag::HotkeyAction::ToggleFollowCursor)) {
            CHECK(mag::chord_is_bound(chord));
        }
        const std::string text = mag::describe_chord(chord);
        mag::HotkeyChord back{};
        CHECK(mag::parse_chord(text, back));
        CHECK(back == chord);
        CHECK(!mag::chord_is_mouse_button(chord));
    }

    // An unbound chord has no text, and the empty string parses back to it.
    CHECK(mag::describe_chord(mag::HotkeyChord{}).empty());
    mag::HotkeyChord unbound{1, 2};
    CHECK(mag::parse_chord("", unbound));
    CHECK(!mag::chord_is_bound(unbound));

    // User-facing punctuation must retain the same VK as legacy config names;
    // the keypad '+' must not silently turn into the main keyboard '+' key.
    struct Punctuation { const char* legacy; const char* label; std::uint32_t vk; };
    const Punctuation punctuation[] = {
        {"OemSemicolon", ";", 0xBA}, {"OemPlus", "=", 0xBB},
        {"OemComma", ",", 0xBC}, {"OemMinus", "-", 0xBD},
        {"OemPeriod", ".", 0xBE}, {"OemQuestion", "/", 0xBF},
        {"OemTilde", "`", 0xC0}, {"OemOpenBracket", "[", 0xDB},
        {"OemBackslash", "\\", 0xDC}, {"OemCloseBracket", "]", 0xDD},
        {"OemQuote", "'", 0xDE}, {"Num+", "Num+", 0x6B},
        {"Num-", "Num-", 0x6D},
    };
    for (const auto& key : punctuation) {
        CHECK(mag::describe_virtual_key(key.vk) == key.label);
        for (std::uint32_t mods = 0; mods < 16; ++mods) {
            const mag::HotkeyChord expected{mods, key.vk};
            const std::string prefix = mag::describe_chord({mods, 'A'});
            const std::string modifiers = prefix.substr(0, prefix.size() - 1);
            mag::HotkeyChord parsed{};
            CHECK(mag::parse_chord(modifiers + key.legacy, parsed));
            CHECK(parsed == expected);
            CHECK(mag::parse_chord(modifiers + key.label, parsed));
            CHECK(parsed == expected);
            CHECK(mag::parse_chord(mag::describe_chord(expected), parsed));
            CHECK(parsed == expected);
        }
    }
    mag::HotkeyChord plus{};
    CHECK(mag::parse_chord("Ctrl+Alt++", plus));
    CHECK(plus == (mag::HotkeyChord{3, 0xBB}));

    // The mouse buttons: what the capture stores, what the field shows, and
    // what a hand-edited file may call them.
    struct MouseName {
        const char* text;
        std::uint32_t vk;
    };
    const MouseName names[] = {
        {"MouseRight", 0x02}, {"MouseMiddle", 0x04}, {"Mouse4", 0x05}, {"Mouse5", 0x06},
        {"MouseBack", 0x05},  {"MouseForward", 0x06}, {"XButton1", 0x05}, {"XButton2", 0x06},
        {"MMB", 0x04},        {"RMB", 0x02},
    };
    for (const MouseName& entry : names) {
        mag::HotkeyChord chord{};
        CHECK(mag::parse_chord(entry.text, chord));
        CHECK(chord.virtual_key == entry.vk);
        CHECK(chord.modifiers == 0);
        CHECK(mag::chord_is_bound(chord));
        CHECK(mag::chord_is_mouse_button(chord));
        // And back out again, under the canonical name.
        const std::string canonical = mag::describe_chord(chord);
        CHECK(!canonical.empty());
        mag::HotkeyChord again{};
        CHECK(mag::parse_chord(canonical, again));
        CHECK(again == chord);
    }
    CHECK(mag::describe_chord(mag::HotkeyChord{0, 0x05}) == "Mouse4");
    CHECK(mag::describe_chord(mag::HotkeyChord{0, 0x06}) == "Mouse5");
    CHECK(mag::describe_chord(mag::HotkeyChord{0, 0x04}) == "MouseMiddle");
    CHECK(mag::describe_chord(mag::HotkeyChord{1, 0x05}) == "Alt+Mouse4");

    // The keyboard is not the mouse, and a key that shares a number with a
    // mouse button must not be read as one.
    CHECK(!mag::is_mouse_button_vk(0x00));
    CHECK(!mag::is_mouse_button_vk(0x08));   // Backspace
    CHECK(!mag::is_mouse_button_vk('M'));
    for (std::uint32_t vk = 0x07; vk <= 0xFF; ++vk) {
        CHECK(!mag::is_mouse_button_vk(vk));
    }

    // A mouse chord survives the configuration file too: it is written as a
    // number pair and read back as itself.
    mag::AppConfig cfg = mag::AppConfig::defaults();
    cfg.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::CycleShape)] =
        mag::HotkeyChord{0, 0x05};
    mag::AppConfig back = mag::AppConfig::defaults();
    CHECK(mag::from_json(mag::to_json(cfg), back));
    CHECK(back.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::CycleShape)] ==
          (mag::HotkeyChord{0, 0x05}));
    CHECK(mag::to_json(cfg).find("Mouse4") == std::string::npos);  // numbers, not names
}

// ---------------------------------------------------------------------------
// §5.4 the ratio lock on every resize path
// ---------------------------------------------------------------------------

void test_output_edge_drag() {
    using H = mag::ResizeHandle;
    const RectPx origin = mk(100, 100, 500, 400);
    const RectPx bounds = mk(-1000, -1000, 2000, 1600);
    struct Case { H handle; mag::PointPx delta; RectPx free; RectPx locked; };
    const Case cases[] = {
        {H::Left, {-80, 0}, mk(20, 100, 500, 400), mk(20, 100, 500, 460)},
        {H::Right, {80, 0}, mk(100, 100, 580, 400), mk(100, 100, 580, 460)},
        {H::Top, {0, -60}, mk(100, 40, 500, 400), mk(100, 40, 580, 400)},
        {H::Bottom, {0, 60}, mk(100, 100, 500, 460), mk(100, 100, 580, 460)},
        {H::TopLeft, {-80, -60}, mk(20, 40, 500, 400), mk(20, 40, 500, 400)},
        {H::TopRight, {80, -60}, mk(100, 40, 580, 400), mk(100, 40, 580, 400)},
        {H::BottomLeft, {-80, 60}, mk(20, 100, 500, 460), mk(20, 100, 500, 460)},
        {H::BottomRight, {80, 60}, mk(100, 100, 580, 460), mk(100, 100, 580, 460)},
    };
    for (const auto& t : cases) {
        CHECK(mag::resize_output_rect(origin, t.handle, t.delta, false, bounds) == t.free);
        CHECK(mag::resize_output_rect(origin, t.handle, t.delta, true, bounds) == t.locked);
        for (bool locked : {false, true}) {
            for (Px delta : {-100000, -280, -80, 0, 80, 100000}) {
                const RectPx r = mag::resize_output_rect(origin, t.handle, {delta, delta}, locked, bounds);
                CHECK(r.left >= bounds.left && r.top >= bounds.top);
                CHECK(r.right <= bounds.right && r.bottom <= bounds.bottom);
                CHECK(mag::width_of(r) >= mag::kMinOutputEdgePx);
                CHECK(mag::height_of(r) >= mag::kMinOutputEdgePx);
                CHECK(mag::handle_has(t.handle, H::Left) ? r.right == origin.right : r.left == origin.left);
                CHECK(mag::handle_has(t.handle, H::Top) ? r.bottom == origin.bottom : r.top == origin.top);
                if (locked) {
                    CHECK(std::abs(mag::width_of(r) * 3 - mag::height_of(r) * 4) <= 2);
                }
            }
        }
    }
    CHECK(mag::resize_output_rect(origin, H::Right, {-80, 0}, true, bounds) == mk(100, 100, 420, 340));
    CHECK(mag::resize_output_rect(origin, H::Bottom, {0, -60}, true, bounds) == mk(100, 100, 420, 340));
    const RectPx small_bounds = mk(0, 0, 600, 500);
    CHECK(mag::resize_output_rect(origin, H::Right, {1000, 0}, true, small_bounds) == mk(100, 100, 600, 475));
    CHECK(mag::resize_output_rect(origin, H::Bottom, {0, 1000}, true, small_bounds) == mk(100, 100, 600, 475));
    const RectPx negative = mk(-900, -300, -500, 0);
    CHECK(mag::resize_output_rect(negative, H::TopLeft, {-1000, -1000}, true, bounds) == mk(-1000, -375, -500, 0));
    CHECK(mag::resize_output_rect(origin, H::None, {100, 100}, true, bounds) == origin);

    RecordingBus bus;
    mag::MagnificationController controller(bus, bounds);
    controller.set_output_rect(mk(100, 100, 580, 460));
    CHECK(controller.output_rect() == mk(100, 100, 580, 460));
    CHECK(controller.current().output_size_px == (mag::SizePx{480, 360}));
    CHECK(count_of<mag::SnapshotChanged>(bus.events) == 1);
    CHECK_THROWS(controller.set_output_rect(mk(100, 100, 110, 110)), std::out_of_range);
    CHECK(controller.output_rect() == mk(100, 100, 580, 460));
}

void test_ratio_lock() {
    RecordingBus bus;
    mag::MagnificationController m(bus, mk(0, 0, 1920, 1440));

    // Start from a 4:3 window with the lock on (the shipped default).
    m.resize_output(mag::SizePx{1280, 960});
    CHECK(m.current().keep_aspect_ratio);
    CHECK(m.current().output_size_px == (mag::SizePx{1280, 960}));

    // Changing one axis moves the other: that is what "keep the ratio" means,
    // and it has to hold however the resize arrived -- a typed width, a stepped
    // hotkey, a dragged slider or an edge drag all come through here.
    m.resize_output(mag::SizePx{800, 960});
    CHECK(m.current().output_size_px == (mag::SizePx{800, 600}));
    m.resize_output(mag::SizePx{800, 1200});
    CHECK(m.current().output_size_px == (mag::SizePx{1600, 1200}));

    // A size that moved both axes keeps the width and derives the height.
    m.resize_output(mag::SizePx{1000, 1000});
    CHECK(m.current().output_size_px == (mag::SizePx{1000, 750}));

    // The arrow hotkeys step one axis and the other follows.
    m.resize_output(mag::SizePx{1000, 750});
    m.step_output_size(64, 0);
    CHECK(m.current().output_size_px == (mag::SizePx{1064, 798}));
    m.step_output_size(0, 40);
    CHECK(m.current().output_size_px == (mag::SizePx{1117, 838}));   // 798 + 40, width derived

    // Undoing a step lands back where it started: the derivation rounds rather
    // than truncating, so a round trip cannot drift a pixel at a time.
    const mag::SizePx before = m.current().output_size_px;
    m.step_output_size(64, 0);
    m.step_output_size(-64, 0);
    CHECK(m.current().output_size_px == before);

    // At the desktop ceiling the derived side clamps and the moved side comes
    // back with it, so the window stops growing instead of going lopsided. A
    // square window asked to be 1920 wide wants to be 1920 tall, and the
    // desktop is 1440: both come back as 1440.
    m.set_keep_aspect_ratio(false);
    m.resize_output(mag::SizePx{1000, 1000});
    m.set_keep_aspect_ratio(true);
    m.resize_output(mag::SizePx{1920, 1000});
    CHECK(m.current().output_size_px == (mag::SizePx{1440, 1440}));

    // With the lock off, one axis moves alone. That is the whole difference
    // between the two settings.
    m.set_keep_aspect_ratio(false);
    m.resize_output(mag::SizePx{1280, 960});
    m.resize_output(mag::SizePx{800, 960});
    CHECK(m.current().output_size_px == (mag::SizePx{800, 960}));
    m.resize_output(mag::SizePx{800, 1200});
    CHECK(m.current().output_size_px == (mag::SizePx{800, 1200}));

    // A resize that asks for nothing keeps the shape it has, and an
    // out-of-range primary axis is still refused rather than clamped into
    // something else: that is the documented contract of resize_output().
    m.set_keep_aspect_ratio(false);
    m.resize_output(mag::SizePx{1024, 768});
    m.set_keep_aspect_ratio(true);
    m.resize_output(mag::SizePx{1024, 768});
    CHECK(m.current().output_size_px == (mag::SizePx{1024, 768}));
    CHECK_THROWS(m.resize_output(mag::SizePx{19, 768}), std::out_of_range);
    CHECK_THROWS(m.resize_output(mag::SizePx{1024, 19}), std::out_of_range);
    CHECK(m.current().output_size_px == (mag::SizePx{1024, 768}));

    // The ratio is the *window's*, not the selection's: fitting the window to
    // the region at a factor sets an exact size and is deliberately not locked,
    // or a region whose proportions differ from the window's could never be
    // shown whole.
    const mag::SelectionConfig sel{mk(0, 0, 320, 180), mag::SelectionShape::Rectangle, 0};
    m.set_factor(mag::kQ16One * 4);
    m.fit_output_to_selection(sel);
    CHECK(m.current().output_size_px == (mag::SizePx{1280, 720}));
}

void test_display_adaptation() {
    // First-run default size: unchanged where the desktop is generous, scaled
    // by the same factor on both axes where it is not.
    CHECK(mag::first_run_output_size(mag::SizePx{1280, 960}, mag::SizePx{2560, 1440}) ==
          (mag::SizePx{1280, 960}));
    const mag::SizePx at_1080p = mag::first_run_output_size(mag::SizePx{1280, 960},
                                                            mag::SizePx{1920, 1080});
    CHECK(at_1080p.width == 960);
    CHECK(at_1080p.height == 720);
    const mag::SizePx at_768p = mag::first_run_output_size(mag::SizePx{1280, 960},
                                                           mag::SizePx{1366, 768});
    // Two thirds of 768 is 512, so the height is the binding axis (512/960).
    CHECK(at_768p.height == 512);
    CHECK(at_768p.width == static_cast<Px>(1280.0 * 512.0 / 960.0));
    // A desktop smaller than the minimum edge still yields a usable window.
    const mag::SizePx tiny = mag::first_run_output_size(mag::SizePx{1280, 960},
                                                        mag::SizePx{640, 480});
    CHECK(tiny.width >= mag::kMinOutputEdgePx);
    CHECK(tiny.height >= mag::kMinOutputEdgePx);
    CHECK(tiny.width <= 640);
    CHECK(tiny.height <= 480);
    // Degenerate input passes through untouched.
    CHECK(mag::first_run_output_size(mag::SizePx{0, 0}, mag::SizePx{1920, 1080}) ==
          (mag::SizePx{0, 0}));

    // A window the desktop shrank underneath is scaled back into it, both axes
    // by the same factor, with the magnification factor itself untouched.
    RecordingBus bus;
    mag::MagnificationController m(bus, mk(0, 0, 2560, 1440));
    m.resize_output(mag::SizePx{1280, 960});
    const Q16 factor_before = m.current().factor_q16;
    m.set_virtual_bounds(mk(0, 0, 1366, 768));
    m.shrink_into_virtual_bounds();
    CHECK(m.current().output_size_px.width == 1024);  // 1280 * 768/960
    CHECK(m.current().output_size_px.height == 768);
    CHECK(m.current().factor_q16 == factor_before);
    CHECK(m.output_rect().right <= 1366);
    CHECK(m.output_rect().bottom <= 768);

    // A window that already fits is left alone.
    mag::MagnificationController fits(bus, mk(0, 0, 2560, 1440));
    fits.resize_output(mag::SizePx{800, 600});
    fits.set_virtual_bounds(mk(0, 0, 1366, 768));
    fits.shrink_into_virtual_bounds();
    CHECK(fits.current().output_size_px == (mag::SizePx{800, 600}));
}

void test_hostile_config_input() {
    const RectPx desktop{0, 0, 1920, 1080};

    // Edges that each fit Px but whose span overflows it: every width_of() on
    // the raw rect is undefined, so validate() pins the edges into a band
    // around the desktop before any clamp arithmetic runs.
    mag::AppConfig cfg = mag::AppConfig::defaults();
    const RectPx hostile{INT32_MIN, INT32_MIN, INT32_MAX, INT32_MAX};
    cfg.selection_bounds_px = hostile;
    for (mag::SelectionConfig& slot : cfg.selection_slots) slot.bounds_px = hostile;
    CHECK(mag::validate(cfg, desktop));
    // Pinned into the band, then clamped: clamp_into slides an oversized rect
    // to the origin edge keeping its (now representable) span.
    CHECK(cfg.selection_bounds_px.left == 0 && cfg.selection_bounds_px.top == 0);
    CHECK(mag::width_of(cfg.selection_bounds_px) == 1920 + 2 * 1'000'000);
    CHECK(mag::height_of(cfg.selection_bounds_px) == 1080 + 2 * 1'000'000);

    // Numbers beyond Px range narrow when decoded; the wrapped values have to
    // come out of validate() bounded rather than absurd.
    mag::AppConfig wrapped = mag::AppConfig::defaults();
    CHECK(mag::from_json(R"({"selection_bounds_px":[3000000000,0,3000000000,100]})", wrapped));
    CHECK(mag::validate(wrapped, desktop));
    CHECK(mag::width_of(wrapped.selection_bounds_px) <= 1920 + 2 * 1'000'000);
    CHECK(mag::height_of(wrapped.selection_bounds_px) <= 1080 + 2 * 1'000'000);

    // The parsed graph is bounded in depth and in size: a hostile file fails
    // the parse rather than the process.
    mag::AppConfig sink = mag::AppConfig::defaults();
    CHECK(!mag::from_json("{\"a\": " + std::string(100, '[') + std::string(100, ']') + "}", sink));
    CHECK(mag::from_json("{\"a\": " + std::string(20, '[') + std::string(20, ']') + "}", sink));
    std::string flood = "{\"a\":[";
    for (int i = 0; i < 1'200'000; ++i) flood += "0,";
    flood += "0]}";
    CHECK(!mag::from_json(flood, sink));
}

void test_multimonitor_dead_zone_snap() {
    // Real asymmetric dual-monitor geometry: landscape primary + portrait
    // secondary at negative coordinates, leaving dead zones above and below
    // the primary display inside virtual_desktop_px.
    const RectPx primary = mk(0, 0, 2560, 1440);
    const RectPx secondary = mk(-1600, -484, 0, 2076);
    const std::array<RectPx, 2> monitors{primary, secondary};

    // Completely inside primary or secondary: untouched.
    const RectPx on_primary = mk(100, 100, 420, 340);
    CHECK(mag::ensure_rect_on_monitors(on_primary, monitors, 1) == on_primary);
    const RectPx on_secondary = mk(-1200, -300, -880, -60);
    CHECK(mag::ensure_rect_on_monitors(on_secondary, monitors, 1) == on_secondary);

    // Cross-monitor selection straddling x=0: preserved intact.
    const RectPx cross_sel = mk(-160, 200, 160, 440);
    CHECK(mag::ensure_rect_on_monitors(cross_sel, monitors, 1) == cross_sel);

    // Cross-monitor window straddling x=0 (60 px on each side, total 120 >= 64): preserved.
    const RectPx cross_win = mk(-60, 200, 60, 320);
    CHECK(mag::ensure_rect_on_monitors(cross_win, monitors, 64) == cross_win);

    // Selection dropped into dead zone below primary (x=[400,720), y=[1600,1840)):
    // snaps up onto primary (closest monitor), preserving size.
    const RectPx dead_below = mk(400, 1600, 720, 1840);
    const RectPx snapped_below = mag::ensure_rect_on_monitors(dead_below, monitors, 1);
    CHECK(mag::width_of(snapped_below) == 320);
    CHECK(mag::height_of(snapped_below) == 240);
    CHECK(mag::intersects(snapped_below, primary));
    CHECK(snapped_below.bottom <= primary.bottom);

    // Selection dropped into dead zone above primary (x=[500,820), y=[-400,-160)):
    // snaps down onto primary.
    const RectPx dead_above = mk(500, -400, 820, -160);
    const RectPx snapped_above = mag::ensure_rect_on_monitors(dead_above, monitors, 1);
    CHECK(mag::width_of(snapped_above) == 320);
    CHECK(mag::height_of(snapped_above) == 240);
    CHECK(mag::intersects(snapped_above, primary));
    CHECK(snapped_above.top >= primary.top);

    // Selection in dead zone close to secondary's right edge (x=[50,250), y=[1800,2000)):
    // center (150, 1900) is 151 px from secondary vs 461 px from primary -> snaps to secondary.
    const RectPx dead_near_sec = mk(50, 1800, 250, 2000);
    const RectPx snapped_sec = mag::ensure_rect_on_monitors(dead_near_sec, monitors, 1);
    CHECK(mag::intersects(snapped_sec, secondary));
    CHECK(snapped_sec.right <= secondary.right);

    // Output window poking only a 5 px sliver onto primary (below 64 px grab threshold):
    // must snap back so the user can always grab it.
    const RectPx sliver_win = mk(400, 1435, 1680, 2395);
    const RectPx snapped_win = mag::ensure_rect_on_monitors(sliver_win, monitors, 64);
    CHECK(mag::width_of(snapped_win) == 1280);
    CHECK(mag::height_of(snapped_win) == 960);
    CHECK(snapped_win.bottom <= primary.bottom);
    CHECK(snapped_win.top >= primary.top);

    // Empty monitor list passes through untouched.
    const std::span<const RectPx> none{};
    CHECK(mag::ensure_rect_on_monitors(dead_below, none, 1) == dead_below);
}

void test_v110_features() {
    // --- B1: appended hotkey indices, uniqueness, and old-config compat ---
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::Quit) == 15u);
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::PickRegion) == 16u);
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::RecallSlot1) == 17u);
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::RecallSlot2) == 18u);
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::RecallSlot3) == 19u);
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::RecallSlot4) == 20u);
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::ToggleFollowCursor) == 21u);
    CHECK(mag::kHotkeyCount >= 22u);

    const mag::AppConfig defaults = mag::AppConfig::defaults();
    for (std::size_t i = 0; i < mag::kHotkeyCount; ++i) {
        const auto action = static_cast<mag::HotkeyAction>(i);
        const char* name = mag::hotkey_action_name(action);
        CHECK(name != nullptr && std::strcmp(name, "?") != 0);
        mag::HotkeyAction parsed{};
        CHECK(mag::hotkey_action_from_name(name, parsed));
        CHECK(parsed == action);
        // Every bound default chord must be distinct so no two actions collide.
        for (std::size_t j = i + 1; j < mag::kHotkeyCount; ++j) {
            if (mag::chord_is_bound(defaults.hotkeys[i]) &&
                mag::chord_is_bound(defaults.hotkeys[j])) {
                CHECK(!(defaults.hotkeys[i] == defaults.hotkeys[j]));
            }
        }
        // Reserved by verify_runtime.py (Ctrl+Alt+Z must stay unbound; N is rebind target).
        CHECK(!(defaults.hotkeys[i] == (mag::HotkeyChord{0x0003u, 'Z'})));
        CHECK(!(defaults.hotkeys[i] == (mag::HotkeyChord{0x0003u, 'N'})));
    }

    // Legacy v1.0.4 config.json lacking the 6 new hotkeys and B2/B3 booleans
    // must upgrade cleanly on top of AppConfig::defaults().
    const std::string legacy_json = R"({
      "version": 1,
      "factor_q16": 196608,
      "hotkeys": {
        "ToggleMagnifier": [3, 77],
        "Quit": [3, 81]
      }
    })";
    mag::AppConfig upgraded = mag::AppConfig::defaults();
    CHECK(mag::from_json(legacy_json, upgraded));
    CHECK(upgraded.factor_q16 == 196608u);
    CHECK(!upgraded.follow_cursor);
    CHECK(!upgraded.launch_at_startup);
    CHECK(!upgraded.start_minimized_to_tray);
    CHECK(upgraded.show_cursor);
    CHECK(upgraded.scale_cursor);
    CHECK(upgraded.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::PickRegion)] ==
          defaults.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::PickRegion)]);
    CHECK(upgraded.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::ToggleFollowCursor)] ==
          defaults.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::ToggleFollowCursor)]);
    CHECK(upgraded.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::RecallSlot1)] ==
          defaults.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::RecallSlot1)]);

    // --- B2: Follow Cursor geometry and state-machine dwell isolation ---
    const mag::RectPx centered = mag::center_rect_on(mag::SizePx{320, 240}, mag::PointPx{1000, 600});
    CHECK(centered == (mag::RectPx{840, 480, 1160, 720}));

    // Negative multi-monitor coordinates and cross-monitor seam at x=0.
    const mag::RectPx neg = mag::center_rect_on(mag::SizePx{320, 240}, mag::PointPx{-800, -200});
    CHECK(neg == (mag::RectPx{-960, -320, -640, -80}));
    const mag::RectPx seam = mag::center_rect_on(mag::SizePx{200, 100}, mag::PointPx{0, 50});
    CHECK(seam == (mag::RectPx{-100, 0, 100, 100}));

    // Extreme coordinates saturate cleanly without signed integer overflow.
    const mag::RectPx near_min =
        mag::center_rect_on(mag::SizePx{400, 400}, mag::PointPx{-2147483647, -2147483647});
    CHECK(mag::width_of(near_min) == 400);
    CHECK(mag::height_of(near_min) == 400);

    // follow_cursor_selection keeps shape and corner radius intact without mutating base.
    const mag::SelectionConfig base_sel{
        mag::RectPx{100, 100, 420, 340}, mag::SelectionShape::RoundedRectangle, 24};
    const mag::SelectionConfig lens_sel =
        mag::follow_cursor_selection(base_sel, mag::PointPx{-500, 250});
    CHECK(lens_sel.bounds_px == (mag::RectPx{-660, 130, -340, 370}));
    CHECK(lens_sel.shape == mag::SelectionShape::RoundedRectangle);
    CHECK(lens_sel.corner_radius_px == 24);
    CHECK(base_sel.bounds_px == (mag::RectPx{100, 100, 420, 340}));

    // Non-dwell cursor movement ticks (has_dwell=false) must not disarm EdgeArmed.
    {
        RecordingBus bus;
        FakeOverlay overlay;
        FakeCapture capture;
        mag::InteractionStateMachine fsm(bus, overlay, capture);
        fsm.request_toggle();
        fsm.request_pass_through(true);
        CHECK(fsm.dispatch(mag::make_event(mag::CursorSampled{mag::PointPx{10, 10}, 600, true})) ==
              mag::InteractionState::EdgeArmed);
        CHECK(fsm.dispatch(mag::make_event(mag::CursorSampled{mag::PointPx{12, 10}, 0, false})) ==
              mag::InteractionState::EdgeArmed);
        CHECK(fsm.dispatch(mag::make_event(mag::CursorSampled{mag::PointPx{500, 500}, 0, true})) ==
              mag::InteractionState::PassThrough);
    }

    // --- B2 & B3 config persistence round-trip ---
    mag::AppConfig cfg = mag::AppConfig::defaults();
    CHECK(!cfg.follow_cursor);
    CHECK(!cfg.launch_at_startup);
    CHECK(!cfg.start_minimized_to_tray);
    CHECK(cfg.show_cursor);
    CHECK(cfg.scale_cursor);
    cfg.follow_cursor = true;
    cfg.launch_at_startup = true;
    cfg.start_minimized_to_tray = true;
    cfg.show_cursor = false;
    cfg.scale_cursor = false;
    mag::AppConfig back = mag::AppConfig::defaults();
    CHECK(mag::from_json(mag::to_json(cfg), back));
    CHECK(back.follow_cursor);
    CHECK(back.launch_at_startup);
    CHECK(back.start_minimized_to_tray);
    CHECK(!back.show_cursor);
    CHECK(!back.scale_cursor);

    // --- Cursor overlay destination mapping (scaled & unscaled, negative coords) ---
    {
        const mag::RectPx vis_src{100, 200, 420, 440};   // 320x240 visible desktop
        const mag::RectPx dst{0, 0, 1280, 960};          // 4x zoom
        // Scaled 4x: cursor 32x32 with hotspot (5, 7) at (260, 320) -> src rect (255,313)-(287,345)
        // Mapped to client: ((255-100)*4, (313-200)*4) = (620, 452), size 128x128.
        const mag::RectPx scaled_rc = mag::compute_cursor_dest_rect(
            mag::PointPx{260, 320}, mag::PointPx{5, 7}, mag::SizePx{32, 32}, vis_src, dst, true);
        CHECK(scaled_rc == (mag::RectPx{620, 452, 748, 580}));

        // Unscaled (native 32x32): hotspot (5, 7) lands on centre of magnified pixel
        // (260-100)*4 + 2 = 642, (320-200)*4 + 2 = 482 -> top-left (637, 475), size 32x32.
        const mag::RectPx native_rc = mag::compute_cursor_dest_rect(
            mag::PointPx{260, 320}, mag::PointPx{5, 7}, mag::SizePx{32, 32}, vis_src, dst, false);
        CHECK(native_rc == (mag::RectPx{637, 475, 669, 507}));

        // Negative multi-monitor coordinates (secondary display at x < 0, y < 0), 2x zoom.
        const mag::RectPx neg_src{-1000, -400, -800, -200};
        const mag::RectPx neg_dst{0, 0, 400, 400};
        const mag::RectPx neg_cur = mag::compute_cursor_dest_rect(
            mag::PointPx{-900, -300}, mag::PointPx{0, 0}, mag::SizePx{32, 32}, neg_src, neg_dst,
            true);
        CHECK(neg_cur == (mag::RectPx{200, 200, 264, 264}));

        // Cursor completely outside visible source returns empty rect.
        CHECK(mag::is_empty(mag::compute_cursor_dest_rect(
            mag::PointPx{900, 900}, mag::PointPx{0, 0}, mag::SizePx{32, 32}, vis_src, dst, true)));
        CHECK(mag::is_empty(mag::compute_cursor_dest_rect(
            mag::PointPx{900, 900}, mag::PointPx{0, 0}, mag::SizePx{32, 32}, vis_src, dst, false)));
    }
}

void test_v120_features() {
    // --- Hotkey index compatibility (0..23 preserved, 24 appended & unbound) ---
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::ToggleFollowCursor) == 21u);
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::ToggleFreeze) == 22u);
    CHECK(static_cast<std::uint32_t>(mag::HotkeyAction::CopyMagnified) == 23u);
    CHECK(mag::kHotkeyCount == 25u);

    const mag::AppConfig defaults = mag::AppConfig::defaults();
    CHECK(!mag::chord_is_bound(
        defaults.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::ToggleFreeze)]));
    CHECK(!mag::chord_is_bound(
        defaults.hotkeys[static_cast<std::size_t>(mag::HotkeyAction::CopyMagnified)]));

    // --- New config fields: defaults, validation, JSON round-trip, legacy upgrade ---
    CHECK(defaults.target_fps == 60);
    CHECK(defaults.window_opacity_pct == 100);
    CHECK(defaults.color_filter == mag::ColorFilter::Normal);
    CHECK(!defaults.show_crosshair);
    CHECK(!defaults.follow_cursor_floating);

    const mag::RectPx desktop{0, 0, 2560, 1440};
    mag::AppConfig cfg = defaults;
    cfg.target_fps = mag::kTargetFpsAuto;  // 0 = follow screen refresh rate
    cfg.window_opacity_pct = 75;
    cfg.color_filter = mag::ColorFilter::Invert;
    cfg.show_crosshair = true;
    cfg.follow_cursor_floating = true;
    cfg.start_in_pass_through = true;
    CHECK(mag::validate(cfg, desktop));
    CHECK(cfg.target_fps == 0);
    CHECK(cfg.window_opacity_pct == 75);
    CHECK(cfg.color_filter == mag::ColorFilter::Invert);

    mag::AppConfig round = defaults;
    CHECK(mag::from_json(mag::to_json(cfg), round));
    CHECK(round.target_fps == 0);
    CHECK(round.window_opacity_pct == 75);
    CHECK(round.color_filter == mag::ColorFilter::Invert);
    CHECK(round.show_crosshair);
    CHECK(round.follow_cursor_floating);
    CHECK(round.start_in_pass_through);

    // Out-of-range values clamp cleanly.
    mag::AppConfig bad = defaults;
    bad.target_fps = -5;
    bad.window_opacity_pct = 5;
    bad.color_filter = static_cast<mag::ColorFilter>(99);
    CHECK(mag::validate(bad, desktop));
    CHECK(bad.target_fps == mag::kTargetFpsAuto);
    CHECK(bad.window_opacity_pct == 20);
    CHECK(bad.color_filter == mag::ColorFilter::Normal);

    bad.target_fps = 500;
    bad.window_opacity_pct = 200;
    CHECK(mag::validate(bad, desktop));
    CHECK(bad.target_fps == 360);
    CHECK(bad.window_opacity_pct == 100);

    // Numeric & string forms of color_filter both parse.
    mag::AppConfig parsed_cf = defaults;
    CHECK(mag::from_json(R"({"color_filter":"GrayHighContrast","window_opacity_pct":65})",
                         parsed_cf));
    CHECK(parsed_cf.color_filter == mag::ColorFilter::GrayHighContrast);
    CHECK(parsed_cf.window_opacity_pct == 65);
    CHECK(mag::from_json(R"({"color_filter":1})", parsed_cf));
    CHECK(parsed_cf.color_filter == mag::ColorFilter::Invert);

    // Legacy v1.1.0 config lacking new fields keeps safe defaults.
    mag::AppConfig legacy = defaults;
    CHECK(mag::from_json(R"({"version":1,"target_fps":60,"show_border":true})", legacy));
    CHECK(legacy.window_opacity_pct == 100);
    CHECK(legacy.color_filter == mag::ColorFilter::Normal);
    CHECK(!legacy.show_crosshair);
    CHECK(!legacy.follow_cursor_floating);

    // --- Floating Lens geometry: edge flip, negative coords, oversized clamp ---
    {
        const mag::RectPx primary{0, 0, 2560, 1380};
        const mag::SizePx win{400, 300};
        // Normal interior: prefers bottom-right of cursor with offset.
        const mag::RectPx br =
            mag::compute_floating_lens_rect(mag::PointPx{500, 400}, win, primary, 24);
        CHECK(br == (mag::RectPx{524, 424, 924, 724}));

        // Near right edge: flips to left of cursor.
        const mag::RectPx flip_l =
            mag::compute_floating_lens_rect(mag::PointPx{2400, 400}, win, primary, 24);
        CHECK(flip_l == (mag::RectPx{1976, 424, 2376, 724}));
        CHECK(flip_l.right <= primary.right);

        // Near bottom-right corner: flips both left and up.
        const mag::RectPx flip_tl =
            mag::compute_floating_lens_rect(mag::PointPx{2450, 1300}, win, primary, 24);
        CHECK(flip_tl == (mag::RectPx{2026, 976, 2426, 1276}));
        CHECK(flip_tl.right <= primary.right && flip_tl.bottom <= primary.bottom);

        // Negative-origin rotated secondary monitor (-1600, -484, 0, 2076).
        const mag::RectPx secondary{-1600, -484, 0, 2076};
        const mag::RectPx neg_mid =
            mag::compute_floating_lens_rect(mag::PointPx{-900, 200}, win, secondary, 24);
        CHECK(neg_mid == (mag::RectPx{-876, 224, -476, 524}));

        // Near right seam of secondary monitor (x = -50): flips left to stay on secondary.
        const mag::RectPx neg_flip =
            mag::compute_floating_lens_rect(mag::PointPx{-50, 200}, win, secondary, 24);
        CHECK(neg_flip == (mag::RectPx{-474, 224, -74, 524}));
        CHECK(neg_flip.left >= secondary.left && neg_flip.right <= secondary.right);

        // Oversized window larger than monitor clamps cleanly to origin edge.
        const mag::RectPx huge = mag::compute_floating_lens_rect(
            mag::PointPx{500, 500}, mag::SizePx{3000, 2000}, primary, 24);
        CHECK(huge.left == primary.left && huge.top == primary.top);

        // Edge-dwell recovery docks the lens around the parked cursor, rather
        // than flipping it beside the pointer. The pointer must remain inside
        // the Win32 half-open window rect on all four edges, including a
        // negative-origin secondary display.
        const auto check_docked_edges = [&](mag::RectPx work) {
            const mag::Px mid_x = work.left + mag::width_of(work) / 2;
            const mag::Px mid_y = work.top + mag::height_of(work) / 2;
            const mag::PointPx edge_cursors[] = {
                {work.left + 2, mid_y},
                {work.right - 2, mid_y},
                {mid_x, work.top + 2},
                {mid_x, work.bottom - 2},
            };
            for (const mag::PointPx cursor : edge_cursors) {
                const mag::RectPx docked =
                    mag::compute_floating_lens_docked_rect(cursor, win, work);
                CHECK(docked.left <= cursor.x && cursor.x < docked.right &&
                      docked.top <= cursor.y && cursor.y < docked.bottom &&
                      mag::width_of(docked) == win.width &&
                      mag::height_of(docked) == win.height);
            }
        };
        check_docked_edges(primary);
        check_docked_edges(mag::RectPx{-1600, -484, 0, 2076});
    }

    // --- PassThrough -> EdgeArmed -> Interactive recovery with follow ticks ---
    {
        RecordingBus bus;
        FakeOverlay overlay;
        FakeCapture capture;
        mag::InteractionStateMachine fsm(bus, overlay, capture);
        fsm.request_toggle();
        CHECK(fsm.state() == mag::InteractionState::Interactive);
        fsm.request_pass_through(true);
        CHECK(fsm.state() == mag::InteractionState::PassThrough);
        // Dwell below threshold stays PassThrough.
        CHECK(fsm.on_edge_dwell(200, 500) == mag::InteractionState::PassThrough);
        // Reaching threshold arms EdgeArmed; follow-only tick (has_dwell=false)
        // must not disarm it; clicking the overlay returns to Interactive.
        CHECK(fsm.on_edge_dwell(500, 500) == mag::InteractionState::EdgeArmed);
        CHECK(fsm.dispatch(mag::make_event(mag::CursorSampled{mag::PointPx{50, 50}, 0, false})) ==
              mag::InteractionState::EdgeArmed);
        CHECK(fsm.on_window_interaction() == mag::InteractionState::Interactive);
    }

    // --- Freeze tile coverage: every monitor intersecting visible_src is required ---
    {
        const std::vector<mag::OutputRectPx> outputs{
            {0, mag::RectPx{0, 0, 2560, 1440}},
            {1, mag::RectPx{-1600, -484, 0, 2076}},
        };
        // Primary only
        const auto on_primary =
            mag::required_outputs_for_region(mag::RectPx{100, 100, 420, 340}, outputs);
        CHECK(on_primary.size() == 1 && on_primary[0] == 0);

        // Secondary only (negative coordinates)
        const auto on_secondary =
            mag::required_outputs_for_region(mag::RectPx{-900, 100, -500, 400}, outputs);
        CHECK(on_secondary.size() == 1 && on_secondary[0] == 1);

        // Cross-monitor seam spans both outputs -> both are required
        const auto cross =
            mag::required_outputs_for_region(mag::RectPx{-100, 100, 100, 300}, outputs);
        CHECK(cross.size() == 2 && cross[0] == 0 && cross[1] == 1);

        // Touching edge only (zero overlap width) does not pull in adjacent monitor
        const auto edge_touch =
            mag::required_outputs_for_region(mag::RectPx{0, 100, 200, 300}, outputs);
        CHECK(edge_touch.size() == 1 && edge_touch[0] == 0);

        // Dead zone outside all monitors requires 0 outputs (cannot freeze blank)
        const auto dead_zone =
            mag::required_outputs_for_region(mag::RectPx{200, 1600, 400, 1800}, outputs);
        CHECK(dead_zone.empty());

        // Empty region requires 0 outputs
        CHECK(mag::required_outputs_for_region(mag::RectPx{10, 10, 10, 10}, outputs).empty());

        // FreezeFailed localised strings exist in both languages
        mag::set_language(mag::Language::Chinese);
        CHECK(mag::tr(mag::Str::FreezeFailed)[0] != L'\0');
        mag::set_language(mag::Language::English);
        CHECK(mag::tr(mag::Str::FreezeFailed)[0] != L'\0');
        mag::set_language(mag::Language::Chinese);
    }
}

}  // namespace

void test_floating_zoom() {
    using namespace mag;
    const SizePx work{2560, 1400};
    // Fixed-window wheel zoom reuses the integer lens geometry at a 100%
    // work-area cap. Saturation must not replace the original reference.
    CHECK((scale_floating_lens_size({400, 300}, 4*kQ16One, 5*kQ16One, work, 100) == SizePx{500, 375}));
    CHECK((scale_floating_lens_size({400, 300}, 4*kQ16One, 4*kQ16One, work, 100) == SizePx{400, 300}));
    CHECK((scale_floating_lens_size({1000, 750}, 4*kQ16One, 10*kQ16One, work, 100) == SizePx{1867, 1400}));
    CHECK((scale_floating_lens_size({1000, 750}, 4*kQ16One, 4*kQ16One, work, 100) == SizePx{1000, 750}));
    CHECK((scale_floating_lens_size({400, 300}, 4*kQ16One, kQ16One, work, 100) == SizePx{160, 120}));
    CHECK((scale_floating_lens_size({301, 401}, 4*kQ16One, kQ16One, work, 100) == SizePx{120, 160}));
    CHECK((scale_floating_lens_size({401, 301}, 4*kQ16One, 5*kQ16One, work, 100) == SizePx{501, 376}));
    CHECK((scale_floating_lens_size({401, 301}, 4*kQ16One, 4*kQ16One, work, 100) == SizePx{401, 301}));
    CHECK((scale_floating_lens_size({400, 300}, 4*kQ16One, 5*kQ16One, work) == SizePx{500, 375}));
    CHECK((scale_floating_lens_size({400, 300}, 4*kQ16One, 4*kQ16One, work) == SizePx{400, 300}));
    CHECK((scale_floating_lens_size({1000, 750}, 4*kQ16One, 10*kQ16One, work) == SizePx{1307, 980}));
    CHECK((scale_floating_lens_size({1000, 750}, 4*kQ16One, 4*kQ16One, work) == SizePx{1000, 750}));
    CHECK((scale_floating_lens_size({400, 300}, 4*kQ16One, kQ16One, work) == SizePx{160, 120}));
    CHECK((scale_floating_lens_size({400, 300}, 4*kQ16One, 10*kQ16One, {1600, 2520}) == SizePx{1000, 750}));
    CHECK((scale_floating_lens_size({400, 300}, 4*kQ16One, 10*kQ16One, {100, 80}) == SizePx{100, 80}));
    for (Q16 factor = kFactorMin; factor <= kFactorMax; factor += 8192) {
        const auto s = scale_floating_lens_size({401, 301}, 4*kQ16One, factor, work);
        CHECK(s.width >= 120 && s.height >= 120 && s.width <= 1792 && s.height <= 980);
        CHECK((scale_floating_lens_size({401, 301}, 4*kQ16One, 4*kQ16One, work) == SizePx{401, 301}));
    }
    RecordingBus bus;
    MagnificationController m(bus, {-1600, -484, 2560, 2076});
    m.set({4*kQ16One, {400, 300}, false});
    m.set_output_position({1800, 1500});
    const PointPx position = m.output_position();
    m.set({10*kQ16One, {1307, 980}, false}, true);
    CHECK(m.output_position() == position);
    m.resize_output({500, 375}, true);
    CHECK(m.output_position() == position);
    m.fit_output_to_selection({{0, 0, 320, 240}}, true);
    CHECK(m.output_position() == position);
}

void test_overlay_interactions() {
    using namespace mag;
    for (auto mode : {WheelZoomMode::Direct, WheelZoomMode::CtrlOnly, WheelZoomMode::Disabled}) {
        auto cfg = AppConfig::defaults();
        cfg.overlay_wheel_zoom = mode;
        auto decoded = AppConfig::defaults();
        CHECK(from_json(to_json(cfg), decoded));
        CHECK(decoded.overlay_wheel_zoom == mode);
    }
    auto cfg = AppConfig::defaults();
    CHECK(from_json("{}", cfg));
    CHECK(cfg.overlay_wheel_zoom == WheelZoomMode::Direct);
    cfg.overlay_wheel_zoom = static_cast<WheelZoomMode>(42);
    CHECK(validate(cfg, {0, 0, 1920, 1080}));
    CHECK(cfg.overlay_wheel_zoom == WheelZoomMode::Direct);
    int rem = 0;
    CHECK(wheel_zoom_steps(WheelZoomMode::Direct, false, 60, rem) == 0 && rem == 60);
    CHECK(wheel_zoom_steps(WheelZoomMode::Direct, false, 60, rem) == 1 && rem == 0);
    CHECK(wheel_zoom_steps(WheelZoomMode::Direct, false, -300, rem) == -2 && rem == -60);
    CHECK(wheel_zoom_steps(WheelZoomMode::CtrlOnly, false, 60, rem) == 0 && rem == 0);
    CHECK(wheel_zoom_steps(WheelZoomMode::CtrlOnly, true, 240, rem) == 2 && rem == 0);
    CHECK(wheel_zoom_steps(WheelZoomMode::Disabled, true, 120, rem) == 0 && rem == 0);
    CHECK((source_pan_delta({20, -40}, 4*kQ16One) == PointPx{-5, 10}));
    CHECK((source_pan_delta({1, -1}, 4*kQ16One) == PointPx{0, 0}));
    CHECK((source_pan_delta({2, -2}, 4*kQ16One) == PointPx{-1, 1}));
    CHECK((source_pan_delta({5, -5}, 81920) == PointPx{-4, 4}));
    const std::vector<RectPx> monitors{{0, 0, 1000, 800}, {1000, -800, 1800, 0}};
    CHECK((pan_source_rect({100, 100, 300, 300}, {-1000, 1000}, kQ16One, monitors) ==
           RectPx{1100, -800, 1300, -600}));
    CHECK((pan_source_rect({100, 100, 300, 300}, {10000, 10000}, kQ16One, monitors) ==
           RectPx{0, 0, 200, 200}));
    const std::vector<RectPx> joined{{-1000, 0, 0, 800}, {0, 0, 1000, 800}};
    CHECK((pan_source_rect({-100, 100, 100, 300}, {}, kQ16One, joined) == RectPx{-100, 100, 100, 300}));
}

void test_ui_theme_config() {
    // A missing/unknown theme must keep old portable profiles usable. Each
    // literal JSON value also protects the on-disk contract from enum drift.
    using namespace mag;
    const char* names[] = {"swiss", "fluent_light", "fluent_dark", "system"};
    for (int i = 0; i < 4; ++i) {
        auto cfg = AppConfig::defaults();
        CHECK(from_json(std::string("{\"ui_theme\":\"") + names[i] + "\"}", cfg));
        CHECK(static_cast<int>(cfg.ui_theme) == i);
        auto decoded = AppConfig::defaults();
        CHECK(from_json(to_json(cfg), decoded));
        CHECK(static_cast<int>(decoded.ui_theme) == i);
        CHECK(to_json(cfg).find(std::string("\"ui_theme\": \"") + names[i] + "\"") != std::string::npos);
    }
    for (const char* text : {"{}", "{\"ui_theme\":\"unknown\"}", "{\"ui_theme\":42}",
                             "{\"ui_theme\":null}"}) {
        auto cfg = AppConfig::defaults();
        CHECK(from_json(text, cfg));
        CHECK(static_cast<int>(cfg.ui_theme) == 0);
    }
    for (int bad : {-1, 4, 999}) {
        auto cfg = AppConfig::defaults();
        cfg.ui_theme = static_cast<UiTheme>(bad);
        CHECK(validate(cfg, {0, 0, 1920, 1080}));
        CHECK(static_cast<int>(cfg.ui_theme) == 0);
    }
}

void test_v140_features() {
    using namespace mag;
    CHECK(static_cast<std::uint32_t>(HotkeyAction::CopyMagnified) == 23u);
    CHECK(static_cast<std::uint32_t>(HotkeyAction::HoldToPeek) == 24u);
    CHECK(kHotkeyCount == 25u);

    auto defaults = AppConfig::defaults();
    CHECK(to_json(defaults).find("\"close_to_tray\": true") != std::string::npos);
    auto close_cfg = defaults;
    CHECK(from_json(R"({"close_to_tray":false})", close_cfg));
    CHECK(to_json(close_cfg).find("\"close_to_tray\": false") != std::string::npos);
    auto close_round = AppConfig::defaults();
    CHECK(from_json(to_json(close_cfg), close_round));
    CHECK(to_json(close_round).find("\"close_to_tray\": false") != std::string::npos);
    close_round = AppConfig::defaults();
    CHECK(from_json(R"({"version":1})", close_round));
    CHECK(to_json(close_round).find("\"close_to_tray\": true") != std::string::npos);
    CHECK(!defaults.follow_focus);
    CHECK(!defaults.wheel_zoom_keep_window_size);
    CHECK(!chord_is_bound(defaults.hotkeys[static_cast<std::size_t>(HotkeyAction::HoldToPeek)]));
    CHECK(should_poll_peek_release_async(true, true, 0x87u));
    CHECK(!should_poll_peek_release_async(true, false, 0x05u));
    CHECK(!should_poll_peek_release_async(false, true, 0x87u));
    CHECK(!should_poll_peek_release_async(true, true, 0u));
    CHECK(hotkey_needs_conflict_warning(HotkeyChord{0u, static_cast<std::uint32_t>('A')}));
    CHECK(hotkey_needs_conflict_warning(HotkeyChord{0u, 0x70u}));
    CHECK(!hotkey_needs_conflict_warning(HotkeyChord{0x0003u, static_cast<std::uint32_t>('A')}));
    CHECK(!hotkey_needs_conflict_warning(HotkeyChord{0u, 0x05u}));
    defaults.follow_focus = true;
    defaults.wheel_zoom_keep_window_size = true;
    auto round = AppConfig::defaults();
    CHECK(from_json(to_json(defaults), round));
    CHECK(round.follow_focus);
    CHECK(round.wheel_zoom_keep_window_size);
    CHECK(round.hotkeys.size() == 25u);
    CHECK(to_json(defaults).find("hold_to_peek") != std::string::npos);
    CHECK(to_json(defaults).find("follow_focus") != std::string::npos);
    CHECK(to_json(defaults).find("wheel_zoom_keep_window_size") != std::string::npos);

    // A v1.3.1 document with 24 actions and no focus flag upgrades without
    // inventing a binding or changing the existing actions.
    auto legacy = AppConfig::defaults();
    CHECK(from_json(R"({"version":1,"hotkeys":{"CopyMagnified":[0,0]}})", legacy));
    CHECK(!legacy.follow_focus);
    CHECK(!chord_is_bound(legacy.hotkeys[static_cast<std::size_t>(HotkeyAction::HoldToPeek)]));

    FocusArbiter arbiter;
    CHECK(arbiter.source() == FocusSource::Fixed);
    CHECK(arbiter.on_mouse(PointPx{100, 100}));
    CHECK(arbiter.on_focus(FocusSampled{PointPx{100, 100}, true}, RectPx{0, 0, 1920, 1080}));
    CHECK(arbiter.source() == FocusSource::Focus);
    CHECK(!arbiter.on_mouse(PointPx{106, 104}));
    CHECK(arbiter.source() == FocusSource::Focus);
    CHECK(arbiter.on_mouse(PointPx{109, 110}));
    CHECK(arbiter.source() == FocusSource::Mouse);
    CHECK(arbiter.on_focus(FocusSampled{PointPx{400, 300}, false}, RectPx{0, 0, 1920, 1080}));
    CHECK(arbiter.source() == FocusSource::Focus);
    CHECK(!arbiter.on_focus(FocusSampled{PointPx{-1, -1}, false}, RectPx{0, 0, 1920, 1080}));
    CHECK(!focus_rect_is_valid(RectPx{0, 0, 1200, 500}, RectPx{0, 0, 1000, 800}));
    CHECK(arbiter.source() == FocusSource::Focus);
    CHECK(focus_point_is_valid(PointPx{-5, 500}, RectPx{-1920, 0, 0, 1080}));
    CHECK(!focus_point_is_valid(PointPx{0, 500}, RectPx{-1920, 0, 0, 1080}));
    CHECK(!focus_point_is_valid(PointPx{-5, 500}, RectPx{0, 0, 0, 1080}));

    const PointPx mouse_target{300, 200};
    const PointPx focus_target{900, 700};
    auto target = active_tracking_target(false, false, FocusSource::Focus,
                                         mouse_target, focus_target);
    CHECK(!target.has_value());
    target = active_tracking_target(false, true, FocusSource::Fixed,
                                    mouse_target, focus_target);
    CHECK(!target.has_value());
    target = active_tracking_target(false, true, FocusSource::Focus,
                                    mouse_target, focus_target);
    CHECK(target.has_value());
    CHECK(target->x == focus_target.x && target->y == focus_target.y);
    target = active_tracking_target(false, true, FocusSource::Mouse,
                                    mouse_target, focus_target);
    CHECK(!target.has_value());
    target = active_tracking_target(true, false, FocusSource::Focus,
                                    mouse_target, focus_target);
    CHECK(target.has_value());
    CHECK(target->x == mouse_target.x && target->y == mouse_target.y);
    target = active_tracking_target(true, true, FocusSource::Focus,
                                    mouse_target, focus_target);
    CHECK(target.has_value());
    CHECK(target->x == focus_target.x && target->y == focus_target.y);
    target = active_tracking_target(true, true, FocusSource::Mouse,
                                    mouse_target, focus_target);
    CHECK(target.has_value());
    CHECK(target->x == mouse_target.x && target->y == mouse_target.y);
    target = active_tracking_target(true, true, FocusSource::Fixed,
                                    mouse_target, focus_target);
    CHECK(target.has_value());
    CHECK(target->x == mouse_target.x && target->y == mouse_target.y);
}

void test_focus_arbiter_independent_anchors() {
    using namespace mag;
    const RectPx work{0, 0, 1920, 1080};
    FocusArbiter arbiter;
    CHECK(arbiter.on_mouse({100, 100}));
    CHECK(arbiter.on_focus({{1200, 800}, true}, work));
    CHECK(!arbiter.on_mouse({105, 103}));
    CHECK(arbiter.source() == FocusSource::Focus);
    CHECK(!arbiter.on_mouse({108, 100}));  // exactly 8px stays with Focus
    CHECK(arbiter.on_mouse({112, 100}));  // accumulates from (100,100)
    CHECK(arbiter.source() == FocusSource::Mouse);
    CHECK(!arbiter.on_focus({{1200, 800}, true}, work));
    CHECK(!arbiter.on_focus({{1201, 800}, true}, work));
    CHECK(arbiter.source() == FocusSource::Mouse);
    CHECK(arbiter.on_focus({{1220, 800}, true}, work));
    CHECK(arbiter.source() == FocusSource::Focus);

    // Mouse ownership records each real resting point, even a 1px step.
    CHECK(arbiter.on_mouse({200, 100}));
    CHECK(arbiter.on_mouse({201, 100}));
    CHECK(arbiter.on_focus({{1300, 800}, false}, work));
    CHECK(!arbiter.on_mouse({209, 100}));
    CHECK(arbiter.source() == FocusSource::Focus);
    CHECK(arbiter.on_mouse({210, 100}));

    arbiter.reset();
    CHECK(arbiter.source() == FocusSource::Fixed);
    CHECK(arbiter.on_focus({{1300, 800}, false}, work));
    // First mouse sample after a focus-only start anchors without stealing.
    CHECK(!arbiter.on_mouse({100, 100}));
    CHECK(arbiter.source() == FocusSource::Focus);
    CHECK(!arbiter.on_mouse({105, 100}));
    CHECK(arbiter.on_mouse({109, 100}));
    CHECK(!arbiter.on_focus({{-1, 800}, true}, work));
    CHECK(arbiter.source() == FocusSource::Mouse);
}

void test_hotkey_conflict_resolution() {
    using namespace mag;
    using Table = std::array<HotkeyChord, kHotkeyCount>;
    const auto target = HotkeyAction::ToggleFreeze;
    const auto invalid = static_cast<HotkeyAction>(999u);
    for (const HotkeyChord chord : {HotkeyChord{3u, 'M'}, HotkeyChord{0u, 'J'},
             HotkeyChord{0u, 0x05u}, HotkeyChord{0u, 0x06u},
             HotkeyChord{0u, 0x04u}, HotkeyChord{0u, 0x02u}}) {
        Table keys{};
        keys[0] = chord;
        CHECK(find_hotkey_conflict(keys, target, chord) == HotkeyAction::ToggleMagnifier);
        CHECK(!find_hotkey_conflict(keys, HotkeyAction::ToggleMagnifier, chord));
        CHECK(!find_hotkey_conflict(keys, target, HotkeyChord{}));
        CHECK(!find_hotkey_conflict(keys, target, HotkeyChord{8u, 0u}));
        keys[1] = keys[24] = chord;
        const auto original = keys;
        CHECK(!assign_hotkey_with_conflict_resolution(keys, target, chord, false));
        CHECK(keys == original);
        CHECK(!assign_hotkey_with_conflict_resolution(keys, invalid, chord, true));
        CHECK(keys == original);
        CHECK(assign_hotkey_with_conflict_resolution(keys, target, chord, true));
        CHECK(keys[22] == chord);
        CHECK(keys[0] == HotkeyChord{} && keys[1] == HotkeyChord{} && keys[24] == HotkeyChord{});
        CHECK(!find_hotkey_conflict(keys, target, chord));
        CHECK(assign_hotkey_with_conflict_resolution(keys, target, chord, false));
        CHECK(assign_hotkey_with_conflict_resolution(keys, target, HotkeyChord{8u, 0u}, false));
        CHECK(keys[22] == HotkeyChord{});
        keys = original;
        CHECK(deduplicate_hotkeys(keys) == 2u);
        CHECK(keys[0] == chord);
        CHECK(keys[1] == HotkeyChord{} && keys[24] == HotkeyChord{});
        CHECK(deduplicate_hotkeys(keys) == 0u);
    }
    auto defaults = AppConfig::defaults();
    const auto shipped = defaults.hotkeys;
    CHECK(deduplicate_hotkeys(defaults.hotkeys) == 0u);
    CHECK(defaults.hotkeys == shipped);
    Table keys{};
    keys[0] = {3u, 'M'};
    keys[1] = {2u, 'M'}; // same main key, different modifiers is not a duplicate
    keys[2] = {0u, 'M'};
    CHECK(deduplicate_hotkeys(keys) == 0u);
    CHECK(!find_hotkey_conflict(keys, HotkeyAction::HoldToPeek, HotkeyChord{1u, 'M'}));
    CHECK(assign_hotkey_with_conflict_resolution(keys, HotkeyAction::HoldToPeek, HotkeyChord{1u, 'M'}, false));
    CHECK((keys[24] == HotkeyChord{1u, 'M'}));
    CHECK(!assign_hotkey_with_conflict_resolution(keys, HotkeyAction::Count, HotkeyChord{}, true));
    // Legacy partial configs can collide with a newer default: older index wins.
    auto legacy = AppConfig::defaults();
    CHECK(from_json(R"({"hotkeys":{"ToggleMagnifier":[3,70],"hold_to_peek":[3,70]}})", legacy));
    CHECK(validate(legacy, RectPx{0, 0, 2560, 1440}));
    CHECK((legacy.hotkeys[0] == HotkeyChord{3u, 'F'}));
    CHECK(legacy.hotkeys[21] == HotkeyChord{});
    CHECK(legacy.hotkeys[24] == HotkeyChord{});
    auto roundtrip = AppConfig::defaults();
    CHECK(from_json(to_json(legacy), roundtrip));
    CHECK(roundtrip.hotkeys == legacy.hotkeys);
}

void test_validate_duplicate_hotkeys() {
    using namespace mag;
    auto cfg = AppConfig::defaults();
    cfg.hotkeys = {};
    cfg.hotkeys[0] = {3u, 'M'};
    cfg.hotkeys[1] = {0u, 'J'};
    cfg.hotkeys[2] = {0u, 0x05u};
    cfg.hotkeys[3] = {0u, 0x06u};
    cfg.hotkeys[4] = {0u, 0x04u};
    cfg.hotkeys[5] = {0u, 0x02u};
    for (std::size_t i = 0; i < 6; ++i) cfg.hotkeys[16 + i] = cfg.hotkeys[i];
    cfg.hotkeys[24] = {3u, 'M'};
    CHECK(validate(cfg, RectPx{0, 0, 2560, 1440}));
    CHECK((cfg.hotkeys[0] == HotkeyChord{3u, 'M'}));
    CHECK((cfg.hotkeys[1] == HotkeyChord{0u, 'J'}));
    for (std::size_t i = 16; i <= 21; ++i) CHECK(cfg.hotkeys[i] == HotkeyChord{});
    CHECK(cfg.hotkeys[24] == HotkeyChord{});
    CHECK(validate(cfg, RectPx{0, 0, 2560, 1440}));
    CHECK(cfg.hotkeys[24] == HotkeyChord{});
}

void test_v140_small_bug_fixes() {
    using namespace mag;

    // 1. EdgeArmed pass-through toggle contract (audit #2)
    CHECK(pass_through_toggle_target(InteractionState::Off));
    CHECK(pass_through_toggle_target(InteractionState::Interactive));
    CHECK(!pass_through_toggle_target(InteractionState::PassThrough));
    CHECK(!pass_through_toggle_target(InteractionState::EdgeArmed));
    CHECK(pass_through_toggle_target(InteractionState::Suspended));

    CHECK(!is_pass_through_like(InteractionState::Off));
    CHECK(!is_pass_through_like(InteractionState::Interactive));
    CHECK(is_pass_through_like(InteractionState::PassThrough));
    CHECK(is_pass_through_like(InteractionState::EdgeArmed));
    CHECK(!is_pass_through_like(InteractionState::Suspended));

    // 2. Zero-width / degenerate UIA caret rect handling (R-07)
    const RectPx work{0, 0, 1920, 1080};
    const RectPx neg_work{-1920, 0, 0, 1080};
    PointPx center{};
    // Standard non-zero caret rect
    CHECK(focus_caret_rect_center(100.0, 200.0, 2.0, 20.0, work, center));
    CHECK(center.x == 101 && center.y == 210);
    // Zero-width caret with positive height (common in Chromium/Electron/RichEdit UIA)
    CHECK(focus_caret_rect_center(400.0, 300.0, 0.0, 18.0, work, center));
    CHECK(center.x == 400 && center.y == 309);
    // Zero-height caret with positive width
    CHECK(focus_caret_rect_center(400.0, 300.0, 16.0, 0.0, work, center));
    CHECK(center.x == 408 && center.y == 300);
    // Negative-coordinate secondary monitor zero-width caret
    CHECK(focus_caret_rect_center(-500.0, 120.0, 0.0, 20.0, neg_work, center));
    CHECK(center.x == -500 && center.y == 130);
    // Reject both-zero, negative, NaN/Inf, out-of-bounds, and oversized container (>60%)
    CHECK(!focus_caret_rect_center(400.0, 300.0, 0.0, 0.0, work, center));
    CHECK(!focus_caret_rect_center(400.0, 300.0, -1.0, 18.0, work, center));
    CHECK(!focus_caret_rect_center(400.0, 300.0, 2.0, -18.0, work, center));
    CHECK(!focus_caret_rect_center(std::numeric_limits<double>::quiet_NaN(), 300.0, 0.0, 18.0, work, center));
    CHECK(!focus_caret_rect_center(400.0, 300.0, std::numeric_limits<double>::infinity(), 18.0, work, center));
    CHECK(!focus_caret_rect_center(2000.0, 300.0, 0.0, 18.0, work, center));
    CHECK(!focus_caret_rect_center(10.0, 10.0, 1500.0, 20.0, work, center));

    // 3. Focus debounce max-wait ceiling prevents starvation under 30Hz key repeat (R-03)
    std::uint64_t first_pending = 0;
    CHECK(focus_debounce_delay_ms(1000, first_pending, 35, 90) == 35u);
    CHECK(first_pending == 1000u);
    CHECK(focus_debounce_delay_ms(1033, first_pending, 35, 90) == 35u);
    CHECK(first_pending == 1000u);
    CHECK(focus_debounce_delay_ms(1066, first_pending, 35, 90) == 24u);  // capped by remaining 90-66
    CHECK(focus_debounce_delay_ms(1090, first_pending, 35, 90) == 0u);   // force immediate sample
    first_pending = 0;
    CHECK(focus_debounce_delay_ms(2000, first_pending, 35, 90) == 35u);
    CHECK(first_pending == 2000u);

    // 4. Low-level keyboard fallback no-repeat tracking (R-04)
    std::array<std::uint32_t, kHotkeyCount> held{};
    std::size_t held_count = 0;
    CHECK(fallback_key_should_fire(held, held_count, 'M'));
    CHECK(!fallback_key_should_fire(held, held_count, 'M'));  // auto-repeat suppressed
    CHECK(fallback_key_should_fire(held, held_count, 'P'));   // distinct key still fires
    CHECK(!fallback_key_should_fire(held, held_count, 'P'));
    fallback_key_released(held, held_count, 'M');
    CHECK(fallback_key_should_fire(held, held_count, 'M'));   // re-press after release fires
    CHECK(!fallback_key_should_fire(held, held_count, 'P'));  // P still held
    fallback_key_released(held, held_count, 'P');
    fallback_key_released(held, held_count, 'M');
    CHECK(held_count == 0u);

    // 5. Swallowed normal mouse-button UP pairing (R-05)
    std::uint8_t mask = 0;
    CHECK(!consume_swallowed_mouse_up(mask, 0x02u));  // unswallowed RBUTTON UP passes through
    mask |= mouse_button_mask_bit(0x02u);             // RBUTTON DOWN swallowed
    mask |= mouse_button_mask_bit(0x05u);             // XBUTTON1 DOWN swallowed
    CHECK(!consume_swallowed_mouse_up(mask, 0x04u));  // MBUTTON UP untouched
    CHECK(consume_swallowed_mouse_up(mask, 0x02u));   // paired RBUTTON UP swallowed once
    CHECK(!consume_swallowed_mouse_up(mask, 0x02u));  // subsequent RBUTTON UP passes through
    CHECK(consume_swallowed_mouse_up(mask, 0x05u));   // paired XBUTTON1 UP swallowed once
    CHECK(mask == 0u);
    CHECK(mouse_button_mask_bit(0x41u) == 0u);        // non-mouse VK yields 0
}

// Catch background failures before flush(), preserve an existing file, and
// clear the error only after a later write really succeeds. A directory at
// config.json.tmp is a deterministic open failure without touching APPDATA.
void test_config_store_runtime_failure() {
    using namespace mag;
    namespace fs = std::filesystem;
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path dir = fs::path("build") / ("config-store-test-" + std::to_string(suffix));
    fs::create_directories(dir);
    const fs::path target = dir / "config.json", tmp = dir / "config.json.tmp";
    const std::string original = "{\"factor_q16\":131072}\n";
    { std::ofstream out(target, std::ios::binary); out << original; }
    auto read_target = [&] {
        std::ifstream in(target, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    {
        static std::atomic<bool> reject_replace{true};
        ConfigStore store(+[](const std::string& from, const std::string& to, std::string& error) {
            if (reject_replace.load()) {
                error = "injected replacement failure (error 13): " + to;
                return false;
            }
            std::error_code ec;
            fs::rename(from, to, ec);
            error = ec ? ec.message() : "";
            return !ec;
        });
        AppConfig loaded;
        CHECK(store.load_now(target.string(), loaded, AppConfig::defaults()));
        CHECK(store.last_write_error().empty());
        CHECK(fs::create_directory(tmp));
        loaded.factor_q16 = kQ16One * 3;
        store.save_async(loaded);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (store.last_write_error().empty() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const auto error = store.last_write_error();
        CHECK(!error.empty());
        CHECK(error.find("config.json.tmp") != std::string::npos);
        CHECK(read_target() == original);
        CHECK(fs::remove(tmp));
        // A failure at the final replacement boundary must not erase the old
        // target even though serialization and the temporary write succeeded.
        store.save_async(loaded);
        const auto rejected = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (store.last_write_error().find("injected") == std::string::npos &&
               std::chrono::steady_clock::now() < rejected)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        CHECK(store.last_write_error().find("injected replacement failure") != std::string::npos);
        CHECK(read_target() == original);
        CHECK(fs::is_regular_file(tmp));
        reject_replace.store(false);
        store.save_async(loaded);
        const auto recovered = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while ((read_target() != to_json(loaded) || !store.last_write_error().empty()) &&
               std::chrono::steady_clock::now() < recovered)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        CHECK(read_target() == to_json(loaded));
        CHECK(store.last_write_error().empty());
        store.flush();
    }
    fs::remove(target);
    fs::remove(dir);
}

int main() {
    std::printf("=== magnifier core tests ===\n");
    test_focus_arbiter_independent_anchors();
    test_shapes();
    test_handles();
    test_corner_radius_and_conform();
    test_fixed_point();
    test_event_bus();
    test_selection_controller();
    test_selection_drag();
    test_random_round_trips();
    test_magnification_controller();
    test_display_adaptation();
    test_hostile_config_input();
    test_multimonitor_dead_zone_snap();
    test_v110_features();
    test_v120_features();
    test_viewport();
    test_ratio_lock();
    test_output_edge_drag();
    test_floating_zoom();
    test_overlay_interactions();
    test_ui_theme_config();
    test_v140_features();
    test_hotkey_text();
    test_validate_duplicate_hotkeys();
    test_hotkey_conflict_resolution();
    test_v140_small_bug_fixes();
    test_config_store_runtime_failure();
    test_selection_slots();
    test_interaction_state_machine();

    if (g_failures == 0) {
        std::printf("all %d checks passed\n", g_checks);
        return 0;
    }
    std::printf("%d of %d checks FAILED\n", g_failures, g_checks);
    return 1;
}
