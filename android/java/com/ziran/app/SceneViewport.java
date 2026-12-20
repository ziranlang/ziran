package com.ziran.app;

/** SceneView dimensions are already inset by its parent. */
final class SceneViewport {
    private SceneViewport() {
    }

    static int extent(int pixels, float density) {
        return Math.max(1, Math.round(pixels / density));
    }

    // GPU capture stretches the integer scene to the measured surface. A hit
    // identifies the containing scene pixel, including at the last visible row.
    static int hit(float position, int pixels, float density) {
        if (pixels <= 0)
            return -1;
        return (int) Math.floor((double) position * extent(pixels, density) / pixels);
    }
}
