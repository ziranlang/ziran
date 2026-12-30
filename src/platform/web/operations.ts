import { VALUE_BUILTIN } from "../../zx/opcodes.ts";

// The browser runner has no byte strings, value identities, fibers, frame
// reflection or collector control. Byte strings come only from BYTES_OF and
// ZX_MEMORY_BYTES, which it lacks, so IS_BYTES is always 0 here. A program that contains such an operation
// runs in the Wasm C executor, which has them all, so this one list decides
// both which executor a build selects and what the browser runner accepts. It
// stays inside the function so that bundles which never ask can drop it.
export function browserBuiltin(id: number) {
  const value = VALUE_BUILTIN;
  const available: number[] = [
    value.SAME_VALUE,
    value.IS_BYTES,
    value.INVOKE_VALUES,
    value.IS_CLOSURE,
    value.CALL_WITH_RECEIVER,
    value.PARAMETER_TYPE,
    value.VALUE_TYPE,
    value.USERDATA_CLASS,
    value.LENGTH_OF,
    value.UNIT_AT,
    value.UNITS,
    value.JOIN,
    value.UNIT_STRING,
    value.ITEMS_APPEND,
    value.ITEMS_SPLICE,
    value.ITEMS_RANGE,
    value.ITEMS_FIND,
    value.UNITS_FIND,
    value.OWN_KEYS,
    value.GC_COLLECT,
    value.PROPERTY_GET,
    value.PROPERTY_SET,
    value.PROPERTY_HAS,
    value.PROPERTY_DEFINE,
    value.PROPERTY_DELETE,
    value.PROPERTY_KEYS,
    value.PARENT_SET,
    value.EXTENSIONS_PREVENT,
    value.CALL_THIS,
    value.CONSTRUCT,
    value.IS_CONSTRUCTOR,
    value.EXOTIC_NEW,
    value.EXOTIC_STATE,
    value.RECEIVER_FUNCTION,
    value.EXOTIC_REVOKE,
    value.HANDLE_CALL,
    value.RESULT_TYPE,
    value.AWAITABLE_NEW,
    value.AWAITABLE_SETTLE,
    value.AWAITABLE_REACT,
    value.AWAITABLE_PARENT,
    value.JOB_ENQUEUE,
    value.TASK_FINISH,
    value.ERROR_TEXT,
    value.STATE_SET,
    value.STATE_GET,
    value.TEXT_HASH,
    value.TABLE_CHANGES,
    value.BOXED_VALUE,
    value.KEY_DESCRIPTION,
    value.DIGITS,
    value.BIND,
    value.PATTERN_COMPILE,
    value.PATTERN_MATCH,
    value.STATE_NAME,
    value.METHOD_DEFINE,
    value.METHODS,
    value.LOCALE,
    value.INSTANCE
  ];
  return (id < 197 && id !== 178 && id !== 179) || available.includes(id);
}
