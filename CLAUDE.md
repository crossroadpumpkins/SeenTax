# CLAUDE.md

## Project

A Windows app that turns a webcam into a mouse pointer using hand tracking. The center of the four knuckles moves the cursor (`PointerAnchor` in `Shared\CursorMapping.cpp`), so pinching the fingertips doesn't move it; a pinch clicks. Built in C++ as a portfolio project, so code quality, clear design decisions, and measurable performance matter as much as features.

The developer is learning this stack. When you make a non-obvious design choice, explain it briefly in your reply and in a short code comment.

## Solution layout

`SeenTax.slnx` holds:

- **Engine** (`Engine\`): a Windows app with no console or window of its own, only a tray icon. Owns the camera, hand tracking, smoothing, gestures, and cursor input, and keeps running when the Control Panel is closed.
- **ControlPanel** (`SeenTax.vcxproj`, at the root): WinUI 3 app in C++/WinRT (packaged): a toolbar window, its settings panel, and a camera view that draws the preview the Engine sends (`CameraView.xaml`). Never runs tracking code or opens the camera; every control goes to the Engine, which applies it live. Its MSIX package also carries the Engine (the `AppxPackagePayload` items in `SeenTax.vcxproj`), and it starts the Engine when none is running (`StartEngine` in `EngineConnection.cpp`). Only one runs: a second launch hands its activation to the first and quits (`OnLaunched` in `App.xaml.cpp`), since the Engine's pipe takes one client.
- **Shared** (`Shared\`): C++ static library. Settings struct, IPC message format, and pure logic (filters, gesture detection, coordinate mapping) so it can be unit tested.
- **Tests** (`Tests\`): Microsoft's native unit test framework, testing Shared; one file per class, such as `PinchTests.cpp`.

## Current state

Constants are named here, not given values: the code is the one place the values live. `benchmark.txt` has the pointer and gesture test results and the logs behind the tuned values; model timings are in README's Performance section.

**Hand tracking.** Either hand can point (no left/right setting), and a second hand in view never takes over (`Search` in `Engine\Kernel\HandTracker.cpp`). Which hand is followed comes from its position, not from the landmark model's left/right guess, which flips when the palm turns. A new hand is followed only once `HandVerifier` (`Shared\HandCheck.h`) has confirmed it over several frames, and the same check drops a followed hand.

**Pointer.** Always absolute (the hand's place in the active area is the cursor's place on the screen), at a fixed speed (`kPointerSpeedPercent` in `Shared\CursorMapping.h`; no speed setting). A new hand, except the first after start, and a hand back at a good distance continue from where the cursor is instead of jumping (`PointerCenter` in `Engine\Gestures\PointerGestures.cpp`); Recenter puts the active area back. Gesture limits are in hand units, shares of the camera picture, not screen units (`Shared\PointerController.h`). Slow moves are scaled down for precision (`PrecisionPointer` in `Shared\MovementPrecision.h`), the cursor glides between camera frames (`Glide`), and cursor updates follow the compositor clock (`DisplayClock`).

**Real mouse.** While SeenTax follows a hand, even at the wrong distance, the real mouse and trackpad are off (`BlockRealMouse` in `Engine\TrackingLoop.cpp`): a low-level mouse hook drops their input and lets SendInput's through, which Windows marks as injected (`RealMouseBlocker` in `Engine\Kernel\`). The hook has a thread of its own, because Windows waits for it on every mouse event, and is in only while blocking. Blocking lasts `kHold` past the last frame that found the hand, so a stopped camera or tracking thread gives the mouse back by itself. A button's release is dropped only if its press was (`RealMouseFilter` in `Shared\RealMouseFilter.h`), so Windows never thinks a button is still down. `--no-cursor` never blocks, and neither does the "Turn off mouse and trackpad" setting turned off (`blockRealMouse`).

**Distance hint.** While the hint says Move closer or Move back (`HandDistanceMeter` in `Shared\HandRegion.h`), the pointer stays where it is and no gesture counts (`HoldReasonNow` in `Engine\TrackingLoop.cpp`). The same hold covers a busy hand: the pointer moves only while all 21 points are in the picture and the palm (or the back, which the model can't tell apart) faces the camera (`HandViewGate` in `Shared\HandView.h`). When such a hold ends, the pointer continues from the cursor. The "Ignore a busy hand" setting (`busyHandCheck`) turns that check off.

**Gestures.** Default poses are `kDefaultPoses`, and each action accepts only its kind of pose (`Allows`, both in `Shared\Settings.h`); a saved choice that breaks this is turned off. The fist is a third trigger next to the index and middle pinches and wins over a pinch that starts at the same time. Every pinch, whatever it becomes, ends by one rule in the pointer (`BeginPinch`, `TrackPinch` and `StillPinched` in `Shared\PointerController.cpp`); `PinchDetector` only decides when a pinch starts, and its own end matters only for pinches the pointer ignores, the log lines and the camera view. The one exception: while a double tap's second pinch is expected, it may start at the looser `kSecondPinchBelow`, since that pinch is often shallower, and the wait for it grows with the camera's frame time (`DoubleTapWindow`). Don't go back to the fixed `kReleaseAbove` line alone, to measuring the release from the pinch's tightest value, or to 50 ms smoothing: `benchmark.txt` says what each of them broke.

**Windows actions.** Minimize (a fist tap: `SC_MINIMIZE` to the focused window, like its minimize button) and Screenshot (the two-hand frame: Win+PrtScn) aren't in the settings; `Normalized` in `Shared\Settings.h` keeps Minimize on the fist, and the frame is in `Shared\FrameGesture.h`. AppWindow has no event that can turn a minimize down, so the guide's Minimize practice catches it in a window subclass (`WatchMessages` in `InstructionsWindow.xaml.cpp`). Windows numbers Win+PrtScn files from a registry counter (`ScreenshotIndex`) that never goes down, so `TakeScreenshot` (`Engine\Kernel\SystemActions.cpp`) first sets it to one past the highest number left in the Screenshots folder: an emptied folder starts again at `Screenshot (1).png`. Clicking the Screenshot taken notification opens that folder. There is no fist hold. Dragging has no action of its own: Press and hold, then moving the hand, drags with the left button down (`Dragging` in `Shared\PointerController.h`). The second hand is looked for only while the followed hand makes an L and shortly after, because the search costs model runs; it never moves the pointer.

**Kernel and gestures.** `Engine\Kernel\` (camera, models, `HandTracker`, `CommandExecutor`, `DisplayClock`, `RealMouseBlocker`) knows nothing about gestures; `Engine\Gestures\` turns a tracked hand into `InputCommand`s (`Shared\InputCommand.h`) behind one interface, `GesturePipeline`, implemented by `PointerGestures`. The kernel never includes a gesture header (includes name their folder, `"Kernel/X.h"` or `"Gestures/X.h"`, so a wrong-way include stands out), and only `LiveTracking.cpp` names `PointerGestures`, so other gestures would be another `GesturePipeline` there. The kernel decides when a hand may not drive input (`HoldReasonNow`); the pipeline decides when to look for a second hand. `TrackingLoop` runs one camera frame at a time and joins the two.

**Pipes and settings.** The Engine serves two named pipes, and claiming them at startup keeps a second Engine from running: `\\.\pipe\SeenTax.Engine.<session id>` carries JSON control messages (`EngineRequest` and `EngineState` in `Shared\ControlMessages.h`), and `\\.\pipe\SeenTax.Preview.<session id>`, open only while the camera view is, carries one binary `PreviewHeader` and a small picture per camera frame (`Shared\PreviewMessage.h`). The tray menu's Settings and How to use SeenTax ask the Control Panel to open that window (`EngineState::open`, sent in one message only); with no Control Panel connected, the Engine starts one from its package's app list (`StartControlPanel` in `Engine\ControlServer.cpp`; an Engine that Visual Studio started has no package and can't), and the request waits until it connects. Those two tray items and the toolbar's Settings and How to use SeenTax buttons work only while hand tracking is on, as the Engine reports it (`EnableWindowButtons` in `MainWindow.xaml.cpp`); a window already open stays usable. The hand tracking on/off shortcut is the `trackingShortcut` setting, saved as text such as `Ctrl+Alt+H` (`Shared\Shortcut.h`); the Engine registers it again when it changes and reports whether another app holds it (`EngineState::shortcutTaken`), and the Settings window records new keys when its button is clicked. With no hand for the time `idlePause` sets, hand tracking turns itself off (`PauseWhenIdle` in `Engine\TrackingLoop.cpp`). Start with Windows is the one setting not in settings.json: Windows keeps it, for the startup task in `Package.appxmanifest` that starts `Engine.exe`, and the Settings window reads and changes it with `StartupTask` (`SettingsWindow.xaml.cpp`). Settings persist as JSON in `%LOCALAPPDATA%\SeenTax\settings.json`, which only the Engine reads and writes. Each setting is listed once in `kSettingFields` (`Shared\Settings.h`: its field and JSON key); saving, loading, `EngineState` and `EngineRequest` all loop over that list (`Shared\ControlMessages.h`), so a new setting is a field in `Settings`, a line in `kSettingFields` and the code that uses it, and the Control Panel sends it with `Change<&Settings::x>(value)`. A setting of a new type also needs a case in `WriteValue`/`ReadValue`, and an enum an `EnumNames` entry. Inside a package, Windows would move new AppData files into a private package folder, so the manifest excludes `%LOCALAPPDATA%\SeenTax` from that (flexible virtualization, which needs the `unvirtualizedResources` capability): the packaged Engine and the one Visual Studio starts use the same folder. It also excludes Explorer's registry key, so the screenshot counter that the packaged Engine sets is the one Windows reads, not a private copy.

**Models and test photos.** Landmark model `models\handpose_estimation_mediapipe_2023feb.onnx` (hand_landmark_lite) and palm detector `models\palm_detection_mediapipe_2023feb.onnx` (palm_detection_lite); both are checked against their expected inputs and outputs at startup (`HandLandmarkModel`, `PalmDetectorModel`). Test photos: `testdata\hand.jpg` (upright) and `testdata\hand_tilted.jpg` (the same photo turned 40° clockwise).

## Tech stack (fixed, don't change without asking)

- C++20, x64 only, Windows 11 and later: `MinVersion="10.0.22000.0"` on both `TargetDeviceFamily` lines of `Package.appxmanifest` and `WindowsTargetPlatformMinVersion` in `SeenTax.vcxproj`, which the build writes into the `Windows.Universal` line (with the installed SDK as its `MaxVersionTested`). Engine and Shared have no minimum of their own; inside the package they follow the package's.
- Windows ML: its ONNX Runtime with the CPU and DirectML execution providers (`Microsoft.Windows.AI.MachineLearning` NuGet, self-contained in the Engine). The Engine's "Run hand tracking on" setting picks the device: `cpu`, `gpu` (a discrete GPU first) or `auto` (Windows' preferred GPU if it is discrete, otherwise the CPU).
- Models: MediaPipe palm detection and hand landmark models, converted to ONNX. Only the `.onnx` files are used.
- Camera: `Windows.Media.Capture` + `MediaFrameReader` via C++/WinRT.
- Cursor: `SendInput` with `MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK`, coordinates normalized to 0–65535. Process is per-monitor DPI aware (v2).
- JSON: `Windows.Data.Json` (no third-party JSON library).
- Image loading for the photo test and benchmark: `stb_image.h` (single header in `third_party\stb`, used only by `Engine\ImageFile.cpp`).

## Do not

- Add OpenCV, the MediaPipe framework, Python, or any other dependency. Ask first if something seems necessary.
- Install NuGet packages. The developer does that in Visual Studio; tell them which package is needed.
- Use raw COM (`AddRef`, `Release`, `QueryInterface`) where C++/WinRT covers the API.
- Guess a model's input/output names, shape, layout (NHWC vs NCHW), or value range. Ask the developer to check the model in Netron and confirm.

## Code style

- RAII everywhere; no raw `new`/`delete`.
- `std::span` for buffers, `std::jthread` for threads, `co_await` for WinRT async calls.
- Keep pure logic (One Euro filter, pinch detection, landmark decoding, coordinate mapping) free of I/O and Windows APIs, in Shared, so it can be unit tested.
- Small, named functions over long ones.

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

Running Engine (from the `Engine` folder, which is Visual Studio's working directory; the models load from `models\` next to `Engine.exe`, where the build copies them): no arguments tracks the hand live and moves the cursor; `--no-cursor` never touches the mouse, scrolls, takes a screenshot or minimizes a window (it only logs them), and never blocks the real mouse; `--seconds N` stops after N seconds; `--photo FILE` runs the photo regression test (use both test photos) on the CPU, or on another device with `--device gpu|auto`; `--benchmark FILE` times both models on cpu, gpu and auto (use the Release build, and note that a laptop on battery saver gives slower CPU numbers and makes Windows prefer the integrated GPU). Live tracking has no window: the camera picture with the hand points, pinch bar and last gesture shows in the ControlPanel's camera view, and the Engine's tray icon menu (click it) turns hand tracking on and off, opens the Control Panel's Settings and How to use SeenTax, and quits the Engine (Exit). Live runs use the saved settings: with hand tracking off, the camera doesn't start. **When Claude runs Engine live, always pass `--no-cursor`**: moving the real cursor is for the developer's own tests. Live tests need the Release build; Debug is ~10x slower.

The Engine has no console. Everything it reports goes to `%LOCALAPPDATA%\SeenTax\Engine.log` (the run before is kept as `Engine.previous.log`) and, under the debugger, to Visual Studio's Output window. If live tracking can't start it also shows a message box. Because it is a Windows app, the shell doesn't wait for it: Claude runs it with `Start-Process -WorkingDirectory Engine -PassThru`, waits with a timeout (a message box would otherwise block), and then reads the log.

## Milestones

Work on one milestone at a time. Each must end with something that works.

Done: 0 photo test (the landmark model on one photo), 1 palm detection on an upright and a tilted photo, 2 live tracking from the webcam, 3 a usable pointer (One Euro smoothing, pinch gestures, a cursor thread at the display's refresh rate with prediction; record the demo here), 4 the Control Panel (floating toolbar and settings panel, JSON settings with live updates over the named pipe, tray icon with an on/off switch).

5. **Polish.** Windows ML with GPU execution provider and a CPU/GPU/Auto setting, latency benchmarks, unit tests, README with numbers.

**Current milestone: 5**
