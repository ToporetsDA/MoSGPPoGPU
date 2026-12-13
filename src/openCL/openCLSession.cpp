#include "OpenCLSession.h"

#include <algorithm>
#include <exception>
#include <limits>
#include <string>
#include <vector>

namespace {
    void SetOpenCLError(
        string& error,
        const string& message,
        cl_int status
    ) {
        error = message + " OpenCL error: " + to_string(status);
    }
}

// Free res. at session's end
OpenCLSession::~OpenCLSession() {
    ReleaseResources();
}

// Find available OpenCL GPU.
int OpenCLSession::FindGPU(string& error) {

    cl_uint platformCount = 0;
    cl_int status = clGetPlatformIDs(
        0,
        nullptr,
        &platformCount
    );

    if (status != CL_SUCCESS) {

        SetOpenCLError(
            error,
            "Failed to get OpenCL platform count.",
            status
        );
        return NoOpenCLPlatform;
    }
    if (platformCount == 0) {
        error = "No OpenCL platforms found.";
        return NoOpenCLPlatform;
    }

    vector<cl_platform_id> platforms(platformCount);
    status = clGetPlatformIDs(
        platformCount,
        platforms.data(),
        nullptr
    );

    if (status != CL_SUCCESS) {

        SetOpenCLError(
            error,
            "Failed to get OpenCL platforms.",
            status
        );
        return NoOpenCLPlatform;
    }

    // Перебираємо доступні OpenCL-платформи.
    for (cl_platform_id platform : platforms) {

        cl_uint deviceCount = 0;
        status = clGetDeviceIDs(
            platform,
            CL_DEVICE_TYPE_GPU,
            0,
            nullptr,
            &deviceCount
        );

        if ( status == CL_DEVICE_NOT_FOUND || deviceCount == 0) {
            continue;
        }
        if (status != CL_SUCCESS) {
            continue;
        }

        vector<cl_device_id> devices(deviceCount);
        status = clGetDeviceIDs(
            platform,
            CL_DEVICE_TYPE_GPU,
            deviceCount,
            devices.data(),
            nullptr
        );

        if (status != CL_SUCCESS) {
            continue;
        }
        if (!devices.empty()) {
            device_ = devices.front();
            return Success;
        }
    }

    error = "No OpenCL GPU device found.";
    return NoGPUFound;
}


// Create new execution slot.
int OpenCLSession::CreateExecutionSlot(
    ExecutionSlot& slot,
    string& error
) {

    cl_int status = CL_SUCCESS;

    // Черга команд.
    slot.queue = clCreateCommandQueue(
        context_,
        device_,
        0,
        &status
    );

    if (status != CL_SUCCESS || slot.queue == nullptr) {

        SetOpenCLError(
            error,
            "Failed to create OpenCL command queue.",
            status
        );
        return CommandQueueCreationFailed;
    }

    // Окремий об'єкт ядра для цього слота.
    slot.kernel = clCreateKernel(
        program_,
        "add_arrays",
        &status
    );

    if (status != CL_SUCCESS || slot.kernel == nullptr) {

        SetOpenCLError(
            error,
            "Failed to create OpenCL kernel.",
            status
        );
        return KernelCreationFailed;
    }

    return Success;
}

// One time session init.
int OpenCLSession::Initialize(
    const string& kernelSource,
    string& error,
    size_t slotCount
) {

    error.clear();

    if (initialized_) {
        error = "OpenCL session is already initialized.";
        return AlreadyInitialized;
    }
    if (kernelSource.empty()) {
        error = "OpenCL kernel source is empty.";
        return InvalidKernelSource;
    }
    if (slotCount == 0) {
        error = "Execution slot count must be greater than zero.";
        return InvalidSlotCount;
    }

    // 1. Find GPU

    int result = FindGPU(error);
    if (result != Success) {
        return result;
    }

    // 2. Create context

    cl_int status = CL_SUCCESS;
    context_ = clCreateContext(
        nullptr,
        1,
        &device_,
        nullptr,
        nullptr,
        &status
    );

    if (status != CL_SUCCESS || context_ == nullptr) {

        SetOpenCLError(
            error,
            "Failed to create OpenCL context.",
            status
        );
        ReleaseResources();
        return ContextCreationFailed;
    }

    // 3. Create OpenCL-program

    const char* source = kernelSource.c_str();
    const size_t sourceLength = kernelSource.size();
    program_ = clCreateProgramWithSource(
        context_,
        1,
        &source,
        &sourceLength,
        &status
    );

    if (status != CL_SUCCESS || program_ == nullptr) {

        SetOpenCLError(
            error,
            "Failed to create OpenCL program.",
            status
        );
        ReleaseResources();
        return ProgramCreationFailed;
    }

    // 4. Compile program

    status = clBuildProgram(
        program_,
        1,
        &device_,
        "-cl-std=CL1.2",
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {

        size_t logSize = 0;
        clGetProgramBuildInfo(
            program_,
            device_,
            CL_PROGRAM_BUILD_LOG,
            0,
            nullptr,
            &logSize
        );

        vector<char> buildLog(logSize + 1, '\0');
        if (logSize > 0) {

            clGetProgramBuildInfo(
                program_,
                device_,
                CL_PROGRAM_BUILD_LOG,
                logSize,
                buildLog.data(),
                nullptr
            );
        }
        SetOpenCLError(
            error,
            "OpenCL kernel compilation failed.",
            status
        );

        error += "\n" + string(buildLog.data());
        ReleaseResources();
        return ProgramBuildFailed;
    }

    // 5. Create execution slots pool

    slots_.reserve(slotCount);
    for (size_t i = 0; i < slotCount; i++) {

        auto slot = make_unique<ExecutionSlot>();
        result = CreateExecutionSlot(
            *slot,
            error
        );

        if (result != Success) {

            ReleaseSlotResources(*slot);
            ReleaseResources();
            return result;
        }

        slots_.push_back(move(slot));
    }

    initialized_ = true;
    return Success;
}

// Free slot's buffers
void OpenCLSession::ReleaseSlotBuffers(ExecutionSlot& slot) {

    if (slot.bufferResult != nullptr) {
        clReleaseMemObject(slot.bufferResult);
        slot.bufferResult = nullptr;
    }
    if (slot.bufferB != nullptr) {
        clReleaseMemObject(slot.bufferB);
        slot.bufferB = nullptr;
    }
    if (slot.bufferA != nullptr) {
        clReleaseMemObject(slot.bufferA);
        slot.bufferA = nullptr;
    }
    slot.capacityElements = 0;
}

// Free slot's res.
void OpenCLSession::ReleaseSlotResources(ExecutionSlot& slot) {

    ReleaseSlotBuffers(slot);

    if (slot.kernel != nullptr) {
        clReleaseKernel(slot.kernel);
        slot.kernel = nullptr;
    }
    if (slot.queue != nullptr) {
        clReleaseCommandQueue(slot.queue);
        slot.queue = nullptr;
    }
}

// Free session res.
void OpenCLSession::ReleaseResources() {

    for (auto& slot : slots_) {
        ReleaseSlotResources(*slot);
    }
    slots_.clear();

    if (program_ != nullptr) {
        clReleaseProgram(program_);
        program_ = nullptr;
    }

    if (context_ != nullptr) {
        clReleaseContext(context_);
        context_ = nullptr;
    }

    device_ = nullptr;
    initialized_ = false;
}

// Check buffers, increase size if needed
int OpenCLSession::EnsureBuffers(
    ExecutionSlot& slot,
    size_t count,
    string& error
) {

    // Current size is enough
    if (count <= slot.capacityElements) {
        return Success;
    }

    const size_t maxElements = numeric_limits<size_t>::max() / sizeof(cl_int);

    if (count > maxElements) {
        error = "Input array is too large.";
        return InputTooLarge;
    }

    // Step by step increase
    size_t newCapacity = count;

    if (slot.capacityElements > 0 && slot.capacityElements <= maxElements / 2) {
        newCapacity = max(
            count,
            slot.capacityElements * 2
        );
    }

    const size_t bytes = newCapacity * sizeof(cl_int);
    cl_int status = CL_SUCCESS;

    // Create buffer A
    cl_mem newBufferA = clCreateBuffer(
        context_,
        CL_MEM_READ_ONLY,
        bytes,
        nullptr,
        &status
    );

    if (status != CL_SUCCESS || newBufferA == nullptr) {
        SetOpenCLError(
            error,
            "Failed to create input buffer A.",
            status
        );

        return BufferACreationFailed;
    }

    // Create buffer B
    cl_mem newBufferB = clCreateBuffer(
        context_,
        CL_MEM_READ_ONLY,
        bytes,
        nullptr,
        &status
    );

    if (status != CL_SUCCESS || newBufferB == nullptr) {

        SetOpenCLError(
            error,
            "Failed to create input buffer B.",
            status
        );
        clReleaseMemObject(newBufferA);

        return BufferBCreationFailed;
    }

    // Create output buffer
    cl_mem newBufferResult = clCreateBuffer(
        context_,
        CL_MEM_WRITE_ONLY,
        bytes,
        nullptr,
        &status
    );

    if (status != CL_SUCCESS || newBufferResult == nullptr) {

        SetOpenCLError(
            error,
            "Failed to create output buffer.",
            status
        );
        clReleaseMemObject(newBufferA);
        clReleaseMemObject(newBufferB);

        return BufferResultCreationFailed;
    }

    // Replace old buffers
    ReleaseSlotBuffers(slot);
    slot.bufferA = newBufferA;
    slot.bufferB = newBufferB;
    slot.bufferResult = newBufferResult;
    slot.capacityElements = newCapacity;

    return Success;
}

// Get free execution slot.
ExecutionSlot* OpenCLSession::AcquireSlot() {

    unique_lock<mutex> lock(slotsMutex_);

    if (slots_.empty()) {
        return nullptr;
    }

    // Await free slot
    slotsAvailable_.wait(lock, [this]() {

        return any_of(
            slots_.begin(),
            slots_.end(),
            [](const unique_ptr<ExecutionSlot>& slot) {
                return !slot->busy;
            }
        );
    });

    for (auto& slot : slots_) {
        if (!slot->busy) {
            slot->busy = true;
            return slot.get();
        }
    }

    return nullptr;
}

// Повернення execution slot до пулу.
void OpenCLSession::ReleaseSlot(ExecutionSlot* slot) {

    if (slot == nullptr) {
        return;
    }

    {
        lock_guard<mutex> lock(slotsMutex_);
        slot->busy = false;
    }

    slotsAvailable_.notify_one();
}

// Виконання додавання масивів.
int OpenCLSession::AddArrays(
    const vector<int32_t>& inputA,
    const vector<int32_t>& inputB,
    vector<int32_t>& output,
    string& error
) {

    error.clear();

    if (!initialized_) {
        error = "OpenCL session is not initialized.";
        return SessionNotInitialized;
    }
    if (inputA.size() != inputB.size()) {
        error = "Input arrays have different lengths.";
        return InvalidInput;
    }
    if (inputA.empty()) {
        output.clear();
        return Success;
    }

    const size_t count = inputA.size();
    if (count > numeric_limits<cl_uint>::max()) {
        error = "Input array is too large for this kernel.";
        return InputTooLarge;
    }

    // Prepare output array
    try {
        output.resize(count);
    }
    catch (const exception& exception) {
        error = exception.what();
        return OutputAllocationFailed;
    }

    // Get free slot
    ExecutionSlot* slot = AcquireSlot();
    if (slot == nullptr) {
        error = "No available OpenCL execution slot.";
        return ExecutionSlotUnavailable;
    }

    // On Core-read error await completion to return

    bool pendingCommands = false;

    auto releaseSlot = [this, &pendingCommands](
        ExecutionSlot* current
    ) {
        if (
            current != nullptr &&
            pendingCommands &&
            current->queue != nullptr
        ) {

            clFinish(current->queue);
        }
        ReleaseSlot(current);
    };


    // RAII: always return slot
    unique_ptr<
        ExecutionSlot,
        decltype(releaseSlot)
    > slotGuard(slot, releaseSlot);

    // 1. Перевіряємо місткість буферів.
    int result = EnsureBuffers(
        *slot,
        count,
        error
    );

    if (result != Success) {
        return result;
    }

    const size_t bytes = count * sizeof(cl_int);

    // 2. Send input arrays
    
    cl_int status = clEnqueueWriteBuffer(
        slot->queue,
        slot->bufferA,
        CL_TRUE,
        0,
        bytes,
        inputA.data(),
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {
        SetOpenCLError(
            error,
            "Failed to write input buffer A.",
            status
        );
        return BufferAWriteFailed;
    }

    status = clEnqueueWriteBuffer(
        slot->queue,
        slot->bufferB,
        CL_TRUE,
        0,
        bytes,
        inputB.data(),
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {
        SetOpenCLError(
            error,
            "Failed to write input buffer B.",
            status
        );
        return BufferBWriteFailed;
    }

    // 3. Send args to Core

    const cl_uint kernelCount = static_cast<cl_uint>(count);

    status = clSetKernelArg(
        slot->kernel,
        0,
        sizeof(cl_mem),
        &slot->bufferA
    );

    if (status != CL_SUCCESS) {
        SetOpenCLError(
            error,
            "Failed to set kernel argument 0.",
            status
        );
        return KernelArgument0Failed;
    }

    status = clSetKernelArg(
        slot->kernel,
        1,
        sizeof(cl_mem),
        &slot->bufferB
    );

    if (status != CL_SUCCESS) {
        SetOpenCLError(
            error,
            "Failed to set kernel argument 1.",
            status
        );
        return KernelArgument1Failed;
    }

    status = clSetKernelArg(
        slot->kernel,
        2,
        sizeof(cl_mem),
        &slot->bufferResult
    );

    if (status != CL_SUCCESS) {
        SetOpenCLError(
            error,
            "Failed to set kernel argument 2.",
            status
        );
        return KernelArgument2Failed;
    }

    status = clSetKernelArg(
        slot->kernel,
        3,
        sizeof(cl_uint),
        &kernelCount
    );

    if (status != CL_SUCCESS) {

        SetOpenCLError(
            error,
            "Failed to set kernel argument 3.",
            status
        );

        return KernelArgument3Failed;
    }

    // 4. Запускаємо обчислювальне ядро.

    const size_t globalSize = count;
    status = clEnqueueNDRangeKernel(
        slot->queue,
        slot->kernel,
        1,
        nullptr,
        &globalSize,
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {
        SetOpenCLError(
            error,
            "Failed to enqueue OpenCL kernel.",
            status
        );
        return KernelEnqueueFailed;
    }

    pendingCommands = true;

    // 5. Отримуємо результат.

    status = clEnqueueReadBuffer(
        slot->queue,
        slot->bufferResult,
        CL_TRUE,
        0,
        bytes,
        output.data(),
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {
        SetOpenCLError(
            error,
            "Failed to read OpenCL result.",
            status
        );
        return ResultReadFailed;
    }

    // CL_TRUE означає, що читання завершилось до повернення з clEnqueueReadBuffer.

    pendingCommands = false;

    return Success;
}
