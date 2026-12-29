#define _POSIX_C_SOURCE 200809L
#include "reader.h"
#include <math.h>
#include <stdio.h>
#include <time.h>
#include <string.h>

static double milliseconds(clockid_t clock) {
  struct timespec ts;
  clock_gettime(clock, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void insert(double *times, int i, double elapsed) {
  while (i && times[i - 1] > elapsed) {
    times[i] = times[i - 1];
    i--;
  }
  times[i] = elapsed;
}

static unsigned mixed_pixel(int x, int y, int spot) {
  if (x >= 32 && x < 288 && y >= 32 && y < 96) {
    return 0xff0000u | (287 - x) * 0x0101u;
  }
  if (y < 768) {
    unsigned level = (x / 8 + y / 3) % 256;
    if (spot) {
      unsigned pale = 255 - (level * level + 127) / 255;
      return 0xff0000u | pale * 0x0101u;
    }
    return (level << 16) | ((255 - level) << 8) | (level / 2);
  }
  unsigned gray = x < 512 ? 255 - (x / 32) * 17 : x % 256;
  return gray * 0x010101u;
}

static unsigned char reference[768 * 768 * 3];

static int measure(const unsigned char *input, size_t length, const char *mode) {
  int requirements = !strcmp(mode, "requirement")    ? 1
                     : !strcmp(mode, "requirements") ? 27
                                                     : 0;
  int external = !strcmp(mode, "external-profile");
  int profiles = !strcmp(mode, "profile") || !strcmp(mode, "compressed-profile");
  int maps = !strcmp(mode, "map") ? 1 : !strcmp(mode, "atlas") ? 16 : 0;
  int columns = !strcmp(mode, "portfolio") ? 64 : !strcmp(mode, "narrow") ? 4 : 0;
  int articles = !strcmp(mode, "articles");
  int repeated = !strcmp(mode, "repeated");
  int ascending = !strcmp(mode, "ascending");
  int screens = !strcmp(mode, "screens");
  int destinations = articles || repeated || screens || ascending ||
                             !strcmp(mode, "legacy") || !strcmp(mode, "named") ||
                             !strcmp(mode, "many") || !strcmp(mode, "four") ||
                             !strcmp(mode, "wide") || !strcmp(mode, "branched") ||
                             !strcmp(mode, "destinations")
                         ? 480
                     : !strcmp(mode, "large")  ? 48
                     : !strcmp(mode, "single") ? 1
                                               : 0;
  int soft = !strcmp(mode, "masked");
  int bilevel = !strcmp(mode, "bilevel");
  int binary = !strcmp(mode, "key") || !strcmp(mode, "explicit");
  int optional = !strcmp(mode, "optional")         ? 64
                 : !strcmp(mode, "optional-dense") ? 32
                                                   : 0;
  int knockout = !strcmp(mode, "knockout");
  int groups = knockout || !strcmp(mode, "layers");
  int mask = !strcmp(mode, "Alpha") || !strcmp(mode, "Luminosity");
  int transfer = !strcmp(mode, "transfer");
  int components = !strcmp(mode, "components");
  int stitching = !strcmp(mode, "stitching");
  int patch = !strcmp(mode, "coons") ? 6 : !strcmp(mode, "tensor") ? 7 : 0;
  int seam = !strcmp(mode, "patch-seam");
  int mesh = patch || seam || !strcmp(mode, "mesh") || !strcmp(mode, "mesh-blank");
  int blank_mesh = !strcmp(mode, "mesh-blank");
  int gradient = !strcmp(mode, "gradient");
  int spot = !strcmp(mode, "separation");
  int mixed = spot || !strcmp(mode, "mixed");
  int calibrated = !strcmp(mode, "calibrated");
  int hand = !strcmp(mode, "hand");
  int lab = !strcmp(mode, "lab");
  int edge = destinations || columns || maps || profiles || external || requirements
                 ? 120
             : optional || groups || mask || transfer || components || stitching ||
                     gradient || mesh || hand
                 ? 512
             : lab                     ? 302
             : calibrated              ? 768
             : soft || binary || mixed ? 1024
                                       : 2048;
  int width = lab ? 298 : edge;
  double times[9], cpu[9], checks[9], totals[9];
  for (int i = -1; i < 9; i++) {
    PdfPage page = {0};
    double start = milliseconds(CLOCK_MONOTONIC);
    double used = milliseconds(CLOCK_PROCESS_CPUTIME_ID);
    int ok = pdf_read_page(input, length, 0, edge, &page);
    used = milliseconds(CLOCK_PROCESS_CPUTIME_ID) - used;
    double elapsed = milliseconds(CLOCK_MONOTONIC) - start;
    double verify = milliseconds(CLOCK_MONOTONIC);
    if (!ok ||
        page.count != (destinations ? 1500
                       : hand       ? 1
                                    : 2) ||
        strcmp(page.text, mixed || gradient ? "Elevation" : "") ||
        page.annotation_count != (size_t)destinations ||
        page.width != (hand ? 128 : width) || page.height != (hand ? 128 : edge) ||
        cairo_image_surface_get_width(page.surface) != width ||
        cairo_image_surface_get_height(page.surface) != edge) {
      return 1;
    }
#ifndef BEFORE_REQUIREMENTS
    if (requirements) {
      const char *kinds[] = {"3DMarkup",
                             "AcroFormInteract",
                             "Action",
                             "Attachment",
                             "AttachmentEditing",
                             "Collection",
                             "CollectionEditing",
                             "DPartInteract",
                             "DigSig",
                             "DigSigMDP",
                             "DigSigValidation",
                             "EnableJavaScripts",
                             "Encryption",
                             "Geospatial2D",
                             "Geospatial3D",
                             "Markup",
                             "Multimedia",
                             "Navigation",
                             "OCAutoStates",
                             "OCInteract",
                             "PRC",
                             "RichMedia",
                             "STEP",
                             "SeparationSimulation",
                             "Transitions",
                             "U3D",
                             "glTF"};
      if (!page.requirements_complete ||
          page.requirement_count != (size_t)requirements) {
        return 1;
      }
      for (int j = 0; j < requirements; j++) {
        const PdfRequirement *r = page.requirements + j;
        int target = j == 12 ? 11 : j >= 8 && j <= 10 ? 10 : 0;
        if (strcmp(r->kind, kinds[j]) || r->penalty != j || !r->version ||
            strcmp(r->version, "2.0") || r->extension_count || r->handler_count != 2 ||
            strcmp(r->handlers[0].kind, "NoOp") || r->handlers[0].script ||
            strcmp(r->handlers[1].kind, "JS") || !r->handlers[1].script ||
            strcmp(r->handlers[1].script, "Nñ") || r->target_number != target ||
            r->target_generation ||
            (target ? (!r->filter ||
                       strcmp(r->filter, target == 11 ? "Standard" : "Adobe.PPKLite"))
                    : r->filter != NULL)) {
          return 1;
        }
      }
    }
#endif
#ifndef BEFORE_OUTPUT_INTENTS
    if (external) {
      if (!page.page_output_intents || page.output_intent_count != 1 ||
          strcmp(page.output_intents[0].identifier, "Press") ||
          page.output_intents[0].profile.number) {
        return 1;
      }
#ifndef BEFORE_PROFILE_REFERENCE
      const PdfProfileReference *ref = page.output_intents[0].reference;
      if (!page.output_intents_complete || !ref || !ref->name ||
          strcmp(ref->name, "Prüfen") || !ref->space || strcmp(ref->space, "CMYK") ||
          !ref->version_hex || strcmp(ref->version_hex, "04300000") ||
          !ref->checksum_hex ||
          strcmp(ref->checksum_hex, "00ff112233445566778899aabbccddee") ||
          ref->colorants.count != 4 || ref->urls.count != 2 ||
          strcmp(ref->urls.items[0], "https://www.color.org/profiles/") ||
          strcmp(ref->urls.items[1], "https://www.color.org/registry/")) {
        return 1;
      }
      const char *inks[] = {"Cyan", "Magenta", "Yellow", "Black"};
      for (int k = 0; k < 4; k++) {
        if (strcmp(ref->colorants.items[k], inks[k])) {
          return 1;
        }
      }
#else
      if (page.output_intents_complete) {
        return 1;
      }
#endif
    }
    if (profiles) {
      if (!page.output_intents_complete || !page.page_output_intents ||
          page.output_intent_count != 1) {
        return 1;
      }
      const PdfOutputIntent *o = page.output_intents;
      if (strcmp(o->identifier, "Press") || o->profile.number != 9 ||
          o->profile.components != 1 || strcmp(o->profile.space, "GRAY") ||
          strcmp(o->profile.version, "2.1.0") ||
          o->profile.decoded_length != o->profile.declared_length ||
          o->profile.decoded_length <= 132) {
        return 1;
      }
    }
#endif
    if (maps) {
#ifndef BEFORE_GEO
      if (!page.viewports_complete || page.viewport_count != (size_t)maps) {
        return 1;
      }
      for (int j = 0; j < maps; j++) {
        const PdfGeospatial *g = page.viewports[j].geo;
        double x = 30 * (j % 4), y = 30 * (j / 4);
        double local[] = {x, y, x, y + 30, x + 30, y + 30, x + 30, y};
        double ground[] = {300 + j, 400, 298 + j, 600, 398 + j, 605, 400 + j, 405};
        if (!g || g->source.epsg != 3857 || g->page_points.count != 8 ||
            g->ground_points.count != 8 ||
            memcmp(g->page_points.values, local, sizeof local) ||
            memcmp(g->ground_points.values, ground, sizeof ground)) {
          return 1;
        }
      }
#elif !defined(BEFORE_VIEWPORTS)
      /* Pre-GEO readers rejected the registration but still drew the page. */
      if (page.viewports_complete || page.viewport_count) {
        return 1;
      }
#endif
    }
    if (destinations) {
      if (!page.links_complete || !page.annotations_complete ||
          page.link_count != (screens ? 0 : (size_t)destinations)) {
        return 1;
      }
#ifndef BEFORE_ARTICLES
      if (!page.articles_complete || page.article_count != (size_t)articles) {
        return 1;
      }
      if (articles) {
        if (page.articles[0].bead_count != (size_t)destinations) {
          return 1;
        }
        for (int j = 0; j < destinations; j++) {
          const PdfBead *b = &page.articles[0].beads[j];
          if (b->page != 0 || b->page_order != destinations - 1 - j ||
              b->rect[0] != j % 32 || b->rect[1] != j / 32 ||
              b->rect[2] != j % 32 + 1 || b->rect[3] != j / 32 + 1) {
            return 1;
          }
        }
      }
#endif
      for (int j = 0; j < destinations; j++) {
        if (screens) {
          if (strcmp(page.annotations[j].subtype, "Screen")) {
            return 1;
          }
#ifndef BEFORE_PAGE_ACTIONS
          if (!page.page_actions_complete ||
              page.page_action_count != (size_t)destinations) {
            return 1;
          }
          const PdfLink *event = &page.page_actions[j];
          if (event->annotation != j || event->page != 1499 - j ||
              strcmp(event->trigger, "A") || strcmp(event->action, "GoTo") ||
              strcmp(event->fit, "Fit")) {
            return 1;
          }
#endif
          continue;
        }
        const PdfLink *link = &page.links[j];
        if (link->annotation != j ||
            link->page != (repeated    ? 1499
                           : ascending ? 1020 + j
                                       : 1499 - j) ||
            strcmp(link->fit, "Fit") || strcmp(link->action, "Dest") ||
            strcmp(page.annotations[j].subtype, "Link")) {
          return 1;
        }
      }
    }
#ifndef BEFORE_COLLECTION
    if (columns) {
      const PdfCollection *c = &page.collection;
      if (!c->complete || !page.files_complete || page.file_count != 256 ||
          c->rows != 256 || c->columns != (size_t)columns) {
        return 1;
      }
      for (size_t row = 0; row < c->rows; row++) {
        for (size_t col = 0; col < c->columns; col++) {
          const PdfCollectionCell *v = c->cells + row * c->columns + col;
          if (!v->numeric || v->number != row * 100 + col || v->prefix || v->text) {
            return 1;
          }
        }
      }
    }
#else
    if (columns) {
      return 1;
    }
#endif
    cairo_surface_flush(page.surface);
    unsigned char *data = cairo_image_surface_get_data(page.surface);
    int stride = cairo_image_surface_get_stride(page.surface);
    for (int y = 0; y < edge; y++) {
      const uint32_t *row = (const uint32_t *)(data + stride * y);
      for (int x = 0; x < width; x++) {
        unsigned alpha = (x + y) % 256;
        unsigned expected =
            soft ? 0xff0000u | (255 - alpha) * 0x0101u : (x % 256) * 0x010101u;
        if (bilevel) {
          expected = ((x + y) / 16) % 2 ? 0xffffffu : 0;
        }
        if (binary) {
          expected = (x + y) % 2 ? 0xffffffu : 0xff0000u;
        }
        if (mixed) {
          expected = mixed_pixel(x, y, spot);
        }
        if (optional) {
          expected = (511 - y) % 32 < 14 && x % optional < optional - 2 ? 0 : 0xffffff;
        }
        if (groups) {
          int first = x % 8 < 5 && 511 - y < 80 + (x / 8) * 53 % 420;
          int second = x % 8 >= 2 && x % 8 < 7 && y >= 256;
          if (knockout) {
            expected = second ? 0x006699 : first ? 0x996600 : 0x00ff00;
          } else {
            expected = first && second   ? 0x002900
                       : first || second ? 0x006600
                                         : 0x00ff00;
          }
        }
        if (mask) {
          static const unsigned levels[] = {255, 153, 51, 0};
          unsigned a = levels[y / 128];
          int covered = x % 4 < 3 && 511 - y < 128 + (x / 4) * 37 % 385;
          expected = covered ? (255 - (a * a + 127) / 255) * 0x010101u : 0xffffffu;
        }
        if (transfer) {
          unsigned r = x % 256, g = 255 - y % 256, b = (x + y) % 256;
          expected = (((r * r + 127) / 255) << 16) | (g << 8) | b;
        }
        if (components) {
          unsigned red = 17 * (x / 32), blue = 255 - red;
          unsigned green = 2 * (red < blue ? red : blue);
          expected = (red << 16) | (green << 8) | blue;
        }
        if (stitching) {
          static const unsigned bands[] = {0xff0000, 0x00ff00, 0x0000ff, 0xffff00};
          expected = bands[x / 2 % 4];
        }
        if (mesh) {
          unsigned red = ((2 * x + 1) * 255 + 512) / 1024,
                   green = ((1023 - 2 * y) * 255 + 512) / 1024;
          unsigned blue = x > y ? ((x - y) * 255 + 256) / 512 : 0;
          if (seam) {
            red = blue = 0;
          }
          if (patch) {
            double v = (511.5 - y) / 512., a = patch == 6 ? .6 : 1.8 * v * (1 - v),
                   t = (x + .5) / 512.;
            double u = 2 * t / (1 + a + sqrt((1 + a) * (1 + a) - 4 * a * t));
            int observed = (row[x] >> 16) & 255;
            if (fabs(observed - round(255 * u)) > 1) {
              return 2;
            }
            if ((row[x] & 65535) != (green << 8)) {
              return 2;
            }
            continue;
          }
          expected = blank_mesh ? 0xffffffu : (red << 16) | (green << 8) | blue;
        }
        if (gradient) {
          unsigned col = x % 256, extent = 64 + ((y / 4) * 17 + (x / 256) * 53) % 192;
          unsigned green = col < 128 ? 2 * col : col == 128 ? 255 : 512 - 2 * col;
          expected = (y % 4 && col < extent) ? (col << 16) | (green << 8) | (255 - col)
                                             : 0xffffffu;
        }
        if (calibrated || lab || hand) {
          const unsigned char *rgb = reference + 3 * (y * width + x);
          expected = (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
        }
        if (destinations || columns || maps || profiles || external || requirements) {
          expected = x < 60 ? 0xff0000 : 0xffffff;
        }
        if ((row[x] & 0xffffff) != expected) {
          fprintf(stderr, "Pixel %d,%d expected %06x observed %06x\n", x, y, expected,
                  row[x] & 0xffffff);
          return 2;
        }
      }
    }
    double checked = milliseconds(CLOCK_MONOTONIC) - verify;
    pdf_page_clear(&page);
    if (i >= 0) {
      insert(times, i, elapsed);
      insert(cpu, i, used);
      insert(checks, i, checked);
      insert(totals, i, elapsed + checked);
    }
  }
  printf("%s median wall %.5f ms (min %.3f, max %.3f), CPU %.3f ms, verify %.3f ms, "
         "combined %.3f ms\n",
         mode, times[4], times[0], times[8], cpu[4], checks[4], totals[4]);
  return 0;
}

int main(int argc, char **argv) {

  static unsigned char input[5 * 1024 * 1024];
  size_t length = fread(input, 1, sizeof input, stdin);
  int calibrated = argc > 1 && !strcmp(argv[1], "calibrated");
  int hand = argc > 1 && !strcmp(argv[1], "hand");
  int lab = argc > 1 && !strcmp(argv[1], "lab");
  if (calibrated || lab || hand) {
    FILE *file = argc >= 3 ? fopen(argv[2], "rb") : NULL;
    if (!file) {
      return 3;
    }
    size_t bytes = fread(reference, 1, sizeof reference, file);
    fclose(file);
    if (bytes != (lab ? 298 * 302 * 3 : hand ? 512 * 512 * 3 : sizeof reference)) {
      return 3;
    }
  }
  for (int i = 0; i < (argc == 2 + calibrated + lab + hand ? 3 : 1); i++) {
    int result = measure(input, length, argc > 1 ? argv[1] : "gray");
    if (result) {
      return result;
    }
  }
  return 0;
}
