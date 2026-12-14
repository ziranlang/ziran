/* The ZX collector cannot call a Java method on reclaimed storage. Retain
 * objects that have finalizers until a Java reachability pass can transfer
 * them to the finalizer queue. A finalized object may be resurrected, but it
 * never goes back on the list of unfinalized allocations. */
static const char finalization_support[] =
    "const $unfinalized: any[] = []; "
    "const $finalizable: any[] = []; "
    "function $register<T>(value: T): T { "
    "  if (typeof (value as any).finalize === 'function') $unfinalized.push(value); "
    "  return value; "
    "} "
    "function $collect(roots: any[]) { "
    "  if (!$canCollect()) return; "
    "  const marked = new Set<any>(); "
    "  for (let i=0; i<roots.length; i++) { "
    "    const o = roots[i]; "
    "    if (!o || typeof o !== 'object' || marked.has(o)) continue; "
    "    marked.add(o); "
    "    for (const key of Object.keys(o)) roots.push(o[key]); "
    "  } "
    "  for (let i=$unfinalized.length-1; i>=0; i--) { "
    "    const o = $unfinalized[i]; "
    "    if (!marked.has(o)) { $unfinalized.splice(i,1); $finalizable.push(o); } "
    "  } "
    "} "
    "function $runFinalization() { "
    "  while ($finalizable.length) { "
    "    const item = $finalizable.pop(); "
    "    try { if (item) item.finalize(); } catch (ignored) {} "
    "  } "
    "} ";

static void collect_garbage(Java *j) {
  expect(j, "(");
  expect(j, ")");
  if (!j->in_main || j->worker) {
    error(j, "explicit collection requires a main-method safe point");
  }
  write_word(j, "$collect([$staticRoots(),");
  for (Name *v = j->locals; v; v = v->next) {
    if (integral(v->type) || !strcmp(v->type, "float") || !strcmp(v->type, "double") ||
        !strcmp(v->type, "boolean")) {
      continue;
    }
    write_word(j, v->base ? v->base : v->name);
    write_word(j, ",");
  }
  write_word(j, "])");
}

static void finalization_roots(Java *j) {
  // A suspended generator can retain references in its lexical environment.
  // Respect those roots by postponing the collection while a worker is live.
  write_word(j, "function $canCollect(): boolean {");
  if (j->threads) {
    write_word(j, "for (const t of $threads) if (t.alive) return false;");
  }
  write_word(j, "return true; } function $staticRoots(): any[] { return [");
  for (Name *d = j->declared_types; d; d = d->next) {
    if (d->type || d->is_annotation) {
      continue;
    }
    for (Name *m = d->members; m; m = m->next) {
      if (m->is_static && !m->is_method) {
        write_word(j, format(j, "%s.%s,", d->name, m->name));
      }
    }
  }
  write_word(j, "]; }");
  wrap(j, 0, finalization_support, "");
}

static const char weak_references[] =
    "class WeakReference<T extends object> { "
    "  ref: WeakRef<T>; constructor(item: T) { this.ref = new WeakRef(item); } "
    "  get(): T | null { return this.ref.deref() ?? null; } "
    "} ";
