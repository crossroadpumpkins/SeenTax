#pragma once

#include <atomic>
#include <optional>

#include "Cursor.h"
#include "FileDetector.h"
#include "InputCommand.h"

namespace seentax
{
    // Not tied to any gesture; call Execute from one thread at a time.
    class CommandExecutor
    {
    public:
        // With `dryRun` it counts everything but never touches the mouse (--no-cursor).
        explicit CommandExecutor(bool dryRun);

        bool Execute(const InputCommand& command);

        // A button held down goes up. Call it before the caller stops sending commands.
        void ReleaseButtons();

        bool DryRun() const { return m_dryRun; }
        DesktopSize Desktop() const { return VirtualDesktopSize(); }

        // Any thread may call it.
        struct Activity
        {
            int leftClicks = 0;
            int rightClicks = 0;
            int filesOpened = 0;
            int holds = 0;
            int windowsMinimized = 0;
            float wheelNotches = 0.0f;
        };
        Activity TakeActivity();

    private:
        bool Move(Point2 desktopFraction, bool evenIfSamePixel);
        bool OnFile() const;
        void Apply(ButtonAction button);
        void Scroll(int wheelDelta);
        void Perform(SystemAction action);
        void MinimizeFocused();

        const bool m_dryRun;
        const FileDetector m_files;
        std::optional<Point2> m_lastMovePixel;
        bool m_leftDown = false;
        std::atomic<int> m_leftClicks{ 0 };
        std::atomic<int> m_rightClicks{ 0 };
        std::atomic<int> m_filesOpened{ 0 };
        std::atomic<int> m_holds{ 0 };
        std::atomic<int> m_windowsMinimized{ 0 };
        std::atomic<int> m_wheelDelta{ 0 };
    };
}
