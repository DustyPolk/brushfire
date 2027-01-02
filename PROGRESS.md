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

## The brush suite

What it does is in `docs/brush-suite.md`, and how the rest of the app has changed with it is in `NOTES.md`. "The app before" is commit `bac67f5`.

- `./check.sh`: all 1018 test cases pass with GCC and with Clang, and all 1017 with the sanitizers. They pass at GitHub as well, where the C
  library is another one, and with GCC 12, which makes the AppImage.
- The first six brushes paint as they did, to the bit: 6000 made-up drawings with one to four strokes each, with shapes, locked layers and areas,
  also seen while they were drawn and after undoing all. They are the same with a C library that was built for newer processors, though its `hypot`
  has another last bit.
- The whole app beside the app before, by 160 scripts of `tools/compare.py`, with a driver that has neither the new keys and icons nor the new way
  to read the opacity slider: all drawings are the same. With the app as it is they differ where a script uses one of those, as that slider can
  give 1 % more now (`NOTES.md`, 19.5).
- `tools/live.py` tells the same on X11 and Wayland as the app before, but for the filters of the file picker. An idle window takes no time
  of the processor.
- The tests of the app pass with no time and with endless time to paint for each picture, so it does not matter how fast the computer is.
- `packaging/appimage.sh` works at GitHub, and the AppImage starts on Debian 12, Ubuntu 24.04 and Fedora.
- Two reviews by eight agents that had not written the code. What they proved with a program was mended, or is under "Known limits" in
  `docs/brush-suite.md`.
- Saving: stopped before each call of the system or let fail there (1620 ways), killed midway (4427 times), and done by two and three windows at
  once (10,200 made-up rounds). No brush was lost, and none was there twice.
- Damaged files: 385,000 altered files with brushes and 60,000 JPEG pictures. None ended the app, and the slowest took 0.9 s.
- 828 exported brushes came back the same. Brushes of Procreate were compared with the pictures that lie in their files: they are near, not equal.
- GCC and Clang paint the same pixels with all 102 brushes: 2754 strokes and 1836 shapes.
- A library that was saved before there was metal, stone and nature has these sets below its own, and what was pinned still is.
- With `quick on`, the script driver skips the pictures that nobody asked for. The drawing and the window at the end are the same without it, in 8
  made-up scripts with 15 brushes.
- The sets Metal, Stone and Nature came last, with light and shade. After them the test cases, the 6000 drawings, the pixels of both compilers,
  the speed and the old library were checked again. The 160 scripts, the reviews, and the checks of saving and of damaged files are older.

How long the engine works for a picture, in milliseconds, on 4 cores of a rented Xeon with 2.1 GHz. The hand goes 1500 px a second. Median of
5 runs that took turns, and the picture that one in a hundred is slower than:

| | App before | One in 100 | Now | One in 100 |
| --- | --- | --- | --- | --- |
| Ink, 8 px | 0.08 | 0.2 | 0.08 | 0.2 |
| Ink, 500 px | 0.56 | 1.2 | 0.30 | 0.7 |
| Pencil, 500 px | 2.34 | 3.8 | 0.93 | 2.0 |
| Marker, 500 px | 1.06 | 1.4 | 0.36 | 0.7 |
| Airbrush, 160 px | 0.65 | 1.1 | 0.49 | 0.9 |
| Airbrush, 500 px | 3.59 | 6.1 | 1.05 | 1.8 |
| Blend, 500 px | 1.34 | 3.4 | 1.21 | 3.1 |

On one core both are equally fast. What is gained comes from sharing large stamps out to the cores. The other brushes stay below 7 ms at their
largest size, but for Dry brush pen, which took 7.4 to 9.5 ms at 500 px. `build/release/pace` measures all of them.

The longest pause between two pictures of the real program, with Pooling watercolor, one of the slowest brushes, 500 px wide:

- 0.09 s while painting at a zoom of 6 %, and 0.05 s while a rectangle is pulled at 19 %;
- 0.07 s when a second shape comes right after a huge one at 11 %, and 0.06 s for Ctrl+Z after one.

With 120 brushes whose grains are 2048 px wide the window is there 0.4 s after the start. Without brushes of the user it takes 0.06 s.

## Painting only what changes

The engine painted the whole box around each change anew for every picture: with ink at 500 px 154,000 pixels, of which 9,500 came out different.
Now it knows which blocks of eight pixels have changed, and only those are painted. Work is shared out to the cores in bands of 32 rows, not in
whole tiles. Stamps leave out blocks that are as full as they can make them, and the empty corners of the picture of a tip. Of a tile that the
graphics card has already, only the part that changed goes there. "Before" is commit `c367701`.

- No pixel has changed: 612 strokes with all brushes, also while they were drawn and in the smaller copies, and 2000 made-up drawings. Eight
  pictures of the window, in two zooms and after undoing, are the same as well.
- `./check.sh`: 1021 test cases with GCC and Clang, and 1020 with the sanitizers.
- An ink stroke of two seconds at 2560x1440 sends 10 MB of tiles to the graphics card instead of 72.
- The graphics card itself was not measured, as there was none. The canvas in sight is still put together from all layers for each picture.

`pace`, in milliseconds, on 4 cores of a rented Xeon. Median of 5 runs that took turns, and the picture that one in fifty is slower than:

| | Before | Now | One in 50, before | Now |
| --- | --- | --- | --- | --- |
| All 102 brushes in both sizes, added up | 131 | 79 | 263 | 159 |
| Dry brush pen, 500 px | 6.21 | 4.92 | 8.6 | 7.1 |
| Wood plank, 300 px | 4.38 | 2.35 | 7.6 | 3.4 |
| Pooling watercolor, 500 px | 3.75 | 3.48 | 5.6 | 4.6 |
| Steady lettering, 500 px | 2.38 | 0.84 | 3.3 | 1.3 |
| Dusty pastel, 500 px | 1.86 | 0.48 | 2.4 | 1.1 |
| Blend, 500 px | 1.67 | 1.70 | 2.5 | 2.7 |

Some small brushes take 0.01 to 0.02 ms longer, for the bookkeeping. What is left is mostly the reading of pictures for stamps, and laying those
on the way to the hand again for each picture.

## Open

- Nobody has painted with these brushes with a real pen, or on a computer with a graphics card.
- The library was never tried on a network disk, nor with a clock that jumps.
- Exporting a picture of 13 million pixels holds the app up for 1.6 seconds.
- If the graphics driver has to start anew, the canvas is not sent to it again. There was no way to cause that here.
- On a locked layer with see-through paint, each further click with the fill changes a few pixels at the edges of lines again.
- A hard line ends up to 0.7 pixels short of the hand with a brush of 40 to 200 pixels, and up to 1 pixel with one of 500.
- With Shift, a pen that slips 4 pixels or more while it is still being pressed draws the straight line with the pressure so far.

What only a hand can try: see the end of NOTES.md.
