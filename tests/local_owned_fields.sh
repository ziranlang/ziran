#!/bin/sh
# A field path of an owned local record, such as `shelf.label` or
# `shelf.bag.items`, takes owned values like a global does: assigning it
# completes the new value, frees the old one and stores it, and a field moved
# out can be assigned again. By-value parameters own their fields too. A whole
# local still has to be moved before it is replaced. Replacing a field while a
# view of it is live, assigning into a moved binding or below a moved field,
# and transfers through unproved pointers stay rejected. Checked record
# references support field replacement and moves that leave an empty field;
# their backing record and Vec allocation remain borrowed. Source and saved IR agree; C
# runs allocation-counted and under AddressSanitizer, and native and VM
# bundles give the same results.
set -eu
ziran=${1:?pass the ziran command}
repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY DBUS_SESSION_BUS_ADDRESS
zi2zx=$(dirname -- "$ziran")/zi2zx
library=${ZIRAN_LIB:-"$(dirname -- "$ziran")/../libziran.a"}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
cat > "$work/fields.zi" <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; counts: Vec(s32); tag: s64; }
Shelf :: struct { bag: Bag; label: Text; }
left_shelf: Shelf;
right_shelf: Shelf;
selected_bag: *Bag;
retained_bag: *Bag;
Width :: (s: string) -> s64 { return s.count }
Make :: (a: string) -> Bag { return Bag.{.items = TextCopy(a)} }
Relabel :: (shelf: Shelf, label: string) -> Shelf {
    shelf.label = TextCopy(label)
    return shelf
}

RefTake :: (bag: *Bag) -> Text { return bag.items }
RefTakeLent :: (argument: *void) -> Text {
    bag := cast(*Bag)argument
    return RefTake(bag)
}
SelectBag :: (left: bool) {
    if left { selected_bag = *left_shelf.bag }
    else { selected_bag = *right_shelf.bag }
    retained_bag = selected_bag
}
GlobalFields :: (left: bool) -> s64 {
    SelectBag(left)
    alias := retained_bag
    alias.items = TextCopy("global")
    moved: Text = RefTake(retained_bag)
    if alias.items.bytes.count != 0 || moved.bytes.count != 6 { return 1000 }
    if left_shelf.bag.items.bytes.count != 0 || right_shelf.bag.items.bytes.count != 0 { return 1000 }
    return 0
}
ReferenceFields :: () -> s64 {
    bag: Bag
    p := *bag
    alias := p
    p.items = TextCopy("abc")
    p.items = TextCopy("de")
    moved := p.items
    if alias.items.bytes.count != 0 { return 1000 }
    alias.items = moved
    if p.items.bytes.count != 2 { return 1000 }
    shelf: Shelf
    shelf.bag.items = TextCopy("owned")
    shelf.bag.tag = 17
    reference := *shelf
    nested := reference.bag
    if reference.bag.items.bytes.count != 0 || reference.bag.tag != 17 ||
        nested.tag != 17 || nested.items.bytes.count != 5 { return 1000 }
    entries: Vec(Bag)
    unused VecResize(entries, 2)
    {
        entry := *entries[0]
        other := entry
        entry.items = TextCopy("xyz")
        taken: Text = RefTake(entry)
        if other.items.bytes.count != 0 { return 1000 }
        other.items = taken
        counts: Vec(s32)
        unused VecPush(counts, 7)
        entry.counts = counts
        taken_counts := other.counts
        if entry.counts.count != 0 || taken_counts.count != 1 { return 1000 }
        entry.counts = taken_counts
    }
    // Closing the reference scope allows growth again.
    unused VecResize(entries, 3)
    taken := entries[0].items
    entries[1].items = taken
    entries[1].items = TextCopy("again")
    if entries[0].items.bytes.count != 0 || entries[1].items.bytes.count != 5 { return 1000 }
    return 0
}

#program_export
Fill :: (rounds: s64) -> s64 {
    total: s64 = 0
    round: s64 = 0
    while round < rounds {
        total += ReferenceFields()
        total += GlobalFields(true) + GlobalFields(false)
        shelf: Shelf
        shelf.label = TextCopy("abc")
        shelf.label = TextCopy("de")
        shelf.bag.items = TextCopy("fgh")
        counts: Vec(s32)
        VecPush(counts, 1)
        shelf.bag.counts = counts
        taken := shelf.bag.items
        shelf.bag.items = TextCopy("ij")
        shelf.bag = Make("klmn")
        total += Width(shelf.label) + Width(taken) + Width(shelf.bag.items) +
            shelf.bag.counts.count
        shelf.bag.items = shelf.label
        shelf.label = TextCopy("z")
        total += Width(shelf.bag.items) + Width(shelf.label)
        moved := Relabel(shelf, "xyz")
        total += Width(moved.label) + Width(moved.bag.items)
        round += 1
    }
    return total
}

#program_export
PushOwned :: (refused: bool, count: s64) -> bool {
    entries: Vec(Bag)
    if !VecResize(entries, count) { return false }
    entries[0].items = TextCopy("kept")
    item := Make("moved")
    if !VecPush(item.counts, 42) { return false }
    pushed := VecPush(entries, item)
    if entries[0].items.bytes.count != 4 { return false }
    if refused { return !pushed && entries.count == count && entries.capacity == count }
    return pushed && entries.count == count + 1 && entries[count].items.bytes.count == 5 && entries[count].counts[0] == 42
}

#program_export
Run :: () -> s64 { return ifx PushOwned(false, 8) then Fill(10) else -1 }

RunRefused :: () -> s32 { return ifx PushOwned(true, 128) then 0 else 1 }

Main :: () -> s32 { return ifx Run() == 170 then 0 else 1 }
ZI
"$ziran" check --root "$work" --module-path "$repo" "$work/fields.zi"
"$ziran" ir --root "$work" --module-path "$repo" -o "$work/ir" "$work/fields.zi"
printf 'using Link :: #import "exec_link"\nusing Exec :: #import "exec"\nusing Lir :: #import "lowered_ir"\n' > "$work/run_refused.zi"
cat >> "$work/run_refused.zi" <<'ZI'
#import "std/byte_text_linux"
#import "std/file"

#program_export
main :: (argc: s32, argv: **u8) -> s32 {
    if argc != 2 { return 1 }
    image, ok := ReadEntireFile(TextFromCString(argv[1]))
    if !ok { return 2 }
    owner: Link.ZxExecOwner
    defer Link.ZxExecReadFree(*owner)
    if Link.ZxExecRead(*owner, image, Lir.LirDefaultLimits()).problem != .None { return 3 }
    plan: Exec.LirExecPlan
    defer Exec.LirExecPlanFree(*plan)
    if Exec.LirExecPlanBuild(Link.ZxExecReadProgram(*owner), Lir.LirDefaultLimits(), *plan).problem != .None { return 4 }
    limits := Exec.LirExecDefaultLimits()
    limits.value_bytes = plan.global_bytes + 10000
    for frame: plan.functions { limits.value_bytes += frame.frame_bytes + frame.word_count * 8 }
    instance: Exec.LirExecInstance
    defer Exec.LirExecInstanceClose(*instance)
    if Exec.LirExecInstanceOpen(*plan, limits, 1, *instance).problem != .None { return 5 }
    result := Exec.LirExecRun(*instance)
    live := Exec.LirExecHeapLive(*instance)
    if result.problem == .None && result.value.bits == 0 && live == 0 { return 0 }
    print("failed growth returned % with problem % and % live allocations\n", result.value.bits, result.problem, live)
    return 6
}
ZI
LDLIBS="${LDLIBS:-} $library ${VM_CFLAGS:-}" "$ziran" build --target=c --exe --entry run_refused:main --root "$work" \
    --module-path "$repo/cmd/compiler/runtime" --module-path "$repo/cmd/compiler/ir" --module-path "$repo/std" -o "$work/runner" "$work/run_refused.zi"
for kind in source saved; do
    root=$work; module=$work/fields.zi
    if test "$kind" = saved; then root=$work/ir; module=$work/ir/fields.zir; fi
    output=$work/$kind-c
    "$ziran" build --target=c --root "$root" --module-path "$repo" -o "$output" "$module"
    cat > "$work/count.c" <<'C'
#include "fields.h"
#include <stddef.h>
#include <stdio.h>
void *__real_realloc(void *, size_t);
void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void __real_free(void *);
static long outstanding;
static int fail_grow;
void *__wrap_malloc(size_t size) { void *r = __real_malloc(size); if (r) outstanding++; return r; }
void *__wrap_calloc(size_t n, size_t size) { void *r = __real_calloc(n, size); if (r) outstanding++; return r; }
void *__wrap_realloc(void *p, size_t size) {
    if (p && fail_grow) { fail_grow = 0; return NULL; }
    void *r = __real_realloc(p, size);
    if (!p && r) outstanding++;
    return r;
}
void __wrap_free(void *p) { if (p) outstanding--; __real_free(p); }
int main(void) {
    /* (2 + 3 + 4 + 0) + (2 + 1) + (3 + 2) for each round */
    if (Fill(1000) != 17000) return 1;
    fail_grow = 1;
    if (!PushOwned(true, 8) || fail_grow || outstanding != 0) return 2;
    if (!PushOwned(false, 8) || outstanding != 0) return 3;
    printf("1000 rounds of local field stores: %ld allocations left\n", outstanding);
    return outstanding == 0 ? 0 : 2;
}
C
    "${CC:-cc}" -std=c11 -I"$repo/include" -I"$output" "$output"/*.c "$work/count.c" \
        -Wl,--wrap=realloc -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=free \
        -o "$work/count-$kind"
    "$work/count-$kind"
    printf '#include "fields.h"\nint main(void) { return Fill(50) == 850 && Run() == 170 ? 0 : 1; }\n' > "$work/plain.c"
    "${CC:-cc}" -std=c11 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
        -fno-omit-frame-pointer -I"$repo/include" -I"$output" "$output"/*.c \
        "$work/plain.c" -o "$work/asan-$kind"
    ASAN_OPTIONS=detect_leaks=0 "$work/asan-$kind"
    "$ziran" build --target=go --pkg main --entry fields:Main --exe --root "$root" \
        --module-path "$repo" -o "$work/$kind-go" "$module"
    GO111MODULE=off go run "$work/$kind-go"/*.go
    "$ziran" bundle --entry fields:Run --root "$root" --module-path "$repo" -o "$work/$kind.zx" "$module"
    test "$("$zi2zx" run "$work/$kind.zx")" = 170
    "$ziran" bundle --entry fields:RunRefused --root "$root" --module-path "$repo" -o "$work/refused-$kind.zx" "$module"
    "$work/runner/run_refused" "$work/refused-$kind.zx"
done
cmp "$work/source-c/fields.c" "$work/saved-c/fields.c"

mkdir "$work/bad"
reject() {
    name=$1 expected=$2
    cat > "$work/bad/$name.zi"
    if "$ziran" check --checks --root "$work/bad" --module-path "$repo" "$work/bad/$name.zi" 2> "$work/bad/$name.err"; then
        echo "$name was accepted" >&2
        exit 1
    fi
    grep -q "$expected" "$work/bad/$name.err"
}
reject whole 'assignment over an owned Vec leaks it; free or move it first' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Main :: () -> s64 {
    bag: Bag
    bag = Bag.{.items = TextCopy("de")}
    return 0
}
ZI
reject view 'mutating text backing storage while its view is live' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Main :: () -> s64 {
    bag: Bag
    bag.items = TextCopy("abc")
    view: string = bag.items
    bag.items = TextCopy("de")
    return view.count
}
ZI
reject moved 'Vec binding is used after moving' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Width :: (s: string) -> s64 { return s.count }
Main :: () -> s64 {
    bag: Bag
    moved := bag
    bag.items = TextCopy("de")
    return Width(moved.items)
}
ZI
reject below 'owned record field is used after moving' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Shelf :: struct { bag: Bag; }
Width :: (s: string) -> s64 { return s.count }
Main :: () -> s64 {
    shelf: Shelf
    taken := shelf.bag
    shelf.bag.items = TextCopy("de")
    return Width(taken.items)
}
ZI
reject pointer 'owned field transfer requires a record reference with a proved backing lifetime' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
opaque :: #system_library "opaque";
Opaque :: () -> *Bag #foreign opaque "Opaque";
Main :: () -> s64 {
    p := Opaque()
    p.items = TextCopy("de")
    return 0
}
ZI
reject reference_view 'mutating text backing storage while its view is live' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Main :: () -> s64 {
    bag: Bag
    p := *bag
    alias := p
    p.items = TextCopy("abc")
    view := TextView(alias.items)
    p.items = TextCopy("de")
    return view.count
}
ZI
reject reference_move_view 'moving owned storage while its text view is live' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Main :: () -> s64 {
    bag: Bag
    p := *bag
    p.items = TextCopy("abc")
    view := TextView(bag.items)
    moved := p.items
    return view.count + moved.bytes.count
}
ZI
reject reference_growth 'cannot mutate a Vec with a live borrowed view' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Main :: () -> s64 {
    entries: Vec(Bag)
    unused VecResize(entries, 1)
    p := *entries[0]
    p.items = TextCopy("abc")
    unused VecResize(entries, 100)
    return p.items.bytes.count
}
ZI
reject reference_owner_move 'cannot move a Vec with a live borrowed view or record reference' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Main :: () -> s64 {
    bag: Bag
    p := *bag
    p.items = TextCopy("abc")
    moved := bag
    return p.items.bytes.count + moved.items.bytes.count
}
ZI
reject reference_call_growth 'cannot mutate a Vec with a live borrowed view' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Take :: (bag: *Bag) -> Text { return bag.items }
Main :: () -> s64 {
    entries: Vec(Bag)
    unused VecResize(entries, 1)
    p := *entries[0]
    unused VecResize(entries, 100)
    moved: Text = Take(p)
    return moved.bytes.count
}
ZI
reject reference_opaque_call 'owned field transfer requires a record reference with a proved backing lifetime' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
opaque :: #system_library "opaque";
Opaque :: () -> *Bag #foreign opaque "Opaque";
Take :: (bag: *Bag) -> Text { return bag.items }
Main :: () -> s64 {
    p := Opaque()
    moved: Text = Take(p)
    return moved.bytes.count
}
ZI
reject reference_opaque_cast 'owned field transfer requires a record reference with a proved backing lifetime' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
opaque :: #system_library "opaque";
Opaque :: () -> *void #foreign opaque "Opaque";
Take :: (bag: *Bag) -> Text { return bag.items }
Main :: () -> s64 {
    p := cast(*Bag)Opaque()
    moved: Text = Take(p)
    return moved.bytes.count
}
ZI
reject reference_escape 'record reference outlives its backing storage' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Main :: () -> s64 {
    p: *Bag
    {
        bag: Bag
        p = *bag
    }
    p.items = TextCopy("abc")
    return 0
}
ZI
reject global_reference_opaque 'owned field transfer requires a record reference with a proved backing lifetime' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
global: Bag;
selected: *Bag;
opaque :: #system_library "opaque";
Opaque :: () -> *Bag #foreign opaque "Opaque";
Take :: () -> Text { return selected.items }
Select :: (checked: bool) {
    if checked { selected = *global }
    else { selected = Opaque() }
}
ZI
reject global_reference_dynamic 'owned field transfer requires a record reference with a proved backing lifetime' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
bags: Vec(Bag);
selected: *Bag;
Take :: () -> Text { return selected.items }
Select :: () { selected = *bags[0] }
ZI
reject global_reference_view 'mutating text backing storage while its view is live' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; spare: Text; }
first: Bag;
second: Bag;
selected: *Bag;
Replace :: (bag: *Bag) { bag.items = TextCopy("new") }
Main :: (one: bool) -> s64 {
    if one { selected = *first }
    else { selected = *second }
    view: string = first.items
    Replace(selected)
    return view.count
}
ZI
reject element_copy 'owned Vec elements cannot be copied' <<'ZI'
#import "std/vec"
Bag :: struct { items: Text; }
Main :: () -> s64 {
    entries: Vec(Bag)
    unused VecResize(entries, 1)
    moved := entries[0]
    return moved.items.bytes.count
}
ZI
echo 'owned record fields: checked reference moves empty the source, replacement drops the old value, invalid aliases and live views are rejected; 0 allocations left; source and saved IR, native and VM agree; ASan clean'
