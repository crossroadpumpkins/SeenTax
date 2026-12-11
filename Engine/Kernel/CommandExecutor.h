#pragma once

#include <atomic>
#include <functional>
#include <optional>

#include "Cursor.h"
#include "InputCommand.h"

namespace seentax
{
    // Carries out InputCommands with the real mouse and keyboard: SendInput moves, clicks and scrolls, and
    // SystemActions minimizes windows and takes screenshots. It doesn't know which gesture asked, so any gesture
    // pipeline can drive it. Call Execute from one thread at a time.
    class CommandExecutor
    {
    public:
        // With `dryRun` it counts everything but never touches the mouse (--no-cursor).
        CommandExecutor(bool dryRun, std::function<void()> onScreenshot);

        // True if the cursor moved to a new pixel.
        bool Execute(const InputCommand& command);

        // A button held down goes up. Call it before the caller stops sending commands.
        void ReleaseButtons();

        bool DryRun() const { return m_dryRun; }
        DesktopSize Desktop() const { return m_desktop; }

        // Counts since the last call, for the status line; any thread may call it.
        struct Activity
        {
            int leftClicks = 0;
            int rightClicks = 0;
            int doubleClicks = 0;
            int holds = 0;
            int windowsMinimized = 0;
            int screenshots = 0;
            int wheelNotches = 0;
        };
        Activity TakeActivity();

    private:
        bool Move(Point2 desktopFraction, bool evenIfSamePixel);
        void Apply(ButtonAction button);
        void Scroll(int wheelNotches);
        void Perform(SystemAction action);
        void MinimizeFocused();
        void Screenshot();

        const bool m_dryRun;
        const std::function<void()> m_onScreenshot;
        const DesktopSize m_desktop;
        std::optional<Point2> m_lastMovePixel;
        bool m_leftDown = false;
        std::atomic<int> m_leftClicks{ 0 };
        std::atomic<int> m_rightClicks{ 0 };
        std::atomic<int> m_doubleClicks{ 0 };
        std::atomic<int> m_holds{ 0 };
        std::atomic<int> m_windowsMinimized{ 0 };
        std::atomic<int> m_screenshots{ 0 };
        std::atomic<int> m_wheelNotches{ 0 };
    };
}
