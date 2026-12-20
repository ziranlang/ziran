/* Direct access to portable ZX values through shared ZX instructions.
 * zxv_native explicitly requests a target-specific host operation. */
#ifndef ZIRAN_PORTABLE_VALUE_H
#define ZIRAN_PORTABLE_VALUE_H

typedef __zx_value zx_value;

/* Public bindings for static void zx_module_init(void). Public types are
 * inferred from the exported definitions and recorded in the image's
 * descriptor table; zxv_type_source declares the shapes inference cannot
 * reach (records, unions with literals, aliases, signatures). The same
 * value slots serve C, Lua and TypeScript callers. */
void __zxv_export(const char *name, zx_value value);
#define zxv_export __zxv_export
void __zxv_type_source(const char *declaration, ...);
#define zxv_type_source __zxv_type_source
/* Marks the module's public surface as spelled by its own C declarations:
 * typed prototypes, extern records, and the annotation macros below. The
 * compiler reads them instead of inferring types; no runtime effect. */
void __zxv_declared_public(void);
#define zxv_declared_public __zxv_declared_public

zx_value __zxv_regexp(zx_value source, zx_value flags);
zx_value __zxv_new_map(zx_value entries);
zx_value __zxv_new_set(zx_value iterable);
zx_value __zxv_error(zx_value message);
zx_value __zxv_type_error(zx_value message);
zx_value __zxv_range_error(zx_value message);
zx_value __zxv_promise_resolve(zx_value value);
zx_value __zxv_promise_all(zx_value values);
#define zxv_regexp __zxv_regexp
#define zxv_new_map __zxv_new_map
#define zxv_new_set __zxv_new_set
#define zxv_error __zxv_error
#define zxv_type_error __zxv_type_error
#define zxv_range_error __zxv_range_error
#define zxv_promise_resolve __zxv_promise_resolve
#define zxv_promise_all __zxv_promise_all

/* Named and side-effect imports use literal paths resolved at build time. */
zx_value __zxv_import(const char *path, const char *name);
void __zxv_load(const char *path);
zx_value __zxv_invoke(zx_value function, ...);
zx_value __zxv_list(zx_value first, ...);
zx_value __zxv_record(const char *key, ...);
zx_value __zxv_number(double number);
double __zxv_as_number(zx_value value);
zx_value __zxv_boolean(int value);
zx_value __zxv_undefined(void);
zx_value __zxv_null(void);
zx_value __zxv_array(void);
zx_value __zxv_object(void);
/* Copy aligned integer storage into a packed array of 32-bit words. The
 * independent snapshot must only hold integers. Release it with free(). */
void *__zxv_copy_words(const void *source, unsigned int words);
zx_value __zxv_get(zx_value object, zx_value key);
void __zxv_set(zx_value object, zx_value key, zx_value value);
double __zxv_length(zx_value value);
zx_value __zxv_concat(zx_value left, zx_value right);
int __zxv_equal(zx_value left, zx_value right);
int __zxv_truth(zx_value value);
int __zxv_less_equal(zx_value left, zx_value right);
int __zxv_is_number(zx_value value);
int __zxv_is_string(zx_value value);
int __zxv_is_array(zx_value value);
zx_value __zxv_typeof(zx_value value);
/* Explicit text conversion: byte strings decode UTF-8, replacing invalid
 * sequences. Passing a dynamic value through a call does not decode it. */
zx_value __zxv_to_string(zx_value value);
zx_value __zxv_keys(zx_value object);
zx_value __zxv_service(const char *name);
zx_value __zxv_value_service(const char *name);
/* Explicit host operation. The provider must be available on the target. */
zx_value __zxv_native(const char *name);
zx_value __zxv_json_parse_safe(zx_value text);
zx_value __zxv_json_stringify(zx_value value);
double __zxv_now(void);
zx_value __zxv_random_id(void);
zx_value __zxv_local_time(double seconds);
zx_value __zxv_host_locale(void);
zx_value __zxv_ui_capabilities(void);
zx_value __zxv_viewport(void);
zx_value __zxv_bounds(zx_value id);
void __zxv_focus(zx_value id);
void __zxv_focus_caret(zx_value id, double caret);
zx_value __zxv_char(unsigned int unit);
zx_value __zxv_empty_string(void);
zx_value __zxv_literal_string(const char *text);
double __zxv_char_code(zx_value string, double index);
/* protect returns [ok, value or thrown reason]. Promise inspection returns
 * [status, value] or undefined for non-promises. task_promise identifies the
 * async call currently executing, including its continuations after await. */
zx_value __zxv_protect(zx_value callback);
zx_value __zxv_promise_info(zx_value promise);
zx_value __zxv_task_promise(void);
/* A promise fulfilled with undefined after the given number of milliseconds. */
zx_value __zxv_delay(zx_value milliseconds);
/* Use a fresh object as a private key. The binding lasts through the call and
 * its async descendants. The caller's bindings are restored even on throw. */
zx_value __zxv_async_get(zx_value key);
zx_value __zxv_async_run(zx_value key, zx_value value, zx_value callback,
                         zx_value arguments);
/* A pending promise as {promise, resolve, reject}. Call either function later
 * to settle it. */
zx_value __zxv_promise_with_resolvers(void);
/* Reflect.defineProperty: a descriptor with get and set functions makes an
 * accessor. Returns whether the property was defined. */
zx_value __zxv_define_property(zx_value object, zx_value key, zx_value descriptor);
/* Reflect.deleteProperty: returns false for a non-configurable property.
 * Deleting an absent property succeeds. Accessors are not invoked. */
zx_value __zxv_delete_property(zx_value object, zx_value key);
/* A Uint8Array of a given length, or with the bytes of an array or another
 * view. set_prototype is Reflect.setPrototypeOf. */
zx_value __zxv_new_bytes(zx_value length_or_source);
/* A DataView over the supplied ArrayBuffer, sharing its bytes. */
zx_value __zxv_new_data_view(zx_value buffer);
zx_value __zxv_get_prototype(zx_value object);
zx_value __zxv_set_prototype(zx_value object, zx_value prototype);
void __zxv_throw(zx_value value);
void __zxv_print(zx_value value);

/* Mark a bound JSON decoder, including one with hooks. Keep the marker off
 * the payload so keys such as "$type" remain ordinary dictionary entries. */
static zx_value __zxv_mark_json_function(zx_value function) {
  __zxv_define_property(function, __zxv_literal_string("$zx_json"),
                        __zxv_record("value", __zxv_boolean(1)));
  return function;
}

#define zxv_mark_json_function __zxv_mark_json_function
zx_value __zxv_call0(zx_value function);
zx_value __zxv_call(zx_value function, zx_value arguments);
zx_value __zxv_call1(zx_value function, zx_value a);
zx_value __zxv_call2(zx_value function, zx_value a, zx_value b);
zx_value __zxv_call3(zx_value function, zx_value a, zx_value b, zx_value c);
/* Keep the original function signature for the compiler to check. */
zx_value __zxv_callback(const char *name, ...);
zx_value __zxv_bind(zx_value (*function)(zx_value context, zx_value arguments),
                    zx_value context);
zx_value __zxv_method0(zx_value receiver, const char *method);
zx_value __zxv_method1(zx_value receiver, const char *method, zx_value a);
zx_value __zxv_method2(zx_value receiver, const char *method, zx_value a, zx_value b);
zx_value __zxv_method3(zx_value receiver, const char *method, zx_value a, zx_value b,
                       zx_value c);

#define zxv_import __zxv_import
#define zxv_load __zxv_load
#define zxv_invoke __zxv_invoke
#define zxv_list __zxv_list
#define zxv_record __zxv_record
#define zxv_number __zxv_number
#define zxv_as_number __zxv_as_number
#define zxv_boolean __zxv_boolean
#define zxv_undefined __zxv_undefined
#define zxv_null __zxv_null
#define zxv_array __zxv_array
#define zxv_object __zxv_object
#define zxv_copy_words __zxv_copy_words
#define zxv_get __zxv_get
#define zxv_set __zxv_set
#define zxv_length __zxv_length
#define zxv_concat __zxv_concat
#define zxv_equal __zxv_equal
#define zxv_truth __zxv_truth
#define zxv_less_equal __zxv_less_equal
#define zxv_is_number __zxv_is_number
#define zxv_is_string __zxv_is_string
#define zxv_is_array __zxv_is_array
#define zxv_typeof __zxv_typeof
#define zxv_to_string __zxv_to_string
#define zxv_keys __zxv_keys
#define zxv_service __zxv_service
#define zxv_value_service __zxv_value_service
#define zxv_native __zxv_native
#define zxv_json_parse_safe __zxv_json_parse_safe
#define zxv_json_stringify __zxv_json_stringify
#define zxv_now __zxv_now
#define zxv_random_id __zxv_random_id
#define zxv_local_time __zxv_local_time
#define zxv_host_locale __zxv_host_locale
#define zxv_ui_capabilities __zxv_ui_capabilities
#define zxv_viewport __zxv_viewport
#define zxv_bounds __zxv_bounds
#define zxv_focus __zxv_focus
#define zxv_focus_caret __zxv_focus_caret
#define zxv_char __zxv_char
#define zxv_char_code __zxv_char_code
#define zxv_protect __zxv_protect
#define zxv_promise_info __zxv_promise_info
#define zxv_task_promise __zxv_task_promise
#define zxv_delay __zxv_delay
#define zxv_async_get __zxv_async_get
#define zxv_async_run __zxv_async_run
#define zxv_promise_with_resolvers __zxv_promise_with_resolvers
#define zxv_define_property __zxv_define_property
#define zxv_delete_property __zxv_delete_property
#define zxv_new_bytes __zxv_new_bytes
#define zxv_new_data_view __zxv_new_data_view
#define zxv_get_prototype __zxv_get_prototype
#define zxv_set_prototype __zxv_set_prototype
#define zxv_throw __zxv_throw
#define zxv_print __zxv_print
#define zxv_call0 __zxv_call0
#define zxv_call __zxv_call
#define zxv_call1 __zxv_call1
#define zxv_call2 __zxv_call2
#define zxv_call3 __zxv_call3
#define zxv_callback(fn) __zxv_callback(#fn, (fn))
#define zxv_bind __zxv_bind
#define zxv_method0 __zxv_method0
#define zxv_method1 __zxv_method1
#define zxv_method2 __zxv_method2
#define zxv_method3 __zxv_method3

/* Declared public types. A module spells its public surface once, in C:
 * typed prototypes and extern const declarations for the exports, typedef
 * struct records with function-pointer members, enums whose enumerators
 * name string literals, and unions over callback-or-nothing. The scalars
 * are C's own types (double is number, bool is boolean, char pointers are
 * strings, bare zx_value is any). The annotations expand to nothing in a
 * plain C build; the frontend records them while parsing the declarations
 * and writes the descriptor entries for what C has no word for: optional
 * members, arrays, index signatures, and undefined or null alternatives. */
#define ZX_OPTIONAL
#define ZX_ARRAY
#define ZX_STRING_INDEX
#define ZX_NUMBER_INDEX
#define ZX_UNDEFINED
#define ZX_NULL
#define ZX_VOID
#define ZX_ANY
#define ZX_UNKNOWN
#define ZX_READONLY
/* The declared scalar aliases: an annotated typedef names a scalar. */
#define ZX_STRING
#define ZX_NUMBER
#define ZX_BOOLEAN
#define ZX_BYTES
#define ZX_TRUE
#define ZX_FALSE
/* The declared public name for a member whose C spelling had to differ
   (a C reserved word, for one). The argument is the member's name. */
#define ZX_NAME(x)

/* Decode a counted UTF-8 range to a ZX string, replacing malformed
 * sequences with U+FFFD. ZX strings store UTF-16 units on every runner.
 * The portable compiler lowers direct calls to shared bulk instructions,
 * and the native-provider path provides the entries against the same
 * decoder the runner uses, so both builds decode identically. A provider
 * build without the entries fails to link by name. */
zx_value __zxv_decode_utf8(const char *text);
zx_value __zxv_string_from_utf8(const void *bytes, unsigned int count);
zx_value __zxv_array_from(const zx_value *values, unsigned int count);

#define zxv_string __zxv_decode_utf8
#define zxv_string_from_utf8 __zxv_string_from_utf8
#define zxv_array_from __zxv_array_from

/* Neutral value machinery for compatibility modules. Each entry lowers to
 * one engine builtin; language behavior stays in the module. */
zx_value __zxv_table_new(zx_value array_hint, zx_value record_hint);
zx_value __zxv_table_get(zx_value table, zx_value key);
double __zxv_table_length(zx_value table);
void __zxv_table_set(zx_value table, zx_value key, zx_value value);
zx_value __zxv_table_meta(zx_value table);
void __zxv_table_set_meta(zx_value table, zx_value metatable);
zx_value __zxv_value_meta(zx_value value);
void __zxv_value_set_meta(zx_value value, zx_value metatable);
int __zxv_same(zx_value left, zx_value right);
int __zxv_is_pack(zx_value value);
zx_value __zxv_pack(zx_value values);
zx_value __zxv_as_bytes(zx_value value);
zx_value __zxv_as_literal_bytes(zx_value value);
zx_value __zxv_as_text(zx_value value);
zx_value __zxv_bytes_of(zx_value values);
zx_value __zxv_tail_request(zx_value function, zx_value arguments);
zx_value __zxv_invoke_values(zx_value function, zx_value arguments);
double __zxv_value_id(zx_value value);
int __zxv_is_closure(zx_value value);
zx_value __zxv_call_receiver(zx_value function, zx_value receiver,
                             zx_value arguments);
double __zxv_parameter_type(zx_value function, zx_value index);
double __zxv_value_type(zx_value value);
zx_value __zxv_table_entry(zx_value table, zx_value key);
int __zxv_is_bytes(zx_value value);
zx_value __zxv_function_field(zx_value function, zx_value key);
zx_value __zxv_userdata_state(zx_value value);
int __zxv_is_accessor(zx_value value);
zx_value __zxv_sequence_length(zx_value value);
zx_value __zxv_userdata_class(zx_value value);

#define zxv_table_new __zxv_table_new
#define zxv_table_get __zxv_table_get
#define zxv_table_length __zxv_table_length
#define zxv_table_set __zxv_table_set
#define zxv_table_meta __zxv_table_meta
#define zxv_table_set_meta __zxv_table_set_meta
#define zxv_value_meta __zxv_value_meta
#define zxv_value_set_meta __zxv_value_set_meta
#define zxv_same __zxv_same
#define zxv_is_pack __zxv_is_pack
#define zxv_pack __zxv_pack
#define zxv_as_bytes __zxv_as_bytes
#define zxv_as_literal_bytes __zxv_as_literal_bytes
#define zxv_as_text __zxv_as_text
#define zxv_bytes_of __zxv_bytes_of
#define zxv_tail_request __zxv_tail_request
#define zxv_invoke_values __zxv_invoke_values
#define zxv_value_id __zxv_value_id
#define zxv_is_closure __zxv_is_closure
#define zxv_call_receiver __zxv_call_receiver
#define zxv_parameter_type __zxv_parameter_type
#define zxv_value_type __zxv_value_type
#define zxv_table_entry __zxv_table_entry
#define zxv_is_bytes __zxv_is_bytes
#define zxv_function_field __zxv_function_field
#define zxv_userdata_state __zxv_userdata_state
#define zxv_is_accessor __zxv_is_accessor
#define zxv_sequence_length __zxv_sequence_length
#define zxv_userdata_class __zxv_userdata_class

#endif
