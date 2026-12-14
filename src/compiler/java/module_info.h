/* A module source path has one directory per named module. Read descriptors
 * separately from ordinary compilation units. Only the root, dependencies and
 * providers bound to consumed services are part of the resolved graph. */
struct JavaModule {
  JavaModule *next;
  const char *name, *root;
  Name *dependencies, *exports, *opens, *uses, *provides;
  int open, resolved, readable;
};

static const char *module_identifier(Java *d) {
  const char *name = identifier(d);
  while (take(d, ".")) {
    if (strlen(name) > 512) {
      error(d, "module name too long");
    }
    name = format(d, "%s.%s", name, identifier(d));
  }
  return name;
}

static JavaModule *module_named(Java *j, const char *name) {
  for (JavaModule *m = j->modules; m; m = m->next) {
    if (!strcmp(m->name, name)) {
      return m;
    }
  }
  return NULL;
}

static JavaModule *read_module(Java *j, const char *root) {
  const char *path = format(j, "%s/module-info.java", root);
  HostFileInfo info;
  if (host_stat(path, 1, &info) || info.kind != HOST_FILE) {
    return NULL;
  }
  Source *source = source_alloc(j->original->arena, sizeof *source);
  *source = (Source){.path = path, .arena = j->original->arena};
  source->text = frontend_read_source(j->frontend, path, &source->length);
  Java unit = {.l = {.source = source, .java_literals = 1}, .original = source};
  Java *d = &unit;
  next(d);
  JavaModule *m = source_alloc(source->arena, sizeof *m);
  *m = (JavaModule){.root = root, .next = j->modules, .open = take(d, "open")};
  expect(d, "module");
  m->name = module_identifier(d);
  if (module_named(j, m->name)) {
    error(d, "duplicate module");
  }
  j->modules = m;
  expect(d, "{");
  while (!take(d, "}")) {
    if (take(d, "requires")) {
      int optional = take(d, "static"), transitive = take(d, "transitive");
      if (!optional) {
        optional = take(d, "static");
      }
      const char *dependency = module_identifier(d);
      declare(j, &m->dependencies, dependency, optional ? "static" : NULL, transitive);
    } else if (token_is(&d->l, "exports") || token_is(&d->l, "opens")) {
      Name **entries = token_is(&d->l, "opens") ? &m->opens : &m->exports;
      next(d);
      declare(j, entries, module_identifier(d), NULL, 0);
      if (take(d, "to")) {
        do {
          declare(j, &(*entries)->members, module_identifier(d), NULL, 0);
        } while (take(d, ","));
      }
    } else if (take(d, "uses")) {
      declare(j, &m->uses, module_identifier(d), NULL, 0);
    } else if (take(d, "provides")) {
      const char *service = module_identifier(d);
      expect(d, "with");
      Name **tail = &m->provides;
      while (*tail) {
        tail = &(*tail)->next;
      }
      do {
        declare(j, tail, service, module_identifier(d), 0);
        tail = &(*tail)->next;
      } while (take(d, ","));
    } else {
      error(d, "expected module directive");
    }
    expect(d, ";");
  }
  if (d->l.token.kind != TOK_END) {
    error(d, "unexpected text following module declaration");
  }
  return m;
}

static void module_graph(Java *j) {
  if (!j->package) {
    return;
  }
  const char *file = j->original->path, *slash = strrchr(file, '/');
  size_t n = strlen(j->package);
  if (!slash || (size_t)(slash - file) <= n || slash[-(ptrdiff_t)n - 1] != '/') {
    return;
  }
  const char *root =
      source_text(j->original->arena, file, (size_t)(slash - file) - n - 1);
  j->module = read_module(j, root);
  if (!j->module) {
    return;
  }
  j->module->resolved = j->module->readable = 1;
  const char *base = strrchr(root, '/');
  if (base && !strcmp(base + 1, j->module->name)) {
    const char *parent = source_text(j->original->arena, root, (size_t)(base - root));
    char **names = NULL;
    int count = host_list(parent, &names);
    if (count < 0) {
      error(j, "cannot read module source path");
    }
    for (int i = 0; i < count; i++) {
      if (names[i][0] != '.' && strcmp(names[i], base + 1)) {
        JavaModule *other = read_module(j, format(j, "%s/%s", parent, names[i]));
        if (other && strcmp(other->name, names[i])) {
          error(j, "module directory does not match descriptor");
        }
      }
      free(names[i]);
    }
    free(names);
  }
  int changed;
  do {
    changed = 0;
    for (JavaModule *m = j->modules; m; m = m->next) {
      if (!m->resolved) {
        continue;
      }
      for (Name *dep = m->dependencies; dep; dep = dep->next) {
        if (!strcmp(dep->name, "java.base")) {
          continue;
        }
        JavaModule *target = module_named(j, dep->name);
        if (!target) {
          if (dep->type) {
            continue;
          }
          source_error(j->original, 0, "Java: module not found: %s", dep->name);
        }
        if (!target->resolved) {
          changed = target->resolved = 1;
        }
        if (!target->readable && (m == j->module || (m->readable && dep->is_static))) {
          changed = target->readable = 1;
        }
      }
      for (Name *use = m->uses; use; use = use->next) {
        for (JavaModule *target = j->modules; target; target = target->next) {
          if (!target->resolved && lookup(target->provides, use->name)) {
            changed = target->resolved = 1;
          }
        }
      }
    }
  } while (changed);
}

static const char *module_file(Java *j, JavaModule *owner, const char *name) {
  char *file = source_text(j->original->arena, name, strlen(name));
  for (char *p = file; *p; p++) {
    if (*p == '.') {
      *p = '/';
    }
  }
  return format(j, "%s/%s.java", owner->root, file);
}

static const char *module_source(Java *j, const char *name) {
  const char *last = strrchr(name, '.');
  if (!last || !j->module) {
    return NULL;
  }
  const char *package = source_text(j->original->arena, name, (size_t)(last - name));
  const char *file = NULL;
  for (JavaModule *m = j->modules; m; m = m->next) {
    if (m == j->module || !m->readable) {
      continue;
    }
    Name *exported = lookup(m->exports, package);
    if (!exported ||
        (exported->members && !lookup(exported->members, j->module->name))) {
      continue;
    }
    const char *candidate = module_file(j, m, name);
    HostFileInfo info;
    if (!host_stat(candidate, 1, &info) && info.kind == HOST_FILE) {
      if (file) {
        error(j, "ambiguous module export");
      }
      file = candidate;
    }
  }
  return file;
}

static void service_loader(Java *j) {
  expect(j, "ServiceLoader");
  expect(j, ".");
  expect(j, "load");
  expect(j, "(");
  const char *key = identifier(j);
  expect(j, ".");
  expect(j, "class");
  expect(j, ")");
  Name *type = lookup(j->declared_types, key);
  const char *service =
      type && type->type ? type->type : format(j, "%s.%s", j->package, key);
  if (!j->module || !lookup(j->module->uses, service)) {
    error(j, "service consumption requires a uses directive");
  }
  write_word(j, format(j, "new $ServiceLoader<%s>([", key));
  j->services = 1;
  for (JavaModule *m = j->modules; m; m = m->next) {
    if (!m->resolved) {
      continue;
    }
    for (Name *p = m->provides; p; p = p->next) {
      if (strcmp(p->name, service)) {
        continue;
      }
      const char *simple = strrchr(p->type, '.');
      if (!simple) {
        error(j, "expected a qualified provider name");
      }
      const char *file = module_file(j, m, p->type);
      const char *alias = format(j, "$provider%u", ++j->serial);
      declare(j, &j->qualified, format(j, "%s as %s", simple + 1, alias), file, 0);
      write_word(j, format(j, "() => new %s(),", alias));
    }
  }
  write_word(j, "])");
}

static const char service_support[] =
    "class $ServiceLoader<T> { "
    "  factories: (() => T)[]; cache: T[] = []; "
    "  constructor(factories: (() => T)[]) { this.factories = factories; } "
    "  iterator() { let i=0; const self=this; return { "
    "    hasNext: () => i < self.factories.length, "
    "    next: () => { if (i >= self.factories.length) throw new "
    "Error('NoSuchElementException'); "
    "      if (i === self.cache.length) self.cache.push(self.factories[i]()); return "
    "self.cache[i++]; } "
    "  }; } "
    "  findFirst() { const it=this.iterator(); const found=it.hasNext(); "
    "    if (found) it.next(); "
    "    return { isPresent: () => found, orElseThrow: (): T => { "
    "      if (!found) throw new Error('NoSuchElementException'); return "
    "this.cache[0]; } }; "
    "  } "
    "} ";

static const char *module_packages(Java *j, Name *entries) {
  const char *predicate = "false";
  for (Name *entry = entries; entry; entry = entry->next) {
    if (!entry->members) {
      predicate = format(j, "%s || p === '%s'", predicate, entry->name);
    }
  }
  return predicate;
}

static void module_object(Java *j) {
  JavaModule *m = j->module;
  const char *resolved = "n === 'java.base'";
  for (JavaModule *t = j->modules; t; t = t->next) {
    if (t->resolved) {
      resolved = format(j, "%s || n === '%s'", resolved, t->name);
    }
  }
  const char *exports = m ? module_packages(j, m->exports) : "true";
  const char *opens = m && !m->open ? module_packages(j, m->opens) : "true";
  wrap(j, 0,
       format(
           j,
           "const $javaModule = { isNamed: () => %s, getName: () => %s, isExported: "
           "(p: string) => %s || %s, isOpen: (p: string) => %s, getLayer: () => %s }; ",
           m ? "true" : "false", m ? format(j, "'%s'", m->name) : "null", exports,
           opens, opens,
           m ? format(j, "({findModule: (n: string) => ({ isPresent: () => %s })})",
                      resolved)
             : "null"),
       "");
}
