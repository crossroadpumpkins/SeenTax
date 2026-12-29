#include "PointerGestures.h"

#include <format>
#include <stdexcept>
#include <utility>

#include "Kernel/Executors/Cursor.h"
#include "Log.h"

namespace seentax
{
    namespace
    {
        std::string JitterStatus(const std::optional<HandPointer::Jitter>& jitter)
        {
            return jitter ? std::format("{:.1f} px raw -> {:.1f} px smoothed -> {:.1f} px pointer", jitter->raw, jitter->smoothed, jitter->pointer)
                          : "- (hand not held still)";
        }

        std::string CursorStatus(bool dryRun, const PointerDriver::Updates& updates, const CommandExecutor::Activity& activity, double seconds)
        {
            const std::string stalls = updates.movingUpdates > 0 ? std::format(" (stalled on {:.0f}% of {} while the hand moved)",
                                                                               100.0 * updates.stalledUpdates / updates.movingUpdates, updates.movingUpdates)
                                                                 : std::string();
            return std::format(
                "{}, {:.0f} updates/s{}, {} left clicks, {} right clicks, {} files opened, {} holds, {} windows minimized, {:.1f} wheel notches",
                dryRun ? "dry run (--no-cursor)" : "on", updates.updates / seconds, stalls, activity.leftClicks, activity.rightClicks,
                activity.filesOpened, activity.holds, activity.windowsMinimized, activity.wheelNotches);
        }
    }

    PointerGestures::PointerGestures(CommandExecutor& executor, ScreenHints& hints)
        : m_executor(executor), m_pointer(executor.Desktop()), m_driver(executor, hints)
    {
    }

    void PointerGestures::Track(const HandFrame& frame)
    {
        if (const auto failure = m_driver.TakeFailure())
        {
            throw std::runtime_error("the cursor thread failed: " + *failure);
        }
        UsePoses(frame.settings.poses);
        // The distance counts even during a recalibration.
        const bool handHeld = WrongDistance(frame.distance) || (frame.hold && HeldByHand(*frame.hold));
        const bool usableAgain = std::exchange(m_handHeld, handHeld) && !handHeld;
        const bool scrolling = m_driver.Ongoing() == OngoingGesture::Scrolling;
        const bool scrollEnded = std::exchange(m_scrolling, scrolling) && !scrolling;
        if (frame.tracked.newHand)
        {
            m_continueWhy = "new hand";
        }
        else if (usableAgain)
        {
            m_continueWhy = "hand usable again";
        }
        else if (scrollEnded)
        {
            m_continueWhy = "scroll ended";
        }
        // Moving the area needs a hand, and during a scroll it would undo the scroll, so it waits.
        const bool canContinue = frame.tracked.handFound && !scrolling;
        const auto continueWhy = canContinue ? std::exchange(m_continueWhy, {}) : std::string_view();
        const auto settings = PointerSettingsFor(frame.settings, PointerCenter(frame, continueWhy));
        m_area = settings.area;
        const auto at = frame.camera.capturedAt;
        m_driver.Publish(frame.hold ? m_pointer.Lose(at, Describe(*frame.hold)) : m_pointer.Update(frame.tracked, frame.camera, settings));
        if (const auto event = m_driver.TakeEvent())
        {
            m_lastEvent = { *event, Clock::now() };
        }
    }

    void PointerGestures::Pause(Clock::time_point at)
    {
        m_driver.Publish(m_pointer.Lose(at, "hand tracking off"));
    }

    void PointerGestures::LetGo(Clock::time_point at)
    {
        // Straight to the driver thread: a sample without a hand lets go of a held button. HandPointer
        // belongs to the tracking thread, so this doesn't touch it.
        m_driver.Publish({ .capturedAt = at });
    }

    Point2 PointerGestures::PointedSpot(const CameraFrame& frame, const TrackedFrame& tracked) const
    {
        const auto anchor = PointerAnchor(tracked.landmarks);
        return { anchor.x / static_cast<float>(frame.width), anchor.y / static_cast<float>(frame.height) };
    }

    void PointerGestures::FillPreview(PreviewHeader& header) const
    {
        const auto& detector = m_pointer.Pinch();
        const auto& fist = m_pointer.Fist();
        header.pinchRatio = detector.Ratio();
        header.pinchThreshold = detector.Threshold();
        header.fistRatio = fist.Ratio();
        header.lastEvent = m_lastEvent.event;
        header.lastEventAgeMs = static_cast<float>(MillisecondsBetween(m_lastEvent.at, Clock::now()));
        header.blocker = detector.Blocker();
        header.pinched = detector.Pinched();
        header.fist = fist.Closed();
        header.fistUsed = m_fistUsed;
        header.activeArea = m_area;
    }

    std::string PointerGestures::DescribeHand(const TrackedFrame& last) const
    {
        if (!last.handFound)
        {
            return {};
        }
        const auto& detector = m_pointer.Pinch();
        const auto& fist = m_pointer.Fist();
        return std::format("pinch {:.2f}{}, fist {:.2f}{}", detector.Ratio(), detector.Pinched() ? " (pinched)" : "", fist.Ratio(),
                           fist.Closed() ? " (closed)" : "");
    }

    std::string PointerGestures::TakeReport(double seconds)
    {
        return std::format("jitter while still: {} | cursor: {}", JitterStatus(m_pointer.TakeJitter()),
                           CursorStatus(m_executor.DryRun(), m_driver.TakeUpdates(), m_executor.TakeActivity(), seconds));
    }

    void PointerGestures::UsePoses(const PoseBindings& poses)
    {
        if (m_poses == poses)
        {
            return;
        }
        m_poses = poses;
        m_fistUsed = UsesFist(poses);
        m_driver.SetGestures(MapGestures(poses));
    }

    // Moves the area so the hand's spot maps to the cursor, so the pointer doesn't jump after a hold or a scroll; Recenter undoes it.
    Point2 PointerGestures::PointerCenter(const HandFrame& frame, std::string_view continueWhy)
    {
        const auto center = frame.settings.center;
        if (m_handCenter && m_handCenterFrom != center)
        {
            m_handCenter.reset();
        }
        if (!continueWhy.empty())
        {
            if (const auto cursor = KeepPointerInPlace(frame))
            {
                Log("         {}: the pointer continues from ({:.2f}, {:.2f})", continueWhy, cursor->x, cursor->y);
            }
        }
        return m_handCenter.value_or(center);
    }

    // The cursor's position, if the area could be moved to it.
    std::optional<Point2> PointerGestures::KeepPointerInPlace(const HandFrame& frame)
    {
        const auto cursor = CursorPosition(m_executor.Desktop());
        if (!cursor)
        {
            return std::nullopt;
        }
        const auto center = frame.settings.center;
        const auto wanted = AreaCenterFor(PointedSpot(frame.camera, frame.tracked), *cursor, ActiveAreaFor(center), true);
        // Otherwise reaching a screen edge can take the hand partly out of the picture, where the model guesses points.
        m_handCenter = KeepHandInPicture(wanted, ReachPastAnchor(frame.tracked.landmarks, frame.camera.width, frame.camera.height));
        m_handCenterFrom = center;
        return cursor;
    }
}
