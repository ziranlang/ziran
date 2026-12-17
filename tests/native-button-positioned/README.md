# Positioned children in native buttons

Run from the SDK checkout:

```sh
python3 tests/native-button-positioned/run.py --artifacts /var/tmp/native-button-positioned
```

The harness builds a native consumer from the current checkout and opens it in a
private Xvfb display. Row, column and naturally sized buttons contain an absolutely positioned
64 × 64 image, a badge anchored to the bottom/right, and an ordinary in-flow child.
It verifies every colored pixel in those three rectangles and clicks through each
image to verify the button handler. No owner desktop or installed app is used.

The magenta PNG is generated in temporary storage; source files and generated
assets are removed after the run. Screenshots, build/app/display logs and exact
expected/actual pixel counts remain in the requested artifact directory. App and
display process groups are terminated and reaped on success or failure.
