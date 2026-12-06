#define _GNU_SOURCE

#include <ctype.h>
#include <ftw.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/cli/package.h"

void bundle_fatal(const char *fmt, ...) {
    va_list ap;
    fputs("zi2deb: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static const struct {
    const char *category;
    const char *section;
} desktop_sections[] = {
    {"Utility", "utils"}, {"Development", "devel"}, {"Game", "games"},
    {"Education", "education"}, {"Network", "net"}, {"Graphics", "graphics"},
    {"Office", "office"}, {"AudioVideo", "sound"}, {"System", "admin"},
};

/* counter -> ziran-counter; owner/counter uses the app name. */
static void debian_package(const char *app_id, char *out, size_t cap) {
    const char *slash = strrchr(app_id, '/');
    const char *app = slash ? slash + 1 : app_id;
    if (!*app)
        bundle_fatal("metadata ID cannot be mapped to a Debian package name");
    char raw[BUNDLE_MAX_APP_ID + 8];
    size_t used = (size_t)snprintf(raw, sizeof raw, "ziran-%s", app);
    for (size_t i = 0; i < used; i++) {
        unsigned char c = (unsigned char)raw[i];
        raw[i] = isalnum(c) ? (char)tolower(c) : '-';
    }
    size_t n = 0;
    for (size_t i = 0; i < used; i++) {
        if (raw[i] == '-' && (!n || out[n - 1] == '-')) continue;
        if (n + 2 >= cap) bundle_fatal("metadata ID cannot be mapped to a Debian package name");
        out[n++] = raw[i];
    }
    while (n && out[n - 1] == '-') n--;
    out[n] = 0;
    if (!n || !isalnum((unsigned char)out[0]))
        bundle_fatal("metadata ID cannot be mapped to a Debian package name");
    for (size_t i = 1; out[i]; i++)
        if (!(isalnum((unsigned char)out[i]) || out[i] == '+' || out[i] == '.' || out[i] == '-'))
            bundle_fatal("metadata ID cannot be mapped to a Debian package name");
}

/* 0.1.0-beta1 -> 0.1.0~beta1; missing numeric components become 0. */
static void debian_version(const char *version, char *out, size_t cap) {
    const char *p = version;
    const char *comps[3] = {0};
    size_t lens[3] = {0};
    for (int i = 0; i < 3; i++) {
        if (i) {
            if (*p != '.' || !isdigit((unsigned char)p[1])) break;
            p++;
        }
        if (!isdigit((unsigned char)*p)) break;
        comps[i] = p;
        while (isdigit((unsigned char)*p)) p++;
        lens[i] = (size_t)(p - comps[i]);
    }
    int ok = 1;
    const char *suffix = NULL;
    if (*p) {
        if (*p == '-' || *p == '+' || *p == '~' || *p == '.') {
            suffix = p + 1;
            for (const char *q = suffix; *q; q++)
                if (!(isalnum((unsigned char)*q) || *q == '.' || *q == '+' || *q == '-')) ok = 0;
        } else ok = 0;
    }
    if (!ok) bundle_fatal("version must contain Debian-compatible numeric components");
    size_t used = 0;
    for (int i = 0; i < 3; i++) {
        if (i) {
            if (used + 1 >= cap) bundle_fatal("version is too long");
            out[used++] = '.';
        }
        if (comps[i]) {
            if (used + lens[i] + 1 >= cap) bundle_fatal("version is too long");
            memcpy(out + used, comps[i], lens[i]);
            used += lens[i];
        } else {
            if (used + 1 >= cap) bundle_fatal("version is too long");
            out[used++] = '0';
        }
    }
    if (suffix && *suffix) {
        if (used + strlen(suffix) + 1 >= cap) bundle_fatal("version is too long");
        out[used++] = '~';
        while (*suffix) out[used++] = *suffix++;
    }
    out[used] = 0;
}

/* "Name <address@example.invalid>" -> maintainer field with a stripped name. */
static void debian_maintainer(const char *author, char *out, size_t cap) {
    while (*author == ' ' || *author == '\t') author++;
    const char *lt = strchr(author, '<');
    const char *gt = lt ? strchr(lt, '>') : NULL;
    int bad = !lt || !gt || gt[1];
    if (!bad) {
        const char *name_end = lt;
        while (name_end > author && (name_end[-1] == ' ' || name_end[-1] == '\t')) name_end--;
        bad = name_end == author;
        for (const char *q = author; !bad && q < lt; q++)
            bad = *q == '<' || *q == '>' || *q == '\n';
        const char *email = lt + 1;
        if (!bad && !memchr(email, '@', (size_t)(gt - email))) bad = 1;
        for (const char *q = email; !bad && q < gt; q++)
            bad = *q == '<' || *q == '>' || *q == '\n';
        if (!bad) {
            size_t name_len = (size_t)(name_end - author);
            size_t email_len = (size_t)(gt - email);
            if (name_len + email_len + 4 >= cap) bad = 1;
            else {
                memcpy(out, author, name_len);
                out[name_len] = 0;
                strcat(out, " <");
                strncat(out, email, email_len);
                strcat(out, ">");
            }
        }
    }
    if (bad) bundle_fatal("author metadata must use Name <address@example.invalid>");
}

static const char *debian_section(const Bundle *b) {
    for (int i = 0;; i++) {
        char key[32];
        snprintf(key, sizeof key, "categories.%d", i);
        const char *value = pkg_meta(b, key);
        if (!value) break;
        for (size_t s = 0; s < sizeof desktop_sections / sizeof desktop_sections[0]; s++)
            if (!strcmp(value, desktop_sections[s].category)) return desktop_sections[s].section;
    }
    bundle_fatal("metadata categories must include one of: Utility, Development, Game, "
                 "Education, Network, Graphics, Office, AudioVideo, System");
    return NULL;
}

static void put_line(FILE *file, const char *text) {
    for (const unsigned char *p = (const unsigned char *)text; *p; p++)
        if (*p >= 32 && *p != 127) fputc(*p, file);
}

static void write_control(FILE *file, const Bundle *b, const char *package, const char *version,
                          const char *owner, const char *section, const char *arch,
                          int installed_size) {
    const char *description = pkg_require(b, "description");
    const char *homepage = pkg_meta(b, "homepage");
    const char *nl = strchr(description, '\n');
    size_t first_len = nl ? (size_t)(nl - description) : strlen(description);
    fprintf(file, "Package: %s\n", package);
    fprintf(file, "Version: %s\n", version);
    fprintf(file, "Architecture: %s\n", arch);
    fputs("Maintainer: ", file);
    put_line(file, owner);
    fprintf(file, "\nInstalled-Size: %d\n", installed_size);
    fprintf(file, "Section: %s\nPriority: optional\n", section);
    if (homepage && *homepage) {
        fputs("Homepage: ", file);
        put_line(file, homepage);
        fputc('\n', file);
    }
    fputs("Depends: libx11-6, libsqlite3-0\n", file);
    fputs("Description: ", file);
    if (first_len) fprintf(file, "%.*s\n", (int)first_len, description);
    else fprintf(file, "%s\n", pkg_require(b, "name"));
    if (nl) {
        const char *p = nl + 1;
        while (*p) {
            const char *end = strchr(p, '\n');
            size_t len = end ? (size_t)(end - p) : strlen(p);
            fprintf(file, "%s%.*s\n", len ? " " : " .", (int)len, p);
            if (!end) break;
            p = end + 1;
        }
    }
}

/* mkdir() honors umask; dpkg-deb requires normalized permissions. */
static int fix_modes(const char *path, const struct stat *st, int flags, struct FTW *ftw) {
    (void)flags;
    (void)ftw;
    return S_ISDIR(st->st_mode) ? chmod(path, 0755) : 0;
}

int main(int argc, char **argv) {
    const char *input = NULL, *output = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            puts("usage: zi2deb INPUT.zx [-o OUTPUT.deb]");
            return 0;
        }
        if (!strcmp(argv[i], "-o") && i + 1 < argc && !output) output = argv[++i];
        else if (argv[i][0] != '-' && !input) input = argv[i];
        else bundle_fatal("usage: zi2deb INPUT.zx [-o OUTPUT.deb]");
    }
    if (!input) bundle_fatal("usage: zi2deb INPUT.zx [-o OUTPUT.deb]");

    const char *needed[] = {"cc", "make", "dpkg-deb", "dpkg"};
    for (size_t i = 0; i < sizeof needed / sizeof needed[0]; i++)
        if (!pkg_have_command(needed[i]))
            bundle_fatal("required command is not available: %s", needed[i]);

    PkgBundle *pkg = pkg_load(input);
    Bundle *b = &pkg->b;
    const char *name = pkg_require(b, "name");
    pkg_require(b, "description");
    char package[BUNDLE_MAX_APP_ID + 8], version[128], owner[BUNDLE_MAX_META_VALUE + 4];
    debian_package(b->app_id, package, sizeof package);
    debian_version(pkg_require(b, "version"), version, sizeof version);
    debian_maintainer(pkg_require(b, "author"), owner, sizeof owner);
    const char *slash = strrchr(b->app_id, '/');
    char launcher[BUNDLE_MAX_APP_ID + 8];
    snprintf(launcher, sizeof launcher, "ziran-%s", slash ? slash + 1 : b->app_id);
    for (char *p = launcher + 4; *p; p++) *p = (char)tolower((unsigned char)*p);
    const char *section = debian_section(b);
    const Asset *icon = pkg_asset(b, ASSET_ICON);
    if (!icon) bundle_fatal("Debian packaging requires an embedded icon asset");

    char output_abs[4096];
    if (output) pkg_resolve_output(output, output_abs, sizeof output_abs);
    else {
        char default_path[4096];
        snprintf(default_path, sizeof default_path, "build/%s.deb", launcher);
        pkg_resolve_output(default_path, output_abs, sizeof output_abs);
    }

    int capture_status;
    char *multiarch_argv[] = {"cc", "-print-multiarch", NULL};
    char *multiarch = pkg_capture(multiarch_argv, &capture_status, 0);
    if (capture_status) bundle_fatal("cannot determine the multiarch triplet");
    char *nl = strchr(multiarch, '\n');
    if (nl) *nl = 0;
    char sqlite[4096];
    snprintf(sqlite, sizeof sqlite, "/usr/lib/%s/libsqlite3.so.0", multiarch);
    struct stat st;
    if (stat(sqlite, &st) || !S_ISREG(st.st_mode))
        bundle_fatal("system SQLite shared library is required to build the packaged runtime");

    char *stage = pkg_temp_dir("zi2deb");
    char build_dir[4096], runtime_bin[4096], root[4096], path[4096], sub[4096];
    pkg_path(build_dir, sizeof build_dir, stage, "runtime");
    pkg_mkdir_p(build_dir);
    pkg_path(runtime_bin, sizeof runtime_bin, build_dir, "ziran-runtime");

    const char *home = getenv("HOME");
    if (!home || !*home) home = "/root";
    char include_dir[4096], ldlibs[4096];
    snprintf(include_dir, sizeof include_dir, "-Isrc -I%s/.local/sqlite3/include", home);
    snprintf(ldlibs, sizeof ldlibs, "-lX11 %s", sqlite);
    char **env = pkg_env("CC", "cc", "BIN", runtime_bin, "SQLITE_HOME", "/usr",
                         "CPPFLAGS", include_dir, "LDFLAGS", "-Wl,--gc-sections -Wl,--as-needed",
                         "LDLIBS", ldlibs, (char *)NULL);
    char *make_argv[] = {"make", "-s", runtime_bin, NULL};
    int status = pkg_run(make_argv, env);
    if (status) bundle_fatal("runtime build failed with status %d", status);

    pkg_path(root, sizeof root, stage, "root");
    pkg_path(path, sizeof path, root, "usr/lib/ziran/bin");
    pkg_mkdir_p(path);
    pkg_path(path, sizeof path, root, "usr/share/ziran/apps");
    pkg_mkdir_p(path);
    pkg_path(path, sizeof path, root, "usr/bin");
    pkg_mkdir_p(path);
    pkg_path(path, sizeof path, root, "usr/share/pixmaps");
    pkg_mkdir_p(path);
    pkg_path(path, sizeof path, root, "usr/share/applications");
    pkg_mkdir_p(path);
    pkg_path(sub, sizeof sub, root, "usr/share/doc");
    snprintf(path, sizeof path, "%s/%s", sub, package);
    pkg_mkdir_p(path);

    pkg_copy(runtime_bin, pkg_path(path, sizeof path, root, "usr/lib/ziran/bin/ziran-runtime"), 0755);

    char app_file[BUNDLE_MAX_APP_ID + 8];
    {
        const char *slash = strrchr(b->app_id, '/');
        const char *app = slash ? slash + 1 : b->app_id;
        snprintf(app_file, sizeof app_file, "%s", app);
    }
    snprintf(path, sizeof path, "%s/usr/share/ziran/apps/%s.zx", root, app_file);
    pkg_write(path, pkg->data, pkg->len, 0644);

    snprintf(path, sizeof path, "%s/usr/bin/%s", root, launcher);
    {
        FILE *file = fopen(path, "w");
        if (!file) bundle_fatal("cannot write %s: %s", path, strerror(errno));
        fprintf(file, "#!/bin/sh\nexec /usr/lib/ziran/bin/ziran-runtime /usr/share/ziran/apps/%s.zx \"$@\"\n",
                app_file);
        if (fclose(file)) bundle_fatal("cannot write %s: %s", path, strerror(errno));
        if (chmod(path, 0755)) bundle_fatal("cannot chmod %s: %s", path, strerror(errno));
    }

    snprintf(path, sizeof path, "%s/usr/share/pixmaps/%s.%s", root, launcher,
             asset_extension(icon->format));
    pkg_write(path, icon->data, (size_t)icon->len, 0644);

    snprintf(path, sizeof path, "%s/usr/share/applications/%s.desktop", root, launcher);
    {
        FILE *file = fopen(path, "w");
        if (!file) bundle_fatal("cannot write %s: %s", path, strerror(errno));
        fputs("[Desktop Entry]\nType=Application\nVersion=1.0\nName=", file);
        put_line(file, name);
        fputs("\nComment=", file);
        put_line(file, pkg_require(b, "description"));
        fprintf(file, "\nExec=%s\nIcon=/usr/share/pixmaps/%s.%s\nCategories=%s;X-Ziran;\nTerminal=false\n",
                launcher, launcher, asset_extension(icon->format), section);
        if (fclose(file)) bundle_fatal("cannot write %s: %s", path, strerror(errno));
    }

    snprintf(path, sizeof path, "%s/usr/share/doc/%s/copyright", root, package);
    {
        FILE *file = fopen(path, "w");
        if (!file) bundle_fatal("cannot write %s: %s", path, strerror(errno));
        fputs("Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/\n", file);
        fputs("Upstream-Name: ", file);
        put_line(file, name);
        fputc('\n', file);
        const char *source = pkg_meta(b, "repository");
        if (!source || !*source) source = pkg_meta(b, "homepage");
        fputs("Source: ", file);
        if (source && *source) put_line(file, source);
        fputc('\n', file);
        const char *license = pkg_meta(b, "license");
        fputs("\nFiles: *\nCopyright: ", file);
        put_line(file, owner);
        fprintf(file, "\nLicense: %s\n", license && *license ? license : "unknown");
        if (fclose(file)) bundle_fatal("cannot write %s: %s", path, strerror(errno));
    }

    char usr[4096];
    pkg_path(usr, sizeof usr, root, "usr");
    char *du_argv[] = {"du", "-k", "--apparent-size", "-s", usr, NULL};
    char *du_out = pkg_capture(du_argv, &capture_status, 0);
    if (capture_status) bundle_fatal("cannot measure the package tree");
    int installed_size = (int)strtol(du_out, NULL, 10);
    char *arch_argv[] = {"dpkg", "--print-architecture", NULL};
    char *arch = pkg_capture(arch_argv, &capture_status, 0);
    if (capture_status) bundle_fatal("cannot determine the host architecture");
    nl = strchr(arch, '\n');
    if (nl) *nl = 0;

    snprintf(path, sizeof path, "%s/DEBIAN", root);
    pkg_mkdir_p(path);
    pkg_path(path, sizeof path, root, "DEBIAN/control");
    {
        FILE *file = fopen(path, "w");
        if (!file) bundle_fatal("cannot write %s: %s", path, strerror(errno));
        write_control(file, b, package, version, owner, section, arch, installed_size);
        if (fclose(file)) bundle_fatal("cannot write %s: %s", path, strerror(errno));
    }

    if (nftw(root, fix_modes, 64, FTW_PHYS))
        bundle_fatal("cannot normalize package tree permissions");

    char *build_argv[] = {"dpkg-deb", "--build", "--root-owner-group", root, output_abs, NULL};
    if (pkg_run(build_argv, environ)) bundle_fatal("dpkg-deb --build failed");
    char *info_argv[] = {"dpkg-deb", "--info", output_abs, NULL};
    if (pkg_run(info_argv, environ)) bundle_fatal("the archive does not pass dpkg-deb --info");
    char *contents_argv[] = {"dpkg-deb", "--contents", output_abs, NULL};
    if (pkg_run(contents_argv, environ)) bundle_fatal("the archive does not pass dpkg-deb --contents");

    printf("%s: %s (%s %s for %s)\n", b->app_id, output_abs, package, version, launcher);
    pkg_remove_tree(stage);
    return 0;
}
