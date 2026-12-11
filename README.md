# SeenTax

SeenTax turns a webcam into a mouse for Windows. It follows one hand: moving the hand moves the pointer, and touching the thumb to a finger clicks. You don't need any other hardware.

Everything runs on your computer. SeenTax doesn't save camera images or send them anywhere.

## Gestures

| Gesture | Action |
|---|---|
| Move the hand | Move the pointer |
| Tap thumb and index finger | Left click |
| Tap thumb and index finger twice | Double click |
| Tap thumb and middle finger | Right click |
| Hold thumb and index finger | Press and hold, to select text or move and resize windows |
| Hold thumb and middle finger, move up or down | Scroll |
| Close and open the fist | Minimize the active window |
| Frame the screen with both hands | Take a screenshot |

You can change which pinch does each click, hold and scroll in Settings.

## Features

- The pointer moves at the display's refresh rate and glides between camera frames, so it keeps up with the hand.
- Filtering removes hand tremor when you hold still without slowing down fast moves.
- Slow, careful moves are scaled down, which makes small buttons easier to hit.
- Either hand can point. When you switch hands, the pointer carries on from where it is.
- A new hand has to be seen over several frames before SeenTax follows it. The pointer stops while the hand is too close to or too far from the camera.
- The pointer also stops while your hand is busy: turned sideways, or partly out of the picture, as when you pick up a cup.
- The mouse and trackpad turn off while SeenTax follows your hand, so the two don't fight over the pointer.

## Settings

Besides the gestures, Settings lets you:

- choose the camera, and whether hand tracking runs on the CPU or the graphics card;
- turn hand tracking off after 5, 10 or 30 minutes with no hand in view, which also turns the camera off;
- change the keyboard shortcut that turns hand tracking on and off from any app (Ctrl+Alt+H by default);
- start SeenTax in the notification area when you sign in to Windows;
- turn off the busy-hand check, or keep the mouse and trackpad working while a hand is followed;
- recenter the pointer on where your hand is.

## Requirements

| | Minimum | Recommended |
|---|---|---|
| OS | Windows 11, 64-bit | Windows 11 24H2 or later |
| Processor | 4-core x64 processor | 6-core x64 processor |
| Graphics | - | DirectX 12 compatible |
| Camera | 640 x 480 at 30 fps | 1920 x 1080 at 60 fps* |
| Storage | 60 MB | 60 MB |

\* A sharper camera won't make the pointer smoother. Good lighting helps tracking much more.

## Performance

Time to run each model on one frame, median of 200 runs:

| | CPU | GPU |
|---|---|---|
| Palm detector | 9.5 ms | 2.0 ms |
| Hand landmark model | 4.3 ms | 1.2 ms |

The palm detector only runs while SeenTax is looking for a hand. Once it follows one, each frame needs only the landmark model.

Measured on an Intel Core i5-13450HX with an NVIDIA GeForce RTX 3050 Laptop GPU (6 GB).

## Technology

SeenTax is written in C++20. The control panel uses WinUI 3. The hand models are Google's MediaPipe models, run with Windows ML on the CPU or, through DirectML, on the GPU.

## License

SeenTax is released under the [MIT License](LICENSE.txt). The hand models are MediaPipe's, converted to ONNX by the [OpenCV Model Zoo](https://github.com/opencv/opencv_zoo) and licensed under Apache 2.0.
