#include "OpenCLSession.h"

#include <algorithm>
#include <exception>
#include <limits>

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

    // // Окремий об'єкт ядра для цього слота.
    // slot.kernel = clCreateKernel(
    //     program_,
    //     "add_arrays",
    //     &status
    // );

    // if (status != CL_SUCCESS || slot.kernel == nullptr) {

    //     SetOpenCLError(
    //         error,
    //         "Failed to create OpenCL kernel.",
    //         status
    //     );
    //     return KernelCreationFailed;
    // }

    return Success;
}

// Отримання ядра OpenCL за назвою.
cl_kernel OpenCLSession::GetKernel(
    ExecutionSlot& slot,
    const string& kernelName,
    string& error
) {

    // Перевіряємо, чи ядро вже створене.
    const auto existing = slot.kernels.find(kernelName);
    if (existing != slot.kernels.end()) {
        return existing->second;
    }

    // Створюємо нове ядро.
    cl_int status = CL_SUCCESS;

    cl_kernel kernel = clCreateKernel(
        program_,
        kernelName.c_str(),
        &status
    );

    if (status != CL_SUCCESS || kernel == nullptr) {

        SetOpenCLError(
            error,
            "Failed to create OpenCL kernel '" + kernelName + "'.",
            status
        );

        return nullptr;
    }

    // Зберігаємо ядро для повторного використання.
    slot.kernels.emplace(kernelName, kernel);

    return kernel;
}

// Передавання набору аргументів OpenCL-ядру.
int OpenCLSession::SetKernelArguments(
    cl_kernel kernel,
    const vector<KernelArgument>& arguments,
    string& error
) {

    for (size_t i = 0; i < arguments.size(); ++i) {

        const KernelArgument& argument = arguments[i];

        if (argument.size == 0) {
            error = "Kernel argument " + to_string(i) + " has invalid size.";
            return InvalidInput;
        }

        cl_int status = clSetKernelArg(
            kernel,
            static_cast<cl_uint>(i),
            argument.size,
            argument.value
        );

        if (status != CL_SUCCESS) {

            SetOpenCLError(
                error,
                "Failed to set OpenCL kernel argument " + to_string(i) + ".",
                status
            );

            return KernelArgumentsFailed;
        }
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
// Звільнення буферів слота.
void OpenCLSession::ReleaseSlotBuffers(ExecutionSlot& slot) {

    for (auto& buffer : slot.buffers) {

        if (buffer.memory != nullptr) {
            clReleaseMemObject(buffer.memory);
            buffer.memory = nullptr;
        }

        buffer.capacityBytes = 0;
        buffer.flags = 0;
    }

    slot.buffers.clear();
}

// Free slot's res.
void OpenCLSession::ReleaseSlotResources(ExecutionSlot& slot) {

    ReleaseSlotBuffers(slot);

    for (auto& entry : slot.kernels) {
        if (entry.second != nullptr) {
            clReleaseKernel(entry.second);
        }
    }
    slot.kernels.clear();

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

// Check buffers, create buffer/increase  size if needed
// Перевірка та за потреби створення або збільшення буфера.
int OpenCLSession::EnsureBuffer(
    ExecutionSlot& slot,
    size_t index,
    size_t requiredBytes,
    cl_mem_flags flags,
    string& error
) {

    if (requiredBytes == 0) {
        error = "Buffer size must be greater than zero.";
        return BufferCreationFailed;
    }

    // Забезпечуємо наявність потрібного індексу.
    try {
        if (slot.buffers.size() <= index) {
            slot.buffers.resize(index + 1);
        }
    }
    catch (const exception& e) {
        error = e.what();
        return InternalError;
    }

    ExecutionBuffer& buffer = slot.buffers[index];

    // Перевикористовуємо наявний буфер, якщо його місткості достатньо
    // і параметри доступу не змінилися.
    if (
        buffer.memory != nullptr &&
        buffer.capacityBytes >= requiredBytes &&
        buffer.flags == flags
    ) {
        return Success;
    }

    // За можливості збільшуємо місткість поступово.
    size_t newCapacity = requiredBytes;

    if (
        buffer.capacityBytes > 0 &&
        buffer.flags == flags &&
        buffer.capacityBytes <= numeric_limits<size_t>::max() / 2
    ) {
        newCapacity = max(
            requiredBytes,
            buffer.capacityBytes * 2
        );
    }

    cl_int status = CL_SUCCESS;

    cl_mem newBuffer = clCreateBuffer(
        context_,
        flags,
        newCapacity,
        nullptr,
        &status
    );

    if (status != CL_SUCCESS || newBuffer == nullptr) {

        SetOpenCLError(
            error,
            "Failed to create OpenCL buffer at index " +
                to_string(index) + ".",
            status
        );

        return BufferCreationFailed;
    }

    // Замінюємо попередній буфер лише після успішного створення нового.
    if (buffer.memory != nullptr) {
        clReleaseMemObject(buffer.memory);
    }

    buffer.memory = newBuffer;
    buffer.capacityBytes = newCapacity;
    buffer.flags = flags;

    return Success;
}

// Передавання даних із CPU у буфер GPU.
int OpenCLSession::WriteBuffer(
    ExecutionSlot& slot,
    size_t index,
    size_t bytes,
    const void* data,
    string& error
) {

    if (
        slot.queue == nullptr ||
        index >= slot.buffers.size() ||
        slot.buffers[index].memory == nullptr ||
        bytes == 0 ||
        bytes > slot.buffers[index].capacityBytes ||
        data == nullptr
    ) {
        error = "Invalid OpenCL buffer write request.";
        return InvalidInput;
    }

    cl_int status = clEnqueueWriteBuffer(
        slot.queue,
        slot.buffers[index].memory,
        CL_TRUE,
        0,
        bytes,
        data,
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {

        SetOpenCLError(
            error,
            "Failed to write OpenCL buffer at index " +
                to_string(index) + ".",
            status
        );

        return BufferWriteFailed;
    }

    return Success;
}

// Отримання даних із буфера GPU.
int OpenCLSession::ReadBuffer(
    ExecutionSlot& slot,
    size_t index,
    size_t bytes,
    void* data,
    string& error
) {

    if (
        slot.queue == nullptr ||
        index >= slot.buffers.size() ||
        slot.buffers[index].memory == nullptr ||
        bytes == 0 ||
        bytes > slot.buffers[index].capacityBytes ||
        data == nullptr
    ) {
        error = "Invalid OpenCL buffer read request.";
        return InvalidInput;
    }

    cl_int status = clEnqueueReadBuffer(
        slot.queue,
        slot.buffers[index].memory,
        CL_TRUE,
        0,
        bytes,
        data,
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {

        SetOpenCLError(
            error,
            "Failed to read OpenCL buffer at index " +
                to_string(index) + ".",
            status
        );

        return BufferReadFailed;
    }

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
    if (count > numeric_limits<size_t>::max() / sizeof(cl_int)) {
        error = "Input array is too large.";
        return InputTooLarge;
    }

    const size_t bytes = count * sizeof(cl_int);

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
    unique_ptr<ExecutionSlot, decltype(releaseSlot)> slotGuard(slot, releaseSlot);

    // 1. Отримуємо потрібне ядро.
    cl_kernel kernel = GetKernel(
        *slot,
        "add_arrays",
        error
    );

    if (kernel == nullptr) {
        return KernelCreationFailed;
    }

    // 2. Забезпечуємо буфери для операції.

    int result = EnsureBuffer(
        *slot,
        0,
        bytes,
        CL_MEM_READ_ONLY,
        error
    );

    if (result != Success) {
        return result;
    }

    result = EnsureBuffer(
        *slot,
        1,
        bytes,
        CL_MEM_READ_ONLY,
        error
    );

    if (result != Success) {
        return result;
    }

    result = EnsureBuffer(
        *slot,
        2,
        bytes,
        CL_MEM_WRITE_ONLY,
        error
    );

    if (result != Success) {
        return result;
    }

    // Зберігаємо локальні посилання на буфери.
    cl_mem bufferA = slot->buffers[0].memory;
    cl_mem bufferB = slot->buffers[1].memory;
    cl_mem bufferResult = slot->buffers[2].memory;
    
    // 3. Send input arrays

    result = WriteBuffer(
        *slot,
        0,
        bytes,
        inputA.data(),
        error
    );

    if (result != Success) {
        return result;
    }

    result = WriteBuffer(
        *slot,
        1,
        bytes,
        inputB.data(),
        error
    );

    if (result != Success) {
        return result;
    }

    // 4. Передаємо аргументи ядру.

    const cl_uint kernelCount = static_cast<cl_uint>(count);

    const vector<KernelArgument> arguments = {

        { sizeof(cl_mem), &bufferA },
        { sizeof(cl_mem), &bufferB },
        { sizeof(cl_mem), &bufferResult },
        { sizeof(cl_uint), &kernelCount }
    };

    result = SetKernelArguments(
        kernel,
        arguments,
        error
    );

    if (result != Success) {
        return result;
    }

    // 5. Запускаємо обчислювальне ядро.

    const size_t globalSize = count;
    cl_int status = clEnqueueNDRangeKernel(
        slot->queue,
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
        SetOpenCLError(
            error,
            "Failed to enqueue OpenCL kernel.",
            status
        );
        return KernelEnqueueFailed;
    }

    pendingCommands = true;

    // 6. Отримуємо результат.

    result = ReadBuffer(
        *slot,
        2,
        bytes,
        output.data(),
        error
    );

    if (result != Success) {
        return result;
    }

// CL_TRUE означає, що читання завершилося.
pendingCommands = false;

    // CL_TRUE означає, що читання завершилось до повернення з clEnqueueReadBuffer.

    pendingCommands = false;

    return Success;
}
