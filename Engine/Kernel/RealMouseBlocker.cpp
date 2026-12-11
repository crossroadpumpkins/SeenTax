#include "RealMouseBlocker.h"

#include <atomic>
#include <latch>
#include <memory>
#include <type_traits>
#include <utility>

#include "Log.h"
#include "RealMouseFilter.h"
#include "Timing.h"

namespace seentax
{
    namespace
    {
        // Posted to the hook's thread by HandFollowed: put the hook in if it isn't.
        constexpr UINT kBlockMessage = WM_APP;
        // How often the hook's thread looks whether blocking is over, to take the hook out.
        constexpr UINT kCheckIntervalMs = 200;

        struct HookDeleter
        {
            void operator()(HHOOK hook) const { UnhookWindowsHookEx(hook); }
        };

        using UniqueHook = std::unique_ptr<std::remove_pointer_t<HHOOK>, HookDeleter>;

        // A hook procedure gets no pointer of ours, so what it reads lives here (there is one RealMouseBlocker).
        // The clock's ticks until which the real mouse is blocked, 0 when it isn't: the tracking thread writes them
        // and the hook reads them, hence atomic.
        std::atomic<Clock::rep> g_blockUntil{ 0 };
        RealMouseFilter g_filter; // the hook's thread only

        bool Blocking()
        {
            return Clock::now().time_since_epoch().count() < g_blockUntil.load();
        }

        RealMouseEvent ToRealMouseEvent(WPARAM message, DWORD mouseData)
        {
            switch (message)
            {
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
                return { MouseButton::Left, message == WM_LBUTTONDOWN };
            case WM_RBUTTONDOWN:
            case WM_RBUTTONUP:
                return { MouseButton::Right, message == WM_RBUTTONDOWN };
            case WM_MBUTTONDOWN:
            case WM_MBUTTONUP:
                return { MouseButton::Middle, message == WM_MBUTTONDOWN };
            case WM_XBUTTONDOWN:
            case WM_XBUTTONUP:
                return { HIWORD(mouseData) == XBUTTON1 ? MouseButton::X1 : MouseButton::X2, message == WM_XBUTTONDOWN };
            default:
                return {}; // a move or a wheel turn
            }
        }

        // Windows calls this on the hook's thread for every mouse event, before any window gets it, and waits.
        LRESULT CALLBACK OnMouseEvent(int code, WPARAM message, LPARAM data)
        {
            if (code == HC_ACTION)
            {
                const auto& event = *reinterpret_cast<const MSLLHOOKSTRUCT*>(data);
                const bool real = (event.flags & LLMHF_INJECTED) == 0;
                if (real && g_filter.Drop(ToRealMouseEvent(message, event.mouseData), Blocking()))
                {
                    return 1; // dropped: no window and no later hook gets it
                }
            }
            return CallNextHookEx(nullptr, code, message, data);
        }
    }

    RealMouseBlocker::RealMouseBlocker()
    {
        std::latch ready(1);
        m_thread = std::jthread([this, &ready] {
            MSG message{};
            // A thread gets its message queue from its first message call, and posting to it fails before that.
            PeekMessageW(&message, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
            m_threadId = GetCurrentThreadId();
            ready.count_down();
            Run();
        });
        ready.wait();
    }

    RealMouseBlocker::~RealMouseBlocker()
    {
        PostThreadMessageW(m_threadId, WM_QUIT, 0, 0);
    }

    void RealMouseBlocker::HandFollowed()
    {
        g_blockUntil = (Clock::now() + kHold).time_since_epoch().count();
        // On every frame: the hook's thread ignores it while the hook is in.
        PostThreadMessageW(m_threadId, kBlockMessage, 0, 0);
    }

    void RealMouseBlocker::Release()
    {
        g_blockUntil = 0;
    }

    // GetMessage also runs the hook procedure: Windows hands it the mouse events through this thread's queue.
    void RealMouseBlocker::Run()
    {
        UniqueHook hook;
        UINT_PTR timer = 0;
        bool loggedFailure = false;
        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0)
        {
            if (message.message == kBlockMessage && !hook && Blocking())
            {
                // A button down now was pressed before the hook was in, so its release goes through.
                g_filter = RealMouseFilter();
                hook.reset(SetWindowsHookExW(WH_MOUSE_LL, OnMouseEvent, GetModuleHandleW(nullptr), 0));
                if (!hook)
                {
                    if (!std::exchange(loggedFailure, true))
                    {
                        Log("         real mouse: couldn't block it: {}", WindowsErrorText(winrt::hresult_error(HRESULT_FROM_WIN32(GetLastError()))));
                    }
                    continue;
                }
                timer = SetTimer(nullptr, 0, kCheckIntervalMs, nullptr);
                Log("         real mouse: blocked while the hand drives the cursor");
            }
            // Not while a dropped press waits for its release, which the hook has to drop too.
            else if (message.message == WM_TIMER && hook && !Blocking() && !g_filter.WaitingForRelease())
            {
                KillTimer(nullptr, timer);
                hook.reset();
                Log("         real mouse: works again");
            }
        }
    }
}
