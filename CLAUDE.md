# CLAUDE.md

## Project

A Windows app that turns a webcam into a mouse pointer using hand tracking. The center of the four knuckles moves the cursor (`PointerAnchor` in `Shared\CursorMapping.cpp`), so pinching the fingertips doesn't move it; a pinch clicks. Built in C++ as a portfolio project, so code quality, clear design decisions, and measurable performance matter as much as features.

The developer is learning this stack. When you make a non-obvious design choice, explain it briefly in your reply and, if it fits the comment rules below, in a one-line code comment.

## Solution layout

`SeenTax.slnx` holds:

- **Engine** (`Engine\`): a Windows app with no console or window of its own, only a tray icon. Owns the camera, hand tracking, smoothing, gestures, and cursor input, and keeps running when the Control Panel is closed.
- **ControlPanel** (`SeenTax.vcxproj`, at the root): WinUI 3 app in C++/WinRT (packaged): a toolbar window whose Settings button drops down a menu of the settings (`SettingsMenu` in `MainWindow.xaml`; the Settings window was removed on 2026-12-21), and a camera view that draws the preview the Engine sends (`CameraView.xaml`). Never runs tracking code or opens the camera; every control goes to the Engine, which applies it live. Its MSIX package also carries the Engine (the `AppxPackagePayload` items in `SeenTax.vcxproj`), and it starts the Engine when none is running (`StartEngine` in `EngineConnection.cpp`). Only one runs: a second launch hands its activation to the first and quits (`OnLaunched` in `App.xaml.cpp`), since the Engine's pipe takes one client.
- **Shared** (`Shared\`): C++ static library. Settings struct, IPC message format, and pure logic (filters, gesture detection, coordinate mapping) so it can be unit tested.
- **Tests** (`Tests\`): Microsoft's native unit test framework, testing Shared; one file per class, such as `PinchTests.cpp`.

## Current state

Constants are named here, not given values: the code holds the values. `benchmark.txt` has the pointer and gesture test results and the logs behind the tuned values; model timings are in README's Performance section.

- **Tracking.** Either hand points; a second hand never takes over (`Search` in `Engine\Kernel\HandTracker.cpp`). The followed hand is picked by position, not by the model's left/right guess. `HandVerifier` (`Shared\HandCheck.h`) confirms a new hand over several frames and drops a lost one.
- **Pointer.** Absolute, at a fixed speed (`kPointerSpeedPercent`, no speed setting). A new hand (also the first after start) or one back at a good distance continues from the cursor (`PointerCenter` in `Engine\Gestures\PointerGestures.cpp`); Recenter resets the active area. When the Engine moves the area itself, `KeepHandInPicture` (`Shared\CursorMapping.h`) keeps it far enough from the picture's edges that every screen edge is reachable with the whole hand in view. Gesture limits are in hand units, shares of the camera picture (`Shared\PointerController.h`). Slow moves are scaled down (`SlowMoveFilter.h`), the cursor glides between frames (`Glide`) and follows the compositor clock (`DisplayClock`).
- **Hand speed.** One `PointFilter` (1€) smooths the pointer; its own speed estimate only opens its cutoff and isn't exposed, because it is taken against the lagging smoothed value (it read 1.3-2.6x the real speed, more at 60 fps, and trailed after a stop). The hand's speed for prediction (`Predict`), when a pinch may start (`kMaxPinchStartSpeed`), the moving-hand check (`kMovingHandSpeed`) and jitter measuring (`kStillSpeed`) is `HandMotion` (`Shared\HandMotion.h`): a least-squares slope over the raw positions of the last `kWindow`, the real speed at any frame rate, zero one window after a stop. All these limits are real speeds in camera picture widths per second; their values are the old limits converted at 30 fps, so retune them from live logs, not by putting back the old estimate. Smoothing is still stacked three deep: 1€, then `SlowMoveFilter`, then the controller's prediction, `Glide` and pinch smoothing.
- **Real mouse.** While a hand is followed, even at the wrong distance, a low-level hook drops real mouse and trackpad input but lets SendInput's through (`HandOnlyMode`, `BlockRealMouse` in `Engine\TrackingLoop.cpp`). It has its own thread and lasts `kHold` past the last found frame. A release is dropped only if its press was (`RealMouseFilter`). `--no-cursor` and the `blockRealMouse` setting turned off never block.
- **Holds.** The pointer stays put and no gesture counts while the distance hint says Move closer or Move back (`HandDistanceMeter`, `HoldReasonNow`). A hand turned sideways or partly outside the picture is not held: that check (`HandView.h`, the `busyHandCheck` setting) cut scrolls off and was removed on 2026-12-22. When a hold ends, the pointer continues from the cursor.
- **Gestures.** Only the thumb and index finger pinch; the fist is the other trigger and wins a simultaneous start. Each action has one pose (`Allows`), as on a Windows touchscreen: a tap left clicks, a pinch that moves `kDragDistance` before `kMaxTapDuration` scrolls, and one held still that long is a long press (`LongPress`) that right clicks when let go and presses the button to drag when moved. Defaults are `kDefaultPoses`; `Normalized` puts the default back for a saved pose its action no longer takes (middle-finger poses, Index slide and Palm touch were removed on 2026-12-19). Every pinch ends by one rule in the pointer (`BeginPinch`, `TrackPinch`, `StillPinched`); `PinchDetector` only decides when one starts. There is no double pinch: it delayed every click, so it was removed on 2026-12-28, and one pinch opens files. Don't go back to the fixed `kReleaseAbove` alone, to measuring release from the tightest value, or to 50 ms smoothing: `benchmark.txt` says what each broke. Scroll follows the knuckles' unclamped height (`PointerSample::hand`) like a phone, in amounts under a notch that glide between frames (`ScrollSmoothly`, `kNotchesPerScreen`, `kScrollSlack` against jitter). The pointer stays put while scrolling; afterwards `PointerGestures` moves the active area under the hand ("scroll ended") and the controller waits for it (`WaitForArea`), so the pointer doesn't jump. No other new gestures for now.
- **Windows actions.** Minimize (fist tap, `SC_MINIMIZE`) isn't a setting; `Normalized` keeps it on the fist. There is no Screenshot gesture. The guide's Minimize practice catches a minimize in a window subclass (`WatchMessages`). Dragging is a long press, then moving the hand (`Dragging`).
- **Kernel and gestures.** `Engine\Kernel\` (camera, models, `HandTracker`, `DisplayClock`, `HandOnlyMode`) knows nothing about gestures. `Engine\Kernel\Executors\` carries out input: `CommandExecutor` hands each `InputCommand` to `Cursor` (mouse) and `SystemActions` (window actions). A left click on a file or folder opens it, sent as the double click Windows wants (`Apply` in `CommandExecutor.cpp`): `FileDetector` asks UI Automation what is under the pointer, but only inside a `SHELLDLL_DefView` window (the desktop, File Explorer, Open and Save dialogs), and never when Windows opens files with a single click. `Engine\Gestures\` turns a tracked hand into `InputCommand`s (`Shared\InputCommand.h`) behind `GesturePipeline`, implemented by `PointerGestures`. The kernel never includes a gesture header; includes name their folder (`"Kernel/X.h"`, `"Gestures/X.h"`), and only `LiveTracking.cpp` names `PointerGestures`. The kernel decides when a hand may not drive input; `TrackingLoop` joins them one frame at a time.
- **Recovery.** A GPU error while tracking moves both models to the CPU (`UseCpuInstead` in `Engine\TrackingLoop.cpp`); the GPU is tried again when the device setting changes or the Engine restarts. `CameraSwitcher` checks the camera every `kCheckEvery`: a reported failure or no picture for `kNoPictureAfter` restarts it, and a failed start is tried again every `kRetryAfter`. The status is Running only once a picture came. While it is Failed, the toolbar shows "Camera not working" (`ShowCameraError`), and clicking it gives the reason.
- **Pipes.** Claiming two named pipes at startup keeps a second Engine from running: `\.\pipe\SeenTax.Engine.<session id>` (JSON, `EngineRequest` and `EngineState` in `Shared\ControlMessages.h`) and `\.\pipe\SeenTax.Preview.<session id>` (open only while the camera view is; a `PreviewHeader` plus a small picture per frame, `Shared\PreviewMessage.h`).
- **Tray and windows.** The tray's Settings asks the Control Panel to drop down the toolbar's settings menu (`EngineState::open`, `ShowSettingsMenu`); with none connected the Engine starts one from its package (`StartControlPanel`, impossible for an Engine Visual Studio started). It and the toolbar's Settings button work only while tracking is on (`EnableSettingsButton`). How to use SeenTax (`InstructionsWindow`, which holds the camera view) has no button or tray item since 2026-12-21, and Precision mode is always on (`kSteadySmoothing` in `HandPointer.cpp`), with no setting or toolbar button. The `trackingShortcut` setting (`Shared\Shortcut.h`) toggles tracking; the menu only shows it, so it changes in settings.json; the Engine re-registers it on change and reports a clash (`shortcutTaken`). With no hand for `idlePause`, tracking turns itself off (`PauseWhenIdle`). Start with Windows is not in settings.json: the manifest's startup task starts `Host.exe`, and the settings menu uses `StartupTask`.
- **Settings.** JSON in `%LOCALAPPDATA%\SeenTax\settings.json`, read and written only by the Engine. Each setting is listed once in `kSettingFields` (`Shared\Settings.h`), and saving, loading, `EngineState` and `EngineRequest` loop over it. A new setting is a field in `Settings`, a line there, and the code that uses it; the Control Panel sends it with `Change<&Settings::x>(value)`. A new type needs a case in `WriteValue`/`ReadValue`; a new enum an `EnumNames` entry. The manifest has no virtualization exclusions and no `unvirtualizedResources` capability (the Store reviews it), so an installed Engine's `settings.json` and `Engine.log` may sit in the package's private AppData folder, apart from the one a Visual Studio-started Engine uses.
- **Models and test photos.** `models\handpose_estimation_mediapipe_2023feb.onnx` (hand_landmark_lite) and `models\palm_detection_mediapipe_2023feb.onnx` (palm_detection_lite), both checked against their expected inputs and outputs at startup. Photos: `testdata\hand.jpg` and `testdata\hand_tilted.jpg` (the same, turned 40° clockwise).

## Tech stack (fixed, don't change without asking)

- x64 only, Windows 10 version 2004 and later: `MinVersion="10.0.19041.0"` on both `TargetDeviceFamily` lines of `Package.appxmanifest` and `WindowsTargetPlatformMinVersion` in `SeenTax.vcxproj`, which the build writes into the `Windows.Universal` line (with the installed SDK as its `MaxVersionTested`). Engine and Shared have no minimum of their own; inside the package they follow the package's.
- Windows ML: its ONNX Runtime with the CPU and DirectML execution providers (`Microsoft.Windows.AI.MachineLearning` NuGet, self-contained in the Engine). The Engine's "Run hand tracking on" setting picks the device: `cpu`, `gpu` (a discrete GPU first) or `auto` (Windows' preferred GPU if it is discrete, otherwise the CPU).
- Models: MediaPipe palm detection and hand landmark models, converted to ONNX. Only the `.onnx` files are used.
- Camera: `Windows.Media.Capture` + `MediaFrameReader` via C++/WinRT.
- Cursor: `SendInput` with `MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK`, coordinates normalized to 0–65535. Process is per-monitor DPI aware (v2).
- JSON: `Windows.Data.Json` (no third-party JSON library).
- Image loading for the photo test and benchmark: `stb_image.h` (single header in `third_party\stb`, used only by `Engine\ImageFile.cpp`).

## Do not

- Add OpenCV, the MediaPipe framework, or any other dependency. Ask first if something seems necessary.
- Install NuGet packages. The developer does that in Visual Studio; tell them which package is needed.
- Use raw COM (`AddRef`, `Release`, `QueryInterface`) where C++/WinRT covers the API.
- Guess a model's input/output names, shape, layout (NHWC vs NCHW), or value range. Ask the developer to check the model in Netron and confirm.

## Code style

- RAII everywhere; no raw `new`/`delete`.
- `std::span` for buffers, `std::jthread` for threads, `co_await` for WinRT async calls.
- Keep pure logic (One Euro filter, pinch detection, landmark decoding, coordinate mapping) free of I/O and Windows APIs, in Shared, so it can be unit tested.
- Small, named functions over long ones.

## Code comments

- One-line comments only; never multi-line blocks, banners or dividers.
- Comment only what the code can't say itself: a workaround, a surprising rule or a warning. Never the what; use clear names and small functions.
- No doc-comment blocks on functions.
- Don't add comments to code you didn't write or change.

## Building

MSBuild is not on PATH in Claude's shell, so call it by full path (the developer can use the Developer PowerShell for Visual Studio instead):

```powershell
$msbuild = "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe"
& $msbuild SeenTax.slnx -t:restore -p:RestorePackagesConfig=true   # restores packages already in packages.config; never adds new ones
& $msbuild SeenTax.slnx -p:Configuration=Debug -p:Platform=x64 -m -v:minimal
```

Run the unit tests after building (the developer uses Test > Test Explorer instead):

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\Extensions\TestPlatform\vstest.console.exe" x64\Debug\Tests.dll /Platform:x64
```

Build after each change and fix errors before reporting back. You can build ControlPanel but not run it (packaged apps are deployed and launched from Visual Studio by the developer).

The downloadable package is made by the developer in Visual Studio: SeenTax project > Package and Publish > Create App Packages > Sideloading, Release x64, signed with a certificate whose subject matches the manifest's `Publisher="CN=Parsa"`. Signing and installing are the developer's steps. To check what goes into a package without signing it, Claude can add `-p:GenerateAppxPackageOnBuild=true -p:AppxPackageSigningEnabled=false -p:UapAppxPackageBuildMode=SideloadOnly -p:AppxBundle=Never -p:AppxPackageDir=<scratchpad folder>\` to a Release build and list the `.msix` (a zip).

Running Engine (from the `Engine` folder, which is Visual Studio's working directory; the models load from `models\` next to `Host.exe`, where the build copies them): no arguments tracks the hand live and moves the cursor; `--no-cursor` never touches the mouse, scrolls or minimizes a window (it only logs them), and never blocks the real mouse; `--seconds N` stops after N seconds; `--fail-camera-after N` and `--fail-gpu-after N` make the camera or the GPU fail on purpose for 10 seconds, N seconds after the start, to test the recovery; `--photo FILE` runs the photo regression test (use both test photos) on the CPU, or on another device with `--device gpu|auto`; `--benchmark FILE` times both models on cpu, gpu and auto (use the Release build, and note that a laptop on battery saver gives slower CPU numbers and makes Windows prefer the integrated GPU). Live tracking has no window: the camera picture with the hand points, pinch bar and last gesture shows in the ControlPanel's camera view, and the Engine's tray icon menu (click it) turns hand tracking on and off, opens the Control Panel's Settings, and quits the Engine (Exit). Live runs use the saved settings: with hand tracking off, the camera doesn't start. Live tests need the Release build; Debug is ~10x slower.

The Engine has no console. Everything it reports goes to `%LOCALAPPDATA%\SeenTax\Engine.log` (the run before is kept as `Engine.previous.log`) and, under the debugger, to Visual Studio's Output window. If live tracking can't start it also shows a message box.

**Live tests are the developer's.** Claude doesn't run the Engine to test a change. Instead, after a change Claude gives the developer steps for a live test: what to do with the hand, what should happen, and which `Engine.log` lines to check. The developer runs it and sends back the log.

## Milestones

Work on one milestone at a time. Each must end with something that works.

Done: 0 photo test (the landmark model on one photo), 1 palm detection on an upright and a tilted photo, 2 live tracking from the webcam, 3 a usable pointer (One Euro smoothing, pinch gestures, a cursor thread at the display's refresh rate with prediction), 4 the Control Panel (floating toolbar and settings panel, JSON settings with live updates over the named pipe, tray icon with an on/off switch).

5. **Polish.** Windows ML with GPU execution provider and a CPU/GPU/Auto setting, latency benchmarks, unit tests, README with numbers.

**Current milestone: 5**
