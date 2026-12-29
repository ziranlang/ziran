/* Real application-provided file and collection loaders over regular.ttf. */
#ifndef D2D_SUITE
#define D2D_SUITE
#include "fonts.c"
#undef D2D_SUITE
#endif
#ifndef _WIN32
#define STDMETHODCALLTYPE
#endif
static IDWriteFontFileLoader *backing_loader;
static IDWriteFontFile *enumerated_file;
static int enumeration_position;
static ULONG callbacks_held;
#define TEST_UNKNOWN(t, p)                                                             \
  static HRESULT STDMETHODCALLTYPE p##_query(t *self, REFIID id, void **out) {         \
    *out = NULL;                                                                       \
    if (memcmp(id, &IID_IUnknown, sizeof(IID)) && memcmp(id, &IID_##t, sizeof(IID)))   \
      return E_NOINTERFACE;                                                            \
    *out = self;                                                                       \
    callbacks_held++;                                                                  \
    return S_OK;                                                                       \
  }                                                                                    \
  static ULONG STDMETHODCALLTYPE p##_add(t *self) {                                    \
    (void)self;                                                                        \
    return ++callbacks_held;                                                           \
  }                                                                                    \
  static ULONG STDMETHODCALLTYPE p##_release(t *self) {                                \
    (void)self;                                                                        \
    return --callbacks_held;                                                           \
  }
TEST_UNKNOWN(IDWriteFontFileLoader, probe_file)
TEST_UNKNOWN(IDWriteFontCollectionLoader, probe_collection)
TEST_UNKNOWN(IDWriteFontFileEnumerator, probe_enum)

static HRESULT STDMETHODCALLTYPE probe_open(IDWriteFontFileLoader *self,
                                            const void *key, UINT32 n,
                                            IDWriteFontFileStream **out) {
  (void)self;
  return IDWriteFontFileLoader_CreateStreamFromKey(backing_loader, key, n, out);
}

static HRESULT STDMETHODCALLTYPE probe_next(IDWriteFontFileEnumerator *self,
                                            BOOL *has) {
  (void)self;
  *has = ++enumeration_position == 1;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE probe_current(IDWriteFontFileEnumerator *self,
                                               IDWriteFontFile **out) {
  (void)self;
  if (enumeration_position != 1) {
    return E_FAIL;
  }
  *out = enumerated_file;
  IDWriteFontFile_AddRef(*out);
  return S_OK;
}

static IDWriteFontFileEnumeratorVtbl enum_vt = {
    probe_enum_query, probe_enum_add, probe_enum_release, probe_next, probe_current};
static IDWriteFontFileEnumerator probe_enumerator = {&enum_vt};

static HRESULT STDMETHODCALLTYPE probe_enumerate(IDWriteFontCollectionLoader *self,
                                                 IDWriteFactory *f, const void *key,
                                                 UINT32 len,
                                                 IDWriteFontFileEnumerator **out) {
  (void)self;
  (void)f;
  if (len != 1 || *(const BYTE *)key != 7) {
    return E_INVALIDARG;
  }
  enumeration_position = 0;
  *out = &probe_enumerator;
  IDWriteFontFileEnumerator_AddRef(*out);
  return S_OK;
}

static IDWriteFontFileLoaderVtbl file_vt = {probe_file_query, probe_file_add,
                                            probe_file_release, probe_open};
static IDWriteFontCollectionLoaderVtbl collection_vt = {
    probe_collection_query, probe_collection_add, probe_collection_release,
    probe_enumerate};
static IDWriteFontFileLoader test_loader = {&file_vt};
static IDWriteFontCollectionLoader test_collection = {&collection_vt};

static unsigned string_hash(const WCHAR *text) {
  unsigned h = 0;
  while (*text) {
    h = h * 31 + *text++;
  }
  return h;
}

static void collection_cases(void) {
  IDWriteFactory *dw = NULL;
  font_ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                              (IUnknown **)&dw));
  WCHAR path[512];
  font_path(path);
  IDWriteFontFile *file = NULL;
  font_ok(IDWriteFactory_CreateFontFileReference(dw, path, NULL, &file));
  font_ok(IDWriteFontFile_GetLoader(file, &backing_loader));
  const void *key = NULL;
  UINT32 n = 0;
  font_ok(IDWriteFontFile_GetReferenceKey(file, &key, &n));
  HRESULT hr = IDWriteFactory_RegisterFontFileLoader(dw, &test_loader);
  font_ok(hr);
  printf("IDWriteFactory_RegisterFontFileLoader %d %08x\n", (int)hr,
         (unsigned)IDWriteFactory_RegisterFontFileLoader(dw, &test_loader));
  font_ok(IDWriteFactory_CreateCustomFontFileReference(dw, key, n, &test_loader,
                                                       &enumerated_file));
  IDWriteFontFileLoader *returned = NULL;
  font_ok(IDWriteFontFile_GetLoader(enumerated_file, &returned));
  printf("IDWriteFactory_CreateCustomFontFileReference %d\n", returned == &test_loader);
  IDWriteFontFileLoader_Release(returned);
  hr = IDWriteFactory_RegisterFontCollectionLoader(dw, &test_collection);
  font_ok(hr);
  printf("IDWriteFactory_RegisterFontCollectionLoader %d %08x\n", (int)hr,
         (unsigned)IDWriteFactory_RegisterFontCollectionLoader(dw, &test_collection));
  BYTE id = 7;
  IDWriteFontCollection *c = NULL;
  hr = IDWriteFactory_CreateCustomFontCollection(dw, &test_collection, &id, 1, &c);
  font_ok(hr);
  printf("IDWriteFactory_CreateCustomFontCollection %d %d\n", (int)hr,
         enumeration_position);
  IDWriteFontFileEnumerator *it = NULL;
  font_ok(IDWriteFontCollectionLoader_CreateEnumeratorFromKey(&test_collection, dw, &id,
                                                              1, &it));
  printf("IDWriteFontCollectionLoader_CreateEnumeratorFromKey %d\n",
         it == &probe_enumerator);
  BOOL yes = FALSE;
  font_ok(IDWriteFontFileEnumerator_MoveNext(it, &yes));
  IDWriteFontFile *current = NULL;
  font_ok(IDWriteFontFileEnumerator_GetCurrentFontFile(it, &current));
  printf("IDWriteFontFileEnumerator_GetCurrentFontFile %d\n",
         current == enumerated_file);
  IDWriteFontFile_Release(current);
  BOOL end = TRUE;
  font_ok(IDWriteFontFileEnumerator_MoveNext(it, &end));
  printf("IDWriteFontFileEnumerator_MoveNext %d %d\n", yes, end);
  IDWriteFontFileEnumerator_Release(it);
  printf("IDWriteFontCollection_GetFontFamilyCount %u\n",
         (unsigned)IDWriteFontCollection_GetFontFamilyCount(c));
  WCHAR name[] = {'z', 'i', 'r', 'a', 'n', ' ', 't', 'e',
                  's', 't', ' ', 'P', 'a', 'g', 'e', 0},
        locale[] = {'e', 'n', '-', 'u', 's', 0}, missing[] = {'z', 'z', 0}, text[128];
  UINT32 index = 0;
  font_ok(IDWriteFontCollection_FindFamilyName(c, missing, &index, &yes));
  printf("IDWriteFontCollection_FindFamilyName %d %u", yes, (unsigned)index);
  font_ok(IDWriteFontCollection_FindFamilyName(c, name, &index, &yes));
  printf(" %d %u\n", yes, (unsigned)index);
  IDWriteFontFamily *family = NULL;
  hr = IDWriteFontCollection_GetFontFamily(c, index, &family);
  font_ok(hr);
  printf("IDWriteFontCollection_GetFontFamily %d %d\n", (int)hr, family != NULL);
  IDWriteLocalizedStrings *strings = NULL;
  font_ok(IDWriteFontFamily_GetFamilyNames(family, &strings));
  printf("IDWriteFontFamily_GetFamilyNames %d\n", strings != NULL);
  printf("IDWriteLocalizedStrings_GetCount %u\n",
         (unsigned)IDWriteLocalizedStrings_GetCount(strings));
  font_ok(IDWriteLocalizedStrings_FindLocaleName(strings, locale, &index, &yes));
  printf("IDWriteLocalizedStrings_FindLocaleName %d %u\n", yes, (unsigned)index);
  UINT32 len = 0;
  font_ok(IDWriteLocalizedStrings_GetLocaleNameLength(strings, 0, &len));
  printf("IDWriteLocalizedStrings_GetLocaleNameLength %u\n", (unsigned)len);
  font_ok(IDWriteLocalizedStrings_GetLocaleName(strings, 0, text, 128));
  printf("IDWriteLocalizedStrings_GetLocaleName %u\n", string_hash(text));
  font_ok(IDWriteLocalizedStrings_GetStringLength(strings, 0, &len));
  printf("IDWriteLocalizedStrings_GetStringLength %u\n", (unsigned)len);
  font_ok(IDWriteLocalizedStrings_GetString(strings, 0, text, 128));
  printf("IDWriteLocalizedStrings_GetString %u\n", string_hash(text));
  IDWriteLocalizedStrings_Release(strings);
  IDWriteFontList *list = NULL;
  hr = IDWriteFontFamily_GetMatchingFonts(family, DWRITE_FONT_WEIGHT_NORMAL,
                                          DWRITE_FONT_STRETCH_NORMAL,
                                          DWRITE_FONT_STYLE_NORMAL, &list);
  printf("IDWriteFontFamily_GetMatchingFonts %08x %d\n", (unsigned)hr, list != NULL);
  font_ok(hr);
  if (!list) {
    abort();
  }
  unsigned variants = 0;
  for (UINT32 i = 0; i < IDWriteFontFamily_GetFontCount(family); i++) {
    IDWriteFont *variant = NULL;
    font_ok(IDWriteFontFamily_GetFont(family, i, &variant));
    variants = variants * 31 + IDWriteFont_GetWeight(variant) * 16 +
               IDWriteFont_GetStyle(variant) * 4 + IDWriteFont_GetSimulations(variant);
    IDWriteFont_Release(variant);
  }
  IDWriteFontCollection *copy = NULL;
  font_ok(IDWriteFontList_GetFontCollection(list, &copy));
  printf("IDWriteFontList_GetFontCollection %d\n", copy == c);
  IDWriteFontCollection_Release(copy);
  printf("IDWriteFontList_GetFontCount %u\n",
         (unsigned)IDWriteFontList_GetFontCount(list));
  IDWriteFont *font = NULL;
  font_ok(IDWriteFontList_GetFont(list, 0, &font));
  printf("IDWriteFontList_GetFont %d\n", font != NULL);
  IDWriteFont_Release(font);
  IDWriteFontList_Release(list);
  font_ok(IDWriteFontFamily_GetFirstMatchingFont(family, DWRITE_FONT_WEIGHT_NORMAL,
                                                 DWRITE_FONT_STRETCH_NORMAL,
                                                 DWRITE_FONT_STYLE_NORMAL, &font));
  printf("IDWriteFontFamily_GetFirstMatchingFont %d\n", font != NULL);
  IDWriteFontFamily *related = NULL;
  font_ok(IDWriteFont_GetFontFamily(font, &related));
  printf("IDWriteFont_GetFontFamily %u %u\n",
         (unsigned)IDWriteFontFamily_GetFontCount(related), variants);
  IDWriteFontFamily_Release(related);
  printf("IDWriteFont_GetWeight %d\n", IDWriteFont_GetWeight(font));
  printf("IDWriteFont_GetStretch %d\n", IDWriteFont_GetStretch(font));
  printf("IDWriteFont_GetStyle %d\n", IDWriteFont_GetStyle(font));
  printf("IDWriteFont_IsSymbolFont %d\n", IDWriteFont_IsSymbolFont(font));
  printf("IDWriteFont_GetSimulations %d\n", IDWriteFont_GetSimulations(font));
  font_ok(IDWriteFont_GetFaceNames(font, &strings));
  font_ok(IDWriteLocalizedStrings_GetString(strings, 0, text, 128));
  printf("IDWriteFont_GetFaceNames %u\n", string_hash(text));
  IDWriteLocalizedStrings_Release(strings);
  font_ok(IDWriteFont_GetInformationalStrings(
      font, DWRITE_INFORMATIONAL_STRING_FULL_NAME, &strings, &yes));
  printf("IDWriteFont_GetInformationalStrings %d", yes);
  if (yes) {
    font_ok(IDWriteLocalizedStrings_GetString(strings, 0, text, 128));
    printf(" %u", string_hash(text));
    IDWriteLocalizedStrings_Release(strings);
  }
  printf("\n");
  DWRITE_FONT_METRICS m;
  IDWriteFont_GetMetrics(font, &m);
  printf("IDWriteFont_GetMetrics %d %d %d\n", m.designUnitsPerEm, m.ascent, m.descent);
  font_ok(IDWriteFont_HasCharacter(font, 65, &yes));
  font_ok(IDWriteFont_HasCharacter(font, 66, &end));
  printf("IDWriteFont_HasCharacter %d %d\n", yes, end);
  IDWriteFontFace *face = NULL;
  font_ok(IDWriteFont_CreateFontFace(font, &face));
  printf("IDWriteFont_CreateFontFace %d\n", IDWriteFontFace_GetGlyphCount(face));
  IDWriteFont *again = NULL;
  font_ok(IDWriteFontCollection_GetFontFromFontFace(c, face, &again));
  printf("IDWriteFontCollection_GetFontFromFontFace %d\n",
         IDWriteFont_GetWeight(again));
  IDWriteFont_Release(again);
  IDWriteFontFace_Release(face);
  IDWriteTextFormat *fmt = NULL;
  font_ok(IDWriteFactory_CreateTextFormat(
      dw, name, c, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
      DWRITE_FONT_STRETCH_NORMAL, 12, locale, &fmt));
  font_ok(IDWriteTextFormat_GetFontCollection(fmt, &copy));
  printf("IDWriteTextFormat_GetFontCollection %d\n", copy == c);
  IDWriteFontCollection_Release(copy);
  IDWriteTextFormat_Release(fmt);
  IDWriteFont_Release(font);
  IDWriteFontFamily_Release(family);
  IDWriteFontCollection_Release(c);
  hr = IDWriteFactory_UnregisterFontCollectionLoader(dw, &test_collection);
  printf("IDWriteFactory_UnregisterFontCollectionLoader %08x %08x\n", (unsigned)hr,
         (unsigned)IDWriteFactory_UnregisterFontCollectionLoader(dw, &test_collection));
  IDWriteFontFile_Release(enumerated_file);
  hr = IDWriteFactory_UnregisterFontFileLoader(dw, &test_loader);
  printf("IDWriteFactory_UnregisterFontFileLoader %08x %08x\n", (unsigned)hr,
         (unsigned)IDWriteFactory_UnregisterFontFileLoader(dw, &test_loader));
  IDWriteFontFileLoader_Release(backing_loader);
  IDWriteFontFile_Release(file);
  IDWriteFactory_Release(dw);
}
#ifndef D2D_SUITE
int main(void) {
  collection_cases();
  return 0;
}
#endif
