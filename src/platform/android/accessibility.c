#include <jni.h>
#include <stdio.h>
#include <string.h>

#include "accessibility.h"
#include "bundle_internal.h"
#include "../../platform.h"
#include "platform/android/platform.h"

static Bundle *locked_bundle(void) {
  Bundle *b = bundle_active();
  return b && b->has_window ? b : NULL;
}

static void refresh(Bundle *b) {
  bundle_layout_all(b);
  platform_redraw(&b->scene);
}

JNIEXPORT jint JNICALL Java_com_ziran_app_MainActivity_a11yRevision(JNIEnv *env,
                                                                    jobject thiz) {
  Bundle *b = locked_bundle();
  (void)env;
  (void)thiz;
  if (!b || a11y_build(b) < 0) {
    return 0;
  }
  return a11y_revision();
}

JNIEXPORT jint JNICALL Java_com_ziran_app_MainActivity_a11yCount(JNIEnv *env,
                                                                 jobject thiz) {
  Bundle *b = locked_bundle();
  (void)env;
  (void)thiz;
  if (!b || a11y_build(b) < 0) {
    return 0;
  }
  return a11y_count();
}

JNIEXPORT jintArray JNICALL
Java_com_ziran_app_MainActivity_a11yTransform(JNIEnv *env, jobject thiz) {
  jint value[5];
  jintArray result;
  Bundle *b = locked_bundle();
  (void)thiz;

  if (!b) {
    return NULL;
  }
  {
    int scale, x, y;
    platform_android_a11y_transform(&scale, &x, &y);
    value[2] = scale;
    value[3] = x;
    value[4] = y;
  }
  value[0] = b->scene.w;
  value[1] = b->scene.h;
  result = (*env)->NewIntArray(env, 5);
  if (result) {
    (*env)->SetIntArrayRegion(env, result, 0, 5, value);
  }
  return result;
}

static void append_flag(char *s, size_t cap, const char *name) {
  if (s[0]) {
    strncat(s, ",", cap - strlen(s) - 1);
  }
  strncat(s, name, cap - strlen(s) - 1);
}

JNIEXPORT jobjectArray JNICALL Java_com_ziran_app_MainActivity_a11yNode(JNIEnv *env,
                                                                        jobject thiz,
                                                                        jint id) {
  Bundle *b = locked_bundle();
  const A11yNode *n;
  jobjectArray result;
  char children[512] = "";
  char flags[256] = "";
  char bounds[64];
  char actions[64] = "";
  char relation[512];
  char parent[16];
  static const char *field[12];

  (void)thiz;
  if (!b || a11y_build(b) < 0) {
    return NULL;
  }
  n = a11y_node(id);
  if (!n) {
    return NULL;
  }

  for (int i = 0; i < n->nkids && n->kids[i] < 100000; i++) {
    char item[16];
    snprintf(item, sizeof item, "%s%d", children[0] ? "," : "", n->kids[i]);
    if (strlen(children) + strlen(item) + 1 > sizeof children) {
      break;
    }
    strcat(children, item);
  }
  snprintf(bounds, sizeof bounds, "%d,%d,%d,%d", n->x, n->y, n->w, n->h);
  if (n->flags & A11Y_DISABLED) {
    append_flag(flags, sizeof flags, "disabled");
  }
  if (n->flags & A11Y_CHECKED) {
    append_flag(flags, sizeof flags, "checked");
  }
  if (n->flags & A11Y_EXPANDED) {
    append_flag(flags, sizeof flags, "expanded");
  }
  if (n->flags & A11Y_SELECTED) {
    append_flag(flags, sizeof flags, "selected");
  }
  if (n->flags & A11Y_REQUIRED) {
    append_flag(flags, sizeof flags, "required");
  }
  if (n->flags & A11Y_READONLY) {
    append_flag(flags, sizeof flags, "readonly");
  }
  if (n->flags & A11Y_FOCUSED) {
    append_flag(flags, sizeof flags, "focused");
  }
  if (n->flags & A11Y_FOCUSABLE) {
    append_flag(flags, sizeof flags, "focusable");
  }
  if (n->flags & A11Y_CLICKABLE) {
    append_flag(flags, sizeof flags, "clickable");
  }
  if (n->flags & A11Y_LIVE) {
    append_flag(flags, sizeof flags, "live");
  }
  if (n->flags & A11Y_EXPANDABLE) {
    append_flag(flags, sizeof flags, "expandable");
  }
  if (n->flags & A11Y_CLICKABLE) {
    append_flag(actions, sizeof actions, "16");
  }
  if (n->flags & A11Y_FOCUSABLE) {
    append_flag(actions, sizeof actions, "64");
    append_flag(actions, sizeof actions, "128");
  }
  if ((n->flags & (A11Y_EXPANDABLE | A11Y_CLICKABLE)) ==
      (A11Y_EXPANDABLE | A11Y_CLICKABLE)) {
    if (n->flags & A11Y_EXPANDED) {
      append_flag(actions, sizeof actions, "2048");
    } else {
      append_flag(actions, sizeof actions, "1024");
    }
  }

  snprintf(relation, sizeof relation,
           "id=%s|labelledby=%s|describedby=%s|"
           "controls=%s|owns=%s|for=%s",
           n->id_attr ? n->id_attr : "", n->labelledby ? n->labelledby : "",
           n->describedby ? n->describedby : "", n->controls ? n->controls : "",
           n->owns ? n->owns : "", n->for_id ? n->for_id : "");

  field[0] = n->name ? n->name : "";
  field[1] = n->role ? n->role : "unknown";
  field[2] = n->value ? n->value : "";
  field[3] = n->placeholder ? n->placeholder : "";
  field[4] = children;
  field[5] = flags;
  field[6] = bounds;
  field[7] = actions;
  field[8] = relation;
  field[9] = n->current ? n->current : "";
  snprintf(parent, sizeof parent, "%d", n->parent);
  field[10] = n->orientation ? n->orientation : "";
  field[11] = parent;

  result =
      (*env)->NewObjectArray(env, 12, (*env)->FindClass(env, "java/lang/String"), NULL);
  if (!result) {
    return NULL;
  }
  for (int i = 0; i < 12; i++) {
    jstring s = (*env)->NewStringUTF(env, field[i]);
    if (!s) {
      return NULL;
    }
    (*env)->SetObjectArrayElement(env, result, i, s);
    (*env)->DeleteLocalRef(env, s);
  }
  return result;
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_MainActivity_a11yAction(JNIEnv *env,
                                                                      jobject thiz,
                                                                      jint id,
                                                                      jint action) {
  Bundle *b = locked_bundle();
  const A11yNode *n;
  (void)env;
  (void)thiz;

  if (!b || a11y_build(b) < 0) {
    return JNI_FALSE;
  }
  n = a11y_node(id);
  if (!n) {
    return JNI_FALSE;
  }
  if (action == 16 && (n->flags & A11Y_CLICKABLE)) {
    bundle_run_handler(b, n->click_event, n->click_arg);
    refresh(b);
    return JNI_TRUE;
  }
  if (action == 64 && (n->flags & A11Y_FOCUSABLE)) {
    a11y_set_focus(id);
    refresh(b);
    return JNI_TRUE;
  }
  if (action == 128 && (n->flags & A11Y_FOCUSABLE)) {
    a11y_clear_focus();
    refresh(b);
    return JNI_TRUE;
  }
  if ((action == 1024 || action == 2048) && (n->flags & A11Y_CLICKABLE) &&
      (n->flags & A11Y_EXPANDABLE)) {
    bundle_run_handler(b, n->click_event, n->click_arg);
    refresh(b);
    return JNI_TRUE;
  }
  return JNI_FALSE;
}
