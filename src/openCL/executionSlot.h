#pragma once

#include <CL/cl.h>

#include <cstddef>

struct ExecutionSlot {

    cl_command_queue queue = nullptr;
    cl_kernel kernel = nullptr;

    cl_mem bufferA = nullptr;
    cl_mem bufferB = nullptr;
    cl_mem bufferResult = nullptr;

    size_t capacityElements = 0;

    bool busy = false;
};