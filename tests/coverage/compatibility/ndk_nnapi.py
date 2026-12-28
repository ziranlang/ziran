"""Android API 28 neural network models, compilation and execution."""

import ndk_io
import ndk_mappings
import ndk_nnapi_cases
import ndk_nnapi_memory

SUITES = (ndk_nnapi_cases, ndk_nnapi_memory)
INPUTS = (*SUITES, ndk_io, ndk_mappings)
MODULE_INPUTS = ndk_mappings.MODULE_INPUTS
LIBRARIES = dict.fromkeys(ndk_io.groups(SUITES), 'libneuralnetworks.so')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
