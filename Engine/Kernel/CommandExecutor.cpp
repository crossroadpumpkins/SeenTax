#include "CommandExecutor.h"

#include <cmath>
#include <cstdlib>
#include <utility>

#include "Log.h"
#include "SystemActions.h"

namespace seentax
{
    namespace
    {
        bool SamePixel(Point2 a, Point2 b)
        {
            return std::lround(a.x) == std::lround(b.x) && std::lround(a.y) == std::lround(b.y);
        }
    }

    CommandExecutor::CommandExecutor(bool dryRun, std::function<void()> onScreenshot)
        : m_dryRun(dryRun), m_onScreenshot(std::move(onScreenshot)), m_desktop(VirtualDesktopSize())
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
        if (command.wheelNotches != 0)
        {
            Scroll(command.wheelNotches);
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
        return { m_leftClicks.exchange(0),    m_rightClicks.exchange(0), m_doubleClicks.exchange(0), m_holds.exchange(0),
                 m_windowsClosed.exchange(0), m_screenshots.exchange(0), m_wheelNotches.exchange(0) };
    }

    void CommandExecutor::Apply(ButtonAction button)
    {
        bool (*send)() = nullptr;
        switch (button)
        {
        case ButtonAction::LeftClick:
            ++m_leftClicks;
            send = ClickLeftButton;
            break;
        case ButtonAction::RightClick:
            ++m_rightClicks;
            send = ClickRightButton;
            break;
        case ButtonAction::DoubleClick:
            ++m_doubleClicks;
            send = DoubleClickLeftButton;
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

    void CommandExecutor::Scroll(int wheelNotches)
    {
        m_wheelNotches += std::abs(wheelNotches);
        if (!m_dryRun && !TurnWheel(wheelNotches))
        {
            Log("         scroll: Windows didn't accept the wheel turn");
        }
    }

    void CommandExecutor::Perform(SystemAction action)
    {
        switch (action)
        {
        case SystemAction::CloseWindow:
            CloseFocused();
            break;
        case SystemAction::Screenshot:
            Screenshot();
            break;
        case SystemAction::None:
            break;
        }
    }

    void CommandExecutor::Screenshot()
    {
        ++m_screenshots;
        if (m_dryRun)
        {
            return;
        }
        if (!TakeScreenshot())
        {
            Log("         screenshot: Windows didn't accept the key presses");
            return;
        }
        m_onScreenshot();
    }

    void CommandExecutor::CloseFocused()
    {
        ++m_windowsClosed;
        if (m_dryRun)
        {
            return;
        }
        switch (CloseFocusedWindow())
        {
        case CloseResult::NoWindow:
            Log("         close window: no window has the focus");
            break;
        case CloseResult::ShellWindow:
            Log("         close window: skipped, the desktop or the taskbar has the focus");
            break;
        case CloseResult::OwnWindow:
            Log("         close window: skipped, the Engine's own window has the focus");
            break;
        case CloseResult::Refused:
            Log("         close window: Windows refused, the app may run as administrator");
            break;
        case CloseResult::Sent:
            break;
        }
    }

    bool CommandExecutor::Move(Point2 desktopFraction, bool evenIfSamePixel)
    {
        // A still hand shouldn't flood Windows with moves to the same pixel.
        const auto pixel = ToDesktopPixels(desktopFraction, m_desktop);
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
