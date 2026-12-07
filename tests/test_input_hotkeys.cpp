// Real InputThread registrations: duplicates must not masquerade as external owners.
#include <cstdio>
#include <string>
#include <vector>
#include "platform/input.h"

namespace {
int checks = 0, failures = 0;
void check(bool ok, const char* name) {
    ++checks;
    if (!ok) ++failures;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
}
}

int main() {
    using namespace mag;
    BoundedEventBus bus;
    InputThread input(bus);
    std::array<HotkeyChord, kHotkeyCount> chords{};
    check(input.start(chords, false), "input thread starts");
    for (const bool strict : {false, true}) {
        input.set_strict_compat(strict);
        chords = {};
        chords[0] = {MOD_CONTROL | MOD_ALT | MOD_SHIFT, VK_F23};
        chords[22] = chords[24] = chords[0];
        std::vector<HotkeyAction> conflicts;
        input.set_hotkeys(chords, conflicts);
        check(conflicts.empty(), "duplicate keyboard / Peek is not an external conflict");
        check(input.peek_vk_for_diagnostics() == 0u,
              "skipped duplicate HoldToPeek leaves peek_vk_ cleared");
        check(input.registration_report().find("duplicate chord within app, skipped") != std::string::npos,
              "internal keyboard duplicate is diagnosed");
        check(input.registration_report().find("another application") == std::string::npos,
              "internal duplicate never blames another application");
        input.set_low_level_fallback(!conflicts.empty());
        check(!input.low_level_active_for_diagnostics(), "duplicate keyboard does not activate hook");
        input.set_low_level_fallback(false);
        for (const unsigned vk : {VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2}) {
            chords = {};
            chords[0] = {0u, vk};
            chords[22] = chords[24] = chords[0];
            input.set_hotkeys(chords, conflicts);
            check(conflicts.size() == 1 && conflicts[0] == HotkeyAction::ToggleMagnifier,
                  "only first unique mouse chord requires fallback");
            const auto report = input.registration_report();
            check(report.find("duplicate chord within app, skipped") != std::string::npos,
                  "mouse / Peek duplicate diagnosed");
            check(report.find("another application") == std::string::npos,
                  "mouse duplicate never blames another application");
        }
    }
    input.set_strict_compat(false);
    chords = {};
    std::vector<HotkeyAction> conflicts;
    input.set_hotkeys(chords, conflicts);
    check(RegisterHotKey(nullptr, 0x7A01, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, VK_F23),
          "fixture reserves a genuine external chord");
    chords[0] = {MOD_CONTROL | MOD_ALT | MOD_SHIFT, VK_F23};
    chords[22] = chords[0];
    input.set_hotkeys(chords, conflicts);
    check(conflicts.size() == 1 && conflicts[0] == HotkeyAction::ToggleMagnifier,
          "real external conflict retained once");
    check(input.registration_report().find("another application") != std::string::npos,
          "real external owner still diagnosed");
    UnregisterHotKey(nullptr, 0x7A01);
    input.stop();
    check(!input.low_level_active_for_diagnostics() && input.thread_id_for_diagnostics() == 0,
          "thread and hooks stopped");

    // R-02: BoundedEventBus full when HoldToPeek releases must retry until HotkeyReleased lands.
    {
        BoundedEventBus tiny_bus(1);
        InputThread tiny_input(tiny_bus);
        std::array<HotkeyChord, kHotkeyCount> peek_chords{};
        peek_chords[static_cast<std::size_t>(HotkeyAction::HoldToPeek)] = {
            MOD_CONTROL | MOD_ALT | MOD_SHIFT, VK_F22};
        check(tiny_input.start(peek_chords, true), "tiny-bus input thread starts");
        std::vector<HotkeyAction> c1;
        tiny_input.set_hotkeys(peek_chords, c1);
        const DWORD tid = tiny_input.thread_id_for_diagnostics();
        check(tid != 0, "tiny-bus input thread id valid");
        check(tiny_input.peek_vk_for_diagnostics() == VK_F22, "active HoldToPeek records peek_vk_");

        // Fill the 1-slot queue with a synthetic WM_HOTKEY press for HoldToPeek (id = 0x4000 + 24).
        // Because VK_F22 is not physically held down, the 16ms poll will trigger clear_peek_held()
        // while the 1-slot bus is still full, exercising the exact R-02 delivery-failure branch.
        PostThreadMessageW(tid, WM_HOTKEY, 0x4000 + static_cast<WPARAM>(HotkeyAction::HoldToPeek), 0);
        for (int i = 0; i < 60 && !tiny_input.pending_peek_release_for_diagnostics(); ++i) Sleep(10);
        check(tiny_input.peek_press_count_for_diagnostics() == 1u, "tiny-bus recorded HoldToPeek press");
        check(tiny_bus.size() == 1u, "tiny-bus queue is full with HotkeyPressed");
        check(!tiny_input.peek_held_for_diagnostics(), "peek_held_ cleared after release");
        check(tiny_input.pending_peek_release_for_diagnostics(),
              "failed HotkeyReleased publish arms pending retry");

        // Even an explicit unregister while still full must keep the retry armed until drained.
        std::array<HotkeyChord, kHotkeyCount> empty_chords{};
        std::vector<HotkeyAction> c2;
        tiny_input.set_hotkeys(empty_chords, c2);
        check(tiny_input.pending_peek_release_for_diagnostics(),
              "pending retry stays armed across unregister while queue is full");

        // Drain the press event; retry timer must deliver the pending HotkeyReleased.
        int press_seen = 0;
        int release_seen = 0;
        auto count_event = [&](const AppEvent& ev) {
            if (std::holds_alternative<HotkeyPressed>(ev.payload)) ++press_seen;
            if (std::holds_alternative<HotkeyReleased>(ev.payload)) ++release_seen;
        };
        tiny_bus.set_handler([](void* ctx, const AppEvent& ev) {
            (*static_cast<decltype(count_event)*>(ctx))(ev);
        }, &count_event);
        tiny_bus.drain(1);
        check(press_seen == 1 && release_seen == 0, "first drain consumes HotkeyPressed");

        for (int i = 0; i < 50 && release_seen == 0; ++i) {
            Sleep(15);
            tiny_bus.drain(4);
        }
        tiny_bus.set_handler(nullptr, nullptr);
        check(release_seen == 1, "retried HotkeyReleased delivered after queue drains");
        check(!tiny_input.pending_peek_release_for_diagnostics(),
              "pending_peek_release_ cleared after successful delivery");

        // T-03: a HoldToPeek press that cannot reach a full bus must not arm the hold.
        tiny_input.set_hotkeys(peek_chords, c1);
        check(tiny_bus.publish(AppEvent::make(HotkeyPressed{0u})), "tiny-bus prefilled to capacity");
        const unsigned presses_before = tiny_input.peek_press_count_for_diagnostics();
        PostThreadMessageW(tid, WM_HOTKEY, 0x4000 + static_cast<WPARAM>(HotkeyAction::HoldToPeek), 0);
        Sleep(120);
        check(!tiny_input.peek_held_for_diagnostics(), "failed HoldToPeek press leaves peek_held_ clear");
        check(tiny_input.peek_press_count_for_diagnostics() == presses_before,
              "failed press is not counted");
        check(!tiny_input.pending_peek_release_for_diagnostics(), "failed press arms no release retry");
        check(tiny_bus.size() == 1u, "full bus untouched by failed press");
        tiny_bus.drain(4);

        tiny_input.stop();
    }

    // T-01: single-instance ownership enforcement and rapid start/stop lifecycle.
    {
        BoundedEventBus cycle_bus;
        InputThread a(cycle_bus), b(cycle_bus);
        std::array<HotkeyChord, kHotkeyCount> none{};
        check(a.start(none, false), "owner A starts");
        check(!b.start(none, false), "a second concurrent InputThread is refused");
        check(a.thread_id_for_diagnostics() != 0, "refused start leaves owner A running");
        a.stop();
        check(b.start(none, false), "B starts once A has stopped");
        b.stop();
        bool cycles_ok = true;
        ULONGLONG worst_ms = 0;
        for (int i = 0; i < 50; ++i) {
            const ULONGLONG t0 = GetTickCount64();
            if (!a.start(none, false)) cycles_ok = false;
            a.stop();
            const ULONGLONG dt = GetTickCount64() - t0;
            if (dt > worst_ms) worst_ms = dt;
            if (a.thread_id_for_diagnostics() != 0) cycles_ok = false;
        }
        check(cycles_ok, "50 start/stop cycles succeed and clear the thread id");
        check(worst_ms < 1000, "every start/stop cycle stays well inside the handshake timeout");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
