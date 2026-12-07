// platform/input.cpp — the input thread: global hotkeys plus cursor sampling.
//
// Design doc §3.3: RegisterHotKey is the default path and the only one that is
// allowed while strict compatibility mode is on. WH_KEYBOARD_LL exists solely
// as a fallback for chords another application already owns, and the edge-dwell
// detector never installs a mouse hook at all — it samples GetCursorPos here.

#include "platform/input.h"

#include <chrono>
#include <condition_variable>
#include <utility>

namespace mag {
namespace {

// Hotkey ids handed to RegisterHotKey must stay inside 0x0000..0xBFFF. One
// contiguous block keeps the translation from WM_HOTKEY back to an action
// unambiguous and cannot collide with ids owned by other code in the process.
constexpr int kHotkeyBaseId = 0x4000;
constexpr UINT_PTR kEdgeTimerId = 1;
constexpr UINT kEdgePollMs = 50;    // requirement 7 measures dwell in 500 ms steps
constexpr UINT kFollowPollMs = 16;  // ~60 Hz while Follow Cursor is active

// Thread messages: the input thread owns no window, so the owner thread talks
// to it with PostThreadMessage.
constexpr UINT kMsgReRegister = WM_APP + 0x101;
constexpr UINT kMsgSetLowLevel = WM_APP + 0x102;
constexpr UINT kMsgSuspend = WM_APP + 0x103;
constexpr UINT kMsgUpdateCursorPoll = WM_APP + 0x104;

// How long the owner thread waits for the input thread before giving up. Both
// operations are a handful of microsecond-scale Win32 calls, so a timeout only
// fires when the thread is wedged, and then returning beats hanging the UI.
constexpr auto kHandshakeTimeout = std::chrono::seconds(2);

// Exactly one InputThread may run at a time, enforced via g_active_owner.
// The frozen class layout keeps the cross-thread channel here; every channel
// field is guarded by g_channel_mutex, and nothing else in the process may
// reference them.
std::atomic<InputThread*> g_active_owner{nullptr};
std::mutex g_channel_mutex;
std::condition_variable g_channel_cv;
bool g_queue_ready = false;
std::array<HotkeyChord, kHotkeyCount> g_requested_chords{};
std::vector<HotkeyAction> g_requested_conflicts;
bool g_reregister_request = false;
bool g_ll_request = false;
bool g_ll_want = false;
bool g_ll_result = false;
bool g_suspend_request = false;
bool g_suspend_want = false;
bool g_strict_compat = false;
std::optional<RectPx> g_requested_zone;
Px g_requested_band = 0;
bool g_requested_edge_enabled = false;
bool g_edge_request = false;
bool g_requested_follow_enabled = false;
bool g_follow_request = false;

// Written by register_all and read by the keyboard hook. Both run on the input
// thread — WH_KEYBOARD_LL callbacks are delivered to the thread that installed
// the hook — so the hook can consult this table without taking a lock, which is
// what keeps it from ever blocking the keyboard.
std::array<HotkeyChord, kHotkeyCount> g_ll_chords{};
std::array<HotkeyAction, kHotkeyCount> g_ll_actions{};
std::size_t g_ll_chord_count = 0;
UINT_PTR g_edge_timer = 0;

int hotkey_id_for(std::size_t index) noexcept {
    return kHotkeyBaseId + static_cast<int>(index);
}

std::uint64_t qpc_now() noexcept {
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return static_cast<std::uint64_t>(counter.QuadPart);
}

bool publish_payload(BoundedEventBus& bus, Payload payload) noexcept {
    AppEvent event = AppEvent::make(std::move(payload));
    event.timestamp_qpc = qpc_now();
    event.source_thread = static_cast<std::uint32_t>(GetCurrentThreadId());
    return bus.publish(event);
}

// Exact modifier match, the same rule RegisterHotKey applies: a chord bound to
// Ctrl+M must not also fire for Ctrl+Alt+M.
bool chord_modifiers_match(std::uint32_t mask) noexcept {
    const bool want_ctrl = (mask & MOD_CONTROL) != 0;
    const bool want_alt = (mask & MOD_ALT) != 0;
    const bool want_shift = (mask & MOD_SHIFT) != 0;
    const bool want_win = (mask & MOD_WIN) != 0;

    const bool have_ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool have_alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    const bool have_shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool have_win = ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) != 0;

    return have_ctrl == want_ctrl && have_alt == want_alt && have_shift == want_shift &&
           have_win == want_win;
}

// The action bound to this key or button, when the fallback table holds a chord
// that matches it right now. Only the chords RegisterHotKey could not have live
// here -- the ones another application owns, and every mouse button -- so a
// match means a hook is the only path that will see this event.
std::optional<HotkeyAction> match_fallback_chord(std::uint32_t vk) noexcept {
    if (g_ll_chord_count == 0) return std::nullopt;
    for (std::size_t i = 0; i < g_ll_chord_count; ++i) {
        const HotkeyChord& chord = g_ll_chords[i];
        if (chord.virtual_key != vk) continue;
        if (!chord_modifiers_match(chord.modifiers)) continue;
        return g_ll_actions[i];
    }
    return std::nullopt;
}

// True when any of the fallback chords is a mouse button, which is what decides
// whether the mouse hook is worth installing.
bool fallback_has_mouse_chord() noexcept {
    for (std::size_t i = 0; i < g_ll_chord_count; ++i) {
        if (is_mouse_button_vk(g_ll_chords[i].virtual_key)) return true;
    }
    return false;
}

}  // namespace

InputThread* InputThread::ll_owner_ = nullptr;

InputThread::InputThread(BoundedEventBus& bus) : bus_(bus) {}

InputThread::~InputThread() {
    stop();
}

bool InputThread::start(const std::array<HotkeyChord, kHotkeyCount>& chords, bool strict_compat) {
    if (running_.load()) return false;
    InputThread* expected = nullptr;
    if (!g_active_owner.compare_exchange_strong(expected, this)) return false;
    key_event_count_.store(0, std::memory_order_relaxed);
    peek_press_count_.store(0, std::memory_order_relaxed);
    peek_poll_release_count_.store(0, std::memory_order_relaxed);
    peek_input_release_count_.store(0, std::memory_order_relaxed);
    pending_peek_release_.store(false, std::memory_order_release);
    peek_vk_.store(0, std::memory_order_release);
    ll_held_vks_ = {};
    ll_held_vk_count_ = 0;
    swallowed_mouse_mask_ = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        chords_ = chords;
        registered_.clear();
        report_.clear();
    }
    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_strict_compat = strict_compat;
        g_queue_ready = false;
        g_reregister_request = false;
        g_ll_request = false;
        g_edge_request = false;
        g_follow_request = false;
        g_requested_follow_enabled = false;
    }
    running_.store(true);
    try {
        thread_ = std::thread(&InputThread::thread_main, this);
    } catch (...) {
        running_.store(false);
        g_active_owner.store(nullptr);
        return false;
    }
    // thread_id_ is written once by the input thread before it publishes
    // g_queue_ready, so this acquire makes the id safe to read.
    std::unique_lock<std::mutex> lock(g_channel_mutex);
    g_channel_cv.wait_for(lock, kHandshakeTimeout, [] { return g_queue_ready; });
    return true;
}

void InputThread::stop() {
    const bool was_running = running_.exchange(false);
    if (thread_.joinable()) {
        if (was_running) {
            std::unique_lock<std::mutex> lock(g_channel_mutex);
            // PostThreadMessage must not race the queue creation, or WM_QUIT
            // is lost and the thread stays blocked in GetMessage forever.
            g_channel_cv.wait_for(lock, kHandshakeTimeout, [] { return g_queue_ready; });
            if (thread_id_ != 0) PostThreadMessageW(thread_id_, WM_QUIT, 0, 0);
        }
        thread_.join();
    }
    // The input thread released its own registrations on the way out; repeating
    // it here (harmlessly failing for a thread that never ran) means a half
    // started session can never leak a global hotkey.
    unregister_all();
    ll_enabled_.store(false);
    if (ll_hook_ != nullptr) {
        UnhookWindowsHookEx(ll_hook_);
        ll_hook_ = nullptr;
    }
    if (ll_mouse_hook_ != nullptr) {
        UnhookWindowsHookEx(ll_mouse_hook_);
        ll_mouse_hook_ = nullptr;
    }
    thread_id_ = 0;
    InputThread* self = this;
    g_active_owner.compare_exchange_strong(self, nullptr);
}

void InputThread::set_hotkeys(const std::array<HotkeyChord, kHotkeyCount>& chords,
                              std::vector<HotkeyAction>& out_conflicts) {
    out_conflicts.clear();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        chords_ = chords;
    }
    if (!running_.load() || thread_id_ == 0) return;  // nothing to re-register on yet

    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_requested_chords = chords;
        g_requested_conflicts.clear();
        g_reregister_request = true;
    }
    if (PostThreadMessageW(thread_id_, kMsgReRegister, 0, 0) == FALSE) {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_reregister_request = false;
        return;
    }
    std::unique_lock<std::mutex> lock(g_channel_mutex);
    g_channel_cv.wait_for(lock, kHandshakeTimeout, [] { return !g_reregister_request; });
    if (!g_reregister_request) out_conflicts = g_requested_conflicts;
}

bool InputThread::set_low_level_fallback(bool enabled) {
    // Strict compatibility mode (design doc §3.3/§6.5) keeps RegisterHotKey as
    // the only input path; disabling the fallback is still allowed.
    if (enabled && g_strict_compat) return false;
    if (!running_.load() || thread_id_ == 0) return false;

    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_ll_want = enabled;
        g_ll_result = false;
        g_ll_request = true;
    }
    if (PostThreadMessageW(thread_id_, kMsgSetLowLevel, 0, 0) == FALSE) {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_ll_request = false;
        return false;
    }
    std::unique_lock<std::mutex> lock(g_channel_mutex);
    g_channel_cv.wait_for(lock, kHandshakeTimeout, [] { return !g_ll_request; });
    return !g_ll_request && g_ll_result;
}

void InputThread::set_strict_compat(bool strict) {
    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_strict_compat = strict;
    }
    // Turning it on has to take the hook down with it, or the flag would say one
    // thing and the keyboard would do another. Turning it off does not put the
    // hook back: whether it is wanted depends on which chords are still in
    // conflict, and the caller re-registers straight afterwards anyway.
    if (strict) set_low_level_fallback(false);
}

void InputThread::set_registration_suspended(bool suspended) {
    if (!running_.load() || thread_id_ == 0) return;

    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_suspend_want = suspended;
        g_suspend_request = true;
    }
    if (PostThreadMessageW(thread_id_, kMsgSuspend, 0, 0) == FALSE) {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_suspend_request = false;
        return;
    }
    std::unique_lock<std::mutex> lock(g_channel_mutex);
    g_channel_cv.wait_for(lock, kHandshakeTimeout, [] { return !g_suspend_request; });
}

void InputThread::set_edge_zone(std::optional<RectPx> zone_px, Px band_px, bool enabled) {
    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        // Applied on the input thread; the owner thread must not touch the
        // detector state directly (the header reserves it for this thread).
        g_requested_zone = zone_px;
        g_requested_band = band_px;
        g_requested_edge_enabled = enabled;
        g_edge_request = true;
    }
    if (running_.load() && thread_id_ != 0) {
        PostThreadMessageW(thread_id_, kMsgUpdateCursorPoll, 0, 0);
    }
}

void InputThread::set_cursor_tracking(bool enabled) {
    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_requested_follow_enabled = enabled;
        g_follow_request = true;
    }
    if (running_.load() && thread_id_ != 0) {
        PostThreadMessageW(thread_id_, kMsgUpdateCursorPoll, 0, 0);
    }
}

std::string InputThread::registration_report() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (report_.empty()) return std::string("all bound hotkeys registered");
    return report_;
}

void InputThread::register_all(const std::array<HotkeyChord, kHotkeyCount>& chords,
                               std::vector<HotkeyAction>& out_conflicts) {
    unregister_all();
    out_conflicts.clear();

    std::vector<HotkeyAction> accepted;
    std::string report;
    std::array<HotkeyChord, kHotkeyCount> fallback{};
    std::array<HotkeyAction, kHotkeyCount> fallback_actions{};
    std::size_t fallback_count = 0;
    std::array<HotkeyChord, kHotkeyCount> seen{};
    std::size_t seen_count = 0;
    std::uint32_t next_peek_vk = 0;

    for (std::size_t i = 0; i < kHotkeyCount; ++i) {
        const HotkeyChord chord = chords[i];
        if (!chord_is_bound(chord)) continue;
        const auto action = static_cast<HotkeyAction>(i);

        bool duplicate = false;
        for (std::size_t j = 0; j < seen_count; ++j) {
            if (seen[j] == chord) { duplicate = true; break; }
        }
        if (duplicate) {
            report += describe_chord(chord);
            report += " (";
            report += hotkey_action_name(action);
            report += ") duplicate chord within app, skipped\n";
            continue;
        }
        seen[seen_count++] = chord;

        // A mouse button never goes to RegisterHotKey, and not because it would
        // refuse: it *accepts* a mouse virtual key and reports success, and the
        // system then never delivers one as a hotkey. Asking would produce a
        // chord that looks registered and does nothing at all, which is the one
        // failure this whole path exists to prevent. The hook is the only place
        // a mouse button can be served, so that is where it goes.
        //
        // The left button is the exception, and it is refused outright: serving
        // it would mean swallowing every click in the session, including the
        // ones that would take the binding back. Nothing in the interface can
        // make such a chord -- a left click on a chord field is what starts the
        // capture -- so this only ever fires for a hand-edited file.
        const bool mouse = is_mouse_button_vk(chord.virtual_key);
        if (chord.virtual_key == VK_LBUTTON) {
            report += describe_chord(chord);
            report += " (";
            report += hotkey_action_name(action);
            report += ") refused: the left button cannot be bound\n";
            continue;
        }
        const bool force_peek_hook = action == HotkeyAction::HoldToPeek && !g_strict_compat;
        if (force_peek_hook) {
            // The low-level hook tracks the press/release pair. Reserve the
            // keyboard chord as a normal hotkey when Windows permits it, so
            // returning from the hook without swallowing still keeps the key
            // away from the foreground app and updates GetAsyncKeyState.
            const bool registered_for_delivery =
                !mouse && RegisterHotKey(nullptr, hotkey_id_for(i),
                                         chord.modifiers | MOD_NOREPEAT, chord.virtual_key) != FALSE;
            if (registered_for_delivery) accepted.push_back(action);
            if (fallback_count < fallback.size()) {
                fallback[fallback_count] = chord;
                fallback_actions[fallback_count] = action;
                ++fallback_count;
            }
            next_peek_vk = chord.virtual_key;
            out_conflicts.push_back(action);
            continue;
        }
        if (!mouse && RegisterHotKey(nullptr, hotkey_id_for(i), chord.modifiers | MOD_NOREPEAT,
                                     chord.virtual_key) != FALSE) {
            accepted.push_back(action);
            if (action == HotkeyAction::HoldToPeek) next_peek_vk = chord.virtual_key;
            continue;
        }
        const DWORD error = mouse ? 0u : GetLastError();
        out_conflicts.push_back(action);
        // A chord RegisterHotKey refused is exactly what the low-level fallback
        // is for. Only those chords go into the hook table: a chord both paths
        // handled would publish HotkeyPressed twice, and the low-level hook
        // would swallow a key the shell already delivered to us.
        if (fallback_count < fallback.size()) {
            fallback[fallback_count] = chord;
            fallback_actions[fallback_count] = action;
            ++fallback_count;
        }
        report += describe_chord(chord);
        report += " (";
        report += hotkey_action_name(action);
        report += ") ";
        if (mouse) {
            report += "is a mouse button, which only the low-level hook can serve";
        } else if (error == ERROR_HOTKEY_ALREADY_REGISTERED) {
            report += "is already registered by another application";
        } else {
            report += "failed to register, error ";
            report += std::to_string(static_cast<unsigned long>(error));
        }
        report += '\n';
    }

    g_ll_chords = fallback;
    g_ll_actions = fallback_actions;
    g_ll_chord_count = fallback_count;
    for (std::size_t i = 0; i < fallback_count; ++i) {
        if (fallback_actions[i] == HotkeyAction::HoldToPeek) {
            next_peek_vk = fallback[i].virtual_key;
            break;
        }
    }
    peek_vk_.store(next_peek_vk, std::memory_order_release);

    std::lock_guard<std::mutex> lock(mutex_);
    registered_ = std::move(accepted);
    report_ = std::move(report);
}

void InputThread::unregister_all() {
    clear_peek_held();
    ll_held_vk_count_ = 0;
    swallowed_mouse_mask_ = 0;
    for (std::size_t i = 0; i < kHotkeyCount; ++i) {
        UnregisterHotKey(nullptr, hotkey_id_for(i));
    }
    std::lock_guard<std::mutex> lock(mutex_);
    registered_.clear();
}

// Arms the hold only when HotkeyPressed actually reached the bus; a press the
// UI never saw must not leave the overlay waiting for a release.
bool InputThread::begin_peek_hold(bool poll_release) noexcept {
    if (!publish_payload(bus_, HotkeyPressed{static_cast<std::uint32_t>(HotkeyAction::HoldToPeek)}))
        return false;
    peek_press_count_.fetch_add(1, std::memory_order_relaxed);
    peek_poll_release_ = poll_release;
    peek_held_ = true;
    update_poll_timer();
    return true;
}

void InputThread::clear_peek_held() noexcept {
    peek_poll_release_ = false;
    if (!peek_held_.exchange(false, std::memory_order_acq_rel)) {
        update_poll_timer();
        return;
    }
    const bool delivered =
        publish_payload(bus_, HotkeyReleased{static_cast<std::uint32_t>(HotkeyAction::HoldToPeek)});
    pending_peek_release_.store(!delivered, std::memory_order_release);
    update_poll_timer();
}

bool InputThread::apply_low_level(bool enabled) {
    if (enabled) {
        if (ll_hook_ == nullptr) {
            // A low-level hook must be installed by the thread that pumps
            // messages, which is this one.
            ll_hook_ = SetWindowsHookExW(WH_KEYBOARD_LL, &InputThread::ll_keyboard_proc,
                                         GetModuleHandleW(nullptr), 0);
        }
        if (ll_mouse_hook_ == nullptr && fallback_has_mouse_chord()) {
            // Mouse buttons are only ever reachable this way: RegisterHotKey
            // has no mouse chords at all, so a binding on one of them lives or
            // dies with this hook. It is installed only when a chord actually
            // needs it, because every mouse event in the session -- moves
            // included, hundreds a second -- costs a trip to this thread while
            // it is up, and a chord another application owns on the *keyboard*
            // does not need the mouse hook at all.
            ll_mouse_hook_ = SetWindowsHookExW(WH_MOUSE_LL, &InputThread::ll_mouse_proc,
                                               GetModuleHandleW(nullptr), 0);
        }
        const bool ready = ll_hook_ != nullptr &&
                           (ll_mouse_hook_ != nullptr || !fallback_has_mouse_chord());
        ll_enabled_.store(ready);
        if (!ready) {
            // Half a hook is worse than none: the chords would report as served
            // while one class of them silently did nothing.
            apply_low_level(false);
        }
        return ready;
    }
    ll_enabled_.store(false);
    ll_held_vk_count_ = 0;
    swallowed_mouse_mask_ = 0;
    if (ll_hook_ != nullptr) {
        UnhookWindowsHookEx(ll_hook_);
        ll_hook_ = nullptr;
    }
    if (ll_mouse_hook_ != nullptr) {
        UnhookWindowsHookEx(ll_mouse_hook_);
        ll_mouse_hook_ = nullptr;
    }
    return true;
}

void InputThread::thread_main() {
    thread_id_ = GetCurrentThreadId();
    ll_owner_ = this;

    // Creating the queue before announcing readiness is what makes the owner
    // thread's PostThreadMessage safe from then on.
    MSG probe{};
    PeekMessageW(&probe, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_queue_ready = true;
    }
    g_channel_cv.notify_all();

    std::array<HotkeyChord, kHotkeyCount> chords{};
    {
        std::lock_guard<std::mutex> lock(mutex_);
        chords = chords_;
    }
    std::vector<HotkeyAction> ignored_conflicts;
    register_all(chords, ignored_conflicts);

    apply_cursor_poll_requests();

    MSG msg{};
    // stop() clears running_ before posting WM_QUIT; an input thread that has
    // not entered the loop yet exits here, so skipping PostThreadMessageW when
    // thread_id_ is still 0 cannot deadlock stop().
    while (running_.load()) {
        const BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got == 0 || got == -1) break;  // WM_QUIT

        switch (msg.message) {
            case WM_HOTKEY: {
                const int id = static_cast<int>(msg.wParam);
                const int base = kHotkeyBaseId;
                if (id >= base && id < base + static_cast<int>(kHotkeyCount)) {
                    const auto action = static_cast<HotkeyAction>(id - base);
                    if (action == HotkeyAction::HoldToPeek) {
                        if (!peek_held_) begin_peek_hold(true);
                    } else {
                        publish_payload(bus_, HotkeyPressed{static_cast<std::uint32_t>(action)});
                    }
                }
                break;
            }
            case kMsgReRegister: {
                std::array<HotkeyChord, kHotkeyCount> next{};
                {
                    std::lock_guard<std::mutex> lock(g_channel_mutex);
                    next = g_requested_chords;
                }
                std::vector<HotkeyAction> conflicts;
                // While the chords are released for a rebind, a re-register
                // would put them straight back and swallow the keystroke the
                // user is in the middle of typing. The table is already stored;
                // resuming registers it.
                if (!suspended_) register_all(next, conflicts);
                {
                    std::lock_guard<std::mutex> lock(g_channel_mutex);
                    g_requested_conflicts = std::move(conflicts);
                    g_reregister_request = false;
                }
                g_channel_cv.notify_all();
                break;
            }
            case kMsgSetLowLevel: {
                bool want = false;
                {
                    std::lock_guard<std::mutex> lock(g_channel_mutex);
                    want = g_ll_want;
                }
                const bool result = apply_low_level(want && !g_strict_compat);
                {
                    std::lock_guard<std::mutex> lock(g_channel_mutex);
                    g_ll_result = result;
                    g_ll_request = false;
                }
                g_channel_cv.notify_all();
                break;
            }
            case kMsgSuspend: {
                bool want = false;
                {
                    std::lock_guard<std::mutex> lock(g_channel_mutex);
                    want = g_suspend_want;
                }
                if (want) {
                    // The hook goes first: a chord it owns is swallowed by
                    // returning 1 from the callback, which is precisely what
                    // must not happen while the user is trying to type it.
                    //
                    // Re-suspending while already suspended must not overwrite
                    // what to restore: the state it was in is only knowable on
                    // the way *into* the first suspend, and the hook would be
                    // lost for good if the second run recorded "it was off".
                    if (!suspended_) ll_resume_ = ll_enabled_.load();
                    apply_low_level(false);
                    unregister_all();
                    g_ll_chord_count = 0;
                } else {
                    std::array<HotkeyChord, kHotkeyCount> chords{};
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        chords = chords_;
                    }
                    std::vector<HotkeyAction> ignored_conflicts;
                    register_all(chords, ignored_conflicts);
                    if (ll_resume_ && !g_strict_compat) apply_low_level(true);
                    ll_resume_ = false;
                }
                suspended_ = want;
                {
                    std::lock_guard<std::mutex> lock(g_channel_mutex);
                    g_suspend_request = false;
                }
                g_channel_cv.notify_all();
                break;
            }
            case kMsgUpdateCursorPoll: {
                apply_cursor_poll_requests();
                break;
            }
            case WM_TIMER: {
                if (msg.wParam == static_cast<WPARAM>(g_edge_timer)) poll_cursor();
                break;
            }
            default:
                break;
        }
    }

    if (g_edge_timer != 0) {
        KillTimer(nullptr, g_edge_timer);
        g_edge_timer = 0;
    }
    poll_interval_ms_ = 0;
    unregister_all();
    ll_enabled_.store(false);
    if (ll_hook_ != nullptr) {
        UnhookWindowsHookEx(ll_hook_);
        ll_hook_ = nullptr;
    }
    if (ll_mouse_hook_ != nullptr) {
        UnhookWindowsHookEx(ll_mouse_hook_);
        ll_mouse_hook_ = nullptr;
    }
    ll_owner_ = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        g_queue_ready = false;
    }
}

void InputThread::update_poll_timer() {
    const bool need_fast_poll =
        (peek_held_ && peek_poll_release_) ||
        pending_peek_release_.load(std::memory_order_acquire) || follow_enabled_;
    const UINT want_ms = need_fast_poll ? kFollowPollMs : (edge_enabled_ ? kEdgePollMs : 0u);
    if (want_ms == poll_interval_ms_) return;
    if (g_edge_timer != 0) {
        KillTimer(nullptr, g_edge_timer);
        g_edge_timer = 0;
    }
    if (want_ms != 0) {
        g_edge_timer = SetTimer(nullptr, kEdgeTimerId, want_ms, nullptr);
    }
    poll_interval_ms_ = want_ms;
}

void InputThread::apply_cursor_poll_requests() {
    bool zone_changed = false;
    bool reported_stay = false;
    bool follow_turned_on = false;
    {
        std::lock_guard<std::mutex> lock(g_channel_mutex);
        if (g_edge_request) {
            zone_changed = true;
            reported_stay = edge_inside_ && edge_fired_;
            g_edge_request = false;
            edge_zone_px_ = g_requested_zone;
            edge_band_px_ = g_requested_band > 0 ? g_requested_band : 1;
            edge_enabled_ = g_requested_edge_enabled && edge_zone_px_.has_value() &&
                            !is_empty(*edge_zone_px_);
            edge_inside_ = false;
            edge_fired_ = false;
            edge_since_ms_ = 0;
        }
        if (g_follow_request) {
            g_follow_request = false;
            if (g_requested_follow_enabled != follow_enabled_) {
                follow_enabled_ = g_requested_follow_enabled;
                have_follow_cursor_ = false;
                follow_turned_on = follow_enabled_;
            }
        }
    }

    update_poll_timer();

    if (zone_changed && reported_stay) {
        POINT raw{};
        if (GetCursorPos(&raw) != FALSE) {
            const PointPx cursor{raw.x, raw.y};
            // A new zone ends whatever stay was in progress. If the state
            // machine was already told about that stay it has to be told it
            // ended too, otherwise it would keep waiting on a border that no
            // longer exists.
            publish_payload(bus_, CursorSampled{cursor, 0, true});
            if (follow_enabled_) {
                last_follow_cursor_ = cursor;
                have_follow_cursor_ = true;
            }
            return;
        }
    }

    if (follow_turned_on) {
        POINT raw{};
        if (GetCursorPos(&raw) != FALSE) {
            const PointPx cursor{raw.x, raw.y};
            last_follow_cursor_ = cursor;
            have_follow_cursor_ = true;
            publish_payload(bus_, CursorSampled{cursor, 0, false});
        }
    }
}

void InputThread::poll_cursor() {
    apply_cursor_poll_requests();
    if (pending_peek_release_.load(std::memory_order_acquire)) {
        if (publish_payload(bus_,
                            HotkeyReleased{static_cast<std::uint32_t>(HotkeyAction::HoldToPeek)})) {
            pending_peek_release_.store(false, std::memory_order_release);
            update_poll_timer();
        }
    }
    if (!edge_enabled_ && !follow_enabled_ && !peek_held_) return;

    const std::uint32_t active_peek_vk = peek_vk_.load(std::memory_order_acquire);
    if (should_poll_peek_release_async(peek_held_, peek_poll_release_, active_peek_vk) &&
        (GetAsyncKeyState(static_cast<int>(active_peek_vk)) & 0x8000) == 0) {
        peek_poll_release_count_.fetch_add(1, std::memory_order_relaxed);
        clear_peek_held();
    }

    POINT raw{};
    if (GetCursorPos(&raw) == FALSE) return;
    const PointPx cursor{raw.x, raw.y};

    bool published = false;

    if (edge_enabled_ && edge_zone_px_.has_value()) {
        const RectPx zone = *edge_zone_px_;
        const Px band = edge_band_px_;

        const bool inside_zone = cursor.x >= zone.left && cursor.x < zone.right &&
                                 cursor.y >= zone.top && cursor.y < zone.bottom;
        const bool on_border = inside_zone &&
                               (cursor.x - zone.left < band || zone.right - cursor.x <= band ||
                                cursor.y - zone.top < band || zone.bottom - cursor.y <= band);
        const std::uint64_t now = GetTickCount64();

        if (on_border) {
            if (!edge_inside_) {
                edge_inside_ = true;
                edge_fired_ = false;
                edge_since_ms_ = now;
                // Nothing is published for dwell on the entry tick: the state
                // machine reads a zero dwell as "the cursor left the edge", so
                // a fresh stay must not start by reporting one.
            } else {
                // An absolute dwell, not a delta: a dropped event cannot
                // corrupt the state machine's notion of how long the cursor has
                // been parked.
                publish_payload(bus_, CursorSampled{cursor, now - edge_since_ms_, true});
                edge_fired_ = true;
                published = true;
            }
        } else if (edge_inside_) {
            // Leaving the band is reported explicitly; a zero dwell is the only
            // signal that lets the state machine fall back to PassThrough.
            edge_inside_ = false;
            edge_fired_ = false;
            edge_since_ms_ = 0;
            publish_payload(bus_, CursorSampled{cursor, 0, true});
            published = true;
        }
    }

    if (follow_enabled_) {
        if (!have_follow_cursor_ || cursor != last_follow_cursor_) {
            last_follow_cursor_ = cursor;
            have_follow_cursor_ = true;
            if (!published) {
                publish_payload(bus_, CursorSampled{cursor, 0, false});
            }
        }
    }
}

LRESULT CALLBACK InputThread::ll_keyboard_proc(int code, WPARAM wparam, LPARAM lparam) {
    InputThread* self = ll_owner_;
    if (code == HC_ACTION && self != nullptr &&
        self->ll_enabled_.load(std::memory_order_relaxed)) {
        const DWORD event = static_cast<DWORD>(wparam);
        self->key_event_count_.fetch_add(1, std::memory_order_relaxed);
        if (event == WM_KEYDOWN || event == WM_SYSKEYDOWN) {
            const auto* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
            if (const std::optional<HotkeyAction> action = match_fallback_chord(info->vkCode)) {
                if (*action == HotkeyAction::HoldToPeek) {
                    if (!self->peek_held_) self->begin_peek_hold(true);
                    // Keep the key state visible to GetAsyncKeyState. When the
                    // chord was reserved above, RegisterHotKey consumes it
                    // after this callback; on a conflict, pass-through avoids
                    // a stuck hold if the OS key-up state is unavailable.
                    return CallNextHookEx(nullptr, code, wparam, lparam);
                } else {
                    if (fallback_key_should_fire(self->ll_held_vks_, self->ll_held_vk_count_,
                                                 info->vkCode)) {
                        publish_payload(self->bus_,
                                        HotkeyPressed{static_cast<std::uint32_t>(*action)});
                    }
                }
                // A nonzero return is what swallows the keystroke: the system
                // stops the chain and no window receives it.
                return 1;
            }
        } else if (event == WM_KEYUP || event == WM_SYSKEYUP) {
            const auto* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
            fallback_key_released(self->ll_held_vks_, self->ll_held_vk_count_, info->vkCode);
            if (self->peek_held_ &&
                self->peek_vk_.load(std::memory_order_acquire) == info->vkCode) {
                self->peek_input_release_count_.fetch_add(1, std::memory_order_relaxed);
                self->clear_peek_held();
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT CALLBACK InputThread::ll_mouse_proc(int code, WPARAM wparam, LPARAM lparam) {
    InputThread* self = ll_owner_;
    if (code == HC_ACTION && self != nullptr &&
        self->ll_enabled_.load(std::memory_order_relaxed)) {
        std::uint32_t vk = 0;
        switch (wparam) {
            case WM_LBUTTONDOWN: vk = VK_LBUTTON; break;
            case WM_RBUTTONDOWN: vk = VK_RBUTTON; break;
            case WM_MBUTTONDOWN: vk = VK_MBUTTON; break;
            case WM_XBUTTONDOWN: {
                const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam);
                const WORD button = HIWORD(info->mouseData);
                if (button == XBUTTON1) vk = VK_XBUTTON1;
                else if (button == XBUTTON2) vk = VK_XBUTTON2;
                break;
            }
            default:
                // Moves, wheels, ups: nothing here is bindable, and this runs
                // for every one of them.
                break;
        }
        if (vk != 0) {
            if (const std::optional<HotkeyAction> action = match_fallback_chord(vk)) {
                if (*action == HotkeyAction::HoldToPeek) {
                    if (!self->peek_held_ && !self->begin_peek_hold(false)) {
                        // DOWN is swallowed below; swallow its UP too so an orphan
                        // XBUTTONUP cannot trigger browser back/forward.
                        self->swallowed_mouse_mask_ = static_cast<std::uint8_t>(
                            self->swallowed_mouse_mask_ | mouse_button_mask_bit(vk));
                    }
                } else {
                    self->swallowed_mouse_mask_ =
                        static_cast<std::uint8_t>(self->swallowed_mouse_mask_ |
                                                  mouse_button_mask_bit(vk));
                    publish_payload(self->bus_, HotkeyPressed{static_cast<std::uint32_t>(*action)});
                }
                // Swallowed, the same rule the keyboard path follows: a chord
                // the program services does not also reach the window under the
                // cursor. Binding the middle button therefore stops middle-drag
                // everywhere, which is what binding it asked for.
                return 1;
            }
        } else if (wparam == WM_LBUTTONUP || wparam == WM_RBUTTONUP || wparam == WM_MBUTTONUP ||
                   wparam == WM_XBUTTONUP) {
            std::uint32_t up_vk = 0;
            if (wparam == WM_LBUTTONUP) up_vk = VK_LBUTTON;
            else if (wparam == WM_RBUTTONUP) up_vk = VK_RBUTTON;
            else if (wparam == WM_MBUTTONUP) up_vk = VK_MBUTTON;
            else {
                const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam);
                const WORD button = HIWORD(info->mouseData);
                if (button == XBUTTON1) up_vk = VK_XBUTTON1;
                else if (button == XBUTTON2) up_vk = VK_XBUTTON2;
            }
            if (self->peek_held_ && self->peek_vk_.load(std::memory_order_acquire) == up_vk) {
                self->peek_input_release_count_.fetch_add(1, std::memory_order_relaxed);
                self->clear_peek_held();
                return 1;
            }
            if (consume_swallowed_mouse_up(self->swallowed_mouse_mask_, up_vk)) {
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

}  // namespace mag
