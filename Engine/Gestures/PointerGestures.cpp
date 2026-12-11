#include "PointerGestures.h"

#include <format>
#include <utility>

#include "FrameGesture.h"
#include "Kernel/Cursor.h"
#include "Log.h"

namespace seentax
{
    namespace
    {
        std::string FrameStatus(const TrackedFrame& last)
        {
            const auto shape = MeasureL(last.model->landmarks);
            std::string text = std::format("L shape: thumb-index {:.0f} deg, thumb out {:.2f}, index {:.2f}, others {:.2f}{}", shape.angleDegrees,
                                           shape.thumbOut, shape.indexReach, shape.othersReach, MakesL(shape) ? " (L)" : "");
            if (last.otherHand)
            {
                text += std::format(", other hand {}{}", MakesL(last.otherHand->shape) ? "(L)" : "(not L)", MakesFrame(last) ? ", frame" : "");
            }
            return text;
        }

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
                "{}, {:.0f} updates/s{}, {} left clicks, {} right clicks, {} double clicks, {} holds, {} windows minimized, {} screenshots, {} wheel notches",
                dryRun ? "dry run (--no-cursor)" : "on", updates.updates / seconds, stalls, activity.leftClicks, activity.rightClicks,
                activity.doubleClicks, activity.holds, activity.windowsMinimized, activity.screenshots, activity.wheelNotches);
        }
    }

    PointerGestures::PointerGestures(CommandExecutor& executor, ScreenHints& hints)
        : m_executor(executor), m_pointer(executor.Desktop()), m_driver(executor, hints)
    {
    }

    bool PointerGestures::WantsOtherHand(const TrackedFrame& tracked, Clock::time_point at)
    {
        // Only the two-hand frame needs a second hand, and it starts with an L.
        if (tracked.handFound && MakesL(tracked.model->landmarks))
        {
            m_madeLAt = at;
        }
        return m_madeLAt && at - *m_madeLAt <= kOtherHandGrace;
    }

    void PointerGestures::Track(const HandFrame& frame)
    {
        UsePoses(frame.settings.poses);
        // The distance counts even during a recalibration.
        const bool handHeld = WrongDistance(frame.distance) || (frame.hold && HeldByHand(*frame.hold));
        const bool usableAgain = std::exchange(m_handHeld, handHeld) && !handHeld && frame.tracked.handFound;
        const auto settings = PointerSettingsFor(frame.settings, PointerCenter(frame, usableAgain));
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
        const auto& detector = m_pointer.ShownDetector();
        const auto& fist = m_pointer.Fist();
        header.pinchRatio = detector.Ratio();
        header.pinchThreshold = detector.Threshold();
        header.fistRatio = fist.Ratio();
        header.lastEvent = m_lastEvent.event;
        header.lastEventAgeMs = static_cast<float>(MillisecondsBetween(m_lastEvent.at, Clock::now()));
        header.blocker = detector.Blocker();
        header.pinchFinger = m_pointer.ShownFinger();
        header.framed = m_pointer.Framed();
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
        const auto& detector = m_pointer.ShownDetector();
        const auto& fist = m_pointer.Fist();
        return std::format("{} pinch {:.2f}{}, fist {:.2f}{}, {}", Describe(m_pointer.ShownFinger()), detector.Ratio(),
                           detector.Pinched() ? " (pinched)" : "", fist.Ratio(), fist.Closed() ? " (closed)" : "", FrameStatus(last));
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

    // A new hand, or one usable again (at a good distance, whole and facing the camera), moves the active
    // area so the hand's spot maps to where the cursor is now: the pointer continues instead of jumping. Recenter (a new settings.center) undoes it.
    Point2 PointerGestures::PointerCenter(const HandFrame& frame, bool usableAgain)
    {
        const auto center = frame.settings.center;
        if (m_handCenter && m_handCenterFrom != center)
        {
            m_handCenter.reset();
        }
        if (frame.tracked.newHand || usableAgain)
        {
            if (const auto cursor = KeepPointerInPlace(frame))
            {
                Log("         {}: the pointer continues from ({:.2f}, {:.2f})", frame.tracked.newHand ? "new hand" : "hand usable again", cursor->x,
                    cursor->y);
            }
        }
        else if (frame.tracked.handFound && m_driver.Scrolling())
        {
            // A scroll holds the cursor still while the hand moves up or down. Moving the area with the hand, on
            // every frame of it, keeps the hand's spot on the cursor, so the pointer doesn't jump when it ends.
            KeepPointerInPlace(frame);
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
        m_handCenter = AreaCenterFor(PointedSpot(frame.camera, frame.tracked), *cursor, ActiveAreaFor(center), true);
        m_handCenterFrom = center;
        return cursor;
    }
}
