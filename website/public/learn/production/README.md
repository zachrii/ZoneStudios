# Zone Studios lesson video production

Every lesson in the learning center has a production package in this folder:

- `<course>/<lesson>.md`: teaching script, scene-by-scene storyboard (what to record, which control to highlight, the on-screen label and the voiceover), chapter timestamps, recording setup, written steps and shortcuts.
- `<course>/<lesson>.vtt` and `.srt`: captions, timed to the storyboard.

The packages are generated from `website/src/data/courses.mjs` by `node tools/build.mjs`. Edit the data, rebuild, and the website, scripts and captions stay in sync. The highlight boxes are in pixels of the screenshots in `assets/img/`, which are rendered from the real app.

## Rules
- Teach only what the current build does. Lessons for unbuilt features are marked "planned" and get no video.
- Record the real app (never mock-ups). Use the window size and settings in each script.
- Show every keyboard shortcut on screen and say the Windows version when it differs (Cmd becomes Ctrl).

## Intro (3 seconds)
1. 0.0-1.2 s: black. A red anaconda (#e0152f, highlight #ff3b52, shadow #4a030b) slides in from the right along an S-curve, scales catching the light.
2. 1.2-2.2 s: it coils into the round Zone Studios logo; the eye (#ffb000, slit pupil) opens.
3. 2.2-3.0 s: "ZONE STUDIOS" in Saira Condensed ExtraBold Italic appears beside the logo; the lesson title fades in below in Inter SemiBold. Sound: a low sub hit and a short hiss.

## Outro (3 seconds)
1. The logo uncoils and the snake slides out to the left, revealing "Next: <next lesson>" and the learning center address.
2. End on the logo for 0.5 s.

The website's lesson player uses the same title-card timing (3 s intro and outro) so the walkthrough and the videos line up chapter for chapter.

## Delivery
- 1920 x 1200 (16:10, the app's shape) or 1920 x 1080 with side bars, 60 fps, H.264, -14 LUFS integrated loudness for narration.
- Upload with the chapter timestamps from the script in the description and the .vtt / .srt captions attached.
