#ifndef ZIRAN_FRONTEND_H
#define ZIRAN_FRONTEND_H
#include "source.h"
#include "zx/numeric_views.h"
#include "zx/string_api.h"

/* Frontend-only builtin numbers for host bindings lowered to instructions. */
#define ZX_BUILTIN_NATIVE_BINDING (ZX_BUILTIN_COUNT + 1)
#define ZX_BUILTIN_VALUE_SERVICE_BINDING (ZX_BUILTIN_COUNT + 2)

/* Immutable global value properties have no writable storage slot. */
enum { FRONTEND_GLOBAL_CONSTANT = -3 };

/* Web globals are properties of the active document's Window. They share the
 * existing document ABI and have ordinary lexical shadowing. */
enum { FRONTEND_WINDOW_MEMBER = -4, FRONTEND_WINDOW_CONSTRUCTOR = -5 };

void frontend_web_globals(Frontend *, Scope *);
Node *frontend_html(Source *);
struct HtmlNode;
int frontend_html_document(const char *path);
Symbol *frontend_jsx_runtime(Frontend *);
Symbol *frontend_jsx_alias(Frontend *, const char *);
Symbol *frontend_jsx_form_event(Frontend *);
int frontend_jsx_text_control(const Node *element);
int frontend_jsx_event(const Node *attribute);
const char *frontend_html_head_url(const struct HtmlNode *, const char *tag,
                                   const char *rel);
char *frontend_html_path(Arena *, const char *url, const char *base);
void frontend_website(Frontend *);
void frontend_pack_website(Frontend *);
ZxProgram frontend_website_scripts(Arena *, ZxRuntime *);
ZxProgram frontend_script_image(Arena *, const ZxProgram *,
                                const unsigned char *selected);
SourceModule *frontend_import(Frontend *, SourceModule *from, const char *name);
SourceModule *frontend_script(Frontend *, const char *path, const char *source,
                              int classic);
const char *frontend_script_path(Frontend *, SourceModule *, Node *);
void frontend_script_call(Frontend *, SourceModule *, Node *);

Node *frontend_binary_signature(Frontend *, SourceModule *, uint32_t signature);
SourceModule **frontend_package_imports(Frontend *, ZxRuntime *input);
void frontend_bind_package(Frontend *, uint32_t module, SourceModule *target);
void frontend_link_strings(ZxInstruction, uint32_t *map, uint32_t count, int relocate);
void frontend_link(Frontend *, int external_packages);
uint32_t frontend_string(Frontend *, const char *, size_t);
uint32_t frontend_units(Frontend *, const uint16_t *, size_t);
uint32_t frontend_name(Frontend *, const char *);
Scope *frontend_scope(Frontend *, Scope *, Node *);
Scope *frontend_field_scope(Frontend *, Scope *, Node *);
Symbol *frontend_declare(Frontend *, Scope *, const char *, Node *, int);
Symbol *frontend_find(Scope *, const char *, int);
Symbol *frontend_resolve(Symbol *);
void frontend_declare_javascript(Frontend *, SourceModule *);
void frontend_bind(Frontend *, SourceModule *);
void frontend_bind_queries(Frontend *, SourceModule *);
int frontend_javascript_source(const Source *);
int frontend_relative_script(const char *);
int frontend_javascript(SourceModule *);
void frontend_check(Frontend *, SourceModule *);
void frontend_lower(Frontend *, SourceModule *);
void frontend_declare_type_parameters(Frontend *, Scope *, Node *);
Type *frontend_type(Frontend *, Scope *, Node *);
Node *frontend_copy_type_syntax(Arena *, Node *);
Type *frontend_expand_application(Frontend *, Type *);
int frontend_same_application(Type *, Type *);

/* Erased assertions preserve the underlying JavaScript reference, including
 * its receiver for method calls and deletion. */
static inline Node *frontend_reference(Node *n) {
  while (n && (n->kind == N_NON_NULL || n->kind == N_CAST)) {
    n = n->a;
  }
  return n;
}

Type *frontend_call_receiver(Frontend *, Scope *, Node *);
Type *frontend_call_signatures(Frontend *, Node *, Type *);
Type *frontend_explicit_candidate(Frontend *, Scope *, Node *, Type *);
Type *frontend_instantiate_call(Frontend *, Scope *, Node *, Type *, Type *);
Type *frontend_literal(Frontend *, Node *, int);
char *frontend_map_string(const char *mapping, const char *text);
int frontend_declared_method(Frontend *, Scope *, Type *, const char *);
int frontend_has_instance_method(Type *);
int frontend_property_key(Type *);
int frontend_numeric_member_name(const char *);
int frontend_readonly_index(Type *, Node *);
const char *frontend_symbol_key(Frontend *, Node *);
Type *frontend_symbol_member(Frontend *, Type *, const char *);
Type *frontend_library_type(Frontend *, Scope *, Node *);
Type *frontend_infer(Frontend *, Scope *, Node *);
Type *frontend_primitive(Frontend *, int);
Type *frontend_undefined(Frontend *);
Type *frontend_promise(Frontend *, Type *element);
Type *frontend_awaited(Frontend *, Type *value);
Type *frontend_collection(Frontend *, const char *, Type *, Type *);
Type *frontend_promise_executor(Frontend *, Type *);
Type *frontend_resolvers(Frontend *, Type *);
Type *frontend_symbol_type(Frontend *, Symbol *);
Type *frontend_builtin_function(Frontend *, Node *);
Type *frontend_proxy_handler(Frontend *, Type *);
Type *frontend_object_member(Frontend *, Type *, const char *);
Type *frontend_primitive_member(Frontend *, Scope *, Type *, const char *);
const char *frontend_suggest_binding(Scope *, const char *);
const char *frontend_suggest_namespace(Scope *, const char *);
const char *frontend_suggest_member(Frontend *, Type *, const char *);
Type *frontend_function_member(Frontend *, Type *, const char *);
Type *frontend_bound_function(Frontend *, Type *, size_t);
Type *frontend_arguments(Frontend *);
Type *frontend_disposable(Frontend *, int async, int stack);
int frontend_disposal_key(Node *);
int frontend_stack_type(Type *);
int frontend_kind(Type *);
int frontend_empty_structure(Type *);
Type *frontend_element(Frontend *, Type *);
Type *frontend_dom_element(Frontend *, const char *);
Type *frontend_from_element(Frontend *, Type *);
Type *frontend_iteration_element(Frontend *, Type *);
Type *frontend_iteration_element_at(Frontend *, Type *, Node *);
Type *frontend_async_iteration_element(Frontend *, Type *);
Type *frontend_iterator(Frontend *, Type *);
Type *frontend_error_options(Frontend *);
int frontend_readonly_array(Type *);
Type *frontend_template_strings(Frontend *);
Type *frontend_atomic_overload(Frontend *, Scope *, Node *, Type *);
Type *frontend_regexp(Frontend *);
Type *frontend_buffer_options(Frontend *);
int frontend_view_call(Node *, int *);
Type *frontend_bigint(Frontend *);
Type *frontend_locales_argument(Frontend *);
Type *frontend_view_type(Frontend *, int);
Type *frontend_backed_view(Frontend *, int, Type *);
Type *frontend_byte_codec(Frontend *, Node *, const char *);

enum ArrayArguments {
  ARRAY_INDICES,
  ARRAY_SEARCH,
  ARRAY_VISITOR,
  ARRAY_REDUCER,
  ARRAY_COMPARATOR,
  ARRAY_REPLACE,
  ARRAY_ITEMS,
  ARRAY_CONCAT,
  ARRAY_SPLICE
};

enum ArrayResult {
  ARRAY_COPY = 100,
  ARRAY_SELF,
  ARRAY_OPTIONAL,
  ARRAY_MAPPED,
  ARRAY_ACCUMULATOR,
  ARRAY_FLAT_MAPPED,
  ARRAY_FLAT,
  ARRAY_ITERATOR
};

typedef struct {
  const char *name;
  size_t min, max;
  enum ArrayArguments arguments;
  int result, mutates;
} ArrayMethod;

const ZxStringMethod *frontend_string_method(const char *);
Type *frontend_string_result(Frontend *, const ZxStringMethod *);
const ArrayMethod *frontend_array_method(const char *name);
Type *frontend_array_result(Frontend *, const ArrayMethod *, Type *, Type *, Type *,
                            Node *);
Type *frontend_union(Frontend *, Type *, Type *);
Type *frontend_logical_left(Frontend *, Type *, const char *);
int frontend_key_subset(Type *, Type *);
Type *frontend_write_index(Frontend *, Type *, Type *);
Type *frontend_indexed(Frontend *, Type *, Type *);
Type *frontend_logical(Frontend *, Type *, Type *, Node *);
int frontend_builtin(Node *);
int frontend_math_constant(Node *, double *value);
Type *frontend_index_type(Frontend *, Type *, size_t index);
Type *frontend_spread_member(Frontend *, Type *owner, Symbol *);
Type *frontend_rest_type(Frontend *, Type *, Node *pattern, size_t index);
void frontend_implicit_bindings(Node *pattern);
Type *frontend_tuple_member(Frontend *, Type *, Node *index);
void frontend_exports(Frontend *, SourceModule *);
void frontend_type_declarations(Frontend *, SourceModule *, FILE *);
#endif
