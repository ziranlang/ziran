# Make a game with libGDX

In Petal Catch, you move a basket to catch falling flowers. Run the game,
change where the first flower falls, then build a portable copy.

## Prepare the SDK

From your Ziran checkout, initialize the modules once.

```sh
git submodule update --init --recursive
./ziran modules install --all
```

## Play Petal Catch

```sh
./ziran run examples/gdx/main.tsx
```

Tap or drag to move the basket. Each catch earns a point. The round ends
after three misses.

## Move the first flower

Open [Catch.java](../examples/gdx/Catch.java). Find `Vector2(160, 348)`
and change the first number to `40`. Save the file and run the same command
again. The first flower now falls near the left edge.

[Catch.java](../examples/gdx/Catch.java) controls the game rules.
[main.tsx](../examples/gdx/main.tsx) draws the game and handles input.

## Build a portable copy

```sh
./ziran build examples/gdx/main.tsx -o build/petal-catch.zx
./ziran run build/petal-catch.zx
```

For other games, [check which libGDX APIs Ziran supports](https://ziran.run/coverage/libgdx).
