// The pictures on the buttons, as lines on a grid of 24 by 24, written the way SVG writes paths. Some have a part that
// is filled, which is a picture of its own.
#pragma once

namespace look::icons {

constexpr const char* BRUSH =
    "M20.4 3.6 L11.2 12.8";
// Filled, on Brush.
constexpr const char* HAIRS =
    "M11.4 13.2 C9.4 11.6 6.6 12.6 5.9 15.2 C5.4 17.2 4.6 18.6 2.8 19.6 C6 21.4 11.2 20.6 12.2 17 C12.6 15.6 "
    "12.3 14 11.4 13.2 Z";
constexpr const char* ERASER =
    "M8.6 19.6 L3.9 14.9 A1.6 1.6 0 0 1 3.9 12.6 L12.9 3.6 A1.6 1.6 0 0 1 15.2 3.6 L20.4 8.8 A1.6 1.6 0 0 1 20.4 "
    "11.1 L11.9 19.6 Z M8.3 8.2 L15.8 15.7 M8.6 19.6 H20.4";
// A finger that smears paint.
constexpr const char* SMUDGE =
    "M8.6 13.6 V5.4 A1.9 1.9 0 0 1 12.4 5.4 V11 L17.2 12 C18.8 12.4 19.6 13.6 19.3 15.2 L18.4 20.4 H10.8 L5.6 15.2 "
    "C4.6 14 5.8 12.4 7.2 13.2 L8.6 14.2";
constexpr const char* DROPPER =
    "M13.6 7.2 L5.2 15.6 L4.2 19.8 L8.4 18.8 L16.8 10.4 M11.6 5.4 L18.6 12.4 M15.2 8.8 L17.6 6.4";
// Filled, on Dropper.
constexpr const char* BULB =
    "M14.4 7.4 L17 4.4 C18.2 3 20 3 20.8 3.8 C21.6 4.6 21.4 6.2 20.2 7.2 L16.8 9.8 Z";
constexpr const char* ZOOM =
    "M10.4 3.8 A6.6 6.6 0 1 0 10.4 17 A6.6 6.6 0 1 0 10.4 3.8 Z M15.3 15.3 L20.4 20.4";
// The two sides of a mirror.
constexpr const char* MIRROR =
    "M12 3.6 V20.4 M9 6.8 V17.2 H3.4 Z M15 6.8 V17.2 H20.6 Z";
constexpr const char* UNDO =
    "M8.6 4.4 L3.8 9.2 L8.6 14 M4.4 9.2 H14.4 A5.3 5.3 0 0 1 14.4 19.8 H9.4";
constexpr const char* REDO =
    "M15.4 4.4 L20.2 9.2 L15.4 14 M19.6 9.2 H9.6 A5.3 5.3 0 0 0 9.6 19.8 H14.6";
// Back to where it began.
constexpr const char* RESET =
    "M5 4.4 V9.2 H9.8 M5.4 8.9 A7.6 7.6 0 1 1 4.6 14.4";
// A clock that goes back.
constexpr const char* BEFORE =
    "M5 4.4 V9.2 H9.8 M5.4 8.9 A7.6 7.6 0 1 1 4.6 14.4 M12 8.4 V12.4 L14.9 14.2";
constexpr const char* NEW =
    "M5.8 3.4 H13.6 L18.6 8.4 V20.6 H5.8 Z M13.4 3.6 V8.6 H18.4";
constexpr const char* OPEN =
    "M3.2 19 V5.4 H9.4 L11.4 8 H20.8 V19 Z";
constexpr const char* SAVE =
    "M12 3.6 V14.6 M7.4 10.2 L12 14.8 L16.6 10.2 M4 15.2 V20 H20 V15.2";
constexpr const char* EXPORT =
    "M3.4 4.8 H20.6 V19.2 H3.4 Z M3.6 16.8 L8.8 11.4 L12.8 15.4 L15.6 12.8 L20.4 17.2 M15.6 8.6 A0.5 0.5 0 1 0 "
    "15.6 8.7 Z";
constexpr const char* CROSS =
    "M6 6 L18 18 M18 6 L6 18";
constexpr const char* PLUS =
    "M12 4.6 V19.4 M4.6 12 H19.4";
constexpr const char* TICK =
    "M5 12.6 L10 17.6 L19 7";
constexpr const char* UNFOLD =
    "M6.4 9.4 L12 15 L17.6 9.4";
constexpr const char* FOLD =
    "M6.4 14.6 L12 9 L17.6 14.6";
constexpr const char* PENCIL =
    "M4.2 19.8 L5.2 15.4 L15.4 5.2 A1.7 1.7 0 0 1 17.8 5.2 L18.8 6.2 A1.7 1.7 0 0 1 18.8 8.6 L8.6 18.8 Z M13.4 7.2 L16.8 10.6";
// White paper or dark paper.
constexpr const char* PAPER =
    "M12 4 A8 8 0 1 0 12 20 A8 8 0 1 0 12 4 Z";
// Filled, on Paper.
constexpr const char* HALF =
    "M12 4 A8 8 0 0 1 12 20 Z";
constexpr const char* LOCK =
    "M5.6 11 H18.4 V20.2 H5.6 Z M8.2 10.8 V7.8 A3.8 3.8 0 0 1 15.8 7.8 V10.8";
// Books on a shelf.
constexpr const char* LIBRARY =
    "M4.8 4.4 V19.6 M10 4.4 V19.6 M14.6 5.2 L19.4 19.2";
// Three sliders, for the studio where a brush is changed.
constexpr const char* SLIDERS =
    "M3.6 6 H12.6 M17.4 6 H20.4 M3.6 12 H6.6 M11.4 12 H20.4 M3.6 18 H11.6 M16.4 18 H20.4 M15 3.8 V8.2 M9 9.8 V14.2 M14 "
    "15.8 V20.2";
// One sheet in front of another.
constexpr const char* COPY =
    "M8.6 8.6 H20 V20 H8.6 Z M15.4 8.2 V4 H4 V15.4 H8.2";
// Out of a tray, which is the other way than on Save.
constexpr const char* SEND =
    "M12 14.8 V3.8 M7.4 8.2 L12 3.6 L16.6 8.2 M4 15.2 V20 H20 V15.2";
// A letter, and the place where the next one goes.
constexpr const char* RENAME =
    "M3.4 19 L8.6 5.2 L13.8 19 M5.3 14.2 H11.9 M18.6 4 V20 M16.6 4 H20.6 M16.6 20 H20.6";
constexpr const char* BIN =
    "M4 6.8 H20 M9 6.4 V3.8 H15 V6.4 M6 7.2 L7 20.2 H17 L18 7.2 M10.2 10.8 V16.4 M13.8 10.8 V16.4";
// From a layer down to the one that it is clipped to.
constexpr const char* CLIPPED =
    "M17.6 5 H9.4 V18.4 M4.8 13.8 L9.4 18.6 L14 13.8";
constexpr const char* LAYERS =
    "M3.6 12.4 L12 16.8 L20.4 12.4 M3.6 16.4 L12 20.8 L20.4 16.4";
// Filled, on Layers.
constexpr const char* SHEET =
    "M12 2.8 L21.2 7.8 L12 12.8 L2.8 7.8 Z";
constexpr const char* EYE =
    "M2.6 12 C6.4 5.6 17.6 5.6 21.4 12 C17.6 18.4 6.4 18.4 2.6 12 Z";
// Filled, on Eye.
constexpr const char* PUPIL =
    "M12 8.8 A3.2 3.2 0 1 0 12 15.2 A3.2 3.2 0 1 0 12 8.8 Z";
constexpr const char* CLOSED_EYE =
    "M2.6 11 C6.4 16.4 17.6 16.4 21.4 11 M6 14.2 L4.4 16.8 M12 15.2 V18.2 M18 14.2 L19.6 16.8";
constexpr const char* FREEHAND =
    "M3.4 16.2 C5.4 6.4 9.2 5.6 11 11.4 C12.8 17.6 16.6 18 20.6 7.4";
constexpr const char* LINE =
    "M4.6 19.4 L19.4 4.6";
constexpr const char* RECTANGLE =
    "M3.8 6 H20.2 V18 H3.8 Z";
constexpr const char* ELLIPSE =
    "M12 5.2 A8.6 6.8 0 1 0 12 18.8 A8.6 6.8 0 1 0 12 5.2 Z";
constexpr const char* TRIANGLE =
    "M12 4.8 L20.6 19 H3.4 Z";
// A pushpin for reference images.
constexpr const char* PIN =
    "M14.6 3.6 L20.4 9.4 L18.6 11.2 L16.8 10.4 L13.4 13.8 L14.4 16.4 L12.6 18.2 L8.8 14.4 L4 19.2 M8.8 14.4 L5.8 "
    "11.4 L7.6 9.6 L10.2 10.6 L13.6 7.2 L12.8 5.4 Z";
// A bucket that is poured out.
constexpr const char* BUCKET =
    "M9.2 3.4 L18.4 12.6 L10.9 20.1 A1.6 1.6 0 0 1 8.6 20.1 L3.4 14.9 A1.6 1.6 0 0 1 3.4 12.6 L10.9 5.1 M3.6 "
    "13.4 H17.6";
// Filled, beside the bucket.
constexpr const char* DROP =
    "M20.6 14.2 C22 16.4 22.6 17.4 22.6 18.5 A2 2 0 0 1 18.6 18.5 C18.6 17.4 19.2 16.4 20.6 14.2 Z";
// A rope to catch things with.
constexpr const char* LASSO =
    "M12 4 C17.4 4 20.8 6.6 20.8 9.8 C20.8 13 17.4 15.6 12 15.6 C6.6 15.6 3.2 13 3.2 9.8 C3.2 6.6 6.6 4 12 4 Z "
    "M8 15 C5.8 15.4 5.2 18 7.2 18.4 C9.2 18.8 9.8 16.6 8.2 15.4 M7.2 18.4 C7.2 19.6 6.6 20.4 5.4 21";

}  // namespace look::icons
