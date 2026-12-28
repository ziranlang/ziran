"""Android 9 NNAPI constants and I/O in disjoint slices of a shared mapping."""


def declarations():
    yield '''#include <android/sharedmem.h>
#include <sys/mman.h>
#include <unistd.h>

enum { GAIN = 64, BIAS = 128, INPUT = 192, OUTPUT = 256, EXTENT = OUTPUT + 24 };
typedef struct {
    ANeuralNetworksMemory *memory;
    unsigned char *view;
    size_t size;
} Pool;

static int open_pool(Pool *pool, size_t offset) {
    pool->size = offset + EXTENT + 32;
    int fd = ASharedMemory_create("nnapi-slices", pool->size);
    if (fd < 0) return 0;
    int prot = PROT_READ | PROT_WRITE;
    pool->view = mmap(NULL, pool->size, prot, MAP_SHARED, fd, 0);
    int rc = ANeuralNetworksMemory_createFromFd(EXTENT, prot, fd, offset, &pool->memory);
    /* The caller's descriptor is gone before any model or binding exists. */
    return !close(fd) && pool->view != MAP_FAILED && !rc && pool->memory;
}

static void close_pool(Pool *pool) {
    ANeuralNetworksMemory_free(pool->memory);
    if (pool->view && pool->view != MAP_FAILED && munmap(pool->view, pool->size)) abort();
}

static int mapped_graph(Graph *g, Pool *pool, size_t offset, int mapped_input, int mapped_output) {
    ANeuralNetworksMemory *memory = pool->memory;
    unsigned char *base = pool->view + offset;
    float gains[] = {-2, 0.5f, 3}, offsets[] = {1, -2};
    float input[] = {-3, -8, 2, 1, 5, -2}, output[6] = {0};
    const float expected[] = {7, -3, 7, -4, 0.5f, -8};
    int32_t none = ANEURALNETWORKS_FUSED_NONE;
    memset(pool->view, 0x5a, pool->size);
    memcpy(base + GAIN, gains, sizeof(gains));
    memcpy(base + BIAS, offsets, sizeof(offsets));
    memcpy(base + INPUT, input, sizeof(input));
    if (!prepare(g, TYPED, 0, 0, 0) ||
        ANeuralNetworksModel_setOperandValueFromMemory(g->model, 1, memory, GAIN, sizeof(gains)) ||
        ANeuralNetworksModel_setOperandValueFromMemory(g->model, 4, memory, BIAS, sizeof(offsets)) ||
        ANeuralNetworksModel_setOperandValue(g->model, 2, &none, sizeof(none)) ||
        ANeuralNetworksModel_setOperandValue(g->model, 5, &none, sizeof(none)) ||
        !finish_graph(g, EXECUTE, 0, ANEURALNETWORKS_PREFER_FAST_SINGLE_ANSWER)) return 0;
    if (mapped_input) {
        if (ANeuralNetworksExecution_setInputFromMemory(g->execution, 0, &matrix, memory,
                                                        INPUT, sizeof(input))) return 0;
    } else if (ANeuralNetworksExecution_setInput(g->execution, 0, NULL, input, sizeof(input))) return 0;
    if (mapped_output) {
        if (ANeuralNetworksExecution_setOutputFromMemory(g->execution, 0, NULL, memory,
                                                         OUTPUT, sizeof(output))) return 0;
    } else if (ANeuralNetworksExecution_setOutput(g->execution, 0, NULL, output, sizeof(output))) return 0;
    if (ANeuralNetworksExecution_startCompute(g->execution, &g->event) || !g->event ||
        ANeuralNetworksEvent_wait(g->event)) return 0;
    if (mapped_output) memcpy(output, base + OUTPUT, sizeof(output));
    for (int i = 0; i < 6; ++i) if (output[i] != expected[i]) return 0;
    if (memcmp(base + GAIN, gains, sizeof(gains)) || memcmp(base + BIAS, offsets, sizeof(offsets)) ||
        memcmp(base + INPUT, input, sizeof(input))) return 0;
    for (size_t i = 0; i < pool->size; ++i) {
        if (i >= offset) {
            size_t p = i - offset;
            if ((p >= GAIN && p < GAIN + sizeof(gains)) || (p >= BIAS && p < BIAS + sizeof(offsets)) ||
                (p >= INPUT && p < INPUT + sizeof(input)) || (mapped_output && p >= OUTPUT && p < EXTENT)) continue;
        }
        if (pool->view[i] != 0x5a) return 0;
    }
    return 1;
}'''


def checks():
    create = 'ANeuralNetworksMemory_createFromFd'
    yield create, 'negative descriptor', '''
        ANeuralNetworksMemory *memory = NULL;
        ok = ANeuralNetworksMemory_createFromFd(EXTENT, PROT_READ, -1, 0, &memory)
             == ANEURALNETWORKS_UNEXPECTED_NULL && !memory;
        ANeuralNetworksMemory_free(memory);'''
    yield create, 'zero size with valid descriptor', '''
        int fd = ASharedMemory_create("empty-nnapi", EXTENT);
        ANeuralNetworksMemory *memory = NULL;
        ok = fd >= 0 && ANeuralNetworksMemory_createFromFd(0, PROT_READ, fd, 0, &memory)
             == ANEURALNETWORKS_BAD_DATA && !memory;
        if (fd >= 0 && close(fd)) abort();
        ANeuralNetworksMemory_free(memory);'''
    constant = 'ANeuralNetworksModel_setOperandValueFromMemory'
    read = 'ANeuralNetworksExecution_setInputFromMemory'
    write = 'ANeuralNetworksExecution_setOutputFromMemory'
    for name, label, offset, source, destination in (
        (create, 'page offset and descriptor lifetime', 'getpagesize()', 1, 1),
        (constant, 'two constant slices and pointer ports', '0', 0, 0),
        (read, 'typed mapped input with pointer output', '0', 1, 0),
        (write, 'output ending exactly at memory limit', '0', 0, 1),
    ):
        yield name, label, f'''
            Pool pool = {{0}};
            Graph g = {{0}};
            size_t offset = {offset};
            ok = open_pool(&pool, offset) && mapped_graph(&g, &pool, offset, {source}, {destination});
            dispose(&g);
            close_pool(&pool);'''
    for name in (constant, read, write):
        stage, owner, index, size = ('TYPED', 'g.model', 1, 12) if name == constant else (
            'EXECUTE', 'g.execution', 0, 24)
        for label, port, memory, offset, length, error in (
            ('negative index', -1, 'pool.memory', 0, size, 'BAD_DATA'),
            ('short slice', index, 'pool.memory', 0, size - 4, 'BAD_DATA'),
            ('one byte beyond memory', index, 'pool.memory', f'EXTENT - {size} + 1', size, 'BAD_DATA'),
            ('null memory', index, 'NULL', 0, size, 'UNEXPECTED_NULL'),
        ):
            args = f'{owner}, {port}, ' + ('' if name == constant else 'NULL, ')
            yield name, label, f'''
                Pool pool = {{0}};
                Graph g = {{0}};
                ok = open_pool(&pool, 0) && prepare(&g, {stage}, 0, 0, 0) &&
                     {name}({args}{memory}, {offset}, {length}) == ANEURALNETWORKS_{error};
                dispose(&g);
                close_pool(&pool);'''
