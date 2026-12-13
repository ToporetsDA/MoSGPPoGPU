#include "runOpenCLAddArrays.h"
#include "getInfoGPU.h"

string FindGPU(
    cl_int* status,
    cl_device_id* device,
    cl_uint platformCount
) {

    if (status == nullptr || device == nullptr) {
        return "Invalid pointers in FindGPU.";
    }

    if (*status != CL_SUCCESS || platformCount == 0) {
        return "No OpenCL platforms found.";
    }

    vector<cl_platform_id> platforms(platformCount);

    *status = clGetPlatformIDs(
        platformCount,
        platforms.data(),
        nullptr
    );

    if (*status != CL_SUCCESS) {
        return "Failed to get OpenCL platforms.";
    }

    // get devices info
    for (cl_platform_id platform : platforms) {
        cl_uint deviceCount = 0;

        *status = clGetDeviceIDs(
            platform,
            CL_DEVICE_TYPE_GPU,
            0,
            nullptr,
            &deviceCount
        );

        if (*status != CL_SUCCESS || deviceCount == 0) {
            continue;
        }

        vector<cl_device_id> devices(deviceCount);

        *status = clGetDeviceIDs(
            platform,
            CL_DEVICE_TYPE_GPU,
            deviceCount,
            devices.data(),
            nullptr
        );

        if (*status != CL_SUCCESS) {
            continue;
        }

        for (cl_device_id candidate : devices) {
            string vendor = GetDeviceInfo(
                candidate,
                CL_DEVICE_VENDOR
            );

            // if (vendor.find("Intel") != string::npos) {
                *device = candidate;
                break;
            // }
        }

        if (*device != nullptr) {
            break;
        }
    }

    if (*device == nullptr) {
        return "Intel GPU was not found.";
    }

    return "";
}

string PrepareRes(
    cl_int* status,
    cl_device_id* device,
    cl_context* context,
    cl_command_queue* queue
) {

    *context = clCreateContext(
        nullptr,
        1,
        device,
        nullptr,
        nullptr,
        status
    );

    if (*status != CL_SUCCESS || *context == nullptr) {
        return "Failed to create OpenCL context.";
    }

    *queue = clCreateCommandQueue(
        *context,
        *device,
        0,
        status
    );

    if (*status != CL_SUCCESS || *queue == nullptr) {
        return "Failed to create command queue.";
    }

    return "";
}

string CompileOpenCLApp(
    cl_int* status,
    cl_device_id* device,
    const string& kernelSource,
    cl_context* context,
    cl_program* program,
    cl_kernel* kernel
) {
    const char* source = kernelSource.c_str();
    const size_t sourceLength = kernelSource.size();

    *program = clCreateProgramWithSource(
        *context,
        1,
        &source,
        &sourceLength,
        status
    );

    if (*status != CL_SUCCESS || *program == nullptr) {
        return "Failed to create OpenCL program.";
    }

    *status = clBuildProgram(
        *program,
        1,
        device,
        "-cl-std=CL1.2",
        nullptr,
        nullptr
    );

    if (*status != CL_SUCCESS) {
        size_t logSize = 0;

        clGetProgramBuildInfo(
            *program,
            *device,
            CL_PROGRAM_BUILD_LOG,
            0,
            nullptr,
            &logSize
        );

        vector<char> buildLog(logSize + 1, '\0');

        if (logSize > 0) {
            clGetProgramBuildInfo(
                *program,
                *device,
                CL_PROGRAM_BUILD_LOG,
                logSize,
                buildLog.data(),
                nullptr
            );
        }

        return "OpenCL kernel compilation failed:\n" + string(buildLog.data());
    }

    *kernel = clCreateKernel(
        *program,
        "add_arrays",
        status
    );

    if (*status != CL_SUCCESS || kernel == nullptr) {
        return "Failed to create OpenCL kernel.";
    }

    return "";
}

string HandleBuffersAndInput(
    cl_int* status,
    cl_context* context,
    const vector<int32_t>& inputA,
    const vector<int32_t>& inputB,
    cl_mem* bufferA,
    cl_mem* bufferB,
    cl_mem* bufferResult,
    const size_t bytes
) {
    

    *bufferA = clCreateBuffer(
        *context,
        CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
        bytes,
        const_cast<int32_t*>(inputA.data()),
        status
    );

    if (*status != CL_SUCCESS || *bufferA == nullptr) {
        return "Failed to create input buffer A.";
    }

    *bufferB = clCreateBuffer(
        *context,
        CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
        bytes,
        const_cast<int32_t*>(inputB.data()),
        status
    );

    if (*status != CL_SUCCESS || *bufferB == nullptr) {
        return "Failed to create input buffer B.";
    }

    *bufferResult = clCreateBuffer(
        *context,
        CL_MEM_WRITE_ONLY,
        bytes,
        nullptr,
        status
    );

    if (*status != CL_SUCCESS || *bufferResult == nullptr) {
        return "Failed to create output buffer.";
    }

    return "";
}

string HandleKernel(
    cl_int* status,
    cl_kernel* kernel,
    const size_t count,
    cl_mem* bufferA,
    cl_mem* bufferB,
    cl_mem* bufferResult
) {
    const cl_uint kernelCount = static_cast<cl_uint>(count);

    *status = clSetKernelArg(
        *kernel,
        0,
        sizeof(cl_mem),
        bufferA
    );

    if (*status != CL_SUCCESS) {
        return "Failed to set kernel argument 0.";
    }

    *status = clSetKernelArg(
        *kernel,
        1,
        sizeof(cl_mem),
        bufferB
    );

    if (*status != CL_SUCCESS) {
        return "Failed to set kernel argument 1.";
    }

    *status = clSetKernelArg(
        *kernel,
        2,
        sizeof(cl_mem),
        bufferResult
    );

    if (*status != CL_SUCCESS) {
        return "Failed to set kernel argument 2.";
    }

    *status = clSetKernelArg(
        *kernel,
        3,
        sizeof(cl_uint),
        &kernelCount
    );

    if (*status != CL_SUCCESS) {
        return "Failed to set kernel argument 3.";
    }

    return "";
}

int RunOpenCLAddArrays(
    const vector<int32_t>& inputA,
    const vector<int32_t>& inputB,
    const string& kernelSource,
    vector<int32_t>& output,
    string& error
) {
    if (inputA.size() != inputB.size()) {
        error = "Input arrays have different lengths.";
        return 100;
    }

    if (inputA.empty()) {
        output.clear();
        return 0;
    }

    const size_t count = inputA.size();

    if (count > numeric_limits<cl_uint>::max()) {
        error = "Input array is too large for this kernel.";
        return 101;
    }

    // 1. Знаходимо Intel GPU.

    cl_uint platformCount = 0;
    cl_int status = clGetPlatformIDs(
        0,
        nullptr,
        &platformCount
    );
    cl_device_id device = nullptr;

    string phase1 = FindGPU(&status, &device, platformCount);

    if (phase1 != "") {
        error = phase1;
        return 1;
    }

    // 2. Готуємо OpenCL-ресурси.

    cl_context context = nullptr;
    cl_command_queue queue = nullptr;
    cl_program program = nullptr;
    cl_kernel kernel = nullptr;

    cl_mem bufferA = nullptr;
    cl_mem bufferB = nullptr;
    cl_mem bufferResult = nullptr;

    // Звільнення створених ресурсів.
    auto releaseResources = [&]() {
        if (bufferResult) clReleaseMemObject(bufferResult);
        if (bufferB) clReleaseMemObject(bufferB);
        if (bufferA) clReleaseMemObject(bufferA);
        if (kernel) clReleaseKernel(kernel);
        if (program) clReleaseProgram(program);
        if (queue) clReleaseCommandQueue(queue);
        if (context) clReleaseContext(context);
    };

    auto fail = [&](const string& message, cl_int code, int n) {
        error = message + " OpenCL error: " + to_string(code);
        releaseResources();
        return n;
    };


    string phase2 = PrepareRes(&status, &device, &context, &queue);

    if (phase2 != "") {
        return fail(phase2, status, 2);
    }

    // 3. Створюємо та компілюємо OpenCL-програму.

    string phase3 = CompileOpenCLApp(&status, &device, kernelSource, &context, &program, &kernel);

    if (phase3 != "") {
        return fail(phase3, status, 3);
    }

    // 4. Створюємо буфери та передаємо вхідні дані.

    const size_t bytes = count * sizeof(cl_int);

    string phase4 = HandleBuffersAndInput(&status, &context, inputA, inputB, &bufferA, &bufferB, &bufferResult, bytes);

    if (phase4 != "") {
        return fail(phase4, status, 4);
    }

    // 5. Передаємо аргументи обчислювальному ядру.

    string phase5 = HandleKernel(&status, &kernel, count, &bufferA, &bufferB, &bufferResult);

    if (phase5 != "") {
        return fail(phase5, status, 5);
    }

    // 6. Launch GPU core

    const size_t globalSize = count;

    status = clEnqueueNDRangeKernel(
        queue,
        kernel,
        1,
        nullptr,
        &globalSize,
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {
        fail("Failed to enqueue OpenCL kernel.", status, 6);
    }

    // 7. Get results

    output.resize(count);

    status = clEnqueueReadBuffer(
        queue,
        bufferResult,
        CL_TRUE,
        0,
        bytes,
        output.data(),
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {
        fail("Failed to read OpenCL result.", status, 7);
    }

    releaseResources();

    return 0;
}
