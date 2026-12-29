#include "CommandExecutor.h"

#include <cmath>
#include <cstdlib>

#include "Log.h"
#include "SystemActions.h"
#include "WindowsHeaders.h"

namespace seentax
{
    namespace
    {
        bool SamePixel(Point2 a, Point2 b)
        {
            return std::lround(a.x) == std::lround(b.x) && std::lround(a.y) == std::lround(b.y);
        }

        bool KeyDown(int key)
        {
            return (GetAsyncKeyState(key) & 0x8000) != 0;
        }

        bool SelectingSeveral()
        {
            return KeyDown(VK_CONTROL) || KeyDown(VK_SHIFT);
        }
    }

    CommandExecutor::CommandExecutor(bool dryRun)
        : m_dryRun(dryRun)
    {
    }

    bool CommandExecutor::Execute(const InputCommand& command)
    {
        const bool usesButton = command.button != ButtonAction::None;
        bool moved = false;
        if (command.moveTo)
        {
            // Before a button action, move even to the same pixel: the real mouse may have been nudged since.
            moved = Move(*command.moveTo, usesButton);
        }
        if (usesButton)
        {
            Apply(command.button);
        }
        if (command.wheelDelta != 0)
        {
            Scroll(command.wheelDelta);
        }
        if (command.system != SystemAction::None)
        {
            Perform(command.system);
        }
        return moved;
    }

    void CommandExecutor::ReleaseButtons()
    {
        if (m_leftDown)
        {
            Apply(ButtonAction::LeftUp);
        }
    }

    CommandExecutor::Activity CommandExecutor::TakeActivity()
    {
        return { m_leftClicks.exchange(0),    m_rightClicks.exchange(0), m_filesOpened.exchange(0), m_holds.exchange(0),
                 m_windowsMinimized.exchange(0), static_cast<float>(m_wheelDelta.exchange(0)) / kWheelNotch };
    }

    bool CommandExecutor::OnFile() const
    {
        return m_lastMovePixel && m_files.FileAt(*m_lastMovePixel);
    }

    void CommandExecutor::Apply(ButtonAction button)
    {
        bool (*send)() = nullptr;
        switch (button)
        {
        case ButtonAction::LeftClick:
            if (!SelectingSeveral() && OnFile())
            {
                Log("         opening the file under the pointer");
                ++m_filesOpened;
                send = DoubleClickLeftButton; // how Windows opens files
                break;
            }
            ++m_leftClicks;
            send = ClickLeftButton;
            break;
        case ButtonAction::RightClick:
            ++m_rightClicks;
            send = ClickRightButton;
            break;
        case ButtonAction::LeftDown:
            ++m_holds;
            m_leftDown = true;
            send = PressLeftButton;
            break;
        case ButtonAction::LeftUp:
            m_leftDown = false;
            send = ReleaseLeftButton;
            break;
        case ButtonAction::None:
            break;
        }
        if (send && !m_dryRun)
        {
            send();
        }
    }

    void CommandExecutor::Scroll(int wheelDelta)
    {
        m_wheelDelta += std::abs(wheelDelta);
        if (!m_dryRun && !TurnWheel(wheelDelta))
        {
            Log("         scroll: Windows didn't accept the wheel turn");
        }
    }

    void CommandExecutor::Perform(SystemAction action)
    {
        switch (action)
        {
        case SystemAction::MinimizeWindow:
            MinimizeFocused();
            break;
        case SystemAction::None:
            break;
        }
    }

    void CommandExecutor::MinimizeFocused()
    {
        ++m_windowsMinimized;
        if (m_dryRun)
        {
            return;
        }
        switch (MinimizeFocusedWindow())
        {
        case MinimizeResult::NoWindow:
            Log("         minimize window: no window has the focus");
            break;
        case MinimizeResult::ShellWindow:
            Log("         minimize window: skipped, the desktop or the taskbar has the focus");
            break;
        case MinimizeResult::OwnWindow:
            Log("         minimize window: skipped, the Engine's own window has the focus");
            break;
        case MinimizeResult::Refused:
            Log("         minimize window: Windows refused, the app may run as administrator");
            break;
        case MinimizeResult::Sent:
            break;
        }
    }

    bool CommandExecutor::Move(Point2 desktopFraction, bool evenIfSamePixel)
    {
        const auto pixel = ToDesktopPixels(desktopFraction, Desktop());
        const bool newPixel = !m_lastMovePixel || !SamePixel(*m_lastMovePixel, pixel);
        if (!newPixel && !evenIfSamePixel)
        {
            return false;
        }
        m_lastMovePixel = pixel;
        if (!m_dryRun)
        {
            MoveCursorTo(desktopFraction);
        }
        return newPixel;
    }
}
