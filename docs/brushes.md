# The round tip and the first six brushes

This is about the round tip, the six brushes that the app began with, and how a line follows the hand. All other settings of a brush are in
`docs/brush-suite.md`.

The six behave like brushes of Photoshop. This is where they leave section 7 of the specification (`docs/spec.md`) on purpose.

## Where the numbers come from

Adobe says what each setting does, but gives no numbers. PhotoCraft, a free editor under the MIT and Apache licenses, measured
Photoshop 27.11 and wrote its results into its tests (`crates/paint/src` at commit `fd4a449`). The numbers marked "measured" below are
theirs. The rest is a choice of ours, and says so.

## One way to paint

Each of the six sets down dabs of a round tip along the way of the hand. What differs between them is their settings (`Recipe`), not code.

A dab has a place, a radius, a flow and an opacity. For each pixel it touches:

    v = tip(distance) * flow
    c = c + v * (opacity - c)      if c < opacity

`c` is how much the stroke covers the pixel. The stroke is laid over what was there before it as a whole, with the opacity of the brush.
So flow builds up where dabs overlap, and opacity is what one stroke never goes beyond, however often it crosses itself.

## The tip (measured)

A solid core, and around it a shoulder that falls off as `exp(-u)`, `u = ((d - core) / shoulder)²`:

| Hardness | 0 | 0.1 | 0.2 | 0.3 | 0.4 | 0.5 | 0.6 | 0.7 | 0.8 | 0.9 | 1 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| core, of the radius | 0 | 0.14 | 0.28 | 0.40 | 0.52 | 0.63 | 0.70 | 0.78 | 0.84 | 0.89 | 1 |
| shoulder, of the radius | 0.664 | 0.58 | 0.50 | 0.44 | 0.36 | 0.29 | 0.24 | 0.19 | 0.15 | 0.11 | 0 |

- Between two columns both go evenly.
- `edge = max(min(1.2, 0.3 R), 0.25)` pixels. The core ends at least `edge` inside of the radius, and the shoulder is at least `edge` wide.
- `exp(-u)` is `(1 - u/64)^64`, six squarings, so that every compiler gives the same bits. The tip ends at `core + 2.6 shoulder`.
- With a radius below 3 pixels, a pixel gets the mean of 4×4 places in it. Otherwise thin lines have beads.
- A brush of size 1 has a square tip of one pixel instead, whatever its hardness. It is shared out by area over the pixels it lies on, so in the
  middle of a pixel it fills that one alone. Pressure does not make it smaller. Its dabs are a pixel apart, counted along the columns or the
  rows, whichever the line crosses more of. A mouse means the middle of the pixel of the window it is on. (Only level lines were measured. How
  sloping ones are counted, and the mouse, are a choice.)
- The ring around the pointer is where the tip is half as strong as in its middle: `core + 0.83 shoulder`.

## Dabs along the way

- The gap between two dabs is a quarter of the width that the dab before has (Photoshop's 25 %), a tenth for the airbrush, and at
  least half a pixel.
- Large hard tips would leave bumps along the edge with that, as they do in Photoshop. At full flow ours are closer together where it would
  show: the gap is halved until it is at most `1.2 * sqrt(0.8 * R * shoulder)`. Each dab then leaves so much less that a stroke is no wider or
  darker for it: `v` becomes `1 - sqrt(1 - v)` for each halving. A tip whose shoulder is only `edge` wide, as at 100 % hardness, needs no such
  thing. (choice)
- With less flow the dabs of a hard tip show as discs, as in Photoshop.
- A line ends with a dab where the hand left. It is a half, a quarter ... of one, by how far the last one is away. (choice)
- The way from the last dab is carried over from one piece of the way to the next.

## Pressure

- With these six, a mouse and a finger press fully, always. The speed of the hand changes nothing. Other brushes can make a pressure up from it.
- A pen changes the width, the opacity or the flow of a dab, from the least of the tool's row at no pressure up to all of it.
- A stroke begins when the pen touches, before it is pressed. As long as it stays within 3 pixels of the window and presses harder, the stroke
  begins again with that pressure, along the way it has gone. So a dot is the one of the hardest press, and a line is not thin at its start.
  An airbrush does so until the first dab by the clock. Leaning the pen, or pressing less, changes nothing of what is there. (choice)

| Tool | In Photoshop | Gap | Least width | Least opacity | Least flow | |
| --- | --- | --- | --- | --- | --- | --- |
| Ink | Hard Round Pressure Size | 25 % | 0 | 1 | 1 | |
| Pencil | a round brush with Texture | 25 % | 0.7 | 0.25 | 1 | paper grain, shades with its side |
| Marker | Hard Round | 25 % | 1 | 1 | 1 | |
| Airbrush | Soft Round, Airbrush on, flow by pressure | 10 % | 1 | 1 | 0 | goes on while it rests |
| Eraser | Eraser, Brush mode | 25 % | 0.4 | 1 | 1 | |
| Blend | Smudge | see below | 1 | 0.3 | 1 | |

| Fresh | Size | Opacity | Smoothing | Hardness | Flow |
| --- | --- | --- | --- | --- | --- |
| Ink | 8 | 100 % | 10 % | 100 % | 100 % |
| Pencil | 5 | 90 % | 10 % | 30 % | 100 % |
| Marker | 40 | 45 % | 10 % | 100 % | 100 % |
| Airbrush | 160 | 100 % | 10 % | 0 % | 10 % |
| Eraser | 40 | 100 % | 10 % | 100 % | 100 % |
| Blend | 60 | 50 % | 0 % | 0 % | 100 % |

Tilt works on the pencil as before: up to 7 times as wide and 0.55 weaker with its side, never wider than 500.

## Airbrush (measured)

A click sets down two dabs. After that it sets down ten a second while it is held still. How Photoshop counts the time while the hand moves was
not measured for a brush. A pen is never quite still, so ours goes by the dabs: whenever there was none for a tenth of a second, there is one,
and the next one along the way is a gap from there. A line drawn at a normal speed has only the dabs along its way, and one that is
drawn more slowly gets darker little by little. (choice)

## Paper

The pencil's paper is laid on the stroke as a whole when it is painted (Photoshop's Texture without "Texture Each Tip"), not on each dab.
The formula is the one of 7.4: `g = clamp((c * deep * 1.45 - (1 - grain)) * 2.6, 0, 1)`, and `g * (0.3 + 0.7 c)` is what the pixel is covered by.
`deep` is 0.8, so that some paper shows even under full pressure, since a mouse always has that. (choice)

## Smoothing (measured)

With each place that the hand reports, the tip goes a part of its way toward the place that the hand reported *before* that one:

| Smoothing | 1 % | 3 % | 5 % | 10 % | 25 % | 50 % | 75 % | 100 % |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Part | 0.47 | 0.43 | 0.40 | 0.31 | 0.158 | 0.066 | 0.05 | 0.05 |

- Between two columns the logarithm of the part goes evenly. At 0 % the tip is where the hand is.
- Photoshop counts places, not time: pens were measured with 8 to 32 ms between two, and a mouse is read every 16 ms. Pens and mice that
  report faster count for less, in proportion: `1 - (1 - part)^min(ms / 8, 1)`, with 16 instead of 8 for a mouse. (choice)
- Only a new place counts. SDL tells pressure on its own; that changes the hand, but is no step.
- After 50 ms without a new place the tip goes on toward the hand itself, one step for every 50 ms (Stroke Catch-Up), a little with each
  picture.
- Pressure and tilt trail along with the place, so thick and thin stay where the pen pressed.
- When the hand leaves, the line goes on to where it was (Catch-Up on Stroke End). Photoshop has a switch for that, which is off at first. Ours
  is always on, or a line would stop short of the hand. (choice)

The places of the tip are joined by a centripetal Catmull-Rom curve through all of them. No handle is longer than 1.5 thirds of the shorter
chord at its place. With smoothing the way is only round where it goes on turning one way: a stretch between two turns that go opposite ways is
straight, and so is the first one. At 0 % every stretch is round. A stretch is drawn once the next place is known, or after 50 ms of rest, or at the end, so what is painted does not
depend on when pictures are made.

## The line keeps up with the hand (choice)

A stretch that waits for the next place, and a tip that trails, make a line that ends behind the pen. So for each picture the line is also
drawn on toward the hand, and that part is taken back before the next one. When the hand leaves, nothing of it is left: the stroke has
the same pixels as without it.

- Up to 25 % smoothing it goes all the way to the hand. From there on it goes less far, and from 50 % on not at all: whoever wants that
  much smoothing steers by the trailing tip.
- The round Blend brush does not do this, because what it carries along cannot be taken back.

How far the end of the line is behind the pen, in milliseconds, with made-up pens that report 133, 200 and 266 times a second:

| Smoothing | Before | Now |
| --- | --- | --- |
| 0 % | 11.8, 7.4, 6.9 | 4.3, 2.4, 2.4 |
| 10 % | 37.6, 32.4, 30.6 | 4.3, 2.4, 2.4 |
| 25 % | 55 to 62 | 4.3, 2.4, 2.4 |
| 40 % | about 88 | about 51 |
| 60 % | about 122 | about 117 |

## Blending (measured)

It is the Smudge tool. A dab every 5 % of the width, at least one pixel. The first dab only takes up what is under it. For each later one, with
`s` the strength (opacity of the brush times that of the dab):

    was   = pixel
    pixel = was + (carried - was) * tip * s
    carried = carried * s + was * (1 - s)

All on premultiplied floats, so nothing gets dark at the edge of paint. Flow has no effect.

That is for a plain round tip. How other brushes blend is in `docs/brush-suite.md`.

## No bands

Soft strokes would show steps when they are rounded to 256 levels. If the hardness is below 100 % or the flow is, each pixel is rounded up or
down by a pattern of noise of less than half a level, the same for all four channels, another one for each stroke. An exact number stays
as it is. Strokes with a hard tip at full flow are flat and stay flat.

## Not here

The "pencil" of Photoshop, whose strokes have hard pixels. The edges of a brush with a threshold come closest, as they are one pixel soft.
