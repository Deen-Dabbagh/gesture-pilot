GESTURE PILOT   /   macOS prototype 0.2

Requires macOS 12 or newer, a webcam and Apple Command Line Tools.
This source build uses Apple's Vision framework locally. No AI account,
video recording or uploads. Voice requires a separate local environment.

From the repository root run
  bash GesturePilot/Start.command
If the tools are missing, run xcode-select --install and retry after installation.
The launcher runs the C++ checks and signs the app in this folder with
the single valid Apple Development identity in your login keychain.
After switching from ad hoc signing, you may need to remove the old
Accessibility entry and add this app once. Keep using the same identity.

If several Apple Development identities exist, run
security find-identity -v -p codesigning
and select the 40-character fingerprint for the intended certificate.
From the repository root, run
GESTURE_PILOT_IDENTITY=FINGERPRINT bash GesturePilot/Start.command

Without a certificate, explicitly opt into ad hoc signing only if needed.
GESTURE_PILOT_IDENTITY=- bash GesturePilot/Start.command
This can invalidate permissions on each rebuild. Use --build-only after
the script name to verify the build without opening it.
Open Gesture Pilot.app directly on subsequent runs. Keep it in the same place
to reduce permission prompts. The app is a development build, not notarized.

PRACTICE
1. Allow Camera. Face the camera with one hand, index up, thumb out.
   Keep the whole hand visible, in even light. Point with your index finger.
2. Move the hand’s fingertip ring to teal. Bring your thumb to your still index finger
   for several frames until the dot turns orange. Release. Hit three targets.
3. Maintain the pinch and move to test dragging. Raise index and middle
   fingers upright with the ring finger curled and thumb out. Move vertically
   to change the scroll count. Tracking loss releases any held click.

NEW CONTROLS
Hold a spread palm for 0.75 seconds to pause. To right-click, keep your
index raised and touch thumb to middle finger for about 0.3 seconds.
Select Calibrate gaze in practice. Sit still and follow the nine yellow
targets on the primary display, then follow two moving passes. The app
trains a small local neural correction on the first pass and checks it
on the second. It falls back to linear aiming if needed. Esc cancels.
Select Test accuracy before trying live control. The yellow dot shows gaze
after calibration. Toggle Aim with eyes off to return to hand aiming.
For hybrid control, turn on Fine-tune with hand. Look at the target,
then raise your hand with thumb and index apart. Adjust the animated hand
with your finger and pinch to click. Lower your hand out of view to re-aim.
Keep the same posture and recalibrate after moving. The latest successful calibration
is saved in ~/Library/Application Support/Gesture Pilot/eye-calibration.plist.
It loads on startup for the same camera, primary display and screen size.
Choose Full-screen eye practice or Aim with eyes. Forget saved gaze removes
the profile. Poor lighting and glasses can affect pupil estimates.

Press Speak and allow microphone access. Say one English command within
three seconds. Try "scroll down" and check the scroll counter. Other commands
include scroll up, pause, resume, practice mode, click, right click, open
Safari and open Finder. Practice simulates clicks and app launches. Live
clicks use the pointer at recognition time. Commands expire after 10 seconds.
Audio is captured in a temporary WAV file and removed after processing.

Voice on this Apple Silicon Mac uses Python 3.11 and MLX Whisper. Keep the
app beside voice.py. To recreate the environment from the repository root
  python3.11 -m venv .venv
  .venv/bin/pip install mlx-whisper==0.4.3
  .venv/bin/hf download mlx-community/whisper-small.en-mlx
The model must be in the default Hugging Face cache. Recognition runs offline.

LIVE TEST
Open a blank TextEdit document first. Click Enable Mac control and allow
Gesture Pilot under System Settings > Privacy & Security > Accessibility.
Retry the button if prompted. A relaunch may be needed. Test pointing and
clicking in the blank document. Mac control sends real mouse events on
the primary display. Avoid sensitive windows. Hold Escape to pause or use
Back to practice. Live mode expires after 60 seconds. Pause leaves the camera
preview running. Close the window to quit. If tracking fails, lower your hand
and use your trackpad. Revoke permissions in System Settings after testing.

Known limits
One hand, primary display only. Thresholds are initial estimates. Rapid hand
motion, glare, finger occlusion and dim lighting can produce missed or false
clicks. Gaze is approximate. Use practice mode to check accuracy first.
