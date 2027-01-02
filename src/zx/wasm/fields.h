#ifndef ZIRAN_ZX_WASM_FIELDS_H
#define ZIRAN_ZX_WASM_FIELDS_H
/* Fields of records and elements of arrays, read and written in place.

   A field is where it was found the last time at the same instruction, if the
   same text is still the key there. Only records without a side index qualify:
   one with descriptors, accessors, a parent of its own or a frozen state has
   one. Such a read or write does what the general one does for a data field
   that exists, and anything else takes the general way. */
#include "arithmetic.h"
#include "zx/guarded.h"

enum { HEAP, AT, SLOT };

#define FIELD(name) ((uint32_t)offsetof(ZxHeap, name))

static void push_address(Work *w, uint32_t reg) {
  get(w, REGS);
  constant(w, reg * (uint32_t)sizeof(ZxValue));
  op(w, 0x6a);
}

static void push_type(Work *w, uint32_t reg) {
  get(w, REGS);
  memory(w, 0x28, 2, TYPE_AT(reg));
}

static void leave_if(Work *w, uint32_t blocks) {
  op1(w, 0x0d, blocks);
}

static void leave(Work *w, uint32_t blocks) {
  op1(w, 0x0c, blocks);
}

/* Leave one block unless the register holds TYPE, and take its heap object. */
static void take_heap(Work *w, uint32_t reg, uint32_t type) {
  push_type(w, reg);
  constant(w, type);
  op(w, 0x47);
  leave_if(w, 0);
  get(w, REGS);
  memory(w, 0x28, 2,
         reg * (uint32_t)sizeof(ZxValue) + (uint32_t)offsetof(ZxValue, heap));
  set(w, temporary(w, HEAP));
}

static void push_part(Work *w, uint32_t offset) {
  get(w, temporary(w, HEAP));
  memory(w, 0x28, 2, offset);
}

/* The slot is the item at AT, counted in bytes. */
static void take_slot(Work *w) {
  push_part(w, FIELD(items));
  get(w, temporary(w, AT));
  op(w, 0x6a);
  set(w, temporary(w, SLOT));
}

static void scale(Work *w) {
  _Static_assert(sizeof(ZxValue) == 16, "values are 16 bytes");
  constant(w, 4);
  op(w, 0x74);
}

/* Copy a register that reads_rarely() may have left out of the frame. */
static void store_known(Work *w, uint32_t reg, uint32_t base, uint32_t offset) {
  unsigned form = known(w, reg);
  if (w->names[reg]) {
    store_text(w, w->names[reg] - 1, base, offset);
  } else if (form == ANY) {
    copy(w, base, offset, REGS, reg * (uint32_t)sizeof(ZxValue));
  } else {
    box(w, reg, form, base, offset);
  }
}

/* Around an access are three nested blocks, from the inside: leaving the first
   goes on to what the engine can still do in place, leaving the second uses
   SLOT, and leaving the third ends the access. Where a suspended call goes on,
   one more block skips everything before the call. */
static void open_access(Work *w) {
  open_block(w);
  open_block(w);
  if (rebuilds(w)) {
    open_block(w);
    op1(w, 0x23, STATE);
    leave_if(w, 0);
  }
  open_block(w);
}

static void found_slot(Work *w) {
  leave(w, rebuilds(w) ? 2 : 1);
  close_if(w);
}

/* The general way, and then what the short ways do with SLOT. */
static void close_access(Work *w, const ZxInstruction *i, int writes, uint32_t mask) {
  if (rebuilds(w)) {
    close_if(w);
  }
  settle(w, i->args[writes ? 1 : 2]);
  if (writes) {
    settle(w, i->args[2]);
  }
  general(w, i);
  leave(w, 1);
  close_if(w);
  if (writes) {
    store_known(w, i->args[2], temporary(w, SLOT), 0);
  } else if (mask) {
    copy(w, REGS, i->args[0] * (uint32_t)sizeof(ZxValue), temporary(w, SLOT), 0);
  }
  close_if(w);
}

/* GET is (result, record, key) and SET (record, key, value). */
static void field(Work *w, const ZxInstruction *i, int writes, uint32_t mask) {
  uint32_t object = i->args[writes ? 0 : 1], key = i->args[writes ? 1 : 2];
  const ZxValue *text = w->m->r->program.strings + (w->names[key] - 1);
  uint32_t place = (uint32_t)(uintptr_t)(w->m->places + w->m->place_count++);
  open_access(w);
  take_heap(w, object, ZX_OBJECT);
  push_part(w, FIELD(data));
  leave_if(w, 0);
  if (writes) {
    push_part(w, FIELD(type)); /* The kind is its upper half. */
    constant(w, ZX_NUMBER_KINDS << 16);
    op(w, 0x4e);
    leave_if(w, 0);
  }
  constant(w, place);
  memory(w, 0x28, 2, 0);
  tee(w, temporary(w, AT));
  push_part(w, FIELD(length));
  op(w, 0x4f);
  leave_if(w, 0);
  push_part(w, FIELD(keys));
  get(w, temporary(w, AT));
  scale(w);
  tee(w, temporary(w, AT));
  op(w, 0x6a);
  memory(w, 0x28, 2, (uint32_t)offsetof(ZxValue, heap));
  constant(w, (uint32_t)(uintptr_t)text->heap);
  op(w, 0x47);
  leave_if(w, 0);
  take_slot(w);
  found_slot(w);
  push_address(w, object);
  constant(w, (uint32_t)(uintptr_t)text);
  constant(w, place);
  call(w, writes ? FUNCTION(zx_wasm_stored_field) : FUNCTION(zx_wasm_field), "iii:i");
  tee(w, temporary(w, SLOT));
  leave_if(w, rebuilds(w) ? 1 : 0);
  close_access(w, i, writes, mask);
}

/* An existing element of an ordinary array, or a number in a typed array, which
   the engine reads and writes. The key is a known number. */
static void element(Work *w, const ZxInstruction *i, int writes, uint32_t mask) {
  uint32_t object = i->args[writes ? 0 : 1], key = i->args[writes ? 1 : 2];
  unsigned form = known(w, key);
  _Static_assert(offsetof(ZxHeap, builtin) == offsetof(ZxHeap, type) + 2,
                 "the kind of an object follows its type");
  open_access(w);
  take_heap(w, object, ZX_ARRAY);
  /* Type and kind at once: an ordinary array has kind 0. */
  push_part(w, FIELD(type));
  constant(w, ZX_ARRAY);
  op(w, 0x47);
  push_part(w, FIELD(data));
  op(w, 0x72);
  push_part(w, FIELD(array_prototype));
  op(w, 0x72);
  leave_if(w, 0);
  if (wasm_type(form) == I32) {
    /* A negative key is larger than every length here. */
    push(w, key, form);
    set(w, temporary(w, AT));
  } else {
    uint32_t value = scratch(w, F64);
    push(w, key, FLOAT);
    tee(w, value);
    op(w, 0xfc);
    op(w, 3);
    tee(w, temporary(w, AT));
    op(w, 0xb8);
    get(w, value);
    op(w, 0x62);
    leave_if(w, 0);
  }
  get(w, temporary(w, AT));
  push_part(w, FIELD(length));
  op(w, 0x4f);
  leave_if(w, 0);
  get(w, temporary(w, AT));
  scale(w);
  set(w, temporary(w, AT));
  take_slot(w);
  get(w, temporary(w, SLOT));
  memory(w, 0x28, 2, (uint32_t)offsetof(ZxValue, type));
  _Static_assert(ZX_VOID == 0, "a hole is zero");
  op(w, 0x45);
  leave_if(w, 0);
  found_slot(w);
  if (writes) {
    settle(w, i->args[2]);
  }
  push_address(w, object);
  push(w, key, FLOAT);
  push_address(w, i->args[writes ? 2 : 0]);
  call(w, writes ? FUNCTION(zx_wasm_element_set) : FUNCTION(zx_wasm_element_get),
       "idi:i");
  leave_if(w, rebuilds(w) ? 2 : 1);
  close_access(w, i, writes, mask);
}

/* The length of an ordinary array, a text or a numeric array. */
static void length(Work *w, const ZxInstruction *i, uint32_t mask) {
  uint32_t object = i->args[1], to = i->args[0];
  open_block(w);
  open_block(w);
  open_block(w);
  get(w, REGS);
  memory(w, 0x28, 2,
         object * (uint32_t)sizeof(ZxValue) + (uint32_t)offsetof(ZxValue, heap));
  set(w, temporary(w, HEAP));
  push_type(w, object);
  constant(w, ZX_STRING);
  op(w, 0x46);
  leave_if(w, 1);
  push_type(w, object);
  constant(w, ZX_ARRAY);
  op(w, 0x47);
  leave_if(w, 0);
  push_part(w, FIELD(data));
  op(w, 0x45);
  leave_if(w, 1);
  close_if(w);
  constant(w, (uint32_t)(uintptr_t)w->m->r);
  push_address(w, object);
  push_address(w, to);
  call(w, FUNCTION(zx_wasm_view_length), "iii:i");
  leave_if(w, 1);
  settle(w, i->args[2]);
  general(w, i);
  leave(w, 1);
  close_if(w);
  if (mask) {
    get(w, REGS);
    push_part(w, FIELD(length));
    op(w, 0xb8);
    memory(w, 0x39, 3, WORD_AT(to));
    get(w, REGS);
    constant(w, ZX_NUMBER);
    memory(w, 0x36, 2, TYPE_AT(to));
  }
  close_if(w);
}

static void access(Work *w, const ZxInstruction *i, int writes, uint32_t mask) {
  uint32_t key = i->args[writes ? 1 : 2];
  if (!w->names[key]) {
    if (numeric(known(w, key))) {
      element(w, i, writes, mask);
    } else {
      settle(w, key);
      if (writes) {
        settle(w, i->args[2]);
      }
      engine(w, i);
    }
  } else if (!writes &&
             zx_trace_length_name(w->m->r->program.strings[w->names[key] - 1])) {
    length(w, i, mask);
  } else {
    field(w, i, writes, mask);
  }
}

#endif
