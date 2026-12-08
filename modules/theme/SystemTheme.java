package com.ziran.modules;

import android.app.Activity;
import android.content.Context;
import android.content.res.Configuration;
import android.graphics.Color;
import android.os.Build;
import android.provider.Settings;
import android.util.TypedValue;
import android.view.ContextThemeWrapper;
import org.json.JSONObject;

/** Live system appearance, independent of the application's Material palette. */
public final class SystemTheme {
    private final Activity activity;
    public SystemTheme(Activity owner) {
        activity = owner;
    }
    private static String hex(int color) {
        return String.format(java.util.Locale.ROOT, "#%06x", color & 0xffffff);
    }
    private static int opaque(int color, int background) {
        int alpha = Color.alpha(color), inverse = 255 - alpha;
        return Color.rgb(
            (Color.red(color) * alpha + Color.red(background) * inverse + 127) / 255,
            (Color.green(color) * alpha + Color.green(background) * inverse + 127)
                / 255,
            (Color.blue(color) * alpha + Color.blue(background) * inverse + 127) / 255);
    }
    private static int attribute(Context context, int id) {
        TypedValue value = new TypedValue();
        if (!context.getTheme().resolveAttribute(id, value, true))
            throw new IllegalStateException("Missing system color");
        if (value.type >= TypedValue.TYPE_FIRST_COLOR_INT
            && value.type <= TypedValue.TYPE_LAST_COLOR_INT)
            return value.data;
        return context.getResources().getColor(value.resourceId);
    }
    private static double linear(int channel) {
        double n = channel / 255.0;
        return n <= 0.04045 ? n / 12.92 : Math.pow((n + 0.055) / 1.055, 2.4);
    }
    public String call(String input) {
        try {
            if (!"read".equals(new JSONObject(input).optString("op")))
                return "{\"state\":\"error\",\"error\":\"protocol\"}";
            Configuration config =
                new Configuration(activity.getResources().getConfiguration());
            boolean dark = (config.uiMode & Configuration.UI_MODE_NIGHT_MASK)
                == Configuration.UI_MODE_NIGHT_YES;
            Context context =
                new ContextThemeWrapper(activity.createConfigurationContext(config),
                    dark ? android.R.style.Theme_Material_NoActionBar
                         : android.R.style.Theme_Material_Light_NoActionBar);
            int background = attribute(context, android.R.attr.colorBackground);
            int text =
                opaque(attribute(context, android.R.attr.textColorPrimary), background);
            int accent = attribute(context, android.R.attr.colorAccent);
            // Android 12+ exposes the user's dynamic tonal palette as system resources.
            if (Build.VERSION.SDK_INT >= 31)
                accent = context.getResources().getColor(dark
                        ? android.R.color.system_accent1_200
                        : android.R.color.system_accent1_600,
                    context.getTheme());
            double luminance = 0.2126 * linear(Color.red(accent))
                + 0.7152 * linear(Color.green(accent))
                + 0.0722 * linear(Color.blue(accent));
            int accentText = luminance > 0.179 ? Color.BLACK : Color.WHITE;
            int selection = opaque(
                attribute(context, android.R.attr.textColorHighlight), background);
            JSONObject colors =
                new JSONObject()
                    .put("window", hex(background))
                    .put("text", hex(text))
                    .put("surface", hex(background))
                    .put("surfaceText", hex(text))
                    .put("field", hex(background))
                    .put("fieldText", hex(text))
                    .put("border",
                        hex(opaque(
                            attribute(context, android.R.attr.textColorSecondary),
                            background)))
                    .put("accent", hex(accent))
                    .put("accentText", hex(accentText))
                    .put("selection", hex(selection))
                    .put("selectionText", hex(text))
                    .put("disabledText",
                        hex(opaque(attribute(context, android.R.attr.textColorTertiary),
                            background)));
            // High text contrast is a secure system setting available to ordinary apps.
            boolean contrast = Settings.Secure.getInt(activity.getContentResolver(),
                                   "high_text_contrast_enabled", 0)
                != 0;
            boolean reduced = Settings.Global.getFloat(activity.getContentResolver(),
                                  Settings.Global.ANIMATOR_DURATION_SCALE, 1f)
                == 0;
            int fontWeight = 400;
            if (Build.VERSION.SDK_INT >= 31
                && config.fontWeightAdjustment != Integer.MAX_VALUE)
                fontWeight =
                    Math.max(100, Math.min(1000, 400 + config.fontWeightAdjustment));
            JSONObject theme =
                new JSONObject()
                    .put("source", "android")
                    .put("name",
                        Build.VERSION.SDK_INT >= 31 ? "Android system dynamic colors"
                                                    : "Android system appearance")
                    .put("mode", dark ? "dark" : "light")
                    .put("highContrast", contrast)
                    .put("reducedMotion", reduced)
                    .put("fontFamily", "sans-serif")
                    .put("fontSize", 14 * config.fontScale)
                    .put("fontWeight", fontWeight)
                    .put("colors", colors);
            return new JSONObject()
                .put("state", "ready")
                .put("theme", theme)
                .toString();
        } catch (Exception error) {
            return "{\"state\":\"error\",\"error\":\"unavailable\"}";
        }
    }
    public void close() {
    }
}
