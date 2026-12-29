# Progress

What is done, what was checked and how, and what is open. The steps are those of section 25 of
`docs/spec.md`. "The old app" is Bloodraw, which was written in Blood and which this one was built after.

The table tells of the port as step 12 left it. What came after that has a section of its own, further down.

How to check: `./check.sh` (GCC, Clang, address and undefined behavior sanitizers), then beside the old app:
`tools/compare.py --keep --opened 0 300`, `tools/exchange.py out/compare/*`, `tools/rescue.py`, and
`tools/live.py x11` and `tools/live.py wayland`, once more with `--app reference/bloodraw-blood`. What these write goes to `out/`.
The old app itself is `reference/bloodraw-blood`, built like the driver from `bloodraw.main`.
The old app's script driver is `reference/drive-blood`, built from `drive.main`. Neither of the two is in this repository, so only `./check.sh`
works without them.

| Step | State | Checked |
| --- | --- | --- |
| 1 Project, numbers, tiles, camera | done | camera and sheet tests, the numbers of 24.1 for them |
| 2 Brushes and strokes | done | all 15 stroke hashes of 24.2 and the numbers of 24.1, with GCC, Clang and the sanitizers |
| 3 Layers and undo | done | `paint_tests` (33) and `layer_tests` (20 of 21; the one with a shape comes with step 5) |
| 4 File format | done | `format_tests`, `image_tests`; the two smallest files byte for byte; the tour drawing and one with four images went through both apps, both ways, with the same pixels; 26 images of all kinds compared with the old app (only JPEG differs, see NOTES.md); 810,000 damaged files opened under the sanitizers without a fault |
| 5 Shapes | done | `shape_tests`, `live_tests` and the last of `layer_tests`; the `Shape::meant` and `Pose` numbers of 24.1 to the last digit; ellipse, curve and rectangle hashes of 24.2 |
| 6 Fill and pieces | done | `fill_tests`, `lift_tests`, and `smear_tests` for the blending brush of step 2; D and turned D of 24.2 |
| 7 References, export | done | `reference_tests`, all 16 `files_tests` (in `format_tests` and `picture_tests`); the tour drawing exported by `repack` has the pixels of the old app's `tour.png` |
| 8 Colors, icons, boards, panels | done | `look_tests`; all panels, the question and a note beside screenshots of the old app at scale 1, 1.5 and 2 with `tools/shots.py`: no block of 8×8 pixels differs by more than 3.5 of 255 on average, and by eye they are the same |
| 9 App state | done | `app_tests`, `layers_tests`, `refs_tests`, and `input_tests` for the tests that come from SDL events: all 91 names of 24.4, and 2 more. `app.cpp` and `hand.cpp` were read against `app.blood` line by line |
| 10 Window and script driver | done | the tour of 24.3: all four hashes, and the window beside the old app's; seven more scripts in `scripts/` (undo, layers, references, smoothing, zoom, shapes, files) and 940 made-up ones with `tools/compare.py` for the GCC build, 120 for Clang, 80 with the sanitizers and 16 with SDL's software renderer: no difference but rounding (NOTES.md, 26); 288 drawings opened by the other app with `tools/exchange.py`, none with a difference |
| 11 Main loop, picker, clipboard, rescue | done | all 15 `rescue_tests`; `tools/rescue.py`: crash (`die`), end of the session (`leave`), a drawing with a file, a tried and a damaged copy, with all four pairs of the two apps; `tools/live.py`: the real program in Xvfb and in sway without a monitor, with clicks, keys, a stand-in for `zenity`, images and links pasted from GTK and `wl-copy`, SIGKILL, SIGHUP and SIGTERM: the same lines as from the old app; the real `zenity` opened in Xvfb and was ended by Escape |
| 12 Speed and a real hand | done but for the hand | the table below, with the release build. The last round of all checks: 269 test cases with GCC, Clang, the sanitizers and the release build; 8 scripts, 660 made-up ones and 360 about pieces beside the old app, without a difference but rounding in the last digit of the camera (2 scripts); 324 drawings opened by the other app; all rescue cases; `tools/live.py` on X11 and Wayland |

## Speed

`tools/speed.py 9` with the release build at 2560x1440 on a Core i7-12700KF, in milliseconds a picture. Both apps took turns; the median of
9 rounds. A browser was running meanwhile.

| What                             | Pictures | Goal | Present app | C++ | Goal, longest | Present app | C++ |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Ink stroke                       | 285 | 0.21 | 0.06 | 0.06 | 6.6 | 0.4 | 0.5 |
| Airbrush                         | 285 | 0.3 | 0.19 | 0.13 | 2.5 | 0.8 | 0.8 |
| Painting in a turned view        | 285 | 0.21 | 0.06 | 0.06 | 2.5 | 0.5 | 0.6 |
| Turning the view                 | 214 | 1.6 | 1.66 | 0.43 | 1.8 | 2.8 | 1.0 |
| Blend, 500 px wide               | 428 | 1.8 | 0.72 | 0.51 | 3.9 | 4.7 | 3.4 |
| Blend, 500 px wide, fast         | 71 | 4.4 | 2.82 | 2.18 | 7.0 | 5.7 | 5.3 |
| Moving a piece of 2000x2000      | 230 | 4.4 | 5.05 | 3.58 | 11.6 | 12.2 | 8.9 |
| Resizing that piece              | 230 | 5.4 | 5.38 | 4.27 | 8.6 | 13.9 | 9.6 |
| Turning that piece               | 230 | 7.1 | 9.04 | 7.07 | 23 | 15.1 | 12.9 |
| Fill of a large place            | 2 |  |  |  | 29 | 40.9 | 28.5 |
| Finding out that a place is open | 2 |  |  |  | 19 | 20.0 | 10.7 |

Only one number is over its goal: the longest picture while a piece is resized, 9.6 ms instead of 8.6. It is the first one, and most of
it is the system handing out memory for 72 tiles. The old app takes 13.9 ms for the same.

## Brushes like Photoshop's

What they do and where each number comes from is in `docs/brushes.md`. `tests/paint/photoshop_tests.cpp` holds them to it.

- `./check.sh`: 328 test cases with GCC, Clang and the sanitizers. The recorded strokes are new, and the same with both compilers.
- Strokes, shapes and fills look different from the old app on purpose. The rest has to be the same as before:
  `tools/compare.py --opened 0 400` runs scripts without painting on drawings of the old app. `tools/exchange.py out/compare/*`,
  `tools/rescue.py` and `tools/live.py` work as before.
- After the last change: 300 such scripts, none with a difference but rounding; the drawings of all of them opened by the other app
  without a difference; all rescue cases; `tools/live.py` on X11 and Wayland.
- Three reviews by agents that had not written the code. What they found and is not mended is listed under Open.
- `tools/speed.py 5`, C++, milliseconds a picture and the longest one: ink 0.06 and 0.6, airbrush 0.17 and 0.6, blend 500 px wide 0.58 and
  3.4, fast 2.41 and 3.8. All are within their goals. Other programs were running meanwhile.

## Clipped layers, selected areas and a quicker pen

What they do is in `README.md`, and how they differ from the old app in `NOTES.md`.

- `./check.sh`: 357 test cases with GCC, Clang and the sanitizers. The recorded strokes are the same as before, so running ahead to the hand
  leaves nothing behind.
- The window beside the exported picture, with clipped layers that multiply and are see-through: no pixel differs by more than 2 of 255.
- `tools/compare.py --opened 0 300`: all the same to the last bit. Its made-up hand now stays off the bar for areas, and it lets the notes
  differ that say why nothing could be taken up. `tools/rescue.py` has no differences, and `tools/live.py` tells the same on X11 and Wayland
  as before the change.
- From an event of the hand to the picture on a screen with 144 Hz, in sway without a monitor: 2.7 ms instead of 14.4 with 200 events a second,
  and 2.5 instead of 12.4 with 1000.
- Speed, before and now, milliseconds a picture: ink 0.06 and 0.08, airbrush 0.17 and 0.50. The airbrush is over its goal of 0.3, because the
  dabs on the way to the hand are laid again for each picture. With 500 px, 25 % smoothing and a very fast hand it takes 4.9 on average and
  7.1 at most, which is about what a screen with 144 Hz allows. The rest is as fast as before. An area or a clipped layer adds
  less than 0.1.

## A review of all the code

Four agents each read a part of `src/`, and three others the changes that came of it. Nothing was mended without a test or program that failed
before. How the app behaves differently is in `NOTES.md`.

- `./check.sh`: 392 test cases with GCC and Clang, and 391 with the sanitizers, which cannot run the one that takes memory away. That build is
  now made by Clang, with checks of the standard library and with new variables filled with a pattern.
- Once more with other checks: the debug containers of the standard library with both compilers, threads, and memory that was never written.
  The thread that makes the rescue copies was run beside painting, saving and loading, since no test in here does that.
- Damaged drawings, images, fonts and texts, made up by libFuzzer: 10.5 million, without a fault.
- `tools/compare.py --opened 0 300`: all the same to the last bit. `tools/exchange.py`: 4114 drawings, none with a difference.
  `tools/rescue.py` has no differences. `tools/live.py` tells the same as before the review.
- Speed, before and after, milliseconds a picture: airbrush 0.51 and 0.46, moving a piece 3.33 and 2.95, resizing it 3.90 and 3.49. The rest is
  as fast as before. A drawing of 511 tiles that has a rescue copy is saved in 45 ms instead of 467.

## The new name

- `./check.sh`: 395 test cases with GCC and Clang, and 394 with the sanitizers.
- `tools/compare.py --opened 0 300`, on drawings of the old app: all the same to the last bit.
- `tools/exchange.py` gives the old app its own name back at the beginning of each file: 3370 drawings, none with a difference.
- `tools/rescue.py` no longer lets one app bring back the copies of the other one, as each has a folder of its own: no differences.
- `tools/live.py` tells the same on X11 and Wayland as before.

## Open

- Exporting a picture of 13 million pixels holds the app up for 1.6 seconds.
- If the graphics driver has to start anew, the canvas is not sent to it again. There was no way to cause that here.
- On a locked layer with see-through paint, each further click with the fill changes a few pixels at the edges of lines again.
- A hard line ends up to 0.7 pixels short of the hand with a brush of 40 to 200 pixels, and up to 1 pixel with one of 500.
- With Shift, a pen that slips 4 pixels or more while it is still being pressed draws the straight line with the pressure so far.

What only a hand can try: see the end of NOTES.md.
