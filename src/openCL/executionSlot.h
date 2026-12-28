#pragma once

#include <CL/cl.h>

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std;

struct ExecutionBuffer {

    cl_mem memory = nullptr;
    size_t capacityBytes = 0;
    cl_mem_flags flags = 0;
    void* mappedPointer = nullptr;
};

struct ExecutionSlot {

    cl_command_queue queue = nullptr;

    // Ключ — назва ядра в OpenCL-програмі.
    unordered_map<string, cl_kernel> kernels;

    // Буфери даних, які використовуються ядрами цього слота.
    vector<ExecutionBuffer> buffers;

    bool busy = false;
};
