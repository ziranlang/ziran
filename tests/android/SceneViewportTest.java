package com.ziran.app;

public final class SceneViewportTest {
    public static void main(String[] args) {
        for (float density : new float[] {2, 2.625f, 3}) {
            // Measured content heights before, during and after IME animation.
            for (int pixels : new int[] {2340, 1741, 1200, 1199, 1200, 1741, 2340}) {
                int height = SceneViewport.extent(pixels, density);
                if (height != Math.round(pixels / density))
                    throw new AssertionError("measured scene height changed");
                if (SceneViewport.hit(pixels - 0.125f, pixels, density) != height - 1)
                    throw new AssertionError("fractional touch missed final row");
                for (int row = pixels - 1; row >= 0; row--) {
                    int y = SceneViewport.hit(row, pixels, density);
                    if (y != (long) row * height / pixels)
                        throw new AssertionError("row " + row + " of " + pixels
                            + " hit " + y + " in scene of height " + height);
                }
                if (SceneViewport.hit(-0.25f, pixels, density) >= 0
                    || SceneViewport.hit(pixels, pixels, density) < height)
                    throw new AssertionError("outside touch entered scene");
            }
        }
    }
}
