#!/bin/sh
# Exercise the real diagnostic writer with Android's log sink stubbed locally.
set -eu
repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
bootstrap=${BOOTSTRAP_ROOT:-"$root/bootstrap"}
ziran=${1:-"$root/build/bin/ziran"}
mkdir -p "$root/build/tests"
work=$(mktemp -d "$root/build/tests/diagnostic-android.XXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
mkdir "$work/android"
cat > "$work/android/log.h" <<'HEADER'
#define ANDROID_LOG_WARN 5
#define ANDROID_LOG_ERROR 6
int __android_log_print(int priority, const char *tag, const char *format, ...);
HEADER
cat > "$work/test.c" <<'C'
#define ZIR_MEMORY_IMPLEMENTATION
#include "zir_diagnostic.h"
#include "zir_document.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
const ZirDocument *DocumentFind(const char *path) { (void)path; return NULL; }
const ZirDocument *DocumentWithSuffix(const char *path) { (void)path; return NULL; }
int DocumentOffset(const ZirDocument *doc, int line, int column, size_t *offset) { (void)doc; (void)line; (void)column; (void)offset; return 0; }
static int calls;
static char message[1024];
void *AllocateOrExit(size_t size) { void *p = malloc(size); assert(p); return p; }
void CompilerFree(void *p) { free(p); }
void FrontendCacheDiagnostic(void) {}
struct CompilerMessage;
void CompilerEmitMessage(struct CompilerMessage *message) { assert(message); }
const char *SpanPath(ZirSourceSpan span) { (void)span; return "fixture.zi"; }
ZirSourceSpan ConvertedSourceSpan(ZirSourceSpan span) { return span; }
int __android_log_print(int priority, const char *tag, const char *format, ...) {
    assert(!strcmp(tag, "Ziran"));
    assert(priority == (calls == 1 ? 5 : 6));
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    calls++;
    return 0;
}
int main(void) {
    ZirSourceSpan span = {.line = 7, .column = 3};
    assert(SetDiagnosticFormat("text"));
    Diagnostic(span, "zx.runtime", "portable execution failed in %s", "Frame");
#ifdef __ANDROID__
    assert(calls == 1);
    assert(!strcmp(message, "fixture.zi:7:3: portable execution failed in Frame [zx.runtime]"));
#else
    assert(calls == 0);
#endif
    Warning(span, "fixture.warning", "warning %d", 42);
    assert(SetDiagnosticFormat("json"));
    Diagnostic(span, "zx.runtime", "second failure");
#ifdef __ANDROID__
    assert(calls == 3);
    assert(strstr(message, "second failure [zx.runtime]"));
#else
    assert(calls == 0);
#endif
    return 0;
}
C
for target in native android; do
    if [ "$target" = android ]; then
        set -- -D__ANDROID__ -I"$work"
    else
        set --
    fi
    for module in ir foreign foreign_ir fixed_array context_types parse_types parse_s14_types check_types text statement declaration source scan diagnostic; do
        set -- "$@" -I"$bootstrap/compiler_$module"
    done
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Wno-unused-label "$@" -I"$root/include" \
        -c "$bootstrap/compiler_diagnostic/diagnostic.c" -o "$work/diagnostic.o"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror "$@" -I"$root/include" -I"$root/bootstrap/runtime" \
        "$work/diagnostic.o" "$root/bootstrap/runtime/zir_diagnostic_host.c" \
        "$root/bootstrap/runtime/zir_atomics.c" "$work/test.c" -o "$work/test-$target"
    "$work/test-$target" 2> "$work/$target.stderr"
done
cmp "$work/native.stderr" "$work/android.stderr"
"$ziran" run --target=c --root "$repo/tests" "$repo/tests/json_assertions.zi" -- diagnostic-android "$work/native.stderr"
echo 'local diagnostic test: Android logcat receives errors/warnings; native stderr text and JSON preserved'
