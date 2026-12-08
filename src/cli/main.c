#define _GNU_SOURCE

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "cli.h"

int main(int argc, char **argv) {
  const char *command = NULL, *input = NULL, *output = NULL, *version = NULL,
             *data_root = NULL;
  const char *kind_name = "app";
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--kind") && i + 1 < argc) {
      kind_name = argv[++i];
    } else if (!strcmp(argv[i], "--version") && i + 1 < argc) {
      version = argv[++i];
    } else if (!strcmp(argv[i], "-o") && i + 1 < argc) {
      output = argv[++i];
    } else if (!strcmp(argv[i], "--data-root") && i + 1 < argc) {
      data_root = argv[++i];
    } else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
      puts("usage: zi build|run|web|android-assets|publish|fetch INPUT [-o DIR] "
           "[--kind app|library] [--version V] [--data-root DIR]");
      return 0;
    } else if (argv[i][0] != '-' && !command) {
      command = argv[i];
    } else if (argv[i][0] != '-' && !input) {
      input = argv[i];
    } else {
      bundle_fatal("usage: zi build|run|web|android-assets|publish|fetch INPUT "
                   "[-o DIR] [--kind app|library] [--version V] [--data-root DIR]");
    }
  }
  if (!command || !input) {
    bundle_fatal("usage: zi build|run|web|android-assets|publish|fetch INPUT");
  }
  int build_like = !strcmp(command, "build") || !strcmp(command, "run") ||
                   !strcmp(command, "web") || !strcmp(command, "android-assets");
  if (!strcmp(command, "publish") && !(version && *version)) {
    bundle_fatal("publish requires an explicit --version");
  }
  if (!build_like && strcmp(command, "publish") && strcmp(command, "fetch")) {
    bundle_fatal("unknown command: %s", command);
  }
  if (strcmp(kind_name, "app") && strcmp(kind_name, "library")) {
    bundle_fatal("--kind must be app or library");
  }

  Manifest m;
  char directory[4096];
  const char *root = NULL;
  if (!strcmp(command, "fetch")) {
    memset(&m, 0, sizeof m);
    snprintf(m.registry, sizeof m.registry, "https://git.waozi.xyz");
    root = input;
    char cwd[4096];
    if (!getcwd(cwd, sizeof cwd)) {
      snprintf(cwd, sizeof cwd, ".");
    }
    snprintf(directory, sizeof directory, "%s", cwd);
  } else {
    char manifest_abs[4096];
    if (!realpath(input, manifest_abs)) {
      bundle_fatal("%s: %s", input, strerror(errno));
    }
    manifest_load(manifest_abs, &m);
    char *slash = strrchr(manifest_abs, '/');
    snprintf(m.directory, sizeof m.directory, "%.*s",
             slash ? (int)(slash - manifest_abs) : 1, manifest_abs);
    snprintf(directory, sizeof directory, "%s", m.directory);
    if (!strcmp(command, "publish")) {
      char version_full[128];
      snprintf(version_full, sizeof version_full, "%s", version);
      return publish_manifest(&m, version_full);
    }
    check_module_id(m.app_id);
    if (!m.app_id[0] || !m.app_source[0]) {
      bundle_fatal("manifest is missing the [app] id and source");
    }
    resolver_add_root(&m, m.app_id, m.app_source);
    root = m.app_id;
  }

  Resolver r;
  resolver_setup(&r, &m);
  resolve_image(&r, root, !strcmp(kind_name, "app"));
  char out[4096];
  if (output) {
    pkg_resolve_output(output, out, sizeof out);
  } else {
    pkg_path(out, sizeof out, directory, "build");
  }
  pkg_mkdir_p(out);
  write_graph(&r, root, out);
  ImageInfo *item = resolver_find(&r, root);
  printf("%s: %s\n", root, item->path);

  if (!strcmp(command, "android-assets")) {
    stage_assets(&r, root, out);
    return 0;
  }
  if (!strcmp(command, "build")) {
    return 0;
  }
  if (strcmp(command, "run") && strcmp(command, "web")) {
    return 0;
  }
  int total = 3 + r.nimages * 2;
  if (total > 254) {
    bundle_fatal("too many module images for one command line");
  }
  char argv_new[256][4096];
  char *run[256];
  int n = 0;
  if (!strcmp(command, "run")) {
    snprintf(argv_new[n++], sizeof argv_new[0], "build/app-x11");
  } else {
    char web_out[4096];
    pkg_path(web_out, sizeof web_out, out, "web");
    snprintf(argv_new[n++], sizeof argv_new[0], "build/zi2web");
    snprintf(argv_new[n], sizeof argv_new[0], "%s", item->path);
    run[n] = argv_new[n];
    n++;
    snprintf(argv_new[n++], sizeof argv_new[0], "-o");
    snprintf(argv_new[n++], sizeof argv_new[0], "%s", web_out);
  }
  if (!strcmp(command, "run")) {
    snprintf(argv_new[n], sizeof argv_new[0], "%s", item->path);
    run[n] = argv_new[n];
    n++;
    for (int i = 0; i < r.nimages; i++) {
      snprintf(argv_new[n++], sizeof argv_new[0], "--module");
      snprintf(argv_new[n], sizeof argv_new[0], "%s=%s", r.images[i].id,
               r.images[i].path);
      run[n] = argv_new[n];
      n++;
    }
    if (data_root) {
      char data_abs[4096];
      if (!realpath(data_root, data_abs)) {
        bundle_fatal("%s: %s", data_root, strerror(errno));
      }
      snprintf(argv_new[n++], sizeof argv_new[0], "--data-root");
      snprintf(argv_new[n++], sizeof argv_new[0], "%s", data_abs);
    }
  }
  for (int i = 0; i < n; i++) {
    run[i] = argv_new[i];
  }
  run[n] = NULL;
  return pkg_run(run, environ);
}
