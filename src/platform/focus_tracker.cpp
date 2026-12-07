#include "platform/focus_tracker.h"

#include "core/magnification_controller.h"
#include <uiautomation.h>

#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <utility>

namespace mag {
namespace {
constexpr UINT kMsgScheduleFocus = WM_APP + 0x220;
constexpr UINT kFocusDebounceMs = 35;
constexpr UINT kFocusMaxWaitMs = 90;
constexpr DWORD kAutomationTimeoutMs = 200;
constexpr auto kInitWaitTimeout = std::chrono::seconds(2);
constexpr DWORD kFocusEvents[] = {EVENT_OBJECT_FOCUS, EVENT_OBJECT_LOCATIONCHANGE,
                                  EVENT_OBJECT_TEXTSELECTIONCHANGED};

void publish_event(BoundedEventBus& bus, Payload payload) noexcept {
    bus.publish(AppEvent::make(std::move(payload)));
}

bool monitor_work_area(PointPx point, RectPx& work) noexcept {
    const POINT native{point.x, point.y};
    const HMONITOR monitor = MonitorFromPoint(native, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    if (!monitor || !GetMonitorInfoW(monitor, &info)) return false;
    work = RectPx{info.rcWork.left, info.rcWork.top, info.rcWork.right, info.rcWork.bottom};
    return focus_point_is_valid(point, work);
}

bool range_center(IUIAutomationTextRange* range, PointPx& center) noexcept {
    if (!range) return false;
    SAFEARRAY* rectangles = nullptr;
    if (FAILED(range->GetBoundingRectangles(&rectangles)) || !rectangles) return false;
    bool found = false;
    if (SafeArrayGetDim(rectangles) == 1) {
        LONG lower = 0;
        LONG upper = -1;
        if (SUCCEEDED(SafeArrayGetLBound(rectangles, 1, &lower)) &&
            SUCCEEDED(SafeArrayGetUBound(rectangles, 1, &upper)) && upper - lower >= 3) {
            for (LONG i = lower; i + 3 <= upper; i += 4) {
                double xywh[4]{};
                bool valid = true;
                for (LONG j = 0; j < 4; ++j) {
                    LONG index = i + j;
                    if (FAILED(SafeArrayGetElement(rectangles, &index, &xywh[j]))) {
                        valid = false;
                        break;
                    }
                }
                if (!valid || !std::isfinite(xywh[0]) || !std::isfinite(xywh[1]) ||
                    !std::isfinite(xywh[2]) || !std::isfinite(xywh[3])) {
                    continue;
                }
                const PointPx probe{static_cast<Px>(std::llround(xywh[0] + xywh[2] * 0.5)),
                                    static_cast<Px>(std::llround(xywh[1] + xywh[3] * 0.5))};
                const POINT native{probe.x, probe.y};
                const HMONITOR monitor = MonitorFromPoint(native, MONITOR_DEFAULTTONEAREST);
                MONITORINFO info{sizeof(info)};
                if (monitor && GetMonitorInfoW(monitor, &info)) {
                    const RectPx work{info.rcWork.left, info.rcWork.top, info.rcWork.right,
                                      info.rcWork.bottom};
                    PointPx candidate{};
                    if (focus_caret_rect_center(xywh[0], xywh[1], xywh[2], xywh[3], work, candidate)) {
                        center = candidate;
                        found = true;
                        break;
                    }
                }
            }
        }
    }
    SafeArrayDestroy(rectangles);
    return found;
}

bool selection_center(IUIAutomationTextPattern* pattern, PointPx& center) noexcept {
    if (!pattern) return false;
    IUIAutomationTextRangeArray* ranges = nullptr;
    if (FAILED(pattern->GetSelection(&ranges)) || !ranges) return false;
    int count = 0;
    bool found = false;
    if (SUCCEEDED(ranges->get_Length(&count))) {
        for (int i = 0; i < count && !found; ++i) {
            IUIAutomationTextRange* range = nullptr;
            if (SUCCEEDED(ranges->GetElement(i, &range)) && range) {
                found = range_center(range, center);
                range->Release();
            }
        }
    }
    ranges->Release();
    return found;
}

}  // namespace

std::atomic<FocusTracker*> FocusTracker::instance_{nullptr};

FocusTracker::~FocusTracker() { stop(); }

bool FocusTracker::start() {
    if (running_.exchange(true, std::memory_order_acq_rel)) return false;
    {
        std::lock_guard<std::mutex> lock(init_mutex_);
        init_complete_ = false;
    }
    owner_pid_ = GetCurrentProcessId();
    try {
        thread_ = std::thread(&FocusTracker::thread_main, this);
    } catch (...) {
        running_.store(false, std::memory_order_release);
        return false;
    }
    return true;
}

void FocusTracker::stop() noexcept {
    running_.store(false, std::memory_order_release);
    if (!thread_.joinable()) return;
    DWORD id = thread_id_.load(std::memory_order_acquire);
    if (id == 0) {
        std::unique_lock<std::mutex> lock(init_mutex_);
        // If init stalls, id may stay 0; running_ is already false so thread_main
        // exits at its running_ checks and join() stays safe (T-04 join boundary remains).
        init_cv_.wait_for(lock, kInitWaitTimeout, [this] { return init_complete_; });
        id = thread_id_.load(std::memory_order_acquire);
    }
    if (id != 0) PostThreadMessageW(id, WM_QUIT, 0, 0);
    thread_.join();
    thread_id_.store(0, std::memory_order_release);
}

void CALLBACK FocusTracker::win_event_proc(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG object, LONG,
                                          DWORD, DWORD) {
    FocusTracker* self = instance_.load(std::memory_order_acquire);
    if (!self) return;
    if (event == EVENT_OBJECT_LOCATIONCHANGE) {
        if (object == OBJID_CURSOR) return;
        const HWND foreground = GetForegroundWindow();
        if (object != OBJID_CARET &&
            (!hwnd || !foreground || (hwnd != foreground && !IsChild(foreground, hwnd))))
            return;
    }
    self->event_count_.fetch_add(1, std::memory_order_relaxed);
    const DWORD id = self->thread_id_.load(std::memory_order_acquire);
    if (id != 0) PostThreadMessageW(id, kMsgScheduleFocus, event, 0);
}

void FocusTracker::thread_main() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const DWORD id = GetCurrentThreadId();
    MSG probe{};
    PeekMessageW(&probe, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    thread_id_.store(id, std::memory_order_release);
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    // CUIAutomation8 exposes IUIAutomation2 on Windows 10/11; the older
    // CUIAutomation class does not support the timeout interface. Keep one
    // client in this apartment rather than rebuilding it for every event.
    IUIAutomation2* automation = nullptr;
    if (SUCCEEDED(com) &&
        SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&automation))) && automation) {
        automation->put_ConnectionTimeout(kAutomationTimeoutMs);
        automation->put_TransactionTimeout(kAutomationTimeoutMs);
    }
    instance_.store(this, std::memory_order_release);

    std::array<HWINEVENTHOOK, 3> hooks{};
    hook_count_.store(0, std::memory_order_release);
    event_count_.store(0, std::memory_order_release);
    sample_count_.store(0, std::memory_order_release);
    scheduled_count_.store(0, std::memory_order_release);
    timer_count_.store(0, std::memory_order_release);
    if (SUCCEEDED(com)) {
        for (std::size_t i = 0; i < hooks.size(); ++i) {
            hooks[i] = SetWinEventHook(kFocusEvents[i], kFocusEvents[i], nullptr,
                                       &FocusTracker::win_event_proc, 0, 0,
                                       WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
            if (hooks[i]) hook_count_.fetch_add(1, std::memory_order_acq_rel);
        }
    }
    {
        std::lock_guard<std::mutex> lock(init_mutex_);
        init_complete_ = true;
    }
    init_cv_.notify_all();

    if (SUCCEEDED(com) && running_.load(std::memory_order_acquire)) sample_focus(automation);
    MSG message{};
    UINT_PTR debounce_timer = 0;
    std::uint64_t first_pending_ms = 0;
    while (SUCCEEDED(com) && running_.load(std::memory_order_acquire)) {
        const BOOL result = GetMessageW(&message, nullptr, 0, 0);
        if (result <= 0) break;
        if (message.message == kMsgScheduleFocus) {
            scheduled_count_.fetch_add(1, std::memory_order_relaxed);
            if (debounce_timer != 0) {
                KillTimer(nullptr, debounce_timer);
                debounce_timer = 0;
            }
            const std::uint32_t delay = focus_debounce_delay_ms(
                GetTickCount64(), first_pending_ms, kFocusDebounceMs, kFocusMaxWaitMs);
            if (delay == 0u) {
                first_pending_ms = 0;
                timer_count_.fetch_add(1, std::memory_order_relaxed);
                if (running_.load(std::memory_order_acquire)) sample_focus(automation);
            } else {
                debounce_timer = SetTimer(nullptr, 0, delay, nullptr);
            }
        } else if (message.message == WM_TIMER && debounce_timer != 0 &&
                   message.wParam == debounce_timer) {
            KillTimer(nullptr, debounce_timer);
            debounce_timer = 0;
            first_pending_ms = 0;
            timer_count_.fetch_add(1, std::memory_order_relaxed);
            if (running_.load(std::memory_order_acquire)) sample_focus(automation);
        }
    }

    if (debounce_timer != 0) KillTimer(nullptr, debounce_timer);
    for (HWINEVENTHOOK hook : hooks) {
        if (hook) UnhookWinEvent(hook);
    }
    hook_count_.store(0, std::memory_order_release);
    FocusTracker* expected = this;
    instance_.compare_exchange_strong(expected, nullptr, std::memory_order_acq_rel);
    if (automation) automation->Release();
    if (SUCCEEDED(com)) CoUninitialize();
    thread_id_.store(0, std::memory_order_release);
    running_.store(false, std::memory_order_release);
}

void FocusTracker::publish(PointPx point, bool caret) {
    RectPx work{};
    if (!monitor_work_area(point, work)) return;
    publish_event(bus_, FocusSampled{point, caret});
}

void FocusTracker::sample_focus(IUIAutomation* automation) {
    sample_count_.fetch_add(1, std::memory_order_relaxed);
    const HWND foreground = GetForegroundWindow();
    if (!foreground) return;
    DWORD pid = 0;
    const DWORD tid = GetWindowThreadProcessId(foreground, &pid);
    if (pid == owner_pid_ || tid == 0) return;

    GUITHREADINFO info{sizeof(info)};
    if (GetGUIThreadInfo(tid, &info) && info.hwndCaret &&
        info.rcCaret.right >= info.rcCaret.left &&
        info.rcCaret.bottom >= info.rcCaret.top &&
        (info.rcCaret.right > info.rcCaret.left || info.rcCaret.bottom > info.rcCaret.top)) {
        POINT top_left{info.rcCaret.left, info.rcCaret.top};
        POINT bottom_right{info.rcCaret.right, info.rcCaret.bottom};
        if (ClientToScreen(info.hwndCaret, &top_left) &&
            ClientToScreen(info.hwndCaret, &bottom_right)) {
            const PointPx center{static_cast<Px>((static_cast<std::int64_t>(top_left.x) +
                                                   bottom_right.x) / 2),
                                 static_cast<Px>((static_cast<std::int64_t>(top_left.y) +
                                                   bottom_right.y) / 2)};
            RectPx work{};
            if (monitor_work_area(center, work)) {
                publish_event(bus_, FocusSampled{center, true});
                return;
            }
        }
    }

    if (!automation || !running_.load(std::memory_order_acquire)) return;

    IUIAutomationElement* element = nullptr;
    if (SUCCEEDED(automation->GetFocusedElement(&element)) && element) {
        if (!running_.load(std::memory_order_acquire)) {
            element->Release();
            return;
        }
        int element_pid = 0;
        if (FAILED(element->get_CurrentProcessId(&element_pid)) ||
            static_cast<DWORD>(element_pid) == owner_pid_) {
            element->Release();
            return;
        }
        PointPx center{};
        bool sampled = false;
        IUIAutomationTextPattern2* pattern2 = nullptr;
        if (running_.load(std::memory_order_acquire) &&
            SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPattern2Id,
                                                   IID_PPV_ARGS(&pattern2))) && pattern2) {
            BOOL active = FALSE;
            IUIAutomationTextRange* caret = nullptr;
            if (SUCCEEDED(pattern2->GetCaretRange(&active, &caret)) && active && caret) {
                sampled = range_center(caret, center);
            }
            if (caret) caret->Release();
            pattern2->Release();
        }

        if (!sampled && running_.load(std::memory_order_acquire)) {
            IUIAutomationTextPattern* pattern = nullptr;
            if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId,
                                                       IID_PPV_ARGS(&pattern))) && pattern) {
                sampled = selection_center(pattern, center);
                pattern->Release();
            }
        }

        if (sampled) {
            publish(center, true);
        } else if (running_.load(std::memory_order_acquire)) {
            RECT rect{};
            if (SUCCEEDED(element->get_CurrentBoundingRectangle(&rect)) && !IsRectEmpty(&rect)) {
                const RectPx bounds{rect.left, rect.top, rect.right, rect.bottom};
                const PointPx candidate{static_cast<Px>((static_cast<std::int64_t>(rect.left) +
                                                          rect.right) / 2),
                                        static_cast<Px>((static_cast<std::int64_t>(rect.top) +
                                                          rect.bottom) / 2)};
                RectPx work{};
                if (monitor_work_area(candidate, work) && focus_rect_is_valid(bounds, work))
                    publish_event(bus_, FocusSampled{candidate, false});
            }
        }
        element->Release();
    }
}

}  // namespace mag
