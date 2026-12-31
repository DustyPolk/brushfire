# Notes

Decisions, and places where the specification was unclear or differs from the old app, which was called Bloodraw and written in Blood. Numbers
are sections of the specification, `docs/spec.md`.

## The new name

- **14.1, files.** A drawing begins with `BRUSHFIR` instead of `BLOODRAW`, and its name ends with `.brushfire`. The rest is the same, so
  drawings of the old app open. The old app does not open new ones. A drawing keeps the name of its file when it is saved again.
- **16.1, copies** of what is not saved are in a folder named `brushfire`. Those of the old app are not looked for.

## Decisions

- **2, libraries.** PlutoVG 1.3.3, stb_image 2.34, qoi.h and doctest 2.5.3 are copies in `third_party/`, so that a build needs no
  network. The versions are in `third_party/VERSIONS.md`.
- **3, borders.** Each module's tests link only what the module may use, and `tests/borders.sh` looks for includes that cross a border.
- **4, whole numbers.** `whole_number<Int>` cuts off, turns NaN into 0 and stops at the ends of the type, as the old app's
  conversions do.
- **5.5, 7.3 and 7.4, loops.** The loops over pixels go eight at a time with the vector types of GCC and Clang (`paint/eight.hpp`),
  because the compilers did not do that by themselves: the largest value of a row stops them without `-ffast-math`. The same loops,
  written plainly for one pixel at a time, are in `tests/paint/port.hpp`, and `loop_tests` checks that both give the same bits.
- **7.5, constructor.** `Stroke` only paints its first dab or line in `touch_down()`, as 8.6 asks for.
- **8.1, `Drawing`.** The fields can only be read from outside. The stroke is held by a pointer, since it refers to a sheet.
- **12.3, the first pull at a piece.** What a tile held before is taken over instead of copied, and a tile that is left empty is not copied
  either. The results are the same; the first picture takes 8 ms instead of 14 with a piece of 2000×2000.
- **14.2, saving.** The new file is written beside the old one as `.brushfire-PID-N`, and renamed. For exports the disk is not waited for,
  as in the old app.
- **14.5, PPM.** Read by a port of the old app's reader instead of stb_image, which makes white darker in files whose largest value is
  not 255 (252 instead of 255 at 100, 238 at 15).
- **14.5, GIF.** Pictures smaller than their canvas were compared with the old app and are the same.
- **17.2, colors on boards.** PlutoVG keeps red and blue the other way round than the textures, so it is given swapped colors. Translucent
  ones may differ by 1 of 255 from the old app.
- **17.3, font.** Letters come from a port of the old app's own font reader. The one inside PlutoVG does not check the bounds of the file.
- **17.3, text that is not UTF-8** is shown with a box or question mark for each wrong byte (U+FFFD).
- **16.5, a copy's file.** As in the old app, a path at the end of a copy that is not UTF-8 is dropped. The drawing then comes back without
  a file.
- **16, tests.** `Rescue` can be told where the system lists its processes, so that its tests can make up some. The test of the long pause after
  a big copy is one of its own, with a copy that is really big.
- **19 and 21, tests.** The 18 tests of `app_tests` that need a pen, fingers or SDL's key events are in `tests/shell/input_tests.cpp`. `Input`
  reads SDL's event structures but calls none of its functions. `App` and its tests build without SDL.
- **19.10, another drawing.** `show` also drops a lasso that is being drawn. The old app would leave its line on the screen.
- **22.3, the picker** is ended by SIGKILL, as in the old app, so the app never waits for it. A folder that it is to begin in gets a blank
  behind it, or zenity 4 would begin in the one above.
- **22.5, links.** The bytes of a decoded path are kept as they are, so names that are not UTF-8 can be opened too.
- **Sanitizers.** On Wayland, the leak sanitizer reports 112 bytes from the graphics driver, below SDL's calls. They are the same after every
  run. On X11 there are none.
- **Tools.** `tools/brushfire_files.py` reads drawings and PNG files without any code of the app, for comparisons. `repack`, `pixels` and
  `fuzz` are small programs for tests; the app does not need them.
- **17.3, the font.** Before all others, the app looks for one in `../share/brushfire/` beside its own folder. Only the AppImage has one there,
  so that it needs none on the computer.

## The brushes are not those of the old app

They were, up to commit `1298a47`. Since then they work like the ones of Photoshop, because the user asked for that. `docs/brushes.md` says
how, and takes the place of section 7 of the specification. What follows from it elsewhere:

- **Strokes and shapes** have other pixels, so the hashes of 24.2 for them no longer hold. The numbers in `stroke_tests`, `live_tests`,
  `fill_tests` and `lift_tests` are now those of this app. They only tell when something changes by accident.
- **11.5, fill.** The edge of a hard line now fades over about 3 pixels instead of 1. So paint goes 3 pixels under a line instead of 2, or
  clearing a place would leave a faint rim. Where the clicked pixel has the color of the paint already, only the same color counts as the
  same place, not one that differs by up to 32. In the old app a second click paints over an outline that looks much like the paint.
- **18.1, panels.** The Brush panel has a row more, for hardness and flow. In a window 800 high, the Layers panel shows 3 layers before it
  scrolls instead of 4.
- **19.7, keys.** Shift with `[` and `]` changes the hardness, as in Photoshop. The smoothing went to Alt with `[` and `]`.
- **21.2, pens.** Ink without pressure is a hair now, no longer a quarter of its width. So a pen that never tells a pressure is taken for one
  that cannot, and presses fully.
- **Drawings** are the same kind of file as before.
- **Comparisons.** Scripts that paint or click on panels cannot come out the same any more. `tools/compare.py --opened` compares the rest.

## Clipped layers, selected areas and a quicker pen

The old app has none of these. They work much like in Procreate, because the user asked for that.

- **14.1, files.** A clipped layer has flag 8, and a drawing with one is written as version 5. Without a clipped layer a drawing is written
  as before.
- **Clipping** is only about how layers are shown. A clipped layer keeps all of its paint. A group is put together first: what is clipped goes
  atop its base, by its own opacity and way of mixing, and then the group goes on the rest with those of the base. If the base is hidden, all of
  the group is.
- **Merging down** is not offered where it would change the picture: a base with layers clipped to it into the one below, or a layer that is
  not clipped into one that is.
- **A selected area** is kept as the lines that were drawn around it, not as pixels, so it can be as large as it likes. It is no part of the
  drawing: it is not saved, and there is no way back to an earlier one. It holds for all layers.
- **An area and a piece.** `M` still takes up what is inside of the line. Taking a brush sets that down first, and in the old app only the
  next stroke does. If it was not moved, the area stays.
- **An area can be selected where nothing is**, or on a locked layer. The old app says that there is nothing in there.
- **19.7, keys.** `J`, `Shift+M`, `Ctrl+D` and `Ctrl+I` are new. While areas are selected, Alt takes away from the area and does not pick a
  color; the switch of the pen and `I` still do.
- **11.5, fill.** The edge of the area closes a place off like a line, so an empty area can be filled.
- **18.1, panels.** The buttons of the Layers panel take two rows. In a window 800 high it shows 2 layers before it scrolls.
- **21, pictures.** On Wayland the app no longer waits for the screen after each picture, since that made a line up to two pictures old. It
  counts the time itself, and draws at most about two pictures for each one of the screen. On X11 it waits as before.

## A library of brushes

The old app has its six brushes and no others. `docs/brush-suite.md` says how the library and the studio work. What follows from the library
elsewhere:

- **8.6, shapes.** A large one is laid in portions over several pictures, and seen as it was until then. While the hand pulls it, one that was
  begun is brought to its end first. A click or a key that comes after it waits for its end, and pictures go on meanwhile.
- **18.1 and 19.2, panels.** The Brush panel has a row for each pinned brush, and one more for a brush in the hand that is not pinned. When it
  gets higher, the panels below make room, also those that the user has put there, and the Layers panel can do with one row. The room for the
  brush that is not pinned stays until the library closes, so that nothing jumps about. While the library is open, no panel goes to a new
  column, because the library would cover it. The library and the report are above the other panels and below the bar.
- **18.1 and 18.3, icons.** The title of the Brush panel has four, for the library, the studio, erasing and blending, and the first row of the panel
  says what the one under the pointer does. The Color panel has the pair of the two colors in the corner that the wheel leaves free. The slider
  that was called `Smooth` is `Smoothing`, as in the studio.
- **18.2, notes.** One that is too wide for the window is broken into lines, and it is above the buttons of the library if that is in its way.
- **18.4, strokes** of brushes are painted at the scale of the window, some milliseconds for each picture, and only those that are in sight. So the
  first picture of the window can be without some of them.
- **19.5, the opacity slider** goes from the least opacity of the brush to its largest, as a brush can have limits. For the first six that is from
  1 % to 100 %, and in the old app it was from 0. So the same click can give 1 % more.
- **19.7, keys.** `1` to `9` take the pinned brushes, and `Shift+B`, `Ctrl+B`, `Shift+E`, `U` and `X` are new. Escape closes the report first and the
  library last, unless the pointer is on it. Tab closes both and does not open them. Enter on the number pad does what the other one does.
- **19.7, typing.** Only Enter, Tab and Escape end it, and all other keys are for the line. With Ctrl, Backspace, Delete, Left and Right go word
  by word, `Ctrl+V` puts in the text of the clipboard, and what a line does not know does nothing. In the old app such a key ends the typing and is
  carried out: a word could not be taken out with `Ctrl+Backspace`, and `Ctrl+Z` undid the last stroke.
- **21.4, dropped files.** Those with brushes come in wherever they are dropped, and pictures become brushes on the library.
- **22.1, the start.** More than one file can be given: brushes, and one drawing. A library with many large pictures takes a second or more to
  open. The window is there meanwhile and says so, and what the user does waits until the brushes are there.
- **22.1, the end.** The window closes once the brushes are saved, and asks if they cannot be. If the session ends, the copy of the drawing is made
  first and the brushes are saved after that, since many of them take a while. What cannot be saved then is told on the error output.
- **22.2, the loop.** Before each picture it looks whether the brushes have to be saved, or were changed by another window of the app. It takes
  events for at most 30 ms, and what is left of them waits for the next picture. So the window stays alive with a brush that is slower than the hand.
- **22.2, times.** On X11 SDL tells when it read an event, not when that happened. After a picture that took long, the hand would seem to have
  jumped, and a line that is steadied would cut its corners. So `spread` in `input` spreads what SDL read all at once evenly over the time since it
  was asked before. Wayland tells the times, but by a clock that is kept right over the network, and the one of SDL is not. After hours the times
  can be behind that by so much that a line gets corners. So `mend_times` in `main` adds what they are behind.
- **22.3, the picker.** Its filters also have the endings in capitals, as other programs write them. More than one file with brushes can be picked.

## Better than the old app, as the specification asks

- **14.2.** Saving keeps the access rights of a file, and its owner where that is allowed. The old app makes a new file with the usual rights.
- **14.2.** Saving through a link changes the file behind it. The old app replaces the link by a file.
- **19.6.** A wheel that is only pushed to its side changes nothing on a slider. The old app makes the brush smaller by 1.
- **14.3, names.** An image is called like its file, whose name may be any bytes. The specification calls a drawing with such a name damaged,
  so an app that saved one could never open it again. Here wrong bytes are written and read as U+FFFD.
- **14.3, places.** A camera or an image that is more than 1e10 places away, which is as far as the app itself goes, comes back to that.
  A camera at 1e300 made the first click never end.
- **14, limits.** Only regular files are read, and none that is larger than the memory of the computer. A drawing that would unpack to more than
  that is refused before it does. Images have no side over 2^24 pixels, since stb_image could not read the PNG again that is kept of them.
- **14.2, a full disk.** What closing a new file tells counts as well, before it takes the place of the old one.
- **8.3, a change that comes to nothing.** A slider that is moved and put back takes away neither what was undone nor the oldest steps. The
  specification clears both as soon as the slider moves. It is no step either if another slider is moved next without letting go, as with the
  wheel. The specification keeps an empty step then, and one test of the old app expects that.
- **12, a piece stops growing** where it would have more pixels than can be taken up at once, 64 million. Zoomed out, one pull at a corner
  could fill the memory of the computer.
- **19, leaving.** After "Save" on the way out the app ends at once, and not with the next move of the hand.
- **19, two wishes at once.** What a key asks for, like saving, is done before the next event is looked at. When two came between two pictures,
  the first one was lost.
- **19.4, letting go.** Only the button that took hold of something lets go of it. A click with another one ended a pull or a stroke.
- **10.4, the ellipse that fits best** is none if it is over twice as long as the line reaches. A nearly straight line could become a huge one.
- **7.4, blending on a locked layer.** Where a pixel has no paint to speak of, its color stays as it was, and is not made up from almost
  nothing. A stroke that begins on paint takes that up at once, also where the tile was looked at before.
- **13, long images.** One with a side that the graphics card cannot take is shown from a smaller copy. It was not shown at all, without a word.
  The canvas does the same in a very wide window.
- **14.2, saving is quicker.** Tiles that were packed for the rescue copy already are not packed again.

## Where the specification was unclear or wrong

- **14.5, JPEG.** The decoders differ: with stb_image some pixels are up to 4 of 255 levels away from the old app's. Drawings keep the
  JPEG file itself, so files stay the same; only the pixels on the screen and in exports differ by that much.
- **14.3.** The compressed bytes of a tile are not those of the old app, as the zstd versions differ. Unpacked they are equal.
- **25, step 9.** It asks for all `app` tests "without SDL", but 18 of them feed SDL events to `Input` (section 21, step 10). They were done
  with step 9, in a module of their own.
- **24.2 and 26, math functions.** Section 26 says that the numbers were made with glibc. The old app does not use glibc for `sin`, `cos`
  and the like: Blood brings its own (its driver imports none), and for 1 to 7 of 100 numbers the last bit is another one. All hashes of 24
  come out equal all the same. In 2 of 500 made-up scripts the last digit of the camera or of an image's place
  differs, after the view was turned. `tools/compare.py` counts these as "rounding" and allows, as section 26 does, 1 of 255 in a pixel.
- **14.5, JPEG again.** A color picked from a JPEG image can differ by a level or two, and so does what is then painted with it.
- **1.4, the goals.** The table does not say which strokes and pulls were measured, so `tools/speed.py` has cases of its own and measures the
  old app beside this one. The old app misses some of its own goals in them.
- **14.5, JPEG in the comparisons.** The made-up scripts use PNG and BMP images only, because of the JPEG decoders. `references.txt` has a JPEG.

## Only a hand can try these

No tablet, pen or touch screen was there, and every pen event in the tests was made up by a program:

- a real tablet on Wayland and on X11: pressure, the eraser end, the two switches, and a pen that leaves and comes back;
- tilt: the side of the pencil. On X11, whether 64 is the right factor (section 26);
- whether the line keeps up with a real pen, and whether its end is calm while it runs ahead;
- how the brushes feel: pressure, smoothing, the airbrush, and the blending brush. The numbers come from measurements of Photoshop that others
  made (`docs/brushes.md`), not from Photoshop beside this app;
- the brushes of the library: how they follow the pressure, the lean and the twist of a pen, and how near the ones of other programs come to what
  they are there;
- a touch screen: painting with a finger until a pen was seen, and moving the canvas with a finger after that;
- a screen with another scale, and moving the window from one screen to another;
- pasting from the browser and the file manager in daily use. The tests used GTK and `wl-copy` in their place;
- logging out with an unsaved drawing. The tests sent the signals that come with it.
