package com.ziran.app;

import android.content.res.AssetManager;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.os.Build;
import android.util.SparseArray;
import java.io.IOException;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;

/**
 * The fonts of a scene. A font is named by the weight of the engine with the place of
 * its family list in the high half. A list may also hold "@" and the axes of a variable
 * font, and "#" and its features.
 */
final class Fonts {
    private final AssetManager assets;
    private String[] lists = {};
    private final HashMap<String, Typeface> families = new HashMap<>();
    private final HashMap<String, Typeface> files = new HashMap<>();
    private HashSet<String> packed;
    private final SparseArray<Typeface> faces = new SparseArray<>();

    Fonts(AssetManager assets) {
        this.assets = assets;
    }

    /** Each list has its names one per line. Returns whether any of them is new. */
    synchronized boolean use(String[] names) {
        if (Arrays.equals(lists, names))
            return false;
        lists = names.clone();
        faces.clear();
        return true;
    }

    synchronized void apply(Paint paint, int weight, int italic) {
        paint.setTypeface(face(weight, italic));
        int list = weight >>> 16;
        weight &= 0xffff;
        String axes = setting(list, '@'), features = setting(list, '#');
        if (Build.VERSION.SDK_INT >= 21)
            paint.setFontFeatureSettings(features);
        if (Build.VERSION.SDK_INT >= 26) {
            // A paint skips unchanged axes even when its typeface is another one.
            if (paint.getFontVariationSettings() != null)
                paint.setFontVariationSettings(null);
            if (axes != null)
                try {
                    paint.setFontVariationSettings(axes);
                } catch (IllegalArgumentException error) {
                    android.util.Log.w("Ziran", "Invalid font axes " + axes, error);
                }
        }
        // As in React Native, only text without any choice has whole advances.
        boolean own = weight != 0 && weight != 40 || italic != 0 || list != 0;
        paint.setSubpixelText(own);
        paint.setLinearText(own);
    }

    private String setting(int list, char kind) {
        if (list <= 0 || list >= lists.length)
            return null;
        StringBuilder text = new StringBuilder();
        for (String name : lists[list].split("\n"))
            if (name.length() > 1 && name.charAt(0) == kind)
                for (String part : name.substring(1).split(",")) {
                    int value = part.indexOf('=');
                    text.append(text.length() == 0 ? "'" : ", '")
                        .append(part, 0, value)
                        .append("' ")
                        .append(part, value + 1, part.length());
                }
        return text.length() == 0 ? null : text.toString();
    }

    synchronized Typeface face(int weight, int italic) {
        return typeface(weight >>> 16, weight & 0xffff, italic);
    }

    private Typeface typeface(int list, int weight, int italic) {
        int actual = weight == 1 ? 700 : weight >= 10 ? weight * 10 : 400;
        int key = (list << 12 | actual) << 1 | (italic != 0 ? 1 : 0);
        Typeface face = faces.get(key);
        if (face == null) {
            face = open(list, actual, italic != 0);
            faces.put(key, face);
        }
        return face;
    }

    private Typeface open(int list, int weight, boolean italic) {
        if (list > 0 && list < lists.length)
            for (String name : lists[list].split("\n")) {
                if (name.isEmpty() || name.charAt(0) == '@' || name.charAt(0) == '#')
                    continue;
                Typeface own = file(name, weight, italic);
                if (own != null)
                    return own;
                Typeface family = family(name);
                if (family != null)
                    return style(family, weight, italic);
            }
        if (Build.VERSION.SDK_INT >= 28)
            return style(
                Typeface.create("sans-serif", Typeface.NORMAL), weight, italic);
        String family = weight <= 200 ? "sans-serif-thin"
            : weight <= 300           ? "sans-serif-light"
            : weight == 500           ? "sans-serif-medium"
            : weight >= 800           ? "sans-serif-black"
                                      : "sans-serif";
        return style(Typeface.create(family, Typeface.NORMAL), weight, italic);
    }

    private static Typeface style(Typeface family, int weight, boolean italic) {
        return Build.VERSION.SDK_INT >= 28
            ? Typeface.create(family, weight, italic)
            : Typeface.create(family,
                  (weight >= 600 ? Typeface.BOLD : 0) | (italic ? Typeface.ITALIC : 0));
    }

    /** A family of the phone, or null without one of this name. */
    private Typeface family(String name) {
        if (!families.containsKey(name)) {
            Typeface found = name.equals("sans-serif") || name.equals("system-ui")
                    || name.equals("ui-sans-serif")
                ? Typeface.create("sans-serif", Typeface.NORMAL)
                : name.equals("ui-monospace") ? Typeface.MONOSPACE
                                              : Typeface.create(name, Typeface.NORMAL);
            boolean unknown = found == null
                || found.equals(Typeface.DEFAULT) && !name.contains("sans")
                    && !name.contains("system") && !name.equalsIgnoreCase("roboto");
            families.put(name, unknown ? null : found);
        }
        return families.get(name);
    }

    /** A font that the app brings in assets/fonts, named as React Native names it. */
    private Typeface file(String name, int weight, boolean italic) {
        if (packed == null) {
            packed = new HashSet<>();
            try {
                String[] found = assets.list("fonts");
                if (found != null)
                    packed.addAll(Arrays.asList(found));
            } catch (IOException error) {
                android.util.Log.w("Ziran", "Cannot list the fonts of the app", error);
            }
        }
        if (packed.isEmpty())
            return null;
        String style = (weight >= 700 ? italic ? "_bold_italic" : "_bold"
                : italic              ? "_italic"
                                      : "");
        for (String ending : new String[] {style + ".ttf", style + ".otf"})
            if (packed.contains(name + ending))
                return asset(name + ending);
        for (String ending : new String[] {".ttf", ".otf"})
            if (packed.contains(name + ending))
                return style(asset(name + ending), weight, italic);
        return null;
    }

    private Typeface asset(String file) {
        Typeface face = files.get(file);
        if (face == null) {
            face = Typeface.createFromAsset(assets, "fonts/" + file);
            files.put(file, face);
        }
        return face;
    }
}
