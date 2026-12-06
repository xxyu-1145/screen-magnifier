#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

#include "core/event_bus.h"

struct IUIAutomation;

namespace mag {

// Runs all foreground-window/UIA work away from the UI and render threads.
// When stopped, the hook, message pump and COM apartment are synchronously
// torn down before the method returns.
class FocusTracker {
public:
    explicit FocusTracker(BoundedEventBus& bus) noexcept : bus_(bus) {}
    ~FocusTracker();

    FocusTracker(const FocusTracker&) = delete;
    FocusTracker& operator=(const FocusTracker&) = delete;

    bool start();
    void stop() noexcept;
    bool running() const noexcept { return running_.load(std::memory_order_acquire); }
    unsigned hook_count_for_diagnostics() const noexcept { return hook_count_.load(); }
    unsigned event_count_for_diagnostics() const noexcept { return event_count_.load(); }
    unsigned sample_count_for_diagnostics() const noexcept { return sample_count_.load(); }
    unsigned scheduled_count_for_diagnostics() const noexcept { return scheduled_count_.load(); }
    unsigned timer_count_for_diagnostics() const noexcept { return timer_count_.load(); }

private:
    static void CALLBACK win_event_proc(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
    void thread_main();
    void sample_focus(IUIAutomation* automation);
    void publish(PointPx point, bool caret);

    BoundedEventBus& bus_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<unsigned> hook_count_{0};
    std::atomic<unsigned> event_count_{0};
    std::atomic<unsigned> sample_count_{0};
    std::atomic<unsigned> scheduled_count_{0};
    std::atomic<unsigned> timer_count_{0};
    std::atomic<DWORD> thread_id_{0};
    std::mutex init_mutex_;
    std::condition_variable init_cv_;
    bool init_complete_{false};
    DWORD owner_pid_{0};
    static std::atomic<FocusTracker*> instance_;
};

}  // namespace mag
