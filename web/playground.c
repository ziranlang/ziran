#include "zir.h"
#include "zir_check.h"
#include "zir_diagnostic.h"
#include "zir_load.h"
#include "zir_serial.h"
#include "zx_exec_run.h"
#include "ziran_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EM_JS(void, report_stage, (const char *stage), {
    postMessage({type: 'stage', stage: UTF8ToString(Number(stage))});
});
#else
static void report_stage(const char *stage) { (void)stage; }
#endif

static int fail_guest(void *context, const char *module, const char *function,
                      const HostValue *args, int count, HostValue *result)
{
    (void)context;
    (void)module;
    (void)function;
    if(count != 2 || args[0].kind != HOST_STRING || args[1].kind != HOST_INTEGER ||
       args[1].integer < 1 || args[1].integer > 255)
        return 0;
    *result = args[0];
    result->integer = args[1].integer;
    return HOST_CALL_FAILED;
}

static int run_source(const char *path, const char *source_map)
{
    const char *inputs[] = {path};
    const char *module_paths[] = {"/std"};
    ProgramSet set = {0};
    ZirProgram merged = {0};
    unsigned char *bytes = NULL;
    size_t size = 0;
    Bundle *bundle = NULL;
    BundleInstance *instance = NULL;
    const char *entry = NULL;
    int unsigned_result = 0;
    long long value;
    int has_result, status = 1;

    SetDiagnosticFormat(source_map == NULL ? "text" : "json");
    report_stage("check");
    int loaded = source_map == NULL
        ? ProgramsLoad(&set, "/", module_paths, 1, inputs, 1)
        : ProgramsLoadConverted(&set, "/", module_paths, 1, inputs, 1, source_map);
    if(!loaded ||
       !CheckCanonicalPrograms(set.programs, set.count,
                               (const char *const *)set.paths))
        goto done;
    for(int p = 0; p < set.count; p++)
        merged.module_count += set.programs[p]->module_count;
    merged.context = set.context;
    merged.modules = calloc((size_t)merged.module_count, sizeof(*merged.modules));
    if(merged.modules == NULL)
        goto done;
    int at = 0;
    for(int p = 0; p < set.count; p++)
        for(int m = 0; m < set.programs[p]->module_count; m++)
            merged.modules[at++] = set.programs[p]->modules[m];
    ZirProgram *program = &merged;
    if(!LinkImports(&program, 1))
        goto done;
    for(int m = 0; m < merged.module_count; m++) {
        ZirModule *module = &merged.modules[m];
        if(strcmp(module->name, "playground") != 0)
            continue;
        for(int f = 0; f < module->function_count; f++) {
            const char *name = module->functions[f].name;
            if(strcmp(name, "main") == 0) {
                entry = "main";
                unsigned_result = module->functions[f].return_type[0] == 'u';
                break;
            }
            if(strcmp(name, "Answer") == 0) {
                entry = "Answer";
                unsigned_result = module->functions[f].return_type[0] == 'u';
            }
        }
    }
    if(entry == NULL) {
        Diagnostic(Span(path, 1, 1), "playground.entry",
                   source_map == NULL ? "add a main :: () or Answer :: () entry procedure"
                                      : "export a main() or Answer() entry function");
        goto done;
    }
    report_stage("build");
    bytes = ZxExecBuild(&merged, "playground", entry, &(const ZxModuleBuild){0},
                        (Slice){0}, 0, &size);
    if(bytes == NULL || (bundle = BundleOpenBytes(bytes, size)) == NULL)
        goto done;
    report_stage("run");
    status = 2;
    /* The page runs in the reader's browser tab: a bound keeps a runaway
     * loop from hanging it. */
    const HostBinding managed_bindings[] = {
        {"guest_process", "FailHost", fail_guest, NULL},
        {"std_guest_process", "FailHost", fail_guest, NULL},
    };
    instance = source_map == NULL
        ? BundleInstantiateLimited(bundle, NULL, 0, 1000000)
        : BundleInstantiateLimited(bundle, managed_bindings, sizeof(managed_bindings) / sizeof(*managed_bindings), 1000000);
    if(instance == NULL)
        goto done;
    if(!BundleInstanceRun(instance, &value, &has_result)) {
        const char *message;
        size_t length;
        int failure;
        if(BundleInstanceFailure(instance, &message, &length, &failure)) {
            fwrite(message, 1, length, stderr);
            fputc('\n', stderr);
            status = failure;
        }
        goto done;
    }
    if(has_result) {
        if(unsigned_result)
            printf("%llu\n", (unsigned long long)value);
        else
            printf("%lld\n", value);
    }
    status = 0;
done:
    fflush(NULL);
    BundleInstanceClose(instance);
    BundleClose(bundle);
    free(bytes);
    free(merged.modules);
    ProgramsFree(&set);
    return status;
}

int RunSource(void)
{
    return run_source("/playground.zi", NULL);
}

int RunConvertedSource(const char *source_map)
{
    return run_source("/playground.tsx", source_map);
}
