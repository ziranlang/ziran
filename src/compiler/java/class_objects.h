/* One descriptor per reified type in a compilation unit. A reference array
 * keeps its allocation-time component even through a covariant alias. */
static const char class_support[] =
    "class $JavaClass { "
    "  name: string; component: $JavaClass | null; accepts: (v: unknown) => boolean; "
    "  constructor(name: string, component: $JavaClass | null, test: (v: unknown) => "
    "boolean) { "
    "    this.name = name; this.component = component; this.accepts = test; "
    "  } "
    "  annotations: Map<string, number[]> = new Map<string, number[]>(); "
    "  containers: Map<string, string> = new Map<string, string>(); "
    "  getAnnotationsByType(t: $JavaClass): any[] { "
    "    const values = this.annotations.get(t.name); const result: any[] = []; "
    "    if (values) for (let i = 0; i < values.length; i++) { const n = values[i]; "
    "result.push({ value: () => n }); } "
    "    return result; "
    "  } "
    "  isAnnotationPresent(t: $JavaClass): boolean { "
    "    const values = this.annotations.get(t.name); "
    "    return this.containers.has(t.name) || (!!values && values.length === 1); "
    "  } "
    "  getAnnotation(t: $JavaClass): any { "
    "    const element = this.containers.get(t.name); "
    "    if (element) return { value: () => "
    "this.getAnnotationsByType($findClass(element)) }; "
    "    const values = this.getAnnotationsByType(t); return values.length === 1 ? "
    "values[0] : null; "
    "  } "
    "  intFields: Map<string,boolean> = new Map<string,boolean>(); "
    "  getDeclaredField(name: string): any { "
    "    if (!this.intFields.has(name)) throw new Error('NoSuchFieldException'); "
    "    let accessible = false; const owner = this; "
    "    return { setAccessible: (flag: boolean) => { accessible = flag; }, "
    "      setInt: (receiver: any, value: number) => { "
    "        if (!owner.accepts(receiver)) throw new "
    "Error('IllegalArgumentException'); "
    "        if (!accessible && owner.intFields.get(name)) throw new "
    "Error('IllegalAccessException'); "
    "        receiver[name] = value | 0; "
    "      }, getInt: (receiver: any) => receiver[name] }; "
    "  } "
    "  bootstrap = false; "
    "  initialize: (() => void) | null = null; "
    "  getClassLoader(): any { return this.bootstrap ? null : $applicationLoader; } "
    "  getModule() { return $javaModule; } "
    "  getName(): string { return this.name; } "
    "  isArray(): boolean { return this.component !== null; } "
    "  getComponentType(): $JavaClass | null { return this.component; } "
    "  isInstance(value: unknown): boolean { return this.accepts(value); } "
    "} "
    "const $javaTypes = new Map<string, $JavaClass>(); "
    "const $applicationLoader = { loadClass: (name: string) => $findClass(name) }; "
    "function $findClass(name: string): $JavaClass { "
    "  const cls = $javaTypes.get(name); "
    "  if (!cls) throw new Error('ClassNotFoundException'); return cls; "
    "} "
    "function $forName(name: string): $JavaClass { "
    "  const cls = $findClass(name); const init = cls.initialize; if (init) init(); "
    "return cls; "
    "} "
    "const $javaArrays = new WeakMap<object, $JavaClass>(); "
    "function $javaArray<T>(type: $JavaClass, a: T[]): T[] { "
    "  $javaArrays.set(a, type); return a; "
    "} "
    "function $getClass(v: any): $JavaClass { "
    "  if (v == null) throw new Error('NullPointerException'); "
    "  if (typeof v === 'string') return $findClass('java.lang.String'); "
    "  const cls = $javaArrays.get(v); if (cls) return cls; "
    "  if (!v.$javaClass) throw new Error('ClassNotFoundException'); return "
    "v.$javaClass; "
    "} "
    "function $checkedStore<T>(a: object, v: T): T { "
    "  const type = $javaArrays.get(a); "
    "  if (type && type.component && v != null && !type.component.accepts(v)) "
    "    throw new Error('ArrayStoreException'); return v as T; "
    "} ";

static const char *primitive_descriptor(const char *name) {
  static const char *names[] = {"boolean", "byte",  "short",  "char", "int",
                                "long",    "float", "double", "void"};
  static const char *codes[] = {"Z", "B", "S", "C", "I", "J", "F", "D", "V"};
  for (unsigned i = 0; i < sizeof names / sizeof *names; i++) {
    if (!strcmp(name, names[i])) {
      return codes[i];
    }
  }
  return NULL;
}

static const char *binary_name(Java *j, const char *name) {
  if (strchr(name, '[')) {
    const char *element = source_text(j->l.source->arena, name, strlen(name) - 2);
    const char *code = primitive_descriptor(element);
    if (code) {
      return format(j, "[%s", code);
    }
    return format(j, strchr(element, '[') ? "[%s" : "[L%s;", binary_name(j, element));
  }
  if (primitive_descriptor(name)) {
    return name;
  }
  Name *descriptor = lookup(j->declared_types, name);
  if (descriptor && descriptor->type) {
    return descriptor->type;
  }
  if (!descriptor && (!strcmp(name, "String") || !strcmp(name, "Integer") ||
                      !strcmp(name, "Object"))) {
    return format(j, "java.lang.%s", name);
  }
  return j->package ? format(j, "%s.%s", j->package, name) : name;
}

static const char *class_object(Java *j, const char *name) {
  Name *existing = lookup(j->literals, name);
  if (existing) {
    return existing->type;
  }
  const char *component = "null";
  if (strchr(name, '[')) {
    component =
        class_object(j, source_text(j->l.source->arena, name, strlen(name) - 2));
  }
  const char *key = format(j, "$class%u", ++j->serial);
  declare(j, &j->literals, name, key, 0);
  j->literals->base = component;
  return key;
}

/* Build the visible groups from the nearest declaration. An inherited
 * group is hidden as a whole when the subclass declares the same annotation. */
static void visible_annotations(Java *j, Name *item) {
  Name *d = lookup(j->declared_types, item->name);
  if (d && d->lazy) {
    write_word(
        j, format(j, "%s.initialize = () => %s.$initialize();", item->type, d->name));
  }
  const char *base =
      source_text(j->original->arena, item->name, strcspn(item->name, "["));
  if (primitive_descriptor(base) || !strncmp(binary_name(j, base), "java.", 5)) {
    write_word(j, format(j, "%s.bootstrap = true;", item->type));
  }
  if (d && !d->is_record) {
    for (Name *m = d->members; m; m = m->next) {
      if (!m->is_method && !m->is_static && !strcmp(m->type, "int")) {
        write_word(j, format(j, "%s.intFields.set('%s',%s);", item->type, m->name,
                             m->is_final ? "true" : "false"));
      }
    }
  }
  Name *seen = NULL;
  for (unsigned depth = 0; d && depth < 160; depth++) {
    for (Name *a = d->annotations; a; a = a->next) {
      Name *type = lookup(j->declared_types, a->name);
      if (!type || !type->retained || (depth && !type->inherited) ||
          lookup(seen, a->name)) {
        continue;
      }
      declare(j, &seen, a->name, NULL, 0);
      const char *name = binary_name(j, a->name);
      write_word(j, format(j, "%s.annotations.set('%s',[", item->type, name));
      int count = 0;
      for (Name *use = a; use; use = lookup(use->next, a->name)) {
        if (count++) {
          write_word(j, ",");
        }
        if (use->type && strspn(use->type, "0123456789") != strlen(use->type)) {
          error(j, "runtime annotation value requires a decimal integer");
        }
        write_word(j, use->type ? use->type : "0");
      }
      write_word(j, "]);");
      if (count > 1 && type->container) {
        Name *container = lookup(j->declared_types, type->container);
        Name *element = container ? lookup(container->members, "value") : NULL;
        if (!container || !container->retained || !element ||
            strcmp(element->type, format(j, "%s[]", a->name))) {
          error(j, "invalid repeatable annotation container");
        }
        write_word(j, format(j, "%s.containers.set('%s','%s');", item->type,
                             binary_name(j, type->container), name));
      }
    }
    d = d->base ? lookup(j->declared_types, d->base) : NULL;
  }
}

static void emit_class_objects(Java *j) {
  if (!j->literals) {
    return;
  }
  for (Name *item = j->literals; item; item = item->next) {
    visible_annotations(j, item);
  }
  for (Name *item = j->literals; item; item = item->next) {
    const char *name = binary_name(j, item->name);
    const char *test =
        primitive_descriptor(item->name) ? "false"
        : strchr(item->name, '[')
            ? format(j, "value != null && $getClass(value).name === '%s'", name)
            : type_test(j, item->name);
    wrap(j, 0,
         format(j,
                "const %s = new $JavaClass('%s',%s,(value: unknown) => %s); "
                "$javaTypes.set('%s',%s); ",
                item->type, name, item->base, test, name, item->type),
         "");
  }
  wrap(j, 0, class_support, "");
  module_object(j);
}

static int literal_ahead(Java *j) {
  if (j->l.token.kind != TOK_NAME) {
    return 0;
  }
  Lexer l = j->l;
  lex_next(&l);
  while (token_take(&l, "[")) {
    if (!token_take(&l, "]")) {
      return 0;
    }
  }
  return token_take(&l, ".") && token_is(&l, "class");
}

/* Ordinary programs that never inspect classes need no per-instance tag. */
static void inspect_selectors(Java *j) {
  Lexer scan = j->l;
  int selector = 0;
  while (scan.token.kind != TOK_END) {
    if (selector && (token_is(&scan, "getClass") || token_is(&scan, "forName") ||
                     token_is(&scan, "class"))) {
      j->class_objects = 1;
    }
    if (selector && (token_is(&scan, "gc") || token_is(&scan, "runFinalization"))) {
      j->finalization = 1;
    }
    if (selector && token_is(&scan, "setOut")) {
      j->redirect = 1;
    }
    selector = token_is(&scan, ".");
    lex_next(&scan);
  }
}
