# Gesture Pilot

![Five hand gestures from the Gesture Pilot simulator — move, pinch to click, drag, scroll and pause](docs/gestures.png)

Control a Mac with hand gestures, experimental webcam gaze tracking and short offline voice commands. Gesture Pilot uses Apple Vision for hand and face landmarks and optional MLX Whisper for English speech recognition.

**Start in practice mode.** Gaze estimates can miss by hundreds of screen points. Keep Mac control off while testing gaze. For reliable pointing, leave “Aim with eyes” unchecked.

## Run on macOS

The native app targets macOS 12 or later. You need a webcam and Apple Command Line Tools. Install the tools with `xcode-select --install` if needed. From the repository root run

```sh
bash GesturePilot/Start.command
```

The launcher runs the C++ tests, signs the local app with your Apple Development certificate and opens it. If you have multiple certificates or none, see the signing options in the setup guide. Grant Camera access for practice. Voice is optional and requires a separate Apple Silicon setup described in the [setup guide](GesturePilot/README.txt).

| Input | Action |
| --- | --- |
| Index finger up, thumb out | Move the pointer |
| Pinch thumb and index | Click, or hold and move to drag |
| Pinch thumb and middle finger with index raised | Right-click |
| Raise index and middle fingers and move vertically | Scroll |
| Hold a spread palm or hold Escape | Pause and return to practice |
| Press Speak and say “scroll down” | Try a three-second voice command |

Hit three teal targets to unlock Mac control. Enabling it requires Accessibility permission and sends real input to the primary display for up to 60 seconds. Test in a blank document. Pausing leaves the camera preview running. Close the window to quit.

![Pointing, pinching, dragging and scrolling](docs/hand-cursor.png)

Aim with the ring on the animated hand. Orange means the pinch registered. Move your palm while pinched to drag (cyan), then open your fingers to release. Two raised fingers indicate scrolling.

## Check finger tracking

Leave **Tracking lines** on in practice and slowly pinch one finger at a time. Cyan lines show the hand skeleton. Red dots flag low confidence. Orange connects the thumb to the index finger and pink connects it to the middle finger. Yellow outlines and pupil dots appear when eye tracking runs.

The numbers above the preview are fingertip distances from the thumb in palm widths. An index pinch starts below 0.32. A right-click requires the middle gap below 0.28 with the index raised and its gap above 0.55. “Both near” flags possible interference when both gaps are small. The readout shows the detected pose, and the practice board shows what the app accepted. Turning off the lines leaves recognition unchanged.

## Help improve gaze accuracy

Select **Calibrate gaze**, look at the nine stationary dots, then follow the yellow dot around two figure eights. Choose **Test accuracy**. Keep your head still and look at five blue targets. The app measures the smoothed gaze position against these separate targets without using them to fit the calibration.

In one early Mac test, the mean error was **685.8 screen points** and the worst target averaged **1,075.8 points**. None of the five targets averaged within 22 points. These results describe one session on one Mac. Passing calibration alone does not establish pointing accuracy.

The first moving pass trains a small neural network on this session’s calibrated pupil coordinates. The second pass checks its predictions. The app keeps the linear model unless the network reduces mean normalized error by more than 5% with adequate coverage and limits the mean error increase on the nine stationary dots to less than 0.02 in normalized coordinates. No model download is needed.

**Calibration saves automatically** when both moving passes finish successfully. On later launches, use **Full-screen eye practice** or **Aim with eyes** with the same camera, primary display and screen size. Eye aiming starts off. Choose **Test gaze accuracy** to check the loaded calibration without replacing it. Leave **Fine-tune with hand** off for continuous gaze following. Recalibrate if your posture or camera position changes.

The latest successful calibration replaces the previous one. The local profile contains fitted coefficients and setup identifiers. Camera frames and training trajectories stay out of the file. Select **Forget saved gaze** to delete it.

Choose **Start practice** after calibration to use the entire primary display. The bottom-right camera preview fades when you point over it. **Exit practice** returns to the controls. Use **Full-screen eye practice** to return without recalibrating. Escape exits and pauses tracking.

For hybrid pointing, select **Aim with eyes** and **Fine-tune with hand**. Look at your target with your hand out of frame. Raise your hand with thumb and index apart to lock the starting point. Move your finger to adjust the animated hand, then pinch. The yellow dot still shows gaze. Lower your hand out of frame to choose a new starting point.

See [Tracking.hpp](GesturePilot/Tracking.hpp) for neural calibration and hybrid pointing, [Controls.hpp](GesturePilot/Controls.hpp) for calibration and scoring, [Pilot.mm](GesturePilot/Pilot.mm) for camera processing, and [PilotExtras.inc](GesturePilot/PilotExtras.inc) for the test flow.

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
