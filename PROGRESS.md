# Progress

What is done, what was checked and how, and what is open. The steps are those of section 25 of
`/home/dustin/Projects/bloodraw/docs/cpp-spec.md`.

How to check everything: `./check.sh` (GCC, Clang, address and undefined behavior sanitizers), then beside the present app:
`tools/compare.py scripts/*.txt`, `tools/compare.py --random 0 400`, `tools/exchange.py out/compare/*`, `tools/rescue.py`, and
`tools/live.py x11` and `tools/live.py wayland`, once more with `--app reference/bloodraw-blood`. What these write goes to `out/`.
The present app itself is `reference/bloodraw-blood`, built like the driver from `bloodraw.main`.
The present app's script driver is `reference/drive-blood`, built with
`cd /home/dustin/Projects/bloodraw && blood build drive.main -o /home/dustin/Projects/bloodraw-cpp/reference/drive-blood`.

| Step | State | Checked |
| --- | --- | --- |
| 1 Project, numbers, tiles, camera | done | camera and sheet tests, the numbers of 24.1 for them |
| 2 Brushes and strokes | done | all 15 stroke hashes of 24.2 and the numbers of 24.1, with GCC, Clang and the sanitizers |
| 3 Layers and undo | done | `paint_tests` (33) and `layer_tests` (20 of 21; the one with a shape comes with step 5) |
| 4 File format | done | `format_tests`, `image_tests`; the two smallest files byte for byte; the tour drawing and one with four images went through both apps, both ways, with the same pixels; 26 images of all kinds compared with the present app (only JPEG differs, see NOTES.md); 810,000 damaged files opened under the sanitizers without a fault |
| 5 Shapes | done | `shape_tests`, `live_tests` and the last of `layer_tests`; the `Shape::meant` and `Pose` numbers of 24.1 to the last digit; ellipse, curve and rectangle hashes of 24.2 |
| 6 Fill and pieces | done | `fill_tests`, `lift_tests`, and `smear_tests` for the blending brush of step 2; D and turned D of 24.2 |
| 7 References, export | done | `reference_tests`, all 16 `files_tests` (in `format_tests` and `picture_tests`); the tour drawing exported by `repack` has the pixels of the present app's `tour.png` |
| 8 Colors, icons, boards, panels | done | `look_tests`; all panels, the question and a note beside screenshots of the present app at scale 1, 1.5 and 2 with `tools/shots.py`: no block of 8×8 pixels differs by more than 3.5 of 255 on average, and by eye they are the same |
| 9 App state | done | `app_tests`, `layers_tests`, `refs_tests`, and `input_tests` for the tests that come from SDL events: all 91 names of 24.4, and 2 more. `app.cpp` and `hand.cpp` were read against `app.blood` line by line |
| 10 Window and script driver | done | the tour of 24.3: all four hashes, and the window beside the present app's; seven more scripts in `scripts/` (undo, layers, references, smoothing, zoom, shapes, files) and 940 made-up ones with `tools/compare.py` for the GCC build, 120 for Clang, 80 with the sanitizers and 16 with SDL's software renderer: no difference but rounding (NOTES.md, 26); 288 drawings opened by the other app with `tools/exchange.py`, none with a difference |
| 11 Main loop, picker, clipboard, rescue | done | all 15 `rescue_tests`; `tools/rescue.py`: crash (`die`), end of the session (`leave`), a drawing with a file, a tried and a damaged copy, with all four pairs of the two apps; `tools/live.py`: the real program in Xvfb and in sway without a monitor, with clicks, keys, a stand-in for `zenity`, images and links pasted from GTK and `wl-copy`, SIGKILL, SIGHUP and SIGTERM: the same lines as from the present app; the real `zenity` opened in Xvfb and was ended by Escape |
