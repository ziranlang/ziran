/* Constructor signatures and the Now namespace are values. The pinned
 * ESNext interfaces supply the prototypes, static methods and option bags. */
static Type *temporal_interface(Frontend *f, const char *name) {
  Node use = {.text = name};
  Type *result = frontend_library_type(f, f->library, &use);
  if (!result) {
    zx_error("missing Temporal declaration %s", name);
  }
  return result;
}

static Type *temporal_namespace(Frontend *f) {
  static const struct {
    const char *name, *declaration;
    unsigned required, arity;
    int parameters[10];
  } signatures[] = {
      {"PlainDate",
       "Temporal.PlainDateConstructor",
       3,
       4,
       {ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_STRING}},
      {"PlainTime",
       "Temporal.PlainTimeConstructor",
       0,
       6,
       {ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER}},
      {"PlainDateTime",
       "Temporal.PlainDateTimeConstructor",
       3,
       10,
       {ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER,
        ZX_NUMBER, ZX_NUMBER, ZX_STRING}},
      {"ZonedDateTime",
       "Temporal.ZonedDateTimeConstructor",
       2,
       3,
       {TYPE_BIGINT, ZX_STRING, ZX_STRING}},
      {"Duration",
       "Temporal.DurationConstructor",
       0,
       10,
       {ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER, ZX_NUMBER,
        ZX_NUMBER, ZX_NUMBER, ZX_NUMBER}},
      {"Instant", "Temporal.InstantConstructor", 1, 1, {TYPE_BIGINT}},
      {"PlainMonthDay",
       "Temporal.PlainMonthDayConstructor",
       2,
       4,
       {ZX_NUMBER, ZX_NUMBER, ZX_STRING, ZX_NUMBER}},
      {"PlainYearMonth",
       "Temporal.PlainYearMonthConstructor",
       2,
       4,
       {ZX_NUMBER, ZX_NUMBER, ZX_STRING, ZX_NUMBER}}};

  Type *ns = frontend_primitive(f, ZX_OBJECT);
  for (size_t i = 0; i < sizeof signatures / sizeof *signatures; i++) {
    Type *declaration = temporal_interface(f, signatures[i].declaration);
    Type *fn = frontend_primitive(f, ZX_FUNCTION);
    fn->constructor = 1;
    fn->library_name = signatures[i].declaration;
    fn->properties = declaration->properties;
    fn->result = get_property(f, declaration, "prototype");
    fn->required = signatures[i].required;
    fn->arity = signatures[i].arity;
    fn->parameters = source_alloc(&f->arena, fn->arity * sizeof *fn->parameters);
    for (size_t j = 0; j < fn->arity; j++) {
      int kind = signatures[i].parameters[j];
      Type *t = kind == TYPE_BIGINT ? frontend_bigint(f) : frontend_primitive(f, kind);
      fn->parameters[j] =
          j < fn->required ? t : frontend_union(f, t, frontend_undefined(f));
    }
    property(f, ns, signatures[i].name, fn, 0);
  }
  Type *now = frontend_primitive(f, ZX_OBJECT);
  property(f, ns, "Now", now, 0);
  Type *zone = frontend_union(f, temporal_interface(f, "Temporal.TimeZoneLike"),
                              frontend_undefined(f));

  static const struct {
    const char *name, *type;
  } local[] = {{"plainDateTimeISO", "Temporal.PlainDateTime"},
               {"zonedDateTimeISO", "Temporal.ZonedDateTime"},
               {"plainDateISO", "Temporal.PlainDate"},
               {"plainTimeISO", "Temporal.PlainTime"}};

  for (size_t i = 0; i < sizeof local / sizeof *local; i++) {
    property(
        f, now, local[i].name,
        library_function(f, temporal_interface(f, local[i].type), 0, zone, NULL, NULL),
        0);
  }
  property(f, now, "timeZoneId",
           library_function(f, frontend_primitive(f, ZX_STRING), 0, NULL, NULL, NULL),
           0);
  property(f, now, "instant",
           library_function(f, temporal_interface(f, "Temporal.Instant"), 0, NULL, NULL,
                            NULL),
           0);
  return ns;
}
