#include "reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void quoted(const char *s) {
  putchar('"');
  for (; s && *s; ++s) {
    unsigned char c = *s;
    if (c < 32 || c == '"' || c == '\\') {
      printf("\\u%04x", c);
    } else {
      putchar(c);
    }
  }
  putchar('"');
}

static void widgets(const PdfPage *page) {
  printf("{\"complete\":%d,\"widgets\":[", page->widgets_complete);
  for (size_t i = 0; i < page->widget_count; i++) {
    const PdfWidget *w = &page->widgets[i];
    printf("%s{\"annotation\":%d,\"Ff\":%d,\"Q\":%d,\"MaxLen\":%d,\"TI\":%d",
           i ? "," : "", w->annotation, w->flags, w->alignment, w->max_length,
           w->top_index);
    const char *keys[] = {"kind", "T", "TU", "TM", "AS", "DA"};
    const char *values[] = {w->kind,
                            w->name,
                            w->alternate,
                            w->mapping,
                            w->appearance_state,
                            w->default_appearance};
    for (size_t j = 0; j < sizeof keys / sizeof *keys; j++) {
      printf(",\"%s\":", keys[j]);
      quoted(values[j]);
    }
    const char *names[] = {"V", "DV", "exports", "labels"};
    const PdfStrings *lists[] = {&w->values, &w->defaults, &w->exports, &w->labels};
    for (size_t j = 0; j < sizeof names / sizeof *names; j++) {
      printf(",\"%s\":[", names[j]);
      for (size_t k = 0; k < lists[j]->count; k++) {
        if (k) {
          putchar(',');
        }
        quoted(lists[j]->items[k]);
      }
      putchar(']');
    }
#ifndef BEFORE_WIDGET_APPEARANCE
    printf(",\"H\":");
    quoted(w->highlight);
    const PdfWidgetAppearance *a = w->appearance;
    if (a) {
      printf(",\"MK\":{\"R\":%d,\"TP\":%d,\"BC\":\"%s\",\"BG\":\"%s\",\"CA\":",
             a->rotation, a->text_position, a->border_color, a->background_color);
      quoted(a->caption);
      printf(",\"RC\":");
      quoted(a->rollover_caption);
      printf(",\"AC\":");
      quoted(a->down_caption);
#ifndef BEFORE_WIDGET_ACTIONS
      if (a->caption_measured) {
        printf(",\"captionSize\":[%.17g,%.17g]", a->caption_width, a->caption_height);
      }
#endif
#ifndef BEFORE_WIDGET_ICONS
      printf(",\"SW\":\"%s\",\"S\":\"%s\",\"A\":[%g,%g],\"FB\":%d,\"icons\":[",
             a->scale_when, a->scale_type, a->alignment[0], a->alignment[1],
             a->fit_bounds);
      for (int k = 0; k < a->icon_count; k++) {
        const PdfWidgetIcon *icon = &a->icons[k];
        printf("%s{\"state\":\"%s\",\"object\":%d,\"generation\":%d,\"length\":%zu,"
               "\"bounds\":[%g,%g,%g,%g],\"rect\":",
               k ? "," : "", icon->state, icon->object_number, icon->generation,
               icon->decoded_length, icon->bounds[0], icon->bounds[1], icon->bounds[2],
               icon->bounds[3]);
        if (icon->fitted) {
          printf("[%g,%g,%g,%g]", icon->rect[0], icon->rect[1], icon->rect[2],
                 icon->rect[3]);
        } else {
          printf("null");
        }
        putchar('}');
      }
      putchar(']');
#endif
      putchar('}');
    } else {
      printf(",\"MK\":null");
    }
#endif
    printf(",\"I\":[");
    for (size_t j = 0; j < w->index_count; j++) {
      printf("%s%d", j ? "," : "", w->indices[j]);
    }
    printf("]}");
  }
  puts("]}");
}

#ifndef BEFORE_COLLECTION
static void collection_cells(const PdfCollectionCell *cells, size_t count) {
  putchar('[');
  for (size_t j = 0; j < count; j++) {
    const PdfCollectionCell *cell = cells + j;
    printf("%s{\"value\":", j ? "," : "");
    if (cell->numeric) {
      printf("%.17g", cell->number);
    } else if (cell->text) {
      quoted(cell->text);
    } else {
      fputs("null", stdout);
    }
    fputs(",\"prefix\":", stdout);
    if (cell->prefix) {
      quoted(cell->prefix);
    } else {
      fputs("null", stdout);
    }
    putchar('}');
  }
  putchar(']');
}

static void collection(const PdfCollection *c) {
  printf(
      "\"collection\":{\"view\":\"%s\",\"initialFile\":%d,\"complete\":%d,\"fields\":[",
      c->view, c->initial_file, c->complete);
  for (size_t i = 0; i < c->columns; i++) {
    const PdfCollectionField *f = c->fields + i;
    printf("%s{\"key\":", i ? "," : "");
    quoted(f->key);
    fputs(",\"label\":", stdout);
    quoted(f->label);
    printf(",\"subtype\":\"%s\",\"visible\":%d,\"editable\":%d,\"sortRank\":%d,"
           "\"ascending\":%d}",
           f->subtype, f->visible, f->editable, f->sort_rank, f->ascending);
  }
  fputs("],\"rows\":[", stdout);
  for (size_t i = 0; i < c->rows; i++) {
    if (i) {
      putchar(',');
    }
    collection_cells(c->columns ? c->cells + i * c->columns : NULL, c->columns);
  }
#ifndef BEFORE_FOLDERS
  printf("],\"position\":%.17g,\"direction\":", c->position);
  quoted(c->direction);
  fputs(",\"colors\":[", stdout);
  for (int i = 0; i < 5; i++) {
    if (i) {
      putchar(',');
    }
    quoted(c->colors[i]);
  }
  fputs("],\"rowFolders\":[", stdout);
  for (size_t i = 0; i < c->rows; i++) {
    printf("%s%d", i ? "," : "", c->row_folders ? c->row_folders[i] : -1);
  }
  fputs("],\"folders\":[", stdout);
  for (size_t i = 0; i < c->folder_count; i++) {
    const PdfCollectionFolder *f = c->folders + i;
    printf("%s{\"id\":%d,\"parent\":%d,\"name\":", i ? "," : "", f->id, f->parent);
    quoted(f->name);
    fputs(",\"description\":", stdout);
    quoted(f->description);
    fputs(",\"created\":", stdout);
    quoted(f->created);
    fputs(",\"modified\":", stdout);
    quoted(f->modified);
    fputs(",\"cells\":", stdout);
    collection_cells(f->cells, c->columns);
    putchar('}');
  }
#endif
  fputs("]},", stdout);
}
#endif

static void files(const PdfPage *page) {
  putchar('{');
#ifndef BEFORE_COLLECTION
  if (page->collection.view) {
    collection(&page->collection);
  }
#endif
  printf("\"complete\":%d,\"files\":[", page->files_complete);
  for (size_t i = 0; i < page->file_count; i++) {
    const PdfFile *file = &page->files[i];
    const char *keys[] = {"source",      "key",          "filename",   "unicodeName",
                          "description", "relationship", "fileSystem", "mime",
                          "created",     "modified",     "checksum"};
    const char *values[] = {file->source,       file->key,         file->filename,
                            file->unicode_name, file->description, file->relationship,
                            file->file_system,  file->mime,        file->created,
                            file->modified,     file->checksum};
    printf("%s{", i ? "," : "");
    for (size_t j = 0; j < sizeof keys / sizeof *keys; ++j) {
      printf("\"%s\":", keys[j]);
      quoted(values[j]);
      putchar(',');
    }
    printf("\"structureNumber\":%d,\"structureGeneration\":%d,", file->structure_number,
           file->structure_generation);
    printf("\"xobjectNumber\":%d,\"xobjectGeneration\":%d,", file->xobject_number,
           file->xobject_generation);
    printf("\"annotation\":%d,\"objectNumber\":%d,\"generation\":%d,\"streamNumber\":%"
           "d,\"streamGeneration\":%d,\"size\":%d,\"encodedLength\":%d,"
           "\"decodedLength\":%d,\"volatile\":%d}",
           file->annotation, file->object_number, file->generation, file->stream_number,
           file->stream_generation, file->size, file->encoded_length,
           file->decoded_length, file->volatile_file);
  }
  puts("]}");
}

static void action_list(const PdfLink *items, size_t count) {
  putchar('[');
  for (size_t i = 0; i < count; i++) {
    const PdfLink *link = items + i;
    printf("%s{\"annotation\":%d,\"page\":%d,\"isMap\":%d,\"fit\":", i ? "," : "",
           link->annotation, link->page, link->is_map);
    quoted(link->fit);
    fputs(",\"highlight\":", stdout);
    quoted(link->highlight);
#ifndef BEFORE_WIDGET_ACTIONS
    if (link->trigger) {
      fputs(",\"trigger\":", stdout);
      quoted(link->trigger);
    }
#endif
    printf(",\"parent\":%d,\"newWindow\":%d,\"action\":", link->parent,
           link->new_window);
    quoted(link->action);
    fputs(",\"command\":", stdout);
    quoted(link->command);
    fputs(",\"filename\":", stdout);
    quoted(link->filename);
    fputs(",\"keyType\":", stdout);
    quoted(link->key_type);
    fputs(",\"keyHex\":", stdout);
    quoted(link->key_hex);
#ifndef BEFORE_EMBEDDED_TARGETS
    fputs(",\"targetPath\":[", stdout);
    for (const PdfTarget *step = link->target; step; step = step->next) {
      printf("%s{\"relation\":\"%s\",\"page\":%d,\"annotation\":%d",
             step == link->target ? "" : ",", step->relation, step->page,
             step->annotation);
      const char *keys[] = {"nameHex", "pageKeyHex", "annotationName"};
      const char *values[] = {step->name_hex, step->page_key_hex,
                              step->annotation_name};
      for (int k = 0; k < 3; k++) {
        printf(",\"%s\":", keys[k]);
        if (values[k]) {
          quoted(values[k]);
        } else {
          fputs("null", stdout);
        }
      }
      putchar('}');
    }
    putchar(']');
#endif
    fputs(",\"uri\":", stdout);
    quoted(link->uri);
    fputs(",\"base\":", stdout);
    quoted(link->base);
    fputs(",\"args\":[", stdout);
    for (int j = 0; j < link->count; j++) {
      if (j) {
        putchar(',');
      }
      if (link->retain & (1u << j)) {
        fputs("null", stdout);
      } else {
        printf("%.17g", link->args[j]);
      }
    }
    fputs("]}", stdout);
  }
  putchar(']');
}

static void links(const PdfPage *page) {
  printf("{\"complete\":%d,\"links\":", page->links_complete);
  action_list(page->links, page->link_count);
  puts("}");
}

#ifndef BEFORE_OUTLINES
static void outlines(const PdfPage *page) {
  printf("{\"complete\":%d,\"items\":[", page->outlines_complete);
  for (size_t i = 0; i < page->outline_count; i++) {
    const PdfOutline *item = page->outlines + i;
    printf("%s{\"title\":", i ? "," : "");
    quoted(item->title);
    printf(",\"parent\":%d,\"visible\":%d,\"expanded\":%d,\"flags\":%d,\"color\":\"%"
           "s\",\"structure\":[%d,%d],\"actions\":",
           item->parent, item->visible, item->expanded, item->flags, item->color,
           item->structure_number, item->structure_generation);
    action_list(item->actions, item->action_count);
    putchar('}');
  }
#ifndef BEFORE_ARTICLES
  printf("],\"articlesComplete\":%d,\"articles\":[", page->articles_complete);
  for (size_t i = 0; i < page->article_count; i++) {
    const PdfArticle *a = page->articles + i;
    printf("%s{\"object\":[%d,%d],\"metadata\":[%d,%d],\"title\":", i ? "," : "",
           a->object_number, a->generation, a->metadata_number, a->metadata_generation);
    quoted(a->title);
    fputs(",\"author\":", stdout);
    quoted(a->author);
    fputs(",\"beads\":[", stdout);
    for (size_t j = 0; j < a->bead_count; j++) {
      const PdfBead *b = a->beads + j;
      printf("%s{\"object\":[%d,%d],\"page\":%d,\"pageOrder\":%d,\"rect\":[%.17g,%.17g,"
             "%.17g,%.17g]}",
             j ? "," : "", b->object_number, b->generation, b->page, b->page_order,
             b->rect[0], b->rect[1], b->rect[2], b->rect[3]);
    }
    fputs("]}", stdout);
  }
#endif
  puts("]}");
}
#endif

static void coordinates(const PdfCoordinates *c) {
  putchar('[');
  for (size_t i = 0; i < c->count; i++) {
    printf("%s%.17g", i ? "," : "", c->values[i]);
  }
  putchar(']');
}

#ifndef BEFORE_GEO
static void geo_system(const PdfCoordinateSystem *s) {
  if (!s->type) {
    printf("null");
    return;
  }
  printf("{\"type\":\"%s\",\"epsg\":", s->type);
  if (s->epsg) {
    printf("%d", s->epsg);
  } else {
    printf("null");
  }
  printf(",\"wkt\":");
  if (s->wkt) {
    quoted(s->wkt);
  } else {
    printf("null");
  }
  printf("}");
}

static void geo_view(const PdfGeospatial *g) {
  printf(",\"geospatial\":");
  if (!g) {
    printf("null");
    return;
  }
  printf("{\"source\":");
  geo_system(&g->source);
  printf(",\"display\":");
  geo_system(&g->display);
  printf(",\"units\":[");
  for (int i = 0; i < 3 && g->units[i]; i++) {
    if (i) {
      putchar(',');
    }
    quoted(g->units[i]);
  }
  printf("],\"bounds\":");
  coordinates(&g->bounds);
  printf(",\"pagePoints\":");
  coordinates(&g->page_points);
  printf(",\"groundPoints\":");
  coordinates(&g->ground_points);
  printf(",\"matrix\":");
  coordinates(&g->matrix);
  printf("}");
}
#endif

static void metadata(const PdfPage *page) {
  if (!page->annotation_count) {
    puts("null");
    return;
  }
  const PdfAnnotation *a = page->annotations;
  printf("{\"Rect\":[%g,%g,%g,%g],\"F\":%u,\"Border\":%g,\"CA\":%g", a->rect[0],
         a->rect[1], a->rect[2], a->rect[3], a->flags, a->border, a->opacity);
  printf(",\"IC\":\"%s\",\"L\":", a->interior_color);
  coordinates(&a->line);
#ifndef BEFORE_BORDER_DETAILS
  const PdfBorderDetails *b = a->border_details;
  if (b) {
    printf(",\"style\":\"%s\",\"radii\":[%g,%g],\"effect\":\"%s\",\"intensity\":%g,"
           "\"dashes\":",
           b->style, b->horizontal_radius, b->vertical_radius, b->effect, b->intensity);
    coordinates(&b->dashes);
  }
#endif
#ifndef BEFORE_LINE_DETAILS
  printf(",\"LE\":[");
  if (a->start_ending) {
    quoted(a->start_ending);
  }
  if (a->end_ending) {
    putchar(',');
    quoted(a->end_ending);
  }
  printf("],\"LL\":%g,\"LLE\":%g,\"LLO\":%g,\"Cap\":%d,\"CP\":", a->leader_length,
         a->leader_extension, a->leader_offset, a->show_caption);
  quoted(a->caption_position);
  printf(",\"CO\":[%g,%g]", a->caption_offset[0], a->caption_offset[1]);
#endif
  printf(",\"QuadPoints\":");
  coordinates(&a->quad_points);
  printf(",\"Vertices\":");
  coordinates(&a->vertices);
  printf(",\"CL\":");
  coordinates(&a->callout);
  printf(",\"RD\":");
  coordinates(&a->insets);
  printf(",\"InkList\":[");
  for (size_t i = 0; i < a->stroke_count; i++) {
    if (i) {
      putchar(',');
    }
    coordinates(&a->ink[i]);
  }
  putchar(']');
  const char *keys[] = {"Subtype", "Contents",     "NM",    "M",         "C",  "T",
                        "Subj",    "CreationDate", "Lang",  "BM",        "RC", "IT",
                        "RT",      "Name",         "State", "StateModel"};
  const char *values[] = {
      a->subtype,    a->contents,   a->name,          a->modified,
      a->color,      a->author,     a->subject,       a->created,
      a->language,   a->blend_mode, a->rich_contents, a->intent,
      a->reply_type, a->icon,       a->state,         a->state_model};
  for (size_t i = 0; i < sizeof keys / sizeof *keys; ++i) {
    printf(",\"%s\":", keys[i]);
    quoted(values[i]);
  }
  printf(",\"complete\":%d,\"Open\":%d,\"StructParent\":%d,\"ca\":%g,\"Popup\":%d,"
         "\"Parent\":%d,\"IRT\":%d",
         page->annotations_complete, a->open, a->structure_parent, a->fill_opacity,
         a->popup, a->popup_parent, a->in_reply_to);
  puts("}");
}

static int inspect(const unsigned char *input, size_t length, const char *model) {
  for (int number = 8; number <= 11; ++number) {
    PdfFields fields = {0};
    if (!pdf_read_object(input, length, number, 0, model, &fields)) {
      fprintf(stderr, "Failed to read %s object %d\n", model, number);
      return 3;
    }
    for (size_t i = 0; i < fields.count; ++i) {
      const PdfField *f = &fields.fields[i];
      printf("[%d,", number);
      quoted(f->key);
      putchar(',');
      quoted(f->declaration);
      putchar(',');
      quoted(f->status);
      putchar(',');
      quoted(f->type);
      putchar(',');
      quoted(f->value);
      printf(",%d,%d]\n", f->object_number, f->generation);
    }
    pdf_fields_clear(&fields);
  }
  return ferror(stdout);
}

static int run(const char *first, const char *second, unsigned char *input,
               size_t length) {
  PdfPage page = {0};
  if (!strcmp(first, "--inspect")) {
    return inspect(input, length, second);
  }
  char language[32], name[32], title[32], organization[32];
  int with_view = !strcmp(first, "--view");
  if (with_view && sscanf(second, "%31[^,],%31[^,],%31[^,],%31s", language, name, title,
                          organization) != 4) {
    return 2;
  }
  PdfView view = {language, name, title, organization};
  int label = !strcmp(first, "--label");
  int boxes = !strcmp(first, "--boxes");
  int events = !strcmp(first, "--page-actions");
  int bookmarks = !strcmp(first, "--outlines");
  int ok = label || boxes || events || bookmarks
               ? pdf_read_page(input, length, atoi(second), 120, &page)
           : with_view ? pdf_read_page_view(input, length, 0, 120, &view, &page)
                       : pdf_read_page(input, length, atoi(first), atoi(second), &page);
  if (!ok) {
    fputs("rejected", stdout);
    return 0;
  }
  cairo_surface_flush(page.surface);
  int width = cairo_image_surface_get_width(page.surface);
  int height = cairo_image_surface_get_height(page.surface);
  int stride = cairo_image_surface_get_stride(page.surface);
  unsigned char *data = cairo_image_surface_get_data(page.surface);
  printf("%d %.0f %.0f %d %d %zu\n%s", page.count, page.width, page.height, width,
         height, strlen(page.text), page.text);
  if (boxes) {
    const char *keys[] = {"MediaBox", "CropBox", "BleedBox", "TrimBox", "ArtBox"};
    double *values[] = {page.media_box, page.crop_box, page.bleed_box, page.trim_box,
                        page.art_box};
    printf("{\"UserUnit\":%.17g,\"Rotate\":%d,\"size\":[%.17g,%.17g]", page.user_unit,
           page.rotation, page.width, page.height);
    for (int i = 0; i < 5; i++) {
      printf(",\"%s\":", keys[i]);
      coordinates(&(PdfCoordinates){values[i], 4});
    }
#ifndef BEFORE_REQUIREMENTS
    printf(",\"requirementsComplete\":%d,\"requirements\":[",
           page.requirements_complete);
    for (size_t i = 0; i < page.requirement_count; i++) {
      const PdfRequirement *r = page.requirements + i;
      printf("%s{\"kind\":\"%s\",\"penalty\":", i ? "," : "", r->kind);
      if (r->penalty < 0) {
        printf("null");
      } else {
        printf("%d", r->penalty);
      }
      printf(",\"version\":");
      if (r->version) {
        quoted(r->version);
      } else {
        printf("null");
      }
      printf(",\"filter\":");
      if (r->filter) {
        quoted(r->filter);
      } else {
        printf("null");
      }
      printf(",\"targetNumber\":%d,\"targetGeneration\":%d,\"extensions\":[",
             r->target_number, r->target_generation);
      for (size_t j = 0; j < r->extension_count; j++) {
        const PdfRequirementExtension *e = r->extensions + j;
        printf("%s{\"prefix\":", j ? "," : "");
        quoted(e->prefix);
        printf(",\"base\":\"%s\",\"level\":%d}", e->base, e->level);
      }
      printf("],\"handlers\":[");
      for (size_t j = 0; j < r->handler_count; j++) {
        const PdfRequirementHandler *h = r->handlers + j;
        printf("%s{\"kind\":\"%s\",\"script\":", j ? "," : "", h->kind);
        if (h->script) {
          quoted(h->script);
        } else {
          printf("null");
        }
        putchar('}');
      }
      printf("]}");
    }
    putchar(']');
#endif
#ifndef BEFORE_OUTPUT_INTENTS
    printf(",\"outputIntentsComplete\":%d,\"pageOutputIntents\":%d,\"outputIntents\":[",
           page.output_intents_complete, page.page_output_intents);
    for (size_t i = 0; i < page.output_intent_count; i++) {
      PdfOutputIntent *o = page.output_intents + i;
      printf("%s{\"subtype\":\"%s\",\"identifier\":", i ? "," : "", o->subtype);
      quoted(o->identifier);
      const char *keys[] = {"condition", "registry", "info"},
                 *fields[] = {o->condition, o->registry, o->info};
      for (int k = 0; k < 3; k++) {
        printf(",\"%s\":", keys[k]);
        if (fields[k]) {
          quoted(fields[k]);
        } else {
          printf("null");
        }
      }
#ifndef BEFORE_PROFILE_REFERENCE
      printf(",\"profileReference\":");
      const PdfProfileReference *ref = o->reference;
      if (!ref) {
        printf("null");
      } else {
        const char *names[] = {"name", "colorSpace", "versionHex", "checksumHex"};
        const char *values[] = {ref->name, ref->space, ref->version_hex,
                                ref->checksum_hex};
        printf("{");
        for (int k = 0; k < 4; k++) {
          printf("%s\"%s\":", k ? "," : "", names[k]);
          if (values[k]) {
            quoted(values[k]);
          } else {
            printf("null");
          }
        }
        const PdfStrings *lists[] = {&ref->colorants, &ref->urls};
        for (int k = 0; k < 2; k++) {
          printf(",\"%s\":[", k ? "urls" : "colorants");
          for (size_t j = 0; j < lists[k]->count; j++) {
            if (j) {
              putchar(',');
            }
            quoted(lists[k]->items[j]);
          }
          printf("]");
        }
        printf("}");
      }
#endif
      printf(",\"profile\":");
      PdfOutputProfile *p = &o->profile;
      if (!p->number) {
        printf("null}");
        continue;
      }
      printf("{\"objectNumber\":%d,\"generation\":%d,\"components\":%d,\"colorSpace\":"
             "\"%s\",\"version\":\"%s\",\"deviceClass\":",
             p->number, p->generation, p->components, p->space, p->version);
      quoted(p->device_class);
      printf(",\"alternate\":\"%s\",\"range\":", p->alternate);
      coordinates(&(PdfCoordinates){p->range, 2 * (size_t)p->components});
      printf(",\"encodedLength\":%d,\"decodedLength\":%d,\"declaredLength\":",
             p->encoded_length, p->decoded_length);
      if (p->declared_length < 0) {
        printf("null");
      } else {
        printf("%d", p->declared_length);
      }
      printf("}}");
    }
    printf("]");
#endif
#ifndef BEFORE_VIEWPORTS
    printf(",\"viewportsComplete\":%d,\"viewports\":[", page.viewports_complete);
    for (size_t i = 0; i < page.viewport_count; i++) {
      PdfViewport *v = page.viewports + i;
      printf("%s{\"name\":", i ? "," : "");
      if (v->name) {
        quoted(v->name);
      } else {
        printf("null");
      }
      printf(",\"box\":");
      coordinates(&(PdfCoordinates){v->box, 4});
#ifndef BEFORE_GEO
      geo_view(v->geo);
#endif
      printf(",\"measure\":");
      if (!v->ratio) {
        printf("null}");
        continue;
      }
      printf("{\"ratio\":");
      quoted(v->ratio);
      printf(",\"origin\":[%.17g,%.17g],\"width\":%.17g,\"height\":%.17g,\"yToX\":",
             v->origin[0], v->origin[1], v->width, v->height);
      if (v->y_to_x) {
        printf("%.17g", v->y_to_x);
      } else {
        printf("null");
      }
      const char *keys[] = {"x", "y", "distance", "area", "angle", "slope"};
      for (int k = 0; k < 6; k++) {
        int axis = k == 1 && !v->counts[1] ? 0 : k;
        printf(",\"%s\":[", keys[k]);
        for (size_t j = 0; j < v->counts[axis]; j++) {
          const PdfNumberFormat *f = v->formats[axis] + j;
          printf("%s{\"unit\":", j ? "," : "");
          quoted(f->unit);
          printf(",\"factor\":%.17g,\"fraction\":\"%s\",\"denominator\":%d,\"fixed\":%"
                 "d,\"unitFirst\":%d,\"thousands\":",
                 f->factor, f->fraction, f->denominator, f->fixed, f->unit_first);
          quoted(f->thousands ? f->thousands : ",");
          printf(",\"decimal\":");
          quoted(f->decimal ? f->decimal : ".");
          printf(",\"prefix\":");
          quoted(f->prefix ? f->prefix : " ");
          printf(",\"suffix\":");
          quoted(f->suffix ? f->suffix : " ");
          printf("}");
        }
        printf("]");
      }
      printf("}}");
    }
    printf("]");
#endif
#ifndef BEFORE_METADATA
    const PdfMetadata *m = &page.metadata;
    const char *fields[] = {"title",   "author",   "subject",      "keywords",
                            "creator", "producer", "pdfxVersion",  "language",
                            "created", "modified", "pageModified", "trapped"};
    const char *text[] = {m->title,
                          m->author,
                          m->subject,
                          m->keywords,
                          m->creator,
                          m->producer,
                          m->pdfx_version,
                          m->language,
                          *m->created ? m->created : NULL,
                          *m->modified ? m->modified : NULL,
                          *m->page_modified ? m->page_modified : NULL,
                          m->trapped};
    printf(",\"metadata\":{\"complete\":%d", m->complete);
    for (size_t i = 0; i < sizeof fields / sizeof *fields; i++) {
      printf(",\"%s\":", fields[i]);
      if (text[i]) {
        quoted(text[i]);
      } else {
        fputs("null", stdout);
      }
    }
    fputs(",\"appleKeywords\":[", stdout);
    for (size_t i = 0; i < m->apple_keywords.count; i++) {
      if (i) {
        putchar(',');
      }
      quoted(m->apple_keywords.items[i]);
    }
    fputs("]}", stdout);
#endif
#ifndef BEFORE_PRESENTATION
    const PdfPresentation *p = &page.presentation;
    printf(",\"presentation\":{\"layout\":\"%s\",\"mode\":\"%s\",\"windowMode\":\"%s\","
           "\"side\":\"%s\",\"facingPage\":%d,\"rightToLeft\":%d,\"complete\":%d,",
           p->layout, p->mode, p->window_mode, p->side, p->facing_page,
           p->right_to_left, p->complete);
    printf("\"HideToolbar\":%d,\"HideMenubar\":%d,\"HideWindowUI\":%d,\"FitWindow\":%d,"
           "\"CenterWindow\":%d,\"DisplayDocTitle\":%d,\"windowTitle\":",
           p->hide_toolbar, p->hide_menubar, p->hide_window_ui, p->fit_window,
           p->center_window, p->display_doc_title);
    if (p->window_title) {
      quoted(p->window_title);
    } else {
      fputs("null", stdout);
    }
#ifndef BEFORE_PRINT_OPTIONS
    printf(",\"printScaling\":\"%s\",\"enforcePrintScaling\":%d,\"pickTrayByPDFSize\":%"
           "d,\"duplex\":",
           p->print_scaling, p->enforce_scaling, p->pick_tray);
    if (p->duplex) {
      quoted(p->duplex);
    } else {
      printf("null");
    }
    printf(",\"numCopies\":");
    if (p->copies) {
      printf("%d", p->copies);
    } else {
      printf("null");
    }
    printf(",\"printSelected\":");
    if (p->print_selected >= 0) {
      printf("%d", p->print_selected);
    } else {
      printf("null");
    }
    printf(",\"printPageRange\":");
    coordinates(&p->print_ranges);
    printf(",\"boxGuides\":[");
    for (size_t i = 0; i < p->guide_count; i++) {
      PdfBoxGuide *g = p->guides + i;
      printf("%s{\"box\":\"%s\",\"rect\":", i ? "," : "", g->box);
      coordinates(&(PdfCoordinates){g->rect, 4});
      printf(",\"color\":\"%s\",\"width\":%.17g,\"dashes\":", g->color, g->width);
      coordinates(&g->dashes);
      printf("}");
    }
    printf("]");
#endif
#ifndef BEFORE_TRANSITION
    const PdfTransition *t = &p->transition;
    printf(",\"advanceAfter\":%.17g,\"transition\":", p->advance_after);
    if (t->style) {
      printf("{\"style\":\"%s\",\"duration\":%.17g,\"vertical\":%d,\"outward\":%d,"
             "\"direction\":%d,\"scale\":%.17g,\"opaque\":%d}",
             t->style, t->duration, t->vertical, t->outward, t->direction, t->scale,
             t->opaque);
    } else {
      fputs("null", stdout);
    }
#endif
    const char *names[] = {"ViewArea", "ViewClip", "PrintArea", "PrintClip"};
    const double *rects[] = {p->view_area, p->view_clip, p->print_area, p->print_clip};
    for (int i = 0; i < 4; i++) {
      const double *box = rects[i];
      printf(",\"%s\":[%.17g,%.17g,%.17g,%.17g]", names[i], box[0], box[1], box[2],
             box[3]);
    }
    printf("},\"openActionsComplete\":%d,\"openActions\":", page.open_actions_complete);
    action_list(page.open_actions, page.open_action_count);
#endif
    puts("}");
  } else if (label) {
    if (page.label) {
      quoted(page.label);
    } else {
      fputs("null", stdout);
    }
    putchar('\n');
  } else if (!strcmp(first, "--widgets")) {
    widgets(&page);
#ifndef BEFORE_OUTLINES
  } else if (bookmarks) {
    outlines(&page);
#endif
#ifndef BEFORE_PAGE_ACTIONS
  } else if (events) {
    PdfPage actions = {.links = page.page_actions,
                       .link_count = page.page_action_count,
                       .links_complete = page.page_actions_complete};
    links(&actions);
#endif
#ifndef BEFORE_WIDGET_ACTIONS
  } else if (!strcmp(first, "--widget-actions")) {
    PdfPage actions = {.links = page.widget_actions,
                       .link_count = page.widget_action_count,
                       .links_complete = page.widget_actions_complete};
    links(&actions);
#endif
  } else if (!strcmp(first, "--links")) {
    links(&page);
  } else if (!strcmp(first, "--files")) {
    files(&page);
  } else {
    metadata(&page);
  }
  for (int y = 0; y < height; ++y) {
    const uint32_t *row = (const uint32_t *)(data + y * stride);
    for (int x = 0; x < width; ++x) {
      putchar((row[x] >> 16) & 255);
      putchar((row[x] >> 8) & 255);
      putchar(row[x] & 255);
    }
  }
  pdf_page_clear(&page);
  return ferror(stdout);
}

int main(int argc, char **argv) {
  static unsigned char input[1024 * 1024];
  if (argc == 2 && !strcmp(argv[1], "--batch")) {
    char line[256], first[32], second[128];
    unsigned length;
    while (fgets(line, sizeof line, stdin)) {
      if (!strcmp(line, "end\n")) {
        return 0;
      }
      if (sscanf(line, "%31s %127s %u", first, second, &length) != 3 ||
          length >= sizeof input || fread(input, 1, length, stdin) != length) {
        return 2;
      }
      if (run(first, second, input, length)) {
        return 3;
      }
      puts("\nEND");
      fflush(stdout);
    }
    return ferror(stdin);
  }
  size_t length = fread(input, 1, sizeof input, stdin);
  return argc == 3 && length < sizeof input ? run(argv[1], argv[2], input, length) : 2;
}
