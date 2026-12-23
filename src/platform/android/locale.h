#ifndef ZIRAN_ANDROID_LOCALE_H
#define ZIRAN_ANDROID_LOCALE_H

/* The LOCALE builtin over com.ziran.app.ZxLocale. The class is loaded at the first
 * question, so that a program without languages pays nothing. */
static struct {
  jclass type, string, strings, objects, doubles;
  jmethodID answer;
  jclass number;
  jmethodID number_new, number_value;
} locale_java;

static jclass locale_class(const char *name) {
  jclass local = (*jni)->FindClass(jni, name);
  if (!local) {
    (*jni)->ExceptionClear(jni);
    zx_error("the app lacks the Java class %s", name);
  }
  jclass type = (*jni)->NewGlobalRef(jni, local);
  (*jni)->DeleteLocalRef(jni, local);
  return type;
}

static void locale_open(void) {
  if (locale_java.answer) {
    return;
  }
  locale_java.type = locale_class("com/ziran/app/ZxLocale");
  locale_java.string = locale_class("java/lang/String");
  locale_java.strings = locale_class("[Ljava/lang/String;");
  locale_java.objects = locale_class("java/lang/Object");
  locale_java.doubles = locale_class("[D");
  locale_java.number = locale_class("java/lang/Double");
  locale_java.number_new =
      (*jni)->GetMethodID(jni, locale_java.number, "<init>", "(D)V");
  locale_java.number_value =
      (*jni)->GetMethodID(jni, locale_java.number, "doubleValue", "()D");
  locale_java.answer = (*jni)->GetStaticMethodID(
      jni, locale_java.type, "answer", "(I[Ljava/lang/Object;)Ljava/lang/Object;");
}

static jobject locale_operand(ZxValue value) {
  switch (value.type) {
  case ZX_STRING:
    return (*jni)->NewString(jni, value.heap->text, (jsize)value.heap->length);
  case ZX_NUMBER:
    return (*jni)->NewObject(jni, locale_java.number, locale_java.number_new,
                             value.number);
  case ZX_ARRAY: {
    jsize count = (jsize)value.heap->length;
    jobjectArray list = (*jni)->NewObjectArray(jni, count, locale_java.string, NULL);
    for (jsize i = 0; list && i < count; i++) {
      if (value.heap->items[i].type != ZX_STRING) {
        zx_error("LOCALE takes arrays of strings");
      }
      jobject item = locale_operand(value.heap->items[i]);
      (*jni)->SetObjectArrayElement(jni, list, i, item);
      (*jni)->DeleteLocalRef(jni, item);
    }
    return list;
  }
  default:
    return NULL;
  }
}

static ZxValue locale_text(jstring text) {
  return text ? from_java(text) : zx_void();
}

/* A String, a Double, an array of either, or a text with the numbers of its parts. */
static ZxValue locale_result(ZxRuntime *r, jobject result) {
  if (!result || (*jni)->IsInstanceOf(jni, result, locale_java.string)) {
    return locale_text(result);
  }
  if ((*jni)->IsInstanceOf(jni, result, locale_java.number)) {
    return zx_number((*jni)->CallDoubleMethod(jni, result, locale_java.number_value));
  }
  ZxValue live[2] = {zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue value;
  if ((*jni)->IsInstanceOf(jni, result, locale_java.strings)) {
    value = live[0] = zx_array(r, NULL, 0);
    jsize count = (*jni)->GetArrayLength(jni, result);
    for (jsize i = 0; i < count; i++) {
      jobject item = (*jni)->GetObjectArrayElement(jni, result, i);
      live[1] = locale_text(item);
      (*jni)->DeleteLocalRef(jni, item);
      zx_set(r, value, zx_number(i), live[1]);
    }
  } else if ((*jni)->IsInstanceOf(jni, result, locale_java.doubles)) {
    value = live[0] = zx_array(r, NULL, 0);
    jsize count = (*jni)->GetArrayLength(jni, result);
    for (jsize i = 0; i < count; i++) {
      jdouble number;
      (*jni)->GetDoubleArrayRegion(jni, result, i, 1, &number);
      zx_set(r, value, zx_number(i), zx_number(number));
    }
  } else {
    jobject text = (*jni)->GetObjectArrayElement(jni, result, 0);
    jintArray runs = (*jni)->GetObjectArrayElement(jni, result, 1);
    live[0] = locale_text(text);
    live[1] = zx_array(r, NULL, 0);
    jsize count = (*jni)->GetArrayLength(jni, runs);
    jint *numbers = (*jni)->GetIntArrayElements(jni, runs, NULL);
    for (jsize i = 0; numbers && i < count; i++) {
      zx_set(r, live[1], zx_number(i), zx_number(numbers[i]));
    }
    if (numbers) {
      (*jni)->ReleaseIntArrayElements(jni, runs, numbers, JNI_ABORT);
    }
    value = zx_array(r, live, 2);
  }
  r->roots = roots.parent;
  return value;
}

static ZxValue locale_data(ZxRuntime *r, int operation, const ZxValue *operands,
                           size_t count) {
  locale_open();
  if ((*jni)->PushLocalFrame(jni, 32)) {
    zx_error("out of memory");
  }
  jobjectArray list =
      (*jni)->NewObjectArray(jni, (jsize)count, locale_java.objects, NULL);
  for (size_t i = 0; list && i < count; i++) {
    (*jni)->SetObjectArrayElement(jni, list, (jsize)i, locale_operand(operands[i]));
  }
  jobject result = (*jni)->CallStaticObjectMethod(
      jni, locale_java.type, locale_java.answer, (jint)operation, list);
  if ((*jni)->ExceptionCheck(jni)) {
    /* The log names what is missing. */
    (*jni)->ExceptionDescribe(jni);
    (*jni)->ExceptionClear(jni);
    (*jni)->PopLocalFrame(jni, NULL);
    zx_throw_error(
        r, ZX_BUILTIN_TYPE_ERROR,
        "this version of Android has no language data for this part of Intl");
  }
  ZxValue value = locale_result(r, result);
  (*jni)->PopLocalFrame(jni, NULL);
  return value;
}
#endif
