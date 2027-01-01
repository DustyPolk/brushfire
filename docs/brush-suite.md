# The brush suite

Brushfire had six tools. With the suite the user has as many brushes as they like: a library to keep them in, a studio to make them in, and
files to share them. This says what a brush is made of, what each setting does to the pixels, how the engine goes about it, what the
files hold, and what the library and the studio do. `docs/brushes.md` still says how the round tip and the six first brushes work.

The studio of Procreate is the model, because it is the one that most makers of brushes know. Its handbook describes the settings but gives no
formulas, so the formulas here are ours. Nothing was taken from the program itself: no code, no pictures, no brushes, and nothing that anybody
found out by taking it apart.

## What it has to do

1. With only a mouse, somebody opens the library, makes a brush, picks a tip and a grain, changes any setting and sees the strokes on the pad
   change at once, saves, paints, closes the app, opens it again and finds the brush as it was.
2. Files of Procreate (`.brush`, `.brushset`), Photoshop (`.abr`) and GIMP (`.gbr`, `.gih`) come in, and what could not be taken over is said.
   A damaged file is refused with a reason and never brings the app down.
3. The six first brushes paint the same pixels as before, to the bit.
4. A stroke is the same whether it was painted ahead of the hand or not, however the reports of the hand were split up, and with GCC and Clang.
5. A brush of 500 px paints within the time of a picture (7 ms at 144 Hz) as far as its settings allow. `PROGRESS.md` has the times that were
   measured.

## What a brush is

A **recipe** (`paint/recipe.hpp`) is all that the maker of a brush decides: some numbers, two pictures (tip and grain), a bent line for the
pressure, and perhaps a second recipe. It never changes once it is made. Whoever changes a setting makes another one. So strokes, previews and
the library can all hold on to the same one, and undoing in the studio is going back to an older one.

A **brush** (`paint/brush.hpp`) is a recipe in the hand of the user: together with how the sliders for size, opacity, smoothing, hardness and
flow stand.

A new recipe is a plain round brush, and in it every setting that is not one of the sliders does nothing. That is a rule: a file leaves out what
is not set, and a brush pays only for what it uses. A brush that somebody makes in the studio, or from a picture, begins the same way, but with the
pressure of a mouse made up from its speed. That also does nothing until a setting goes by the pressure.

All settings that are numbers are in one table (`settings()`). It has the key that files use, the name, a sentence that says what it does, the
limits, and why it does nothing in a brush that is like this one. The studio draws its sliders from the table, files are read and written by it,
and tests go through it. A new setting is a member of the recipe, a row in the table, and a formula in the engine.

## What the settings do

Each place on the way of the hand gives these numbers:

| | |
| --- | --- |
| `p` | pressure from 0 to 1, bent by the line of the brush. A mouse has 1, or what is made up from its speed, see "Steadiness" |
| `lean` | the tilt from 0 to 1: `smoothstep(tilt_from, tilt_from + 30°, tilt)` |
| `v` | the speed from 0 to 1: `s / (s + 1.2)`, with `s` in pixels of the screen per millisecond |
| `way`, `left` | how far it is from the start of the stroke and from its end |
| `dir` | the direction of the stroke in turns: over the last 6 px of the screen or a tenth of the width, whichever is more, and at the start over the first ones. It is counted on when the stroke goes all the way round. A dot has 0 |
| `luck(X)` | chance, from 0 to 1, for this stamp and for thing X (`paint/chance.hpp`). `sway(X)` is the same from -1 to 1 |

Most influences go by one function. `k(a, x) = 1 - a (1 - x)` for `a` from 0 to 1: it takes all of `x` to keep the whole. For `a` below 0 it is
`k(-a, 1 - x)`: here `x` takes away.

**Stamps.** A stroke is a row of stamps, as before. For each one:

- width `W = min(size · k(pressure_size, p) · (1 + tilt_size · lean), 500) · k(speed_size, 1 - v) · (1 - size_jitter · luck) · taper`
- opacity `o = k(pressure_opacity, p) · (1 - tilt_opacity · lean) · k(speed_opacity, 1 - v) · (1 - opacity_jitter · luck) · taper · fall off`.
  The opacity slider counts for the stroke as a whole, not for a stamp.
- flow `f = flow · k(pressure_flow, p)`
- bleed `gain = 1 / (1 - 0.95 min(pressure_bleed · p + tilt_bleed · lean, 1))`. The tip and its grain are made so much stronger, up to 1.
- angle in turns `angle / 360 + rotation · dir + (toward or twist, if turned_by says so) + angle_jitter · sway / 2`, and `luck` of the stroke if
  it is randomized. With `upright`, the turn of the canvas is taken out, and its mirror too.
- height of the tip `H = roundness · k(pressure_roundness, p) · k(tilt_roundness, 1 - lean) · (1 - roundness_jitter · luck)` and width
  `1 - width_jitter · luck`, both as parts of `W` and at least 0.03. What is thinner than a pixel is drawn as wide as one, and so much fainter
- a flip across and along for half of the stamps, if wanted

**Gaps.** The next stamp is `spacing · W' · (1 + 2 spacing_jitter · luck) · (1 + 3 speed_spacing · v)` further on. `W'` is how wide the brush is
there, measured along the stroke, so the gaps get narrower with a stroke that gets thinner. For a flat tip that is how wide its ellipse is along a
line through its middle. The chance of single stamps does not count, but for their angle.

- A gap is never below half a pixel. If the spacing asks for less, the gap is doubled until it is not, and then each stamp counts for so many
  more, so that the paint stays as dense. Where one stamp is enough, the gap is just half a pixel: with light glaze, and with a solid round tip
  at full flow. So it is with plain brushes whose spacing is 10 % or more, as the first ones always had it. For a brush that blends, and for a
  tip of a single pixel, the least gap is one pixel, and nothing is doubled.
- With a spacing of 25 % or less there is also a stamp at the very end, and a round, hard tip gets its gap halved as in `docs/brushes.md`, if its
  stamps are all alike: one on each place, none that differs by chance, and no gaps that go by the speed. Where it falls off or tapers in opacity,
  that goes on until a stamp is about a hundredth clearer than the one before, or there would be rings. With a wider spacing the user wants to see
  stamps, so nothing of this happens.

**Place.** A stamp lies `lateral_jitter · sway · W` beside the way and `linear_jitter · sway · W` along it, also by the width without the chance of
the stamp. `count` stamps lie on each place, of which `count_jitter` leaves out some: `max(1, round(count · (1 - count_jitter · luck)))` are left.

**Taper.** The ends are `taper_start` and `taper_end` widths long, by the slider for the size, and at most 1500 px each. If the stroke is shorter
than both together, both shrink so that they fit. So a short stroke is a leaf, and a dot is a whole stamp. With `x` from 0 at the very end to 1
where the taper stops, `q = x (2 - x)` and `e = (1 - tip) q + tip √q`, so the outline has no corner there. The width gets `1 - taper_size (1 - e)`,
and the opacity the same with `taper_opacity`. A stroke that is all taper has a whole stamp where it is widest, or a dot for which the hand slipped a
little would be two thin ends. A closed shape has no ends, so it does not taper.

**Fall off.** The opacity gets `max(0, 1 - way / (size · (0.5 + 60 (1 - fall_off)²)))`.

**Glaze.** How stamps add up. `t` is the tip at a pixel, times grain and bleed, and `c` how much the stroke covers there:

| | |
| --- | --- |
| light | `c = max(c, t f o)`: only the strongest stamp counts |
| uniform | `c += t f (o - c)` if `c < o`: never beyond the opacity. The six first brushes do this |
| intense | `c += t f o (1 - c)`: goes on up to full |
| heavy | the same twice: `v = t f o`, `c += (1 - (1 - v)²) (1 - c)` |
| uniform and intense blending | like the two above, but onto wet paint, see below |

**Grain.** A picture that repeats. One of its pixels is `G = grain_scale · (1 + grain_zoom (size / 256 - 1))` places wide. Brightness `b` and contrast `c`
make `g = clamp((m - 0.5) (1 + c) / (1.02 - c) + 0.5 + b)` of a pixel `m`, and `1 - m` takes its place if it is inverted.

- One that lies still is cut out of the stroke as a whole, once per picture. So it keeps its contrast however close the stamps are.
- One that moves is cut out of each stamp. With `movement` at 100 % it rolls along as if it lay still, at 0 one patch is dragged along into streaks.
  `grain_rotation` turns it with the direction. Depth goes by `grain_depth · k(…pressure, p) · k(…tilt, lean) · (1 - …jitter · luck)`, but not below
  `grain_depth_least` of it. Each stroke begins on another place of the grain. If that is turned off, a grain that rolls along is in the same places
  under all strokes, as if it lay still.

**Cuts.** How a grain `m` or a second brush `m` acts on `a`. The result is `a + (r - a) · depth`, within 0 and 1, except for the two that say so:

| | `r` | | `r` |
| --- | --- | --- | --- |
| multiply | `a m` | overlay | `a < ½ ? 2am : 1 - 2(1-a)(1-m)` |
| darken | `min(a, m)` | color dodge | `a / (1 - m)` |
| color burn | `1 - (1 - a) / m` | lighten | `max(a, m)` |
| linear burn | `a + m - 1` | screen | `a + m - a m` |
| subtract | `a - m` | difference | `abs(a - m)` |
| hard mix | `a + m ≥ 1`, within ⅛ | divide | `a / m` |
| height | `(a - d (1 - m)) / (1 - 0.9 d)`, with the depth `d` in it | normal | `m` |
| linear height | `q = a (1 + 11 d)`, `n = 1 - d (1 - m)`: `q < 1 ? q n : q - 1 + n` | | |

The right column can add paint, but never where the stroke has none: `r` counts `min(1, 8a)`. Whatever divides stays within 0 and 1 by itself, before
the depth counts, or a little depth would do as much as all of it.

**Light and shade.** A grain can shade the paint instead of cutting holes into it, and so can the picture of a tip. A number `m` of the picture makes
`s = (2m - 1) · light`, for a grain after brightness and contrast. Above 0 the paint goes `s` of the way to white, and below it `-s` of the way to
black, so a half leaves it as it is.

- A grain that lies still shades the stroke as a whole, before its edges are burnt. A grain that moves shades each stamp, and so does a tip. If both
  do, their `s` are added, and the sum stays between -1 and 1.
- The lowest quarter of the numbers `p` of a tip is the edge of the thing in the picture. From there on it is solid, and only its light changes:
  `solid = min(1, 4p)` and `m = (p - ¼) / ¾`. The tip covers `p + (solid - p) · min(1, 4 light)`, so with a quarter of the light all of the thing is
  solid. The smaller copies are made of `solid` and of `solid · m`. If they were made of `p`, a light thing would get a dark rim.
- Things like that get no weaker stamp at the end of the stroke, as they would be seen through.
- Who erases, blends or paints wet has no light and shade.

**Edges.** `e` is how deep a pixel is inside of the stroke, 0 where a stamp has no paint and 1 where that is farthest, and the deepest of all stamps
counts. Many tips fade out and have no outline. So a place with the paint `t` counts as `λ t` away from the end, with `λ` for the way from the middle
to where a quarter is left, and `e` is the shortest way to the end over any place `q`: `√(|p - q|² + (λ t(q))²)`. `S` is smoothstep. Wet edges leave
`c · S(0, 0.6 wet, e)`. Burnt edges lay the paint over itself in the burnt mode, by `burnt · (1 - S(0, 0.1 + 0.4 burnt, e))`.

**Threshold.** `clamp((c - level) · sharp + ½)`, where `sharp` is half as many as the soft edge of the tip has pixels, so that the cut has one smooth
pixel. A grain with softer edges makes it up to twice that.

**Order.** Wet edges, second brush, still grain, paper, threshold, opacity, the selected area, and last the blend mode over what was on the layer.

**Color.** For each stamp, or once for the stroke: hue `+ amount · sway / 2` turns, saturation `amount · luck` of the way to a chance one, `amount · luck`
of the way to white, black and the second color. By pressure and by tilt `x`: hue `+ amount · x`, saturation `· k(amount, x)`, brightness `|amount| · x`
of the way to white (above 0) or black, second color `amount · x` of the way (above 0) or `|amount| (1 - x)`. Hue and saturation are those of HSV.
The second color comes first, then hue, saturation, white, and black. A gray has no hue, so it stays gray.

**Second brush.** It has stamps, gaps, chance and grain of its own along the same way, and is `second_size` times as big. How much it covers is cut
out of the first one with `second_mode`. It has the hardness and the flow of its own recipe. Its colors, its edges, its paper and threshold do not
count. If its grain lies still, it does so under each of its stamps.

**Wet mix.** The two glazes that blend mix what they lay with what is on the canvas. Their stamps go one after the other: each first takes up some
of what it meets, and then lays its ink. The canvas under the stroke is `before · (1 - c) + S`. `S` is the color that the stroke has laid, times its
alpha, and that alpha. All colors here are times their alpha, so nothing gets dark or gray at the rim of paint.

The brush carries 16 colors `H` in a row across the stroke, as wide as its tip is there, and between them it goes evenly. When the hand goes back,
the row does not turn over. There is one alpha with each color, `H_a`. `fade(x) = (1 + x / 64)^-64` is nearly `e^-x`, and `step` is how far the tip
went for this stamp, as a part of its width.

- *Taking up.* `K` is the mean of the canvas along a sixteenth, where the tip has paint and no stamp before this one has been. `m` is how much of
  the way there it meets like that, at most 1, on the half of the sixteenth where that is more. Then `H += (K - H) · m · (1 - pulled)` with
  `pulled = fade(step (1 - 0.95 pull))`. If it carries less paint than it meets, it also takes up what it lacks, and gives nothing for that:
  `H += K · m · (pulled - fade(2 step)) · (1 - H_a / K_a)`. So a brush with nothing on it is nearly full after one and a half widths, and from then
  on it hardly matters where it was set down. The first stamp takes on all of `K`.
- *Ink.* `fresh = fade((way (1 - charge) / charge / (8 size))²) · (1 - water)`, so a brush with a charge of 100 % never runs out, and one with 0 has
  no paint. `ink = H + (own - H) · fresh`, where the pull stains the paint of the brush as well: `own = paint + 0.7 pull (H - H_a paint)`.
  `water = dilution + wetness_jitter · sway`, within 0 and 1, in patches: 5 across the stroke, and 1.5 along each width. As long as the
  brush has not moved, it lays only its own paint, times `fresh`. So a dot of a brush without paint changes nothing.
- *Laying.* Intense blending goes `v = t f o` of the way to the ink: `c += (1 - c) v`, `S += (ink - S) v`. Uniform blending goes with `v = t f`
  toward `o` of it, `c += (max(c, o) - c) v`, `S += (o · ink - S · o / max(c, o)) v`. So it never covers more than the opacity within a stroke.
- *Attack* below 100 % makes the flow weaker, by how long the tip is over a place: `1 - fade(0.7 attack / (1 - attack) · step)`. So the paint is as
  strong with any spacing. One more stamp at the end of the stroke does what is missing of a whole width there, so a dot is about as strong as a line.
- *Grade* takes `t`, with the grain, so much of the way to `t⁴` above 0, and to its fourth root below.
- *Blur* comes after the ink of a stamp, for the canvas as it is then. Each place goes `min(4 b, 1) · (1 - fade(4 step))` of the way to the mean of
  what is around it, as far as `max(b / 4, 1/16)` widths, with `b = blur (1 - blur_jitter · luck)`. That is done in a soft ellipse, which is
  larger than the tip by as much. Stamps closer than a fifth of the width take turns, and the last one makes the end as soft as the sides.
- *No rings.* Where the ink of a stamp is another one than that of the stamp before, its outline would show. So over the last gap at its end each
  stamp gets stronger from 0 to 1, by how much the ink has changed. With less attack that is so at its front, too. Stamps that are meant to be seen,
  because they are scattered or have gaps of more than a quarter of the width, do without it.

Then the stroke is laid over the canvas like any other. Edges, second brush, grain, paper, threshold, opacity and the selected area change `c`, and
the color stays `S / c`. A locked layer keeps its alpha. Blend modes do nothing in wet paint: the color that a stroke has from the canvas would count
twice, so a brush without paint would make a dark streak with "Multiply".

**Blending.** A brush that blends has no paint. It carries a square of the canvas along that is as large as its largest stamp, and rubs that into
what it passes. A plain round brush does it as before, see "Blending" in `docs/brushes.md`. That needs gaps of just 5 %, full flow, one stamp on each
place, and nothing that flattens the tip, changes its size, moves its stamps or cuts something away. Any other brush rubs with its own tip:

- `s` is the opacity slider times `o`. The round brush rubs that strongly with gaps of 5 % of the width, so for others it is
  `u = 1 - (1 - s)^(step / 0.05)`, with the `step` of wet paint. The slider does not count again for the stroke as a whole.
- Each pixel `P` of the canvas goes `v = t f u` of the way to `D`, the mean of what the brush carries on some places along its way: from half a gap
  before the pixel to half a gap behind it, about 2 px apart, and at most 33. The square jumps on by a whole gap with each stamp, so a single place
  would leave a copy of every edge in the square at each of them. The canvas under the stroke is as with wet paint, with `c += (1 - c) v` and
  `S += (D - S) v`.
- What the brush carries on the place of the pixel goes `u · max((1 - s) / s, 0.1)` of the way to what `P` was before. So for all that it lays it
  loses a part that does not depend on the gaps, and drags the paint about as far with any of them. As it always loses some, not even the strongest
  one drags the same paint for ever.
- The first stamp only takes up. Paint is taken up beside the selected area, too, and carried into it.
- If all stamps are alike and their gaps are not meant to be seen, up to 25 %, the gaps are at most 5 %, or their outlines would show in what they
  drag. Stamps that differ by chance keep their gaps. So chalk leaves a rough mix, and a dry brush leaves streaks.

Then it goes on as with wet paint. Colors, edges and blend modes do nothing here.

**Steadiness.** Smoothing is as it was before. Stabilization is the mean of where the hand was within a time of up to 0.6 s.
Motion filtering is a rope: the tip only follows once the hand has pulled it taut, up to 60 px of the screen, and expression lets it follow
earlier. Pressure smoothing gives the pressure a delay of up to 0.4 s. When the hand lets go, the line goes on to where it was.

**Mouse.** Whoever cannot tell a pressure presses fully, or with `mouse_pressure` `a` by `1 - a (1 - m)`. `m` heads for `2.5 / (2.5 + s)`, with the
speed `s` in pixels of the screen per millisecond, and goes `1 - e^(-d / 80)` of the way there while the hand goes `d` pixels. So a stroke does not
end in a blot when the hand slows down. It sets off with `m` at a half. As long as the hand is within 3 px of where it began, `m` is 1, so a dot is
as big as the brush.

## How a stroke is made

`Trail` turns reports of the hand into a smooth way. A `Walker` for each of the two brushes goes along it and decides on stamps. `lay_stamp`
turns them into planes of numbers per tile, and `finish` paints the tile from those and from what was on it before the stroke.

- A brush has only the planes that it needs: coverage; four for colors of its own; one for the rim; one for the second brush. A plain round brush
  uses the loops that were there before, so its pixels stay the same.
- Each picture is painted ahead to the hand, and that is taken back afterwards. All planes, the walker and what a brush carries take part in this.
  Only the plain round brush that blends does not do it. For the same reason it does not begin again when the pen is pressed harder.
- The window stays alive with a brush that is slower than the hand. Stamps are laid in portions that take about 10 ms, counted in pixels, so that
  they are the same each time. After 30 ms of moves there is a picture, and the rest of them waits. Then a line is only shown as far toward the
  hand as there is time for. A large shape is laid over several pictures, and seen as it was until it is done. A click or a key that comes after it waits
  for that. No pixel depends on this in the end.
- What depends on how the stroke goes on is not settled until it is known: the last taper, and the first stamps of a brush that tapers or follows a
  direction. Until then these stamps are laid anew with each picture in which something happens. So a long taper at the end costs time with a large
  brush. An airbrush that rests keeps the stamps of half a minute waiting for its taper, and settles older ones without it.
- Numbers of chance come from the stroke, the number of the stamp and what they are for. So a stamp keeps its jitter from one picture to the next.
  Those of a stroke come from when and where it began. A shape has its own as well, by when the hand went down for it, and keeps them while it is
  changed. One that `S` makes of a stroke keeps those of the stroke.
- Stamps are gathered and laid tile by tile. No tile needs another one, so they are shared out to the cores of the processor as soon as there is more
  to do than waking them takes. That cannot change a pixel.
- Wet paint and blending are not like that, as each stamp takes up what the one before has left, maybe on another tile. So these stamps are laid one
  by one, each on all of its tiles, and only the tiles of one large stamp are shared out. Such a brush always has planes for colors, and needs no
  other store of paint.
- The loops that lay stamps and paint pixels do with `+ - · ÷ √`, which give the same bits with every compiler and on every computer. Steadying
  the hand and finding the place of a stamp take `hypot`, `sin`, `exp` and the like of the system. Their last bit can differ from one system to the
  next, as that of `hypot` does where the C library was built for newer processors. So a stroke can in theory, too.
- A picture is read from smaller copies of itself, each half as big as the one before, from the smallest one that is not smaller than the stamp.
  Between four pixels it goes evenly, and from one copy to the next as well. If a stamp is flat, several places are read across it, and if it is
  only a few pixels large, places all over each pixel.

## Files

A `.firebrush` file is a ZIP file with `brushes.json` and gray PNG files in `pictures/`:

    {
      "brushfire": 1,
      "set": "Inks",
      "brushes": [
        {
          "name": "Dry ink", "maker": "", "note": "",
          "settings": {"spacing": 0.07, "glaze": "intense glaze", "sprays": false},
          "pressure": [[0, 0], [0.4, 0.7], [1, 1]],
          "tip": {"file": "pictures/0.png", "name": "Blot"},
          "grain": {"file": "pictures/1.png", "name": "Rough paper"},
          "second": {"settings": {}},
          "origin": {"name": "Dry ink", "settings": {}}
        }
      ]
    }

- `set` is only there for a set. `second` is written like a brush, but has no second one of its own. So is `origin`: what "Reset" leads back to,
  if that is not the same.
- A brush that is exported begins the way its sliders stand: they are written as its size, opacity, smoothing, hardness and flow.
- Settings are named by their keys, choices are words, and what is as in a new recipe is left out. What is missing is as in a new recipe, a key that
  this version does not know is passed over, and a number beyond its limits is taken to them.
- A file with a higher number after `brushfire` is refused, as it was made by a newer version.
- The pictures are packed in pieces of 256 KB, so that threads can share the work. The file does not depend on how many there are. Most grains are
  noise, in which a search for repetitions takes long and finds nothing. So only short searches are made, and the ZIP file does not try again.
- Of any file that comes in, a name is one line of at most 200 letters, and a note has at most 4000. The rest is cut off, and control characters
  become spaces. So whatever was read can be written, and read again.
- Limits for any file that comes in: 512 brushes, 2048 px a side for a picture (bigger ones are made smaller), 512 MB unpacked, 64 levels of JSON.
  In a file of ours the 512 MB are what its pictures take in the end. To get them at most 2 GB are unpacked: a small file can point to the same
  picture under thousands of names, and a small PNG file can go on for gigabytes behind its last row. So each picture is unpacked once, and only as
  far as it has rows.
  The tip of a brush of another program, or one from a picture, has at most 1024 px a side, as no stamp is wider than 500 px. In files of
  Procreate 512 MB may be unpacked, and what stays of the pictures may take 512 MB. In files of Photoshop only what stays counts, up to 256 MB, as each
  picture is made smaller before the next one is read. Brushes that would need more are left out, and this is told. A JPEG picture may go over its
  pixels 250 times. Most do it ten times, and ten more bytes in the file are enough for one more time.

The library is a folder, `brushfire/brushes/` in `$XDG_DATA_HOME` or `~/.local/share`. `library.json` has the sets, the order, the pinned and the last
brushes and how the sliders stand. Each brush that the user made or changed is a `.firebrush` file of its own, named by its id. The brushes that
come with the app are in the app, and are only written once they are changed. A file that `library.json` does not know, because somebody put it
there, comes into a set named "Found". Files are replaced in one step, so a crash leaves the old one or the new one. A file of
another kind, or with several brushes, is moved into `taken/` once its brushes have files of their own. A file is only written over or deleted if the
library has all that is in it, and if nobody else has changed it since. Any other one gets a new name that ends in `.kept` or `-kept.firebrush`.

Several windows of the app may save into the folder, one after the other. Before one of them writes `library.json`, it looks whether that is still the
one it knows. If not, it reads the folder and brings both together, by the ids of the sets and the brushes: what was changed in this window
counts, and all else is as the others have it. So all that is new in one of them is there, and what was removed in one is gone. A brush that was
removed in one and changed in another stays. One whose recipe was changed in both becomes two: the other one goes into "Found". Only the order of
a list, a name or a slider that both have changed is that of the window which saves last. The list is written before the files of the brushes. So
whoever reads the folder meanwhile knows already where the brushes will be. They keep their places in the list, also those that cannot be read.

## Brushes of other programs

They come in as near as the engine gets to how they painted there. The app tells what it had to leave out, and of which brushes. What it does without
a word is in the list below the table.

| | What is read | What is left out |
| --- | --- | --- |
| Procreate: `.brush`, `.brushset` | tip, grain, second brush, stroke, stabilization, taper, rendering, wet mix, color, dynamics, and pen | 3D materials, blending by luminance, painting behind what is there, hard pixels, a softer edge by tilt, what the twist of a pen does beside turning the tip, and what pressure or tilt do to settings that go by neither here. Several curves for the pressure become one |
| Photoshop: `.abr` of versions 1, 2, and 6 to 10 | tip, shape dynamics, scattering, texture, second brush, color dynamics, transfer, the pressure of a pose, noise, wet edges, build-up, smoothing, and the opacity, flow, and mode of the tool | tips with bristles, tips that wear down, tips with one bit to a pixel, the paint of the Mixer Brush, the stylus wheel, and the purity of colors |
| GIMP: `.gbr`, `.gih` | the first picture, its size, and the spacing | the other pictures, and colors |

- Procreate says nowhere what its numbers mean. So they were measured on the pictures of a stroke that lie in such files. It is always the same
  stroke: the brush is as wide as the file says, and the pressure rises from a tenth to all of it in the middle and falls again. ProCraft writes such
  files too, but paints otherwise with some of the same numbers, so its files are told apart.
- Some brushes of Procreate only name a picture that the program has itself. One of ours stands in for it, chosen by a word in the name, such as
  "charcoal". That is told.
- A brush of Procreate begins with at most 120 px and at least 10 % opacity, however its sliders were left. The limits of the sliders stay.
- A taper of Procreate is a part of the whole stroke. Here it gets as long as it is there in a stroke of 500 px.
- The attack of Procreate is not read, because a brush without any covers there like one with all of it here.
- Whatever goes by the pressure gets the pressure of a mouse from its speed.
- A brush that is in a Photoshop file twice comes in once.
- Wet edges and noise of Photoshop are near, and not the same.

A picture becomes a brush with that tip. If some of it can be seen through, its alpha is the tip. Otherwise the tip is what differs from the ground
around it, so a dark blot on white paper does as well as a white one on black. In a grain, bright places let the paint through.

## The library and the studio

The **Brush panel** keeps its place and its look. Its rows are the pinned brushes, at first the six that were there before, on the keys 1 to 9. So
nine can be pinned. A brush that is not pinned gets a row of its own while it is in the hand. Two new icons in its title open the library and the
studio.

Two more, on the other side of the title, make the brush in the hand **erase** (Shift+E) or **blend** (U) with its own tip, grain and size. One
of them can be on. It is a state of the app and not of the brush: the library stays as it is, and it ends when another brush is taken, a color
is chosen or the studio is opened. The title says so meanwhile. A brush that erases or blends by itself has that icon dimmed. E takes the brush that
erased last, or the first one of the library that does, and leads back to the brush before it.

The sliders below the rows set the hardness and the flow of the brush in the hand. If it has no such thing, the slider is dimmed: a tip that is a
picture has no hardness, and a plain round brush that blends has no flow.

The Color panel has a **second color**, which brushes can vary toward. A small pair of swatches in its corner shows both, the first one in front.
A click on it or `X` swaps them. Everything else on the panel, the dropper and fill take the first one. The second one begins as white.

The **library** is a large panel beside it. The sets are on the left, with "Pinned" and "Recent" on top, and the brushes of the chosen one on the right,
each with its name and a stroke that the engine painted. "Recent" has the last eight that painted. A click takes a brush, a double click opens it in the
studio, and dragging puts it elsewhere or into another set. The line at the foot shows the note of the brush under the pointer, if it has one. There are
a search field, and buttons for a new brush, a new set, import, export, a copy, and delete. What was deleted last can be brought back until the app is
closed, and so can every brush that came with the app at any time. A set with more than 512 brushes cannot be exported, as no file has more.

Files come in with the Import button, from the command line, or by dropping them on the window. A picture (PNG, JPEG, WebP, BMP, or GIF) that is
dropped on the library becomes a brush, and one that is dropped on the studio becomes the tip or the grain there. Files are read beside the app, so
painting goes on, and a note says so if it takes longer than a moment. Then the brushes of all files that were picked together come in at once, but never in the middle of a
line, a name or a question. Files that are picked meanwhile wait for their turn. If the app is closed before, nothing comes in. Brushes are exported
beside the app as well, as they were when that was asked for. If the app is closed before their file is there, it ends once the file is written.

A set becomes a new set above the others, named after what is in the file or after the file. A brush that comes alone goes into the set that is open,
or else into one named "Imported", and into the hand. One thing that could not be taken over is told in a note, and more of them in a list that stays
until it is closed.

A library with many large pictures takes a second or more to open. The window is there meanwhile and says so. What the user does waits, and is done
once the brushes are there.

The library is saved a second after the last change, when the user goes to another window, and when the app ends. Two windows of the app have the
same brushes: whoever comes back to one finds what was done in the other. While the studio is open, something is typed or the hand is down, that
waits.

What cannot be saved is told, and tried again every 20 seconds. That is the same if the folder could not be read at the start: nothing is written
over, and once it can be read, both come together. One brush that cannot be written does not keep the others from it, and is told by its name. When
the window is closed, it waits until the brushes are saved, and says so if that takes longer than a moment. If they cannot be saved, it asks
whether to try again, to close anyway, or to stay.

The **studio** takes up the whole window. On the left are the sections, in the middle the settings of one, and the rest is a pad to paint on. The pad
is a drawing of its own, so nothing happens to the real one. Its strokes are kept as the hand made them and painted again with every change, and at
first there are some on it already, drawn with rising and falling pressure. So somebody with a mouse sees what a pen would do. Below the
settings a line says what the one under the pointer does, and why it does nothing if that is so: because of what the brush is like, because the
hand holds a mouse, which cannot tilt and may have no pressure, or because the color is a gray, which has no hue. Numbers can be typed. A double click
takes a setting back to what a new brush has. The wheel scrolls the settings, and with Ctrl it moves the slider under the pointer. Changes can be
undone. Tips and grains come from a list that is built in, from a picture file, or from what is drawn on the canvas.

A brush that erases, blends, paints wet or has a blend mode finds bands of color on the pad, as nothing could be seen of it on empty paper. Sliders
below the pad set the size, the opacity, and how hard the mouse presses there. The paper can be dark. As long as the button "Before" is held, the
strokes are those of the brush as it was when the studio was opened.

A second brush begins as a round one or as any brush of the library. Two buttons lead from the settings of one to those of the other, and only what
counts for a second brush is shown for it.

Its keys are Ctrl+Z and Ctrl+Shift+Z to undo and redo, [ and ] for the size, + and - to zoom the pad, and Ctrl+0 for 100 %. With Space held, the hand
moves the pad. Escape closes the list that is open, or else the studio. While something is typed, all keys but Enter, Tab and Escape are for that.

"Done" saves the brush the way it was on the pad, and leaves it in the hand. "Save as new" puts it beside the one that it was made from, which
stays as it was. If their settings differ, the new one gets no note, as that is about the other one. "Reset" sets all settings back to how the brush
came. Its name stays, and so do the size and the opacity that the user paints with. Cancel and Escape ask first if something was changed.

If the session ends in the middle of it, what was made of the brush is kept as a new one. If the app is killed, it comes back at the next start, into
the set "Found", as it was at most ten seconds before.

A mouse has no pressure. A brush can have it made up from the speed: slow is firm and fast is light, with a soft start. The brushes of the app that go
by pressure do that, but for the six first ones, so that a mouse paints with them as it did. Brushes of other programs that go by pressure do it
too, and so does every new brush.

## What comes with the app

102 brushes in eleven sets: Basics (the six), Inking, Sketching, Painting, Wet, Airbrushes, Textures, Metal, Stone, Nature and Effects. Their tips
and grains are made by formulas of our own when they are first asked for, so there is no picture whose license could be in doubt.

The brushes for metal, stone and nature have light and shade in them, and so do three of the textures. One color is enough for them. A medium one looks
best, as a very dark or very light one leaves no room for either the shade or the light. In the library they are shown in gray for the same reason,
with a grain that is smaller than on the canvas.

![The brushes for metal, stone and nature, and three of the textures, each painted with one or two colors](materials.webp)

## Known limits

- Wet paint and blending go stamp by stamp, so they are the slowest. If such a brush cannot keep up with the hand, its stroke trails behind and is
  there a moment after the hand has let go. That happens far zoomed out, where a large brush covers a lot of the canvas.
- Far zoomed out, a stroke of any large brush with a picture takes a lot of memory while it is painted. One of four seconds at a zoom of 5 % took 3.9 GB
  with Loose rocks at 400 px, 2.6 GB with Chain at 400 px, and over 2 GB with wet paint at 500 px.
- A straight line with Shift is laid all at once. With one of the slowest brushes, 500 px wide, that holds the window up for up to 0.2 s at 100 %. Far
  zoomed out it takes one second across a small window, and two and a half across one of 2560x1440.
- Whoever comes back to a window after another one has taken in dozens of brushes with large pictures waits for up to a second until they are read.
- The pictures of a set are made when it is opened for the first time after the start. That holds the window up for up to 0.3 s.
- At 500 px a round tip that blends leaves faint copies of edges, and the pictures of Broken color, Watercolor blots and Thrown paint can be seen to
  repeat.
- The stamps of Flat bristle, Fan brush, Stencil shade and Wood plank clump in turns that are tighter than the brush is wide.
- If a tip turns with the stroke and with the lean of the pen, the two turns add up.
- Steel pipe, Chain, Steel cable, Metal hose and Barbed wire turn with the stroke, and so does the light on them. It comes from above in a stroke that
  goes to the right, and from below in one that goes to the left.
- The rocks of Loose rocks are all made from one picture, turned, flattened and in many sizes.
- Erasing with a brush that has light and shade, like Chain, leaves a faint picture of it, as it erases less where the picture is dark.
- If S makes a rectangle of a stroke with Steel cable, two of its corners have a small stub.

## What is left out for now

- Settings that only a pen can use and that need one to be judged: gradation by tilt, size by twist, hover.
- Materials for painting on 3D models, and blending by luminance.
- The older taper of Procreate, and how its app-wide smoothing adds up with that of a brush.
- Libraries beside the one library. Sets do for now.
