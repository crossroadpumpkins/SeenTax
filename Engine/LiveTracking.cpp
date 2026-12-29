#include "LiveTracking.h"

#include <chrono>
#include <cstddef>
#include <exception>
#include <format>
#include <functional>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <winrt/base.h>

#include "ControlMessages.h"
#include "ControlServer.h"
#include "Gestures/PointerGestures.h"
#include "Kernel/CameraSwitcher.h"
#include "Kernel/Executors/CommandExecutor.h"
#include "Kernel/HandModels.h"
#include "Kernel/HandTracker.h"
#include "Kernel/HandOnlyMode.h"
#include "Kernel/ScreenHints.h"
#include "Log.h"
#include "MessageWindow.h"
#include "PreviewMessage.h"
#include "PreviewServer.h"
#include "ServerPipe.h"
#include "Settings.h"
#include "SettingsStore.h"
#include "Shortcut.h"
#include "Timing.h"
#include "TrackingLoop.h"
#include "TrayIcon.h"
#include "WindowsHeaders.h"

namespace seentax
{
    namespace
    {
        constexpr int kToggleHotkeyId = 1;

        constexpr UINT kStopMessage = WM_APP + 1;
        constexpr UINT kSettingsChangedMessage = WM_APP + 3;
        constexpr UINT kCameraChangedMessage = WM_APP + 4;
        constexpr UINT kControlPanelNotStartedMessage = WM_APP + 6;
        constexpr UINT kAdminAppMessage = WM_APP + 7;
        constexpr UINT_PTR kStopTimerId = 1;

        void RequestStop()
        {
            PostToEngine(kStopMessage);
        }

        void TrackHand(std::stop_token stop, const TrackingParts& parts, std::optional<std::string>& failure)
        {
            try
            {
                RunTrackingLoop(stop, parts);
            }
            catch (const std::exception& error)
            {
                failure = std::format("Tracking stopped: {}", error.what());
                RequestStop();
            }
        }

        FailureWindow FailureAfter(std::string_view part, std::optional<int> seconds)
        {
            if (!seconds)
            {
                return {};
            }
            Log("Test: the {} fails on purpose after {} seconds, for {} seconds", part, *seconds, FailureWindow::kLength.count());
            return { Clock::now() + std::chrono::seconds(*seconds) };
        }

        std::string DescribePoses(const PoseBindings& poses)
        {
            std::string text;
            for (std::size_t i = 0; i < poses.size(); ++i)
            {
                text += std::format("{}{} = {}", i == 0 ? "" : ", ", kPointerActionNames[i], NameOf(poses[i], kPoseNames));
            }
            return text;
        }

        std::string DescribeCamera(const std::wstring& cameraId)
        {
            return cameraId.empty() ? "the default camera" : winrt::to_string(cameraId);
        }

        std::string DescribeSettings(const Settings& settings)
        {
            return std::format("Settings: hand tracking {}, {}, {}, inference device {}", settings.trackingOn ? "on" : "off",
                               DescribePoses(settings.poses), DescribeCamera(settings.cameraId),
                               NameOf(settings.inferenceDevice, kInferenceDeviceNames));
        }

        void LogChanges(const Settings& before, const Settings& after)
        {
            if (before.trackingOn != after.trackingOn)
            {
                Log("Hand tracking {}", after.trackingOn ? "on" : "off");
            }
            if (before.poses != after.poses)
            {
                Log("Poses: {}", DescribePoses(after.poses));
            }
            if (before.cameraId != after.cameraId)
            {
                Log("Chosen camera: {}", DescribeCamera(after.cameraId));
            }
        }

        void LogSetup(const LiveOptions& options, DesktopSize desktop, int refreshRateHz, const Settings& settings)
        {
            Log("Desktop: {} x {}; the cursor moves {} times a second while a hand is in view.", desktop.width, desktop.height, refreshRateHz);
            Log("Cursor: {}", options.moveCursor ? "on"
                                                 : "dry run (--no-cursor). Everything runs except moving, clicking and scrolling the real "
                                                   "mouse and minimizing windows.");
            Log("{}", DescribeSettings(settings));
        }

        UINT HotkeyModifiers(const Shortcut& shortcut)
        {
            UINT modifiers = MOD_NOREPEAT; // holding the keys down toggles once
            modifiers |= (shortcut.modifiers & Shortcut::kCtrl) ? MOD_CONTROL : 0;
            modifiers |= (shortcut.modifiers & Shortcut::kAlt) ? MOD_ALT : 0;
            modifiers |= (shortcut.modifiers & Shortcut::kShift) ? MOD_SHIFT : 0;
            return modifiers;
        }

        // The hand tracking on/off shortcut, registered again whenever its setting changes. Another app may
        // hold the same keys; the Settings window then says so (EngineState::shortcutTaken).
        void UseShortcut(std::optional<ScopedHotkey>& hotkey, HWND window, std::wstring_view text, SharedState& shared)
        {
            const auto shortcut = ShortcutOrDefault(text);
            hotkey.reset(); // first: the same keys can't be registered twice
            hotkey.emplace(window, kToggleHotkeyId, HotkeyModifiers(shortcut), shortcut.key);
            shared.shortcutTaken = !hotkey->Registered();
            const auto name = winrt::to_string(ToText(shortcut));
            if (hotkey->Registered())
            {
                Log("{} turns hand tracking off and on from any window", name);
            }
            else
            {
                Log("{} is taken by another app, so it does nothing", name);
            }
        }

        struct EngineParts
        {
            SettingsStore& settings;
            GesturePipeline& gestures;
            CameraSwitcher& camera;
            TrayIcon& tray;
            ControlServer& controlPanel;
        };

        void ApplySettings(const EngineParts& parts, Settings& applied)
        {
            const auto settings = parts.settings.Current();
            LogChanges(applied, *settings);
            if (applied.trackingOn && !settings->trackingOn)
            {
                parts.gestures.LetGo(Clock::now()); // now, not when the tracking thread next wakes up
            }
            if (applied.trackingOn != settings->trackingOn || applied.cameraId != settings->cameraId)
            {
                parts.camera.Want(settings->trackingOn, settings->cameraId);
            }
            parts.tray.ShowState(settings->trackingOn, parts.camera.CurrentStatus().status == CameraStatus::Failed);
            parts.controlPanel.StateChanged();
            applied = *settings;
        }

        void ShowCameraStatus(const EngineParts& parts, CameraSwitcher::Status& shown)
        {
            const auto status = parts.camera.CurrentStatus();
            parts.controlPanel.StateChanged();
            parts.tray.ShowState(parts.settings.Current()->trackingOn, status.status == CameraStatus::Failed);
            if (status.status == CameraStatus::Failed && shown.status != CameraStatus::Failed)
            {
                parts.tray.ShowError(L"The camera isn't working: " + status.text);
            }
            shown = status;
        }

        EngineState MakeState(const SettingsStore& settings, const CameraSwitcher& camera, const SharedState& shared)
        {
            EngineState state;
            state.settings = *settings.Current();
            state.cameras = camera.Cameras();
            const auto status = camera.CurrentStatus();
            state.cameraStatus = status.status;
            state.cameraText = status.text;
            state.fps = shared.fps;
            state.calibration = shared.calibration;
            state.calibrationSecondsLeft = shared.calibrationSecondsLeft;
            state.inferenceText = winrt::to_hstring(*shared.inferenceText.load());
            state.shortcutTaken = shared.shortcutTaken;
            return state;
        }

        void HandleRequest(const EngineRequest& request, SettingsStore& settings, SharedState& shared)
        {
            if (request.ChangesSettings())
            {
                settings.Change([&request](Settings& changed) { Apply(request, changed); });
            }
            if (request.recalibrate && settings.Current()->trackingOn)
            {
                shared.calibrationRequested = true;
            }
        }

        void RunMessageLoop()
        {
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0)
            {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
    }

    EnginePipes ClaimPipes()
    {
        const auto session = CurrentSessionId();
        return { ServerPipe(ControlPipeName(session), kMaxMessageBytes), ServerPipe(PreviewPipeName(session), kMaxPreviewMessageBytes) };
    }

    int RunLiveTracking(const LiveOptions& options, HandModels& models, EnginePipes pipes)
    {
        MessageWindow messages;
        SettingsStore settings([] { PostToEngine(kSettingsChangedMessage); });
        Settings applied = *settings.Current();
        HandTracker tracker(models);
        SharedState shared;

        // The kernel carries out input; the gesture pipeline decides it. Swapping the gestures means
        // constructing another GesturePipeline here: nothing else in the Engine names PointerGestures.
        CommandExecutor executor(!options.moveCursor);
        ScreenHints hints; // here, on the message loop's thread, where its windows have to live
        HandOnlyMode handOnlyMode; // the tracking loop says when; made before `tracking`, whose thread has stopped when it goes
        PointerGestures gestures(executor, hints);
        LogSetup(options, executor.Desktop(), gestures.RefreshRateHz(), applied);
        std::optional<ScopedHotkey> hotkey; // none in a dry run
        if (options.moveCursor)
        {
            UseShortcut(hotkey, messages.Handle(), applied.trackingShortcut, shared);
        }

        const auto toggleTracking = [&settings] { settings.Change([](Settings& changed) { changed.trackingOn = !changed.trackingOn; }); };
        CameraSwitcher camera(
            [&shared](CameraFrame&& frame) {
                if (shared.frames.Put(std::move(frame)))
                {
                    ++shared.droppedFrames;
                }
            },
            [] { PostToEngine(kCameraChangedMessage); }, FailureAfter("camera", options.failCameraAfterSeconds));
        camera.Want(applied.trackingOn, applied.cameraId);
        ControlServer controlPanel(
            std::move(pipes.control), [&settings, &camera, &shared] { return MakeState(settings, camera, shared); },
            [&settings, &shared](const EngineRequest& request) { HandleRequest(request, settings, shared); }, [&camera] { camera.RefreshList(); });
        PreviewServer preview(std::move(pipes.preview));

        // The tray menu's Settings is a Control Panel window, so the Engine asks the Control Panel for it, and
        // starts one if none is connected or on its way.
        const auto openInControlPanel = [&controlPanel](PanelWindow window) {
            if (!controlPanel.Open(window))
            {
                StartControlPanel([] { PostToEngine(kControlPanelNotStartedMessage); });
            }
        };
        // Made after controlPanel, because its menu uses it.
        TrayIcon tray({ .toggleTracking = toggleTracking,
                        .openSettings = [&openInControlPanel] { openInControlPanel(PanelWindow::Settings); },
                        .exit = RequestStop });
        tray.ShowState(applied.trackingOn, false);

        const EngineParts parts{ settings, gestures, camera, tray, controlPanel };
        CameraSwitcher::Status shownCamera;
        std::optional<std::string> trackingFailure;
        const TrackingParts trackingParts{ shared, settings, models, tracker, gestures, hints, handOnlyMode, preview, controlPanel,
                                           !options.moveCursor, FailureAfter("GPU", options.failGpuAfterSeconds),
                                           [] { PostToEngine(kAdminAppMessage); } };
        std::jthread tracking(TrackHand, std::cref(trackingParts), std::ref(trackingFailure));

        if (options.secondsToRun)
        {
            SetTimer(messages.Handle(), kStopTimerId, static_cast<UINT>(*options.secondsToRun) * 1000, nullptr);
        }
        messages.OnMessage([&](UINT message, WPARAM wParam) {
            switch (message)
            {
            case kStopMessage:
                PostQuitMessage(0);
                break;
            case WM_TIMER:
                PostQuitMessage(0);
                break;
            case WM_HOTKEY:
                if (wParam == static_cast<WPARAM>(kToggleHotkeyId))
                {
                    toggleTracking();
                }
                break;
            case kSettingsChangedMessage:
            {
                const auto shortcutBefore = applied.trackingShortcut;
                ApplySettings(parts, applied);
                if (options.moveCursor && applied.trackingShortcut != shortcutBefore)
                {
                    UseShortcut(hotkey, messages.Handle(), applied.trackingShortcut, shared);
                    controlPanel.StateChanged();
                }
                break;
            }
            case kCameraChangedMessage:
                ShowCameraStatus(parts, shownCamera);
                break;
            case kControlPanelNotStartedMessage:
                controlPanel.DropOpenRequest();
                tray.ShowError(L"Couldn't open SeenTax. Open it from the Start menu instead.");
                break;
            case kAdminAppMessage:
                tray.ShowWarning(L"This application is running with administrator privileges. SeenTax may not function as expected.");
                break;
            default:
                break;
            }
        });
        RunMessageLoop();
        messages.OnMessage(nullptr);

        Log("Stopping");
        tracking.request_stop();
        tracking.join();
        gestures.LetGo(Clock::now());
        if (trackingFailure)
        {
            throw std::runtime_error(*trackingFailure);
        }
        return 0;
    }
}
