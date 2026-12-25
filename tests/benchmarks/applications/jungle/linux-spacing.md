# Picture books and drawing on Linux after the spacing change

Picture books took 60.29 ms to open and 27.58 ms to return to, up 9.09 and
8.18 ms respectively from [the welcome build](linux-welcome.json). The median
of the 19 shared action totals rose 12.4%. The three runs varied by 150 ms.
The app, SDK, local changes and host load were uncontrolled across builds.
These observations cannot establish a compiler or spacing effect.

## Reading

The [AOT walk](README.md) used three fresh profiles on private Xvfb at
1280 × 720, resizing to 412 × 850. All 63 image checks passed and both
reading positions matched in every profile. The Animals shelf showed six
filters and six covers above a centered pair. All 40 English dictionary
caption reads matched, including after reopening. Peak resident memory in
KiB was 325928, 325920 and 325332. Times below include input and image
readback in milliseconds. The shared total starts at `pictures`.

| Action | Previous median | Three runs | Current median |
|---|---:|---:|---:|
| welcome | 242.71 | 349.18, 303.57, 288.1 | 303.57 |
| library | 56.13 | 98.36, 74.44, 74.26 | 74.44 |
| pictures | 51.2 | 78.92, 60.29, 60.04 | 60.29 |
| landscapes | 34.49 | 66.47, 41.3, 40.21 | 41.3 |
| animals | 21.02 | 27.83, 25.65, 23.28 | 25.65 |
| book | 54.86 | 80.85, 60.54, 55.77 | 60.54 |
| page2 | 48.23 | 105.97, 64.49, 52.02 | 64.49 |
| page1 | 20.47 | 26.31, 25.34, 22.11 | 25.34 |
| shelf | 19.4 | 27.58, 29.92, 22.9 | 27.58 |
| chooser | 21.38 | 25.94, 27.58, 21.82 | 25.94 |
| stories | 52.65 | 65.25, 60.14, 56.65 | 60.14 |
| fairy | 20.64 | 29.26, 22.68, 21.63 | 22.68 |
| tale | 49.96 | 62.54, 58.58, 56.41 | 58.58 |
| tale-page2 | 36.99 | 60.47, 42.42, 54.29 | 54.29 |
| tale-page1 | 22.2 | 29.03, 26.52, 24.86 | 26.52 |
| back-stories | 20.82 | 26.53, 25.4, 25.17 | 25.4 |
| chapters | 23.49 | 24.42, 27.97, 25.42 | 25.42 |
| chaptergrid | 83.08 | 103.28, 120.2, 122.02 | 120.2 |
| chaptergrid-scrolled | 414.84 | 415.39, 415.26, 416.75 | 415.39 |
| chapterphone | 22.59 | 22.81, 26.06, 24.94 | 24.94 |
| chapterphone-scrolled | 209.94 | 211.14, 210.53, 213.79 | 211.14 |
| Shared total | 1219.73 | 1489.99, 1370.87, 1340.08 | 1370.87 |

**Portrait failure.** On the Mowgli grid scroll four wheel clicks down at
1280 × 720, resize to 412 × 850, scroll two clicks down and wait one second.
The visible rows show chapters 9–10, 15–16 and 21–22. Back, flag and audio
controls disappear and the area below y = 714 stays blank. The four color
samples miss this failure. A separate untimed replay confirmed it.

## Draw and color

The same native package ran three separate fresh profiles at 1280 × 720.
No previous drawing samples exist in either historical walk. Use this as
the first baseline. Times in milliseconds include full-window readback.

| Action | Three runs | Median |
|---|---:|---:|
| Open Draw and color | 154.95, 201.08, 319.00 | 201.08 |
| Draw one pencil line | 59.33, 144.83, 127.85 | 127.85 |
| Return to welcome | 27.42, 123.21, 43.22 | 43.22 |

After the welcome check, click (175,495), drag from (540,360) through
(640,360) to (740,360) in one xdotool invocation, then click (30,30).
Start each timer before injection. Poll every 10 ms until the frame matches
the settled blank canvas or welcome reference captured one second after
the same action in a separate profile. For the stroke require all RGB
channels below 120 at x = 545 through 735 in steps of five at y = 360.
All three strokes and returns passed. Maximum observed VmHWM was 276320 KiB.

## Build inputs

[Measurements and fingerprints](linux-spacing.json) include snapshots around
`ziran package app.tsx -o <package>` and the artifact hashes. Jungle stayed at
`51ace57` with no tracked edits. The untracked design folder was outside the
inputs. SDK HEAD advanced from `7d5b76094` to `68f6b57cc` and the compiler
from `f09ee446` with local edits to `5764bb6e` during packaging. The snapshots
bound the build but cannot identify an exact clean source revision. The host
was shared with other builds. Only `zx01-aot` ran.
