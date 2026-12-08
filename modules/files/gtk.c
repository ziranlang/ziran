#include "protocol.h"
#include "../host/services.h"
#include <gtk/gtk.h>
#include <string.h>

enum { PICKING = 1, WORKING, FINISHED, CANCELLED, FAILED };

typedef struct {
  int op;
  GFile *file;
  char *text;
  size_t length, limit;
} Work;

typedef struct {
  char *name, *text;
  size_t length;
  const char *error;
} Output;

typedef struct {
  int next, id, state;
  GtkWidget *dialog;
  GCancellable *cancel;
  Work *work;
  Output *output;
} Files;

static void work_free(void *p) {
  Work *w = p;
  g_clear_object(&w->file);
  if (w->text) {
    memset(w->text, 0, w->length);
    g_free(w->text);
  }
  g_free(w);
}

static void output_free(void *p) {
  Output *o = p;
  if (!o) {
    return;
  }
  g_free(o->name);
  if (o->text) {
    memset(o->text, 0, o->length);
    g_free(o->text);
  }
  g_free(o);
}

static void reset(Files *f) {
  output_free(f->output);
  f->output = NULL;
  g_clear_object(&f->cancel);
  f->id = 0;
  f->state = 0;
}

static void worker(GTask *task, void *source, void *data, GCancellable *cancel) {
  (void)source;
  Work *w = data;
  Output *o = g_new0(Output, 1);
  GError *error = NULL;
  o->name = g_file_get_basename(w->file);
  if (!o->name || strlen(o->name) > 1024 ||
      !zx_files_utf8((unsigned char *)o->name, strlen(o->name))) {
    o->error = "utf8";
  } else if (w->op == FILES_SAVE) {
    if (!g_file_replace_contents(w->file, w->text, w->length, NULL, FALSE,
                                 G_FILE_CREATE_PRIVATE |
                                     G_FILE_CREATE_REPLACE_DESTINATION,
                                 NULL, cancel, &error)) {
      o->error = "io";
    }
  } else if (g_file_query_file_type(w->file, G_FILE_QUERY_INFO_NONE, cancel) !=
             G_FILE_TYPE_REGULAR) {
    o->error = "io";
  } else {
    GFileInputStream *stream = g_file_read(w->file, cancel, &error);
    if (!stream) {
      o->error = "io";
    } else {
      o->text = g_malloc(w->limit + 1);
      while (o->length <= w->limit) {
        gssize n = g_input_stream_read(G_INPUT_STREAM(stream), o->text + o->length,
                                       w->limit + 1 - o->length, cancel, &error);
        if (n < 0) {
          o->error = "io";
          break;
        }
        if (!n) {
          break;
        }
        o->length += (size_t)n;
        if (o->length > w->limit) {
          o->error = "size";
          break;
        }
      }
      if (!o->error && !zx_files_utf8((unsigned char *)o->text, o->length)) {
        o->error = "utf8";
      }
      g_object_unref(stream);
    }
  }
  g_clear_error(&error);
  g_task_return_pointer(task, o, output_free);
}

static void completed(GObject *source, GAsyncResult *result, void *data) {
  (void)source;
  Files *f = data;
  GError *error = NULL;
  f->output = g_task_propagate_pointer(G_TASK(result), &error);
  g_clear_error(&error);
  f->work = NULL;
  if (!f->id) {
    reset(f);
    return;
  }
  f->state = f->output && !f->output->error ? FINISHED : FAILED;
}

static void response(GtkDialog *dialog, int code, void *data) {
  Files *f = data;
  GFile *file = code == GTK_RESPONSE_ACCEPT
                    ? gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dialog))
                    : NULL;
  f->dialog = NULL;
  gtk_widget_destroy(GTK_WIDGET(dialog));
  if (!file) {
    work_free(f->work);
    f->work = NULL;
    f->state = CANCELLED;
    return;
  }
  f->work->file = file;
  f->cancel = g_cancellable_new();
  f->state = WORKING;
  GTask *task = g_task_new(NULL, f->cancel, completed, f);
  g_task_set_task_data(task, f->work, work_free);
  g_task_run_in_thread(task, worker);
  g_object_unref(task);
}

static void pump(void) {
  for (int i = 0; i < 32 && g_main_context_pending(NULL); i++) {
    g_main_context_iteration(NULL, FALSE);
  }
}

static void cancel(Files *f) {
  f->id = 0;
  if (f->dialog) {
    GtkWidget *dialog = f->dialog;
    f->dialog = NULL;
    gtk_widget_destroy(dialog);
    work_free(f->work);
    f->work = NULL;
    reset(f);
  } else if (f->state == WORKING) {
    g_cancellable_cancel(f->cancel);
  } else {
    reset(f);
  }
}

static ZxValue call(ZxRuntime *r, void *state, ZxValue input) {
  Files *f = state;
  ZxFilesRequest q = {0};
  pump();
  if (!zx_files_request(r, input, &q)) {
    zx_files_request_free(&q);
    return zx_files_error(r, "request");
  }
  ZxValue result;
  if (q.op == FILES_OPEN || q.op == FILES_SAVE) {
    if (f->state) {
      result = zx_files_error(r, "busy");
    } else if (f->next == 2147483647) {
      result = zx_files_error(r, "capacity");
    } else if (!gtk_init_check(NULL, NULL)) {
      result = zx_files_error(r, "unavailable");
    } else {
      f->id = ++f->next;
      f->state = PICKING;
      f->work = g_new0(Work, 1);
      f->work->op = q.op;
      f->work->limit = q.limit;
      f->work->length = q.length;
      f->work->text = q.text;
      q.text = NULL;
      f->dialog = gtk_file_chooser_dialog_new(
          q.title, NULL,
          q.op == FILES_OPEN ? GTK_FILE_CHOOSER_ACTION_OPEN
                             : GTK_FILE_CHOOSER_ACTION_SAVE,
          q.cancel, GTK_RESPONSE_CANCEL, q.confirm, GTK_RESPONSE_ACCEPT, NULL);
      gtk_file_chooser_set_local_only(GTK_FILE_CHOOSER(f->dialog), TRUE);
      if (q.op == FILES_SAVE) {
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(f->dialog), q.name);
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(f->dialog),
                                                       TRUE);
      }
      GtkFileFilter *filter = gtk_file_filter_new();
      for (size_t i = 0; i < q.count; i++) {
        gtk_file_filter_add_mime_type(filter, q.types[i]);
      }
      gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(f->dialog), filter);
      g_signal_connect(f->dialog, "response", G_CALLBACK(response), f);
      gtk_widget_show(f->dialog);
      char json[64];
      g_snprintf(json, sizeof json, "{\"state\":\"started\",\"id\":%d}", f->id);
      result = zx_utf8(r, json);
    }
  } else if (q.id != f->id) {
    result = zx_files_error(r, "unknown");
  } else if (q.op == FILES_CANCEL) {
    cancel(f);
    result = zx_utf8(r, "{\"state\":\"cancelled\"}");
  } else if (f->state == PICKING || f->state == WORKING) {
    result = zx_utf8(r, "{\"state\":\"pending\"}");
  } else {
    result =
        f->state == CANCELLED ? zx_utf8(r, "{\"state\":\"cancelled\"}")
        : f->state == FINISHED
            ? zx_files_done(r, f->output->name, f->output->text ? f->output->text : "",
                            f->output->length)
            : zx_files_error(r,
                             f->output && f->output->error ? f->output->error : "io");
    reset(f);
  }
  zx_files_request_free(&q);
  return result;
}

static void dispose(void *state) {
  Files *f = state;
  cancel(f);
  while (f->state == WORKING) {
    g_main_context_iteration(NULL, TRUE);
  }
  reset(f);
  g_free(f);
}

void zx_files_prepare(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_service(r, "files", call, g_new0(Files, 1), dispose);
}
