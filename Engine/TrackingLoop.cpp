#include "TrackingLoop.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "Calibration.h"
#include "ControlServer.h"
#include "Gestures/GesturePipeline.h"
#include "HandRegion.h"
#include "ImagePreprocessing.h"
#include "Kernel/Executors/SystemActions.h"
#include "Kernel/HandModels.h"
#include "Kernel/HandTracker.h"
#include "Kernel/HandOnlyMode.h"
#include "Kernel/ScreenHints.h"
#include "Log.h"
#include "PreviewFrame.h"
#include "PreviewMessage.h"
#include "PreviewServer.h"
#include "Settings.h"
#include "SettingsStore.h"
#include "Timing.h"
#include "TrackingStatus.h"

namespace seentax
{
    namespace
    {
        constexpr auto kStatusInterval = std::chrono::seconds(1);
        constexpr auto kCalibrationResultShown = std::chrono::seconds(5);

        class TrackingLoop
        {
        public:
            explicit TrackingLoop(const TrackingParts& parts) : m_parts(parts) {}

            void Run(std::stop_token stop)
            {
                while (!stop.stop_requested())
                {
                    auto frame = m_parts.shared.frames.WaitAndTake(stop, kStatusInterval);
                    if (stop.stop_requested())
                    {
                        break;
                    }
                    const auto settings = m_parts.settings.Current();
                    UseDevice(settings->inferenceDevice);
                    if (!settings->trackingOn)
                    {
                        Pause();
                        continue;
                    }
                    Resume();
                    if (frame)
                    {
                        Track(*frame, *settings);
                    }
                    else
                    {
                        Calibrate(nullptr, nullptr);
                        m_parts.hints.ShowDistance(HandDistance::Unknown); // no picture for a second: the camera stopped
                        BlockRealMouse(false);
                        m_handSeenAt = Clock::now(); // otherwise waking from a long sleep would turn tracking off
                    }
                    Report();
                }
            }

        private:
            void UseDevice(InferenceDevice device)
            {
                if (m_device == device)
                {
                    return;
                }
                m_device = device;
                m_parts.models.UseDevice(device);
                Log("Inference device {}: the models run on {}", NameOf(device, kInferenceDeviceNames), m_parts.models.DeviceName());
                ShowDevice();
            }

            void ShowDevice()
            {
                m_parts.shared.inferenceText = std::make_shared<const std::string>(m_parts.models.DeviceName());
                m_parts.controlPanel.StateChanged();
            }

            void Track(const CameraFrame& frame, const Settings& settings)
            {
                const auto frameStart = Clock::now();
                const bool wasFollowing = m_last.handFound;
                FindHands(frame);
                NoteHandCheck(wasFollowing);
                // A frame without a hand changes nothing: the block runs out by itself after HandOnlyMode::kHold.
                if (m_last.handFound || !settings.blockRealMouse)
                {
                    BlockRealMouse(settings.blockRealMouse);
                }
                MeasureDistance(frame);
                m_parts.hints.ShowDistance(m_distance.Distance());
                Calibrate(&m_last, &frame);
                m_parts.gestures.Track({ frame, m_last, settings, m_distance.Distance(), HoldReasonNow() });
                const auto frameEnd = Clock::now();
                ++m_interval.frames;
                m_interval.palmDetectorRuns += m_last.ranPalmDetector ? 1 : 0;
                m_interval.processingMs += MillisecondsBetween(frameStart, frameEnd);
                m_interval.latencyMs += MillisecondsBetween(frame.capturedAt, frameEnd);
                m_interval.brightness = MeanBrightness(frame.View());
                SendPreview(frame);
                PauseWhenIdle(settings.idlePause);
            }

            // Turns hand tracking off after the chosen time without a hand, as the tray switch does, so the
            // camera and its light go off too.
            void PauseWhenIdle(IdlePause pause)
            {
                const auto now = Clock::now();
                if (m_last.handFound || pause != m_idlePause)
                {
                    m_handSeenAt = now; // a new choice counts from now, not from the last hand
                    m_idlePause = pause;
                    return;
                }
                const auto after = PauseAfter(pause);
                if (!after || now - m_handSeenAt < *after)
                {
                    return;
                }
                Log("No hand for {} minutes: hand tracking off", after->count());
                m_handSeenAt = now; // asked once: the change reaches this loop a frame or so later
                m_parts.settings.Change([](Settings& changed) { changed.trackingOn = false; });
            }

            void FindHands(const CameraFrame& frame)
            {
                const auto image = frame.View();
                try
                {
                    SimulateGpuFailure();
                    m_last = m_parts.tracker.Process(image, frame.capturedAt);
                }
                catch (const std::exception& error)
                {
                    if (!m_parts.models.UsesGpu())
                    {
                        throw;
                    }
                    Log("The GPU failed, so the models move to the CPU: {}", error.what());
                    UseCpuInstead();
                    m_last = m_parts.tracker.Process(image, frame.capturedAt);
                }
            }

            // Leaves m_device alone, or the next frame would go straight back to the broken GPU.
            void UseCpuInstead()
            {
                m_parts.models.UseDevice(InferenceDevice::Cpu);
                Log("The models now run on {}", m_parts.models.DeviceName());
                ShowDevice();
            }

            void SimulateGpuFailure() const
            {
                if (m_parts.simulatedGpuFailure.Open() && m_parts.models.UsesGpu())
                {
                    throw std::runtime_error("Simulated GPU failure (--fail-gpu-after)");
                }
            }

            void NoteHandCheck(bool wasFollowing)
            {
                if (!TurnedDown(m_last.check))
                {
                    return;
                }
                ++m_interval.handsTurnedDown;
                m_interval.mostSureTurnedDown = std::max(m_interval.mostSureTurnedDown, m_last.model->handPresence);
                if (wasFollowing)
                {
                    Log("         hand dropped: {} (presence {:.2f})", Describe(m_last.check), m_last.model->handPresence);
                }
            }

            // While SeenTax follows a hand, even at a distance where the hand doesn't drive input, the real mouse
            // and trackpad are off, unless the settings say otherwise. A dry run never touches the mouse, so it
            // leaves them alone too.
            void BlockRealMouse(bool block)
            {
                if (m_parts.dryRun)
                {
                    return;
                }
                if (block)
                {
                    m_parts.handOnlyMode.HandFollowed();
                }
                else
                {
                    m_parts.handOnlyMode.Release();
                }
            }

            void MeasureDistance(const CameraFrame& frame)
            {
                std::optional<float> square;
                if (m_last.handFound)
                {
                    // The hand's own square, not the one the model looked at: LookAgain enlarges that one, and a
                    // recovered hand would otherwise start out "too close".
                    square = HandRegionFromLandmarks(m_last.landmarks).size / static_cast<float>(frame.height);
                }
                m_distance.Update(square, frame.capturedAt);
            }

            // The kernel's gate: while recentering, or at a distance where tracking isn't reliable, the hand
            // mustn't drive input, whatever the gestures are.
            std::optional<HoldReason> HoldReasonNow() const
            {
                if (m_calibration.Running())
                {
                    return HoldReason::Recalibrating;
                }
                if (WrongDistance(m_distance.Distance()))
                {
                    return HoldReason::WrongDistance;
                }
                return std::nullopt;
            }

            void SendPreview(const CameraFrame& frame)
            {
                if (!m_parts.preview.Watched())
                {
                    return;
                }
                const PreviewStatus status{
                    .fps = m_fps,
                    .cursor = m_parts.dryRun ? CursorMode::DryRun : CursorMode::On,
                    .tooDark = m_interval.brightness < kDarkPicture,
                    .calibrationSecondsLeft = m_calibration.SecondsLeft(Clock::now()),
                    .distance = m_distance.Distance(),
                };
                if (auto message = MakePreview(frame, m_last, status, m_parts.gestures))
                {
                    m_parts.preview.Publish(std::move(*message));
                }
            }

            void Calibrate(const TrackedFrame* tracked, const CameraFrame* frame)
            {
                const auto now = Clock::now();
                if (m_parts.shared.calibrationRequested.exchange(false))
                {
                    m_calibration.Start(now);
                    m_calibrationFinishedAt.reset();
                    Log("Recalibrating: hold your hand where the middle of the screen should be");
                }
                if (!m_calibration.Running())
                {
                    ForgetOldCalibrationResult(now);
                    return;
                }
                std::optional<Point2> handPoint;
                if (tracked && frame && tracked->handFound)
                {
                    handPoint = m_parts.gestures.PointedSpot(*frame, *tracked);
                }
                if (const auto result = m_calibration.Update(handPoint, now))
                {
                    FinishCalibration(*result, now);
                    return;
                }
                ShowCalibration(CalibrationStatus::Running, m_calibration.SecondsLeft(now));
            }

            void FinishCalibration(const Calibration::Result& result, Clock::time_point now)
            {
                if (result.handSeen)
                {
                    m_parts.settings.Change([&result](Settings& settings) { settings.center = result.center; });
                    Log("Recalibrated: the middle of the screen is now at ({:.2f}, {:.2f}) of the camera picture", result.center.x, result.center.y);
                }
                else
                {
                    Log("Recalibration: no hand in view, so nothing changed");
                }
                m_calibrationFinishedAt = now;
                ShowCalibration(result.handSeen ? CalibrationStatus::Done : CalibrationStatus::NoHand, 0);
            }

            void ForgetOldCalibrationResult(Clock::time_point now)
            {
                if (m_calibrationFinishedAt && now - *m_calibrationFinishedAt > kCalibrationResultShown)
                {
                    m_calibrationFinishedAt.reset();
                    ShowCalibration(CalibrationStatus::None, 0);
                }
            }

            void ShowCalibration(CalibrationStatus status, int secondsLeft)
            {
                const bool statusChanged = m_parts.shared.calibration.exchange(status) != status;
                const bool secondsChanged = m_parts.shared.calibrationSecondsLeft.exchange(secondsLeft) != secondsLeft;
                if (statusChanged || secondsChanged)
                {
                    m_parts.controlPanel.StateChanged();
                }
            }

            void Pause()
            {
                m_parts.shared.calibrationRequested = false;
                if (m_paused)
                {
                    return;
                }
                m_paused = true;
                m_parts.gestures.Pause(Clock::now());
                m_parts.hints.ShowDistance(HandDistance::Unknown);
                BlockRealMouse(false);
                m_calibration.Cancel();
                m_calibrationFinishedAt.reset();
                m_parts.shared.calibration = CalibrationStatus::None;
                m_parts.shared.calibrationSecondsLeft = 0;
                m_fps = 0.0;
                m_parts.shared.fps = 0.0f;
                m_last = TrackedFrame{};
                m_parts.controlPanel.StateChanged();
            }

            void Resume()
            {
                if (!m_paused)
                {
                    return;
                }
                m_paused = false;
                m_handSeenAt = Clock::now();
                m_interval = TrackingInterval{};
                m_parts.shared.droppedFrames = 0;
            }

            void Report()
            {
                const auto now = Clock::now();
                if (now - m_interval.start < kStatusInterval)
                {
                    return;
                }
                const double seconds = MillisecondsBetween(m_interval.start, now) / 1000.0;
                m_fps = m_interval.frames / seconds;
                m_parts.shared.fps = static_cast<float>(m_fps);
                LogStatus(m_started, m_interval, m_parts.shared.droppedFrames.exchange(0),
                          HandStatus(m_interval, m_last, m_parts.gestures, m_calibration.Running(), m_distance.Square()),
                          m_parts.gestures.TakeReport(seconds));
                m_interval = TrackingInterval{};
                m_parts.controlPanel.StateChanged();
                WarnAboutAdminApp();
            }

            // Once per app: coming back to the same one doesn't warn again.
            void WarnAboutAdminApp()
            {
                if (m_parts.dryRun || !m_last.handFound)
                {
                    return;
                }
                const auto process = FocusedAdminProcess();
                if (process && process != m_warnedProcess)
                {
                    m_warnedProcess = process;
                    Log("         The active application is running with administrator privileges. SeenTax may not function as expected.");
                    m_parts.onAdminApp();
                }
            }

            TrackingParts m_parts;
            Calibration m_calibration;
            std::optional<Clock::time_point> m_calibrationFinishedAt;
            TrackingInterval m_interval;
            TrackedFrame m_last;
            HandDistanceMeter m_distance;
            Clock::time_point m_handSeenAt = Clock::now(); // or when tracking started: PauseWhenIdle counts from it
            IdlePause m_idlePause = IdlePause::Never;
            Clock::time_point m_started = Clock::now();
            double m_fps = 0.0;
            bool m_paused = false;
            std::optional<InferenceDevice> m_device;
            std::optional<std::uint32_t> m_warnedProcess;
        };
    }

    void RunTrackingLoop(std::stop_token stop, const TrackingParts& parts)
    {
        TrackingLoop(parts).Run(stop);
    }
}
