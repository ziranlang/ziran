"""Exercise API 28 state transitions and broadcast inference with exact float values."""


def declarations():
    yield '''#include <android/NeuralNetworks.h>

typedef struct {
    ANeuralNetworksModel *model;
    ANeuralNetworksCompilation *compilation;
    ANeuralNetworksExecution *execution;
    ANeuralNetworksEvent *event;
} Graph;

static void dispose(Graph *g) {
    ANeuralNetworksEvent_free(g->event);
    ANeuralNetworksExecution_free(g->execution);
    ANeuralNetworksCompilation_free(g->compilation);
    ANeuralNetworksModel_free(g->model);
}

static const uint32_t shape[] = {2, 3}, column[] = {2, 1};
static const ANeuralNetworksOperandType matrix = {ANEURALNETWORKS_TENSOR_FLOAT32, 2, shape, 0, 0};
static const uint32_t product[] = {0, 1, 2}, sum[] = {3, 4, 5};
static const uint32_t result = 6;

/* Stop at each boundary so a failed prerequisite cannot pass an error check. */
enum { EMPTY, TYPED, DEFINED, FINAL, COMPILE, READY, EXECUTE };
static int finish_graph(Graph *g, int stage, int relax, int preference) {
    ANeuralNetworksModel *m = g->model;
    if (ANeuralNetworksModel_addOperation(m, ANEURALNETWORKS_MUL, 3, product, 1, sum) ||
        ANeuralNetworksModel_addOperation(m, ANEURALNETWORKS_ADD, 3, sum, 1, &result) ||
        ANeuralNetworksModel_identifyInputsAndOutputs(m, 1, product, 1, &result) ||
        ANeuralNetworksModel_relaxComputationFloat32toFloat16(m, relax)) return 0;
    if (stage == DEFINED) return 1;
    if (ANeuralNetworksModel_finish(m)) return 0;
    if (stage == FINAL) return 1;
    if (ANeuralNetworksCompilation_create(m, &g->compilation) || !g->compilation) return 0;
    if (stage == COMPILE) return 1;
    if (ANeuralNetworksCompilation_setPreference(g->compilation, preference) ||
        ANeuralNetworksCompilation_finish(g->compilation)) return 0;
    if (stage == READY) return 1;
    return !ANeuralNetworksExecution_create(g->compilation, &g->execution) && g->execution;
}

static int prepare(Graph *g, int stage, int32_t activation, int relax, int preference) {
    ANeuralNetworksOperandType row = {ANEURALNETWORKS_TENSOR_FLOAT32, 1, shape + 1, 0, 0};
    ANeuralNetworksOperandType bias = {ANEURALNETWORKS_TENSOR_FLOAT32, 2, column, 0, 0};
    ANeuralNetworksOperandType scalar = {ANEURALNETWORKS_INT32, 0, NULL, 0, 0};
    float gains[] = {2, -1, 0.5f}, offsets[] = {-1, 2};
    int32_t none = ANEURALNETWORKS_FUSED_NONE;
    if (ANeuralNetworksModel_create(&g->model) || !g->model) return 0;
    if (stage == EMPTY) return 1;
    ANeuralNetworksModel *m = g->model;
    if (ANeuralNetworksModel_addOperand(m, &matrix) || ANeuralNetworksModel_addOperand(m, &row) ||
        ANeuralNetworksModel_addOperand(m, &scalar) || ANeuralNetworksModel_addOperand(m, &matrix) ||
        ANeuralNetworksModel_addOperand(m, &bias) || ANeuralNetworksModel_addOperand(m, &scalar) ||
        ANeuralNetworksModel_addOperand(m, &matrix)) return 0;
    if (stage == TYPED) return 1;
    if (ANeuralNetworksModel_setOperandValue(m, 1, gains, sizeof(gains)) ||
        ANeuralNetworksModel_setOperandValue(m, 2, &none, sizeof(none)) ||
        ANeuralNetworksModel_setOperandValue(m, 4, offsets, sizeof(offsets)) ||
        ANeuralNetworksModel_setOperandValue(m, 5, &activation, sizeof(activation))) return 0;
    /* Small constants must already belong to the model. */
    gains[0] = offsets[0] = 99;
    return finish_graph(g, stage, relax, preference);
}

static int infer(Graph *g, const float *input, const float *expected, int typed) {
    float output[] = {91, 92, 93, 94, 95, 96, 97, 98};
    const ANeuralNetworksOperandType *type = typed ? &matrix : NULL;
    if (ANeuralNetworksExecution_setInput(g->execution, 0, type, input, 6 * sizeof(float)) ||
        ANeuralNetworksExecution_setOutput(g->execution, 0, type, output + 1, 6 * sizeof(float)) ||
        ANeuralNetworksExecution_startCompute(g->execution, &g->event) || !g->event ||
        ANeuralNetworksEvent_wait(g->event)) return 0;
    if (output[0] != 91 || output[7] != 98) return 0;
    for (int i = 0; i < 6; ++i) if (output[i + 1] != expected[i]) return 0;
    return 1;
}

static int run_pair(int activation, int relax, int preference, const float *first, const float *second) {
    Graph g = {0};
    float a[] = {-2, -4, 3, 4, 5, 8}, b[] = {5, 1, 2, -1, -6, -5};
    int ok = prepare(&g, EXECUTE, activation, relax, preference) && infer(&g, a, first, 0);
    if (ok) {
        ANeuralNetworksEvent_free(g.event);
        ANeuralNetworksExecution_free(g.execution);
        g.event = NULL;
        g.execution = NULL;
        ok = !ANeuralNetworksExecution_create(g.compilation, &g.execution) && g.execution &&
             infer(&g, b, second, 1);
    }
    dispose(&g);
    return ok;
}'''


def checks():
    prefix = 'ANeuralNetworks'
    for name, stage, label, args, error in (
        ('Model_create', None, 'null destination', 'NULL', 'UNEXPECTED_NULL'),
        ('Model_addOperand', 'EMPTY', 'null type', 'g.model, NULL', 'UNEXPECTED_NULL'),
        ('Model_addOperand', 'FINAL', 'sealed operands', 'g.model, &matrix', 'BAD_STATE'),
        ('Model_setOperandValue', 'TYPED', 'short gain vector', 'g.model, 1, data, 8', 'BAD_DATA'),
        ('Model_setOperandValue', 'TYPED', 'negative index', 'g.model, -1, data, 4', 'BAD_DATA'),
        ('Model_addOperation', 'TYPED', 'missing activation',
         'g.model, ANEURALNETWORKS_MUL, 2, product, 1, sum', 'BAD_DATA'),
        ('Model_addOperation', 'FINAL', 'sealed operations',
         'g.model, ANEURALNETWORKS_ADD, 3, sum, 1, &result', 'BAD_STATE'),
        ('Model_identifyInputsAndOutputs', 'TYPED', 'unknown output', 'g.model, 1, product, 1, &bad', 'BAD_DATA'),
        ('Model_identifyInputsAndOutputs', 'FINAL', 'sealed ports', 'g.model, 1, product, 1, &result', 'BAD_STATE'),
        ('Model_relaxComputationFloat32toFloat16', 'FINAL', 'sealed precision', 'g.model, 1', 'BAD_STATE'),
        ('Model_finish', 'FINAL', 'already finalized', 'g.model', 'BAD_STATE'),
        ('Compilation_create', 'DEFINED', 'unfinished model', 'g.model, &g.compilation', 'BAD_STATE'),
        ('Compilation_setPreference', 'COMPILE', 'unknown preference', 'g.compilation, 99', 'BAD_DATA'),
        ('Compilation_setPreference', 'READY', 'sealed preference', 'g.compilation, 0', 'BAD_STATE'),
        ('Compilation_finish', 'READY', 'already compiled', 'g.compilation', 'BAD_STATE'),
        ('Execution_create', 'COMPILE', 'unfinished compilation', 'g.compilation, &g.execution', 'BAD_STATE'),
        ('Execution_setInput', 'EXECUTE', 'negative index', 'g.execution, -1, NULL, data, 24', 'BAD_DATA'),
        ('Execution_setOutput', 'EXECUTE', 'unknown output', 'g.execution, 1, NULL, data, 24', 'BAD_DATA'),
        ('Execution_setInput', 'EXECUTE', 'short input', 'g.execution, 0, NULL, data, 20', 'BAD_DATA'),
        ('Execution_setOutput', 'EXECUTE', 'short output', 'g.execution, 0, NULL, data, 20', 'BAD_DATA'),
        ('Execution_startCompute', 'EXECUTE', 'unbound ports', 'g.execution, &g.event', 'BAD_DATA'),
        ('Event_wait', None, 'null event', 'NULL', 'UNEXPECTED_NULL'),
    ):
        expected = f'{prefix}{name}({args}) == ANEURALNETWORKS_{error}'
        if stage:
            extra = 'float data[6] = {0}; ' if 'data' in args else ''
            if '&bad' in args:
                extra = 'uint32_t bad = 7; '
            body = (f'Graph g = {{0}}; {extra}ok = prepare(&g, {stage}, 0, 0, 0) && '
                    f'{expected}; dispose(&g);')
        else:
            body = f'ok = {expected};'
        yield prefix + name, label, body

    # Each pair uses one compilation with two distinct executions. Expected
    # matrices are literal fixtures, independent of the guest's arithmetic.
    for activation, relax, preference, first, second in (
        ('NONE', 0, 'LOW_POWER', '-5,3,0.5f,10,-3,6', '9,-2,0,0,8,-0.5f'),
        ('RELU', 0, 'FAST_SINGLE_ANSWER', '0,3,0.5f,10,0,6', '9,0,0,0,8,0'),
        ('RELU1', 0, 'SUSTAINED_SPEED', '-1,1,0.5f,1,-1,1', '1,-1,0,0,1,-0.5f'),
        ('RELU6', 1, 'FAST_SINGLE_ANSWER', '0,3,0.5f,6,0,6', '6,0,0,0,6,0'),
    ):
        yield prefix + 'Event_wait', f'broadcast MUL + ADD with {activation}', (
            f'float first[] = {{{first}}}, second[] = {{{second}}}; '
            f'ok = run_pair(ANEURALNETWORKS_FUSED_{activation}, {relax}, '
            f'ANEURALNETWORKS_PREFER_{preference}, first, second);')
