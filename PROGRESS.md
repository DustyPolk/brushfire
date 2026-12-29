# Progress

What is done, what was checked and how, and what is open. The steps are those of section 25 of
`/home/dustin/Projects/bloodraw/docs/cpp-spec.md`.

How to check everything: `./check.sh` (GCC, Clang, address and undefined behavior sanitizers).
The present app's script driver is `reference/drive-blood`, built with
`cd /home/dustin/Projects/bloodraw && blood build drive.main -o /home/dustin/Projects/bloodraw-cpp/reference/drive-blood`.

| Step | State | Checked |
| --- | --- | --- |
| 1 Project, numbers, tiles, camera | done | camera and sheet tests, the numbers of 24.1 for them |
| 2 Brushes and strokes | done | all 15 stroke hashes of 24.2 and the numbers of 24.1, with GCC, Clang and the sanitizers |
| 3 Layers and undo | done | `paint_tests` (33) and `layer_tests` (20 of 21; the one with a shape comes with step 5) |
