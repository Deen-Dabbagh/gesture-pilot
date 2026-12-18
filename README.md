# Gesture Pilot

![Five hand gestures from the Gesture Pilot simulator — move, pinch to click, drag, scroll and pause](docs/gestures.png)

Control a Mac with hand gestures, experimental webcam gaze tracking and short offline voice commands. Gesture Pilot uses Apple Vision for hand and face landmarks and optional MLX Whisper for English speech recognition.

**Start in practice mode.** Gaze estimates can miss by hundreds of screen points. Keep Mac control off while testing gaze. For reliable pointing, leave “Aim with eyes” unchecked.

## Run on macOS

The native app targets macOS 12 or later. You need a webcam and Apple Command Line Tools. Install the tools with `xcode-select --install` if needed. From the repository root run

```sh
bash GesturePilot/Start.command
```

The launcher runs the C++ tests, builds an ad hoc signed app locally and opens it. Grant Camera access for practice. Voice is optional and requires a separate Apple Silicon setup described in the [setup guide](GesturePilot/README.txt).

| Input | Action |
| --- | --- |
| Index finger up, thumb out | Move the pointer |
| Pinch thumb and index | Click, or hold and move to drag |
| Pinch thumb and middle finger with index raised | Right-click |
| Raise index and middle fingers and move vertically | Scroll |
| Hold a spread palm or hold Escape | Pause and return to practice |
| Press Speak and say “scroll down” | Try a three-second voice command |

Hit three teal targets to unlock Mac control. Enabling it requires Accessibility permission and sends real input to the primary display for up to 60 seconds. Test in a blank document. Pausing leaves the camera preview running. Close the window to quit.

## Help improve gaze accuracy

Select **Calibrate gaze**, follow the nine yellow dots, then choose **Test accuracy**. Keep your head still and look at five blue targets. The app measures the smoothed gaze position against these separate targets without using them to fit the calibration.

In one early Mac test, the mean error was **685.8 screen points** and the worst target averaged **1,075.8 points**. None of the five targets averaged within 22 points. These results describe one session on one Mac. Passing calibration alone does not establish pointing accuracy.

Our first priorities are improving pupil localization, compensating for head motion and reducing tracking jitter. See [Controls.hpp](GesturePilot/Controls.hpp) for calibration and scoring, [Pilot.mm](GesturePilot/Pilot.mm) for camera processing, and [PilotExtras.inc](GesturePilot/PilotExtras.inc) for the test flow.

## Contribute

Issues and pull requests are welcome. For tracking changes, include the macOS version, display dimensions in points, camera type and before/after results under similar lighting. Report failed calibrations too. Please keep face images, recordings and private screen contents out of reports.

Run the portable checks without starting the camera or enabling system input.

```sh
c++ -std=c++17 GesturePilot/tests.cpp -o /tmp/gesture-pilot-tests
/tmp/gesture-pilot-tests
```

Camera frames are processed locally. Voice commands use temporary audio files removed after processing. Downloading optional voice dependencies and model weights requires a network connection. Model weights are not bundled.

## License

[MIT](LICENSE). Third-party software and model weights retain their own licenses.
