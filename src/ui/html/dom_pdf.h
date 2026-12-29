/* Shows PDF files in place, with one canvas for each page. Poppler draws a page when
 * something first uses its canvas. Like Cairo, it loads on first use: a host without it
 * has no PDF viewer, and says so in navigator.pdfViewerEnabled. */
typedef struct {
  void *document;
} PdfFile;

static struct {
  int state; /* 0 before the first look, 1 with Poppler, -1 without */
  void *(*bytes)(const void *, size_t);
  void (*bytes_unref)(void *), (*unref)(void *);
  void *(*open)(void *, const char *, void *), *(*page)(void *, int);
  int (*pages)(void *);
  void (*size)(void *, double *, double *), (*render)(void *, cairo_t *);
} pdf_viewer;

static int pdf_viewer_enabled(void) {
  if (pdf_viewer.state) {
    return pdf_viewer.state > 0;
  }
  pdf_viewer.state = -1;
  void *library = dlopen("libpoppler-glib.so.8", RTLD_NOW | RTLD_LOCAL);
  if (!library) {
    return 0;
  }
#define PDF_LOAD(name, symbol)                                                         \
  pdf_viewer.name = dlsym(library, symbol);                                            \
  if (!pdf_viewer.name) {                                                              \
    zx_error("missing Poppler operation: " symbol);                                    \
  }
  PDF_LOAD(bytes, "g_bytes_new")
  PDF_LOAD(bytes_unref, "g_bytes_unref")
  PDF_LOAD(unref, "g_object_unref")
  PDF_LOAD(open, "poppler_document_new_from_bytes")
  PDF_LOAD(pages, "poppler_document_get_n_pages")
  PDF_LOAD(page, "poppler_document_get_page")
  PDF_LOAD(size, "poppler_page_get_size")
  PDF_LOAD(render, "poppler_page_render")
#undef PDF_LOAD
  pdf_viewer.state = 1;
  return 1;
}

static void pdf_free(void *data) {
  pdf_viewer.unref(((PdfFile *)data)->document);
  free(data);
}

static const ZxClass pdf_class = {"PdfFile", pdf_free, NULL};

/* CSS pixels to the inch over PDF points to the inch. */
static const double pdf_scale = 96.0 / 72;

/* The document that shows a PDF file, or NULL if the file cannot be read. */
static Node *pdf_document(ZxRuntime *r, const char *data, size_t size) {
  void *bytes = pdf_viewer.bytes(data, size);
  void *opened = pdf_viewer.open(bytes, NULL, NULL);
  pdf_viewer.bytes_unref(bytes);
  if (!opened) {
    return NULL;
  }
  PdfFile *file = malloc(sizeof *file);
  if (!file) {
    zx_error("out of memory");
  }
  file->document = opened;
  ZxValue held = zx_userdata(r, &pdf_class, file, zx_void());
  ZxValue markup = zx_utf8(r, "<!doctype html><title></title><body>");
  ZxValue live[] = {held, markup};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  int pages = pdf_viewer.pages(opened);
  for (int i = 0; i < pages; i++) {
    void *page = pdf_viewer.page(opened, i);
    if (!page) {
      continue;
    }
    double width, height;
    pdf_viewer.size(page, &width, &height);
    pdf_viewer.unref(page);
    char tag[96];
    snprintf(tag, sizeof tag,
             "<canvas width=%.0f height=%.0f data-page-number=%d></canvas>",
             ceil(width * pdf_scale), ceil(height * pdf_scale), i + 1);
    live[1] = zx_join_strings(r, live[1], zx_utf8(r, tag));
  }
  Node *doc = parse_html_document(r, live[1]);
  doc->pdf = held;
  r->roots = roots.parent;
  return doc;
}

/* Draws the page that belongs to a canvas of the viewer. */
static void pdf_draw(Node *node, Canvas *canvas) {
  PdfFile *file = zx_userdata_data(tree_root(node)->pdf, &pdf_class);
  const char *number = attribute(node, "data-page-number");
  void *page = file && number
                   ? pdf_viewer.page(file->document, (int)strtol(number, NULL, 10) - 1)
                   : NULL;
  if (!page) {
    return;
  }
  raster.save(canvas->cr);
  raster.set_source_rgba(canvas->cr, 1, 1, 1, 1);
  raster.paint(canvas->cr);
  raster.scale(canvas->cr, pdf_scale, pdf_scale);
  pdf_viewer.render(page, canvas->cr);
  raster.restore(canvas->cr);
  pdf_viewer.unref(page);
}
