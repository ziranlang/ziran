#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "pkg.h"

void bundle_fatal(const char *fmt, ...) {
    va_list ap;
    fputs("zi2apk: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static void write_attr(FILE *file, const char *value) {
    for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
        switch (*p) {
        case '&': fputs("&amp;", file); break;
        case '<': fputs("&lt;", file); break;
        case '>': fputs("&gt;", file); break;
        case '"': fputs("&quot;", file); break;
        case '\'': fputs("&apos;", file); break;
        default: fputc(*p, file); break;
        }
    }
}

/* waozi/counter -> ziran.counter.waozi: components reversed and sanitized. */
static void android_package(const char *app_id, char *out, size_t cap) {
    const char *slash = strchr(app_id, '/');
    if (!slash || strchr(slash + 1, '/'))
        bundle_fatal("Android packaging requires an owner/package metadata ID");
    const char *parts[2] = {slash + 1, app_id};
    size_t lens[2] = {strlen(slash + 1), (size_t)(slash - app_id)};
    size_t used = (size_t)snprintf(out, cap, "ziran.");
    for (int i = 0; i < 2; i++) {
        if (!lens[i])
            bundle_fatal("metadata ID cannot be mapped to an Android application ID");
        if (used + 1 >= cap) bundle_fatal("Android application ID is too long");
        for (size_t j = 0; j < lens[i]; j++) {
            unsigned char c = (unsigned char)parts[i][j];
            out[used++] = (char)(isalnum(c) || c == '_' ? c : '_');
        }
        out[used++] = '.';
    }
    out[used - 1] = 0;
}

static long component(const char **p) {
    long value = 0;
    if (!isdigit((unsigned char)**p)) return -1;
    while (isdigit((unsigned char)**p)) {
        if (value <= 100000000000L) value = value * 10 + (*(*p)++ - '0');
        else (*p)++;
    }
    return value;
}

/* major.minor.patch with an optional [-+]suffix; versionCode packs the numbers. */
static long android_version_code(const char *version) {
    const char *p = version;
    long major = component(&p), minor = -1, patch = -1;
    if (major >= 0 && *p == '.') {
        p++;
        minor = component(&p);
    }
    if (minor >= 0 && *p == '.') {
        p++;
        patch = component(&p);
    }
    int ok = major >= 0 && minor >= 0 && patch >= 0;
    if (ok && *p) {
        if ((*p == '-' || *p == '+') && p[1]) p++;
        else ok = 0;
    }
    if (!ok) bundle_fatal("version must use numeric semantic-version form major.minor.patch");
    if (major > 99999999 || minor > 999 || patch > 999)
        bundle_fatal("version components exceed Android versionCode capacity");
    return major * 1000000 + minor * 1000 + patch;
}

static void write_manifest(const char *path, const char *name, const char *version, long code) {
    FILE *file = fopen(path, "w");
    if (!file) bundle_fatal("cannot write %s: %s", path, strerror(errno));
    fputs("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n", file);
    fputs("<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\"\n", file);
    fputs("    package=\"com.ziran.app\"\n", file);
    fprintf(file, "    android:versionCode=\"%ld\"\n", code);
    fputs("    android:versionName=\"", file);
    write_attr(file, version);
    fputs("\">\n\n", file);
    fputs("    <uses-sdk android:minSdkVersion=\"21\" android:targetSdkVersion=\"35\" />\n\n", file);
    fputs("    <application\n", file);
    fputs("        android:label=\"", file);
    write_attr(file, name);
    fputs("\"\n", file);
    fputs("        android:icon=\"@drawable/ziran_icon\"\n", file);
    fputs("        android:allowBackup=\"false\"\n", file);
    fputs("        android:debuggable=\"true\"\n", file);
    fputs("        android:extractNativeLibs=\"true\"\n", file);
    fputs("        android:theme=\"@android:style/Theme.Material.NoActionBar.Fullscreen\">\n\n", file);
    fputs("        <activity\n", file);
    fputs("            android:name=\"com.ziran.app.MainActivity\"\n", file);
    fputs("            android:exported=\"true\"\n", file);
    fputs("            android:screenOrientation=\"sensorLandscape\"\n", file);
    fputs("            android:configChanges=\"orientation|screenSize|keyboardHidden|screenLayout|uiMode\">\n", file);
    fputs("            <meta-data\n", file);
    fputs("                android:name=\"android.app.lib_name\"\n", file);
    fputs("                android:value=\"ziran\" />\n", file);
    fputs("            <intent-filter>\n", file);
    fputs("                <action android:name=\"android.intent.action.MAIN\" />\n", file);
    fputs("                <category android:name=\"android.intent.category.LAUNCHER\" />\n", file);
    fputs("            </intent-filter>\n", file);
    fputs("        </activity>\n", file);
    fputs("    </application>\n", file);
    fputs("</manifest>\n", file);
    if (fclose(file)) bundle_fatal("cannot write %s: %s", path, strerror(errno));
}

int main(int argc, char **argv) {
    const char *input = NULL, *output = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            puts("usage: zi2apk INPUT.zx [-o OUTPUT.apk]");
            return 0;
        }
        if (!strcmp(argv[i], "-o") && i + 1 < argc && !output) output = argv[++i];
        else if (argv[i][0] != '-' && !input) input = argv[i];
        else bundle_fatal("usage: zi2apk INPUT.zx [-o OUTPUT.apk]");
    }
    if (!input) bundle_fatal("usage: zi2apk INPUT.zx [-o OUTPUT.apk]");

    PkgBundle *pkg = pkg_load(input);
    Bundle *b = &pkg->b;
    const char *name = pkg_require(b, "name");
    const char *version = pkg_require(b, "version");
    pkg_require(b, "description");
    char package[BUNDLE_MAX_APP_ID + 8];
    android_package(b->app_id, package, sizeof package);
    long code = android_version_code(version);
    const Asset *icon = pkg_asset(b, ASSET_ICON);
    if (!icon) bundle_fatal("Android packaging requires an embedded icon asset");

    char output_abs[4096];
    if (output) pkg_resolve_output(output, output_abs, sizeof output_abs);
    else {
        const char *slash = strrchr(b->app_id, '/');
        char default_path[4096];
        snprintf(default_path, sizeof default_path, "build/ziran-%s.apk", slash ? slash + 1 : b->app_id);
        pkg_resolve_output(default_path, output_abs, sizeof output_abs);
    }

    char *stage = pkg_temp_dir("zi2apk");
    char path[4096], build_dir[4096], manifest_path[4096], res_dir[4096];
    pkg_path(path, sizeof path, stage, "res/drawable");
    pkg_mkdir_p(path);
    snprintf(res_dir, sizeof res_dir, "%s/res", stage);
    snprintf(path, sizeof path, "%s/res/drawable/ziran_icon.%s", stage, asset_extension(icon->format));
    pkg_write(path, icon->data, (size_t)icon->len, 0644);
    pkg_path(manifest_path, sizeof manifest_path, stage, "AndroidManifest.xml");
    write_manifest(manifest_path, name, version, code);
    pkg_path(build_dir, sizeof build_dir, stage, "android-build");

    char bundle_abs[4096];
    if (!realpath(input, bundle_abs)) bundle_fatal("%s: %s", input, strerror(errno));
    char **env = pkg_env("ZIRAN_ANDROID_BUILD", build_dir, "ZIRAN_ANDROID_APK", output_abs,
                         "ZIRAN_ANDROID_MANIFEST", manifest_path, "ZIRAN_ANDROID_RES", res_dir,
                         "ZIRAN_ANDROID_PACKAGE", package, (char *)NULL);
    char *build_argv[] = {"android/build.sh", bundle_abs, NULL};
    int status = pkg_run(build_argv, env);
    if (status) bundle_fatal("Android build failed with status %d", status);

    char *badging_argv[] = {"aapt2", "dump", "badging", output_abs, NULL};
    int badging_status;
    char *badging = pkg_capture(badging_argv, &badging_status, 1);
    if (badging_status) bundle_fatal("generated APK cannot be inspected: %s", badging);
    char needle_package[BUNDLE_MAX_APP_ID + 32], needle_label[BUNDLE_MAX_META_VALUE + 32];
    snprintf(needle_package, sizeof needle_package, "package: name='%s'", package);
    snprintf(needle_label, sizeof needle_label, "application-label:'%s'", name);
    if (!strstr(badging, needle_package)) bundle_fatal("generated APK has the wrong application ID");
    if (!strstr(badging, needle_label)) bundle_fatal("generated APK has the wrong launcher label");

    printf("%s: %s (%s, %s)\n", b->app_id, output_abs, package, version);
    pkg_remove_tree(stage);
    return 0;
}
