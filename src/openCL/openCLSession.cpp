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

    // Метадані буфера, доступного під час виконання ComputeTask.
    struct RuntimeValueInfo {
        OperationOperandInfo operation;
        // Індекс у ExecutionSlot::buffers.
        size_t bufferIndex = 0;
    };

    // Розмір одного елемента фіксованого типу.
    size_t GetGpuElementSize(const GpuValueType type) {
        switch (type) {
            case GpuValueType::Int32: {
                return sizeof(int32_t);
            }
            case GpuValueType::Int64: {
                return sizeof(int64_t);
            }
            case GpuValueType::Float32: {
                return sizeof(float);
            }
            case GpuValueType::Boolean: {
                return sizeof(uint8_t);
            }
            case GpuValueType::String: {
                return 0;
            }
        }
        return 0;
    }

    // Перевірка розміру підготовленого входу.
    bool GetPreparedBufferSize(
        const PreparedBuffer& data,
        size_t& outputBytes,
        string& error
    ) {

        outputBytes = 0;

        // Рядки зберігаються у спільному UTF-8 буфері.
        // elementCount тут означає кількість рядків, а не байтів.
        if (data.valueType == GpuValueType::String) {

            if (data.usesExternalData) {
                error = "String input cannot use external TypedArray storage.";
                return false;
            }
            if (
                data.elementCount == numeric_limits<size_t>::max() ||
                data.stringOffsets.size() != data.elementCount + 1
            ) {
                error = "Invalid string offsets.";
                return false;
            }
            if (
                data.stringOffsets.empty() ||
                data.stringOffsets.front() != 0 ||
                data.stringOffsets.back() != data.valueBytes.size()
            ) {
                error = "Invalid string buffer boundaries.";
                return false;
            }

            for (size_t i = 1; i < data.stringOffsets.size(); ++i) {
                if (data.stringOffsets[i] < data.stringOffsets[i - 1]) {
                    error = "String offsets must be non-decreasing.";
                    return false;
                }
            }

            outputBytes = data.valueBytes.size();
            return true;
        }

        const size_t elementSize = GetGpuElementSize(data.valueType);

        if (elementSize == 0) {
            error = "Unsupported input value type.";
            return false;
        }
        if (data.elementCount > numeric_limits<size_t>::max() / elementSize) {
            error = "Input buffer size overflow.";
            return false;
        }

        outputBytes = data.elementCount * elementSize;

        if (outputBytes != data.ByteSize()) {
            error = "Input buffer byte count does not match element count.";
            return false;
        }
        if (outputBytes > 0 && data.Data() == nullptr) {
            error = "Input buffer has an invalid data pointer.";
            return false;
        }

        return true;
    }

    // Перевірка можливості передавання розміру через cl_uint.
    bool ToClUint(
        const size_t value,
        cl_uint& output
    ) {
        if (value > numeric_limits<cl_uint>::max()) {
            return false;
        }
        output = static_cast<cl_uint>(value);
        return true;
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

    bool hasMappedBuffers = false;
    // Завершуємо незакриті mapping-и, якщо вони залишилися.
    for (auto& buffer : slot.buffers) {

        if (
            buffer.memory == nullptr ||
            buffer.mappedPointer == nullptr
        ) {
            continue;
        }

        hasMappedBuffers = true;

        const cl_int status = clEnqueueUnmapMemObject(
            slot.queue,
            buffer.memory,
            buffer.mappedPointer,
            0,
            nullptr,
            nullptr
        );

        if (status == CL_SUCCESS) {
            buffer.mappedPointer = nullptr;
        }
    }

    if (hasMappedBuffers && slot.queue != nullptr) {
        clFinish(slot.queue);
    }

    for (auto& buffer : slot.buffers) {

        if (buffer.memory != nullptr) {
            clReleaseMemObject(buffer.memory);
            buffer.memory = nullptr;
        }

        buffer.capacityBytes = 0;
        buffer.flags = 0;
        buffer.mappedPointer = nullptr;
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

    const cl_mem_flags allocationFlags =
        flags | CL_MEM_ALLOC_HOST_PTR;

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

    if (buffer.mappedPointer != nullptr) {
        error = "Cannot reuse an OpenCL buffer while it is mapped.";
        return BufferCreationFailed;
    }

    // Повторне використання наявного буфера.
    if (
        buffer.memory != nullptr &&
        buffer.capacityBytes >= requiredBytes &&
        buffer.flags == allocationFlags
    ) {
        return Success;
    }

    size_t newCapacity = requiredBytes;

    if (
        buffer.capacityBytes > 0 &&
        buffer.flags == allocationFlags &&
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
        allocationFlags,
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

    if (buffer.memory != nullptr) {
        clReleaseMemObject(buffer.memory);
    }

    buffer.memory = newBuffer;
    buffer.capacityBytes = newCapacity;
    buffer.flags = allocationFlags;
    buffer.mappedPointer = nullptr;

    return Success;
}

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
        data == nullptr ||
        slot.buffers[index].mappedPointer != nullptr
    ) {
        error = "Invalid OpenCL buffer write request.";
        return InvalidInput;
    }

    ExecutionBuffer& buffer = slot.buffers[index];

    // ----------------------------------------
    // 1. Відображаємо пам'ять для запису.
    // ----------------------------------------

    cl_int status = CL_SUCCESS;

    void* mapped = clEnqueueMapBuffer(
        slot.queue,
        buffer.memory,
        CL_TRUE,
        CL_MAP_WRITE,
        0,
        bytes,
        0,
        nullptr,
        nullptr,
        &status
    );

    if (status != CL_SUCCESS || mapped == nullptr) {

        SetOpenCLError(
            error,
            "Failed to map OpenCL input buffer at index " +
                to_string(index) + ".",
            status
        );

        return BufferWriteFailed;
    }

    buffer.mappedPointer = mapped;

    // ----------------------------------------
    // 2. Записуємо CPU-дані.
    // ----------------------------------------

    memcpy(
        mapped,
        data,
        bytes
    );

    // ----------------------------------------
    // 3. Повертаємо буфер OpenCL.
    // ----------------------------------------

    status = clEnqueueUnmapMemObject(
        slot.queue,
        buffer.memory,
        mapped,
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {

        SetOpenCLError(
            error,
            "Failed to unmap OpenCL input buffer at index " +
                to_string(index) + ".",
            status
        );

        // mappedPointer зберігаємо:
        // спробуємо завершити mapping під час повернення слота.
        return BufferWriteFailed;
    }

    buffer.mappedPointer = nullptr;

    return Success;
}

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
        data == nullptr ||
        slot.buffers[index].mappedPointer != nullptr
    ) {
        error = "Invalid OpenCL buffer read request.";
        return InvalidInput;
    }

    ExecutionBuffer& buffer = slot.buffers[index];

    // ----------------------------------------
    // 1. Відображаємо пам'ять для читання.
    // ----------------------------------------

    cl_int status = CL_SUCCESS;

    void* mapped = clEnqueueMapBuffer(
        slot.queue,
        buffer.memory,
        CL_TRUE,
        CL_MAP_READ,
        0,
        bytes,
        0,
        nullptr,
        nullptr,
        &status
    );

    if (status != CL_SUCCESS || mapped == nullptr) {

        SetOpenCLError(
            error,
            "Failed to map OpenCL output buffer at index " +
 to_string(index) + ".",
            status
        );

        return BufferReadFailed;
    }

    buffer.mappedPointer = mapped;

    // ----------------------------------------
    // 2. Копіюємо результат у C++.
    // ----------------------------------------

    memcpy(
        data,
        mapped,
        bytes
    );

    // ----------------------------------------
    // 3. Повертаємо буфер OpenCL.
    // ----------------------------------------

    status = clEnqueueUnmapMemObject(
        slot.queue,
        buffer.memory,
        mapped,
        0,
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {

        SetOpenCLError(
            error,
            "Failed to unmap OpenCL output buffer at index " + to_string(index) + ".",
            status
        );

        return BufferReadFailed;
    }

    buffer.mappedPointer = nullptr;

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

OpenCLSession::StatusCode OpenCLSession::ExecuteComputeTask(
    const PreparedComputeTask& task,
    vector<ResultData>& results,
    string& error
) {
    error.clear();
    results.clear();

    if (!initialized_) {
        error = "OpenCL session is not initialized.";
        return SessionNotInitialized;
    }
    if (task.instructions.empty()) {
        error = "ComputeTask contains no instructions.";
        return InvalidInput;
    }

    // Індекси операндів та кінцевого результату мають тип int32.
    if (
        task.inputs.size() > static_cast<size_t>(numeric_limits<int32_t>::max()) ||
        task.instructions.size() > static_cast<size_t>(numeric_limits<int32_t>::max())
    ) {
        error = "ComputeTask contains too many inputs or instructions.";
        return InputTooLarge;
    }
    if (
        task.inputs.size() >
        numeric_limits<size_t>::max() - task.instructions.size()
    ) {
        error = "ComputeTask buffer index overflow.";
        return InputTooLarge;
    }

    try {

        // ========================================
        // 1. Захоплення ExecutionSlot.
        // ========================================

        ExecutionSlot* slot = AcquireSlot();

        if (slot == nullptr) {
            error = "No available OpenCL execution slot.";
            return ExecutionSlotUnavailable;
        }

        // Якщо відбувся запуск kernel, але метод завершився
        // раніше за фінальне читання, очікуємо завершення черги.
        bool pendingCommands = false;

        auto releaseSlot = [this, &pendingCommands](
            ExecutionSlot* current
        ) {

            if (current == nullptr) {
                return;
            }

            bool hasMappedBuffers = false;

            // Якщо попередня операція map/unmap завершилася помилкою,
            // намагаємося повернути відображені буфери OpenCL.

            for (auto& buffer : current->buffers) {

                if (
                    buffer.memory == nullptr ||
                    buffer.mappedPointer == nullptr
                ) {
                    continue;
                }

                hasMappedBuffers = true;

                const cl_int status = clEnqueueUnmapMemObject(
                    current->queue,
                    buffer.memory,
                    buffer.mappedPointer,
                    0,
                    nullptr,
                    nullptr
                );

                if (status == CL_SUCCESS) {
                    buffer.mappedPointer = nullptr;
                }
            }

            // Завершуємо всі команди, зокрема незавершені unmap.
            if (
                (pendingCommands || hasMappedBuffers) &&
                current->queue != nullptr
            ) {
                clFinish(current->queue);
            }

            ReleaseSlot(current);
        };

        // Гарантоване повернення слота навіть у разі помилки.
        unique_ptr<ExecutionSlot, decltype(releaseSlot)> slotGuard(
            slot,
            releaseSlot
        );

        // ========================================
        // 2. Початкові входи.
        // ========================================

        vector<RuntimeValueInfo> inputValues;
        inputValues.reserve(task.inputs.size());

        int status = Success;

        for (size_t i = 0; i < task.inputs.size(); ++i) {

            const PreparedInput& input = task.inputs[i];

            // Перевіряємо структуру скаляра.
            if (
                input.type == ComputeDataType::Val &&
                input.data.elementCount != 1
            ) {
                error = "Input " + to_string(i) + " is marked as a scalar but does not contain one element.";
                return InvalidInput;
            }

            size_t bytes = 0;

            if (!GetPreparedBufferSize(input.data, bytes, error)) {
                error = "Input " + to_string(i) + ": " + error;
                return InvalidInput;
            }

            const size_t allocationBytes = max(bytes, size_t{1});

            status = EnsureBuffer(
                *slot,
                i,
                allocationBytes,
                CL_MEM_READ_ONLY,
                error
            );

            if (status != Success) {
                return static_cast<StatusCode>(status);
            }

            // Порожні дані передавати не потрібно.
            if (bytes > 0) {

                status = WriteBuffer(
                    *slot,
                    i,
                    bytes,
                    input.data.Data(),
                    error
                );

                if (status != Success) {
                    return static_cast<StatusCode>(status);
                }

                pendingCommands = true;
            }

            // Для CL_MEM_USE_HOST_PTR дані вже знаходяться
            // у пам'яті, переданій у clCreateBuffer().
            // Додатковий WriteBuffer / memcpy не потрібен.

            RuntimeValueInfo value;

            value.operation.dataType = input.type;
            value.operation.valueType = input.data.valueType;
            value.operation.elementCount = input.data.elementCount;
            value.bufferIndex = i;

            // Для ancestorAccess потрібні фактичні значення
            // двох Int32-скалярів nodeCount та userCount.
            if (
                input.type == ComputeDataType::Val &&
                input.data.valueType == GpuValueType::Int32
            ) {

                if (
                    input.data.ByteSize() != sizeof(int32_t) ||
                    input.data.Data() == nullptr
                ) {
                    error = "Invalid Int32 scalar input.";
                    return InvalidInput;
                }

                memcpy(
                    &value.operation.int32ScalarValue,
                    input.data.Data(),
                    sizeof(int32_t)
                );

                value.operation.hasInt32ScalarValue = true;
            }

            inputValues.push_back(value);
        }

        // Тут зберігаються метадані результатів усіх інструкцій.
        // GPU-буфери фізично розташовані у slot->buffers.
        vector<RuntimeValueInfo> instructionValues(
            task.instructions.size()
        );

        // ========================================
        // Допоміжне отримання операнда.
        // ========================================

        auto resolveOperand = [&](
            const PreparedOperand& reference,
            const size_t currentInstruction,
            RuntimeValueInfo& resolved
        ) -> bool {

            int64_t resolvedIndex = reference.index;

            switch (reference.space) {
                // Початковий вхід.
                case OperandSpace::Input: {

                    if (resolvedIndex < 0) {
                        error = "Input operand index cannot be negative.";
                        return false;
                    }
                    if (
                        static_cast<uint64_t>(resolvedIndex) >=
                        inputValues.size()
                    ) {
                        error = "Input operand index is out of range.";
                        return false;
                    }

                    resolved = inputValues[
                        static_cast<size_t>(resolvedIndex)
                    ];

                    return true;
                }
                // Результат попередньої інструкції.
                case OperandSpace::InstructionOutput: {

                    // Від'ємний індекс відносний:
                    // -1 — попередня інструкція,
                    // -2 — дві інструкції тому.
                    if (resolvedIndex < 0) {
                        resolvedIndex = static_cast<int64_t>(currentInstruction) + resolvedIndex;
                    }
                    // Дозволяємо звернення лише до вже виконаних
                    // інструкцій.
                    if (
                        resolvedIndex < 0 ||
                        static_cast<uint64_t>(resolvedIndex) >= currentInstruction
                    ) {
                        error = "Instruction operand must reference " "an earlier instruction.";
                        return false;
                    }

                    resolved = instructionValues[
                        static_cast<size_t>(resolvedIndex)
                    ];

                    return true;
                }
                default: {
                    error = "Unknown operand space.";
                    return false;
                }
            }
        };

        // ========================================
        // 3. Послідовне виконання інструкцій.
        // ========================================

        for (size_t i = 0; i < task.instructions.size(); ++i) {

            const PreparedInstruction& instruction = task.instructions[i];

            // ----------------------------------------
            // 3.1. Розв'язуємо посилання на операнди.
            // ----------------------------------------

            vector<RuntimeValueInfo> resolvedOperands;
            vector<OperationOperandInfo> operandInfos;

            resolvedOperands.reserve(instruction.inputs.size());
            operandInfos.reserve(instruction.inputs.size());

            for (const PreparedOperand& reference : instruction.inputs) {

                RuntimeValueInfo operand;

                if (!resolveOperand(reference, i, operand)) {
                    error = "Instruction " + to_string(i) + ": " + error;
                    return InvalidOperand;
                }

                resolvedOperands.push_back(operand);
                operandInfos.push_back(operand.operation);
            }

            // ----------------------------------------
            // 3.2. Визначаємо спосіб виконання.
            // ----------------------------------------

            OperationDescriptor descriptor;

            if (!OperationDispatcher::Resolve(
                instruction,
                operandInfos,
                descriptor,
                error
            )) {

                error = "Instruction " + to_string(i) + ": " + error;
                return InvalidInstruction;
            }

            cl_uint workItemCount = 0;

            if (!ToClUint(
                descriptor.workItemCount,
                workItemCount
            )) {
                error = "Instruction " + to_string(i) + " exceeds OpenCL work-item count limits.";
                return InputTooLarge;
            }

            // ----------------------------------------
            // 3.3. Підготовка вихідного буфера.
            // ----------------------------------------

            const size_t outputBufferIndex = task.inputs.size() + i;
            const size_t elementSize = GetGpuElementSize(descriptor.outputValueType);

            if (elementSize == 0) {
                error = "Instruction " + to_string(i) + " produces an unsupported output value type.";
                return InvalidInput;
            }
            if (
                descriptor.workItemCount >
                numeric_limits<size_t>::max() / elementSize
            ) {
                error = "Instruction output buffer size overflow.";
                return InputTooLarge;
            }

            const size_t outputBytes = descriptor.workItemCount * elementSize;

            status = EnsureBuffer(
                *slot,
                outputBufferIndex,
                max(outputBytes, size_t{1}),
                CL_MEM_READ_WRITE,
                error
            );

            if (status != Success) {
                return static_cast<StatusCode>(status);
            }

            RuntimeValueInfo instructionOutput;

            instructionOutput.operation.dataType = instruction.outputType;
            instructionOutput.operation.valueType = instruction.outputValueType;
            instructionOutput.operation.elementCount = descriptor.workItemCount;
            instructionOutput.bufferIndex = outputBufferIndex;

            // Зберігаємо метадані до переходу
            // до наступної інструкції.
            instructionValues[i] = instructionOutput;

            // Порожній результат не потребує запуску NDRange.
            if (descriptor.workItemCount == 0) {
                continue;
            }

            // Перевіряємо наявність усіх GPU-буферів.
            auto getBufferMemory = [&](
                const size_t bufferIndex
            ) -> cl_mem {
                if (bufferIndex >= slot->buffers.size()) {
                    return nullptr;
                }
                return slot->buffers[bufferIndex].memory;
            };

            cl_mem outputMemory = getBufferMemory(outputBufferIndex);

            if (outputMemory == nullptr) {
                error = "Instruction output buffer is unavailable.";
                return BufferCreationFailed;
            }

            for (const RuntimeValueInfo& operand : resolvedOperands) {
                if (getBufferMemory(operand.bufferIndex) == nullptr) {
                    error = "Instruction input buffer is unavailable.";
                    return InvalidInput;
                }
            }

            // ----------------------------------------
            // 3.4. Отримання потрібного OpenCL kernel.
            // ----------------------------------------

            cl_kernel kernel = GetKernel(
                *slot,
                descriptor.kernelName,
                error
            );

            if (kernel == nullptr) {
                return KernelCreationFailed;
            }

            // ----------------------------------------
            // 3.5. Передавання аргументів ядру.
            // ----------------------------------------

            vector<KernelArgument> arguments;
            const cl_uint count = workItemCount;

            switch (descriptor.kind) {

                // ====================================
                // Поелементна бінарна операція.
                // ====================================

                case OperationKind::ElementwiseBinary: {

                    if (resolvedOperands.size() != 2) {
                        error = "Binary operation requires two operands.";
                        return InvalidInstruction;
                    }

                    const RuntimeValueInfo& a = resolvedOperands[0];
                    const RuntimeValueInfo& b = resolvedOperands[1];
                    const cl_mem aMemory = getBufferMemory(a.bufferIndex);
                    const cl_mem bMemory = getBufferMemory(b.bufferIndex);
                    const cl_uint aIsScalar = a.operation.dataType == ComputeDataType::Val ? 1 : 0;
                    const cl_uint bIsScalar = b.operation.dataType == ComputeDataType::Val ? 1 : 0;

                    arguments = {
                        { sizeof(cl_mem), &aMemory },
                        { sizeof(cl_uint), &aIsScalar },

                        { sizeof(cl_mem), &bMemory },
                        { sizeof(cl_uint), &bIsScalar },

                        { sizeof(cl_mem), &outputMemory },
                        { sizeof(cl_uint), &count }
                    };

                    break;
                }

                // ====================================
                // Поелементна унарна операція.
                // ====================================

                case OperationKind::ElementwiseUnary: {

                    if (resolvedOperands.size() != 1) {
                        error = "Unary operation requires one operand.";
                        return InvalidInstruction;
                    }

                    const RuntimeValueInfo& input = resolvedOperands[0];
                    const cl_mem inputMemory = getBufferMemory(input.bufferIndex);
                    const cl_uint inputIsScalar = (input.operation.dataType == ComputeDataType::Val)
                            ? 1
                            : 0;

                    arguments = {
                        { sizeof(cl_mem), &inputMemory },
                        { sizeof(cl_uint), &inputIsScalar },

                        { sizeof(cl_mem), &outputMemory },
                        { sizeof(cl_uint), &count }
                    };

                    break;
                }

                // ====================================
                // Спеціалізована операція has.
                // ====================================

                case OperationKind::HasInt32: {

                    if (resolvedOperands.size() != 4) {
                        error = "has operation requires four operands.";
                        return InvalidInstruction;
                    }

                    const cl_mem candidateWeekdays = getBufferMemory(resolvedOperands[0].bufferIndex);
                    const cl_mem selectedWeekdays = getBufferMemory(resolvedOperands[1].bufferIndex);
                    const cl_mem selectedWeekdayOffsets = getBufferMemory(resolvedOperands[2].bufferIndex);
                    const cl_mem candidateOwners = getBufferMemory(resolvedOperands[3].bufferIndex);

                    cl_uint selectedCount = 0;
                    cl_uint offsetsCount = 0;

                    if (
                        !ToClUint(
                            resolvedOperands[1].operation.elementCount,
                            selectedCount
                        ) ||
                        !ToClUint(
                            resolvedOperands[2].operation.elementCount,
                            offsetsCount
                        )
                    ) {
                        error = "has input count exceeds OpenCL limits.";
                        return InputTooLarge;
                    }

                    arguments = {
                        { sizeof(cl_mem), &candidateWeekdays },
                        { sizeof(cl_mem), &selectedWeekdays },
                        { sizeof(cl_mem), &selectedWeekdayOffsets },
                        { sizeof(cl_mem), &candidateOwners },
                        { sizeof(cl_mem), &outputMemory },

                        { sizeof(cl_uint), &count },
                        { sizeof(cl_uint), &selectedCount },
                        { sizeof(cl_uint), &offsetsCount }
                    };

                    break;
                }

                // ====================================
                // Спеціалізована операція ancestorAccess.
                // ====================================

                case OperationKind::AncestorAccess: {

                    if (resolvedOperands.size() != 4) {
                        error = "ancestorAccess operation requires four operands.";
                        return InvalidInstruction;
                    }

                    const cl_mem ownAccess = getBufferMemory(resolvedOperands[0].bufferIndex);
                    const cl_mem parentIndices = getBufferMemory(resolvedOperands[1].bufferIndex);
                    const cl_mem nodeCount = getBufferMemory(resolvedOperands[2].bufferIndex);
                    const cl_mem userCount = getBufferMemory(resolvedOperands[3].bufferIndex);

                    arguments = {
                        { sizeof(cl_mem), &ownAccess },
                        { sizeof(cl_mem), &parentIndices },
                        { sizeof(cl_mem), &nodeCount },
                        { sizeof(cl_mem), &userCount },

                        { sizeof(cl_mem), &outputMemory },
                        { sizeof(cl_uint), &count }
                    };

                    break;
                }
            
                case OperationKind::ActivityAncestorAccess: {

                    if (resolvedOperands.size() != 5) {
                        error = "activityAncestorAccess operation requires five operands.";
                        return InvalidInstruction;
                    }

                    const cl_mem ownAccess = getBufferMemory(resolvedOperands[0].bufferIndex);
                    const cl_mem parentIndices = getBufferMemory(resolvedOperands[1].bufferIndex);
                    const cl_mem activityNodeIndices = getBufferMemory(resolvedOperands[2].bufferIndex);
                    const cl_mem nodeCount = getBufferMemory(resolvedOperands[3].bufferIndex);
                    const cl_mem userCount = getBufferMemory(resolvedOperands[4].bufferIndex);

                    arguments = {
                        { sizeof(cl_mem), &ownAccess },
                        { sizeof(cl_mem), &parentIndices },
                        { sizeof(cl_mem), &activityNodeIndices },
                        { sizeof(cl_mem), &nodeCount },
                        { sizeof(cl_mem), &userCount },

                        { sizeof(cl_mem), &outputMemory },
                        { sizeof(cl_uint), &count }
                    };
                    
                    break;
                }
            
            }

            // ----------------------------------------
            // 3.6. Передаємо аргументи та запускаємо kernel.
            // ----------------------------------------

            status = SetKernelArguments(
                kernel,
                arguments,
                error
            );

            if (status != Success) {
                return static_cast<StatusCode>(status);
            }

            const size_t globalSize = descriptor.workItemCount;
            cl_int openCLStatus = clEnqueueNDRangeKernel(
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

            if (openCLStatus != CL_SUCCESS) {
                SetOpenCLError(
                    error,
                    "Failed to enqueue kernel '" + descriptor.kernelName + "'.",
                    openCLStatus
                );
                return KernelEnqueueFailed;
            }

            // Черга містить незавершені команди.
            // Наступний kernel буде доданий після попереднього
            // у тій самій in-order черзі.
            pendingCommands = true;
        }

        // ========================================
        // 4. Отримання кінцевих результатів.
        // ========================================

        // Старий формат не повинен містити додаткових результатів.
        if (!task.namedResults && !task.additionalResults.empty()) {
            error = "Legacy ComputeTask cannot contain additional results.";
            return InvalidResult;
        }

        if (
            task.additionalResults.size() ==
            numeric_limits<size_t>::max()
        ) {
            error = "ComputeTask result count overflow.";
            return InputTooLarge;
        }

        // Результати накопичуються локально.
        // У вихідний вектор вони потраплять лише після успішного
        // зчитування всіх кінцевих буферів.
        vector<ResultData> collectedResults;

        collectedResults.reserve(
            1 + task.additionalResults.size()
        );

        // ----------------------------------------
        // Допоміжне зчитування одного результату.
        // ----------------------------------------

        auto readPreparedResult = [&](
            const PreparedResult& descriptor
        ) -> StatusCode {

            // Перевіряємо індекс інструкції.
            if (
                descriptor.index < 0 ||
                static_cast<size_t>(descriptor.index) >= instructionValues.size()
            ) {
                error = "Final result instruction index is out of range.";
                return InvalidResult;
            }

            const RuntimeValueInfo& finalValue =
                instructionValues[static_cast<size_t>(descriptor.index)];

            // Перевіряємо відповідність типів.
            if (
                finalValue.operation.dataType != descriptor.type ||
                finalValue.operation.valueType != descriptor.valueType
            ) {
                error =
                    "Final result metadata does not match the requested result.";

                return InvalidResult;
            }

            const size_t resultCount =
                finalValue.operation.elementCount;

            // ----------------------------------------
            // Перевіряємо розмірність результату.
            // ----------------------------------------

            if (descriptor.dimension == 1) {

                if (
                    descriptor.type == ComputeDataType::Val &&
                    resultCount != 1
                ) {
                    error = "Scalar result must contain exactly one element.";
                    return InvalidResult;
                }
            }
            else if (descriptor.dimension == 2) {

                if (descriptor.type != ComputeDataType::Array) {
                    error = "Two-dimensional result must be an array.";
                    return InvalidResult;
                }
                if (
                    descriptor.rows != 0 &&
                    descriptor.columns > numeric_limits<size_t>::max() / descriptor.rows
                ) {
                    error = "Final result dimensions overflow.";
                    return InvalidResult;
                }
                if (
                    descriptor.rows * descriptor.columns != resultCount
                ) {
                    error = "Final result dimensions do not match its element count.";
                    return InvalidResult;
                }
            }
            else {
                error = "Unsupported final result dimension.";
                return InvalidResult;
            }

            // ----------------------------------------
            // Визначаємо розмір вихідного буфера.
            // ----------------------------------------

            const size_t resultElementSize = GetGpuElementSize(finalValue.operation.valueType);

            if (resultElementSize == 0) {
                error = "String output is not supported by the current kernels.";
                return InvalidInput;
            }

            if (
                resultCount >
                numeric_limits<size_t>::max() / resultElementSize
            ) {
                error = "Final result buffer size overflow.";
                return InputTooLarge;
            }

            const size_t resultBytes = resultCount * resultElementSize;

            // ----------------------------------------
            // Формуємо ResultData.
            // ----------------------------------------

            ResultData result;

            result.valueType = finalValue.operation.valueType;
            result.elementCount = resultCount;
            result.stringOffsets.clear();

            result.valueBytes.resize(resultBytes);

            if (resultBytes > 0) {

                const int readStatus = ReadBuffer(
                    *slot,
                    finalValue.bufferIndex,
                    resultBytes,
                    result.valueBytes.data(),
                    error
                );

                if (readStatus != Success) {
                    return static_cast<StatusCode>(readStatus);
                }

                pendingCommands = true;
            }

            collectedResults.push_back(move(result));

            return Success;
        };
 
        // ========================================
        // 4.1. Основний результат.
        // ========================================

        StatusCode resultStatus = readPreparedResult(
            task.result
        );

        if (resultStatus != Success) {
            return resultStatus;
        }

        // ========================================
        // 4.2. Додаткові результати.
        // ========================================

        for (const PreparedResult& descriptor : task.additionalResults) {

            resultStatus = readPreparedResult(descriptor);

            if (resultStatus != Success) {
                return resultStatus;
            }
        }

        // CL_TRUE у ReadBuffer означає, що успішне блокувальне
        // читання завершилося разом із попередніми командами
        // тієї самої in-order черги.
        //
        // Якщо читань не було (наприклад, усі результати порожні),
        // pendingCommands залишаємо true. Тоді releaseSlot виконає
        // clFinish перед поверненням слота до пулу.

        // Передаємо результати Worker тільки після успішного
        // отримання всіх кінцевих результатів.
        results = move(collectedResults);

        return Success;
    }
    catch (const exception& exception) {
        error = exception.what();
        return InternalError;
    }
    catch (...) {
        error = "Unknown ComputeTask execution error.";
        return InternalError;
    }
}

// ============================================================
// Diagnostic: mapped OpenCL buffer
//
// 1. Allocate host-accessible OpenCL buffers.
// 2. Map input buffers.
// 3. Write input data from CPU.
// 4. Unmap input buffers.
// 5. Execute an OpenCL kernel.
// 6. Map output buffer.
// 7. Validate the result.
// ============================================================

int OpenCLSession::RunMappedBufferSmokeTest(
    string& error
) {

    error.clear();

    if (!initialized_) {
        error = "OpenCL session is not initialized.";
        return SessionNotInitialized;
    }

    // ----------------------------------------
    // 1. Отримуємо execution slot.
    // ----------------------------------------

    ExecutionSlot* slot = AcquireSlot();

    if (slot == nullptr) {
        error = "No available OpenCL execution slot.";
        return ExecutionSlotUnavailable;
    }

    auto releaseSlot = [this](
        ExecutionSlot* current
    ) {
        ReleaseSlot(current);
    };

    unique_ptr<ExecutionSlot, decltype(releaseSlot)> slotGuard(
        slot,
        releaseSlot
    );

    try {

        // ----------------------------------------
        // 2. Тимчасові ресурси тесту.
        // ----------------------------------------

        struct MappedResources {

            cl_command_queue queue = nullptr;

            cl_mem inputA = nullptr;
            cl_mem inputB = nullptr;
            cl_mem output = nullptr;

            void* mappedA = nullptr;
            void* mappedB = nullptr;
            void* mappedOutput = nullptr;

            bool pendingCommands = false;

            ~MappedResources() {

                // Незакриті mapping-и потрібно відобразити назад.

                auto unmap = [&](
                    cl_mem buffer,
                    void*& pointer
                ) {

                    if (
                        buffer != nullptr &&
                        pointer != nullptr
                    ) {

                        const cl_int status =
                            clEnqueueUnmapMemObject(
                                queue,
                                buffer,
                                pointer,
                                0,
                                nullptr,
                                nullptr
                            );

                        if (status == CL_SUCCESS) {
                            pointer = nullptr;
                            pendingCommands = true;
                        }
                    }
                };

                unmap(inputA, mappedA);
                unmap(inputB, mappedB);
                unmap(output, mappedOutput);

                if (pendingCommands && queue != nullptr) {
                    clFinish(queue);
                }

                if (inputA != nullptr) {
                    clReleaseMemObject(inputA);
                }

                if (inputB != nullptr) {
                    clReleaseMemObject(inputB);
                }

                if (output != nullptr) {
                    clReleaseMemObject(output);
                }
            }

        } resources;

        resources.queue = slot->queue;

        // ----------------------------------------
        // 3. Тестові вхідні дані.
        // ----------------------------------------

        constexpr size_t count = 4;

        constexpr size_t bytes =
            count * sizeof(int32_t);

        const int32_t inputA[] = {
            100, 50, -10, 17
        };

        const int32_t inputB[] = {
            30, 25, -20, 7
        };

        const int32_t expected[] = {
            70, 25, 10, 10
        };

        // ----------------------------------------
        // 4. Створення mapped buffers.
        // ----------------------------------------

        const cl_mem_flags flags =
            CL_MEM_READ_WRITE |
            CL_MEM_ALLOC_HOST_PTR;

        auto createBuffer = [&](
            cl_mem& buffer,
            const string& name
        ) -> bool {

            cl_int status = CL_SUCCESS;

            buffer = clCreateBuffer(
                context_,
                flags,
                bytes,
                nullptr,
                &status
            );

            if (
                status != CL_SUCCESS ||
                buffer == nullptr
            ) {

                SetOpenCLError(
                    error,
                    "Failed to create mapped buffer '" + name + "'.",
                    status
                );

                return false;
            }

            return true;
        };

        if (!createBuffer(resources.inputA, "inputA")) {
            return BufferCreationFailed;
        }

        if (!createBuffer(resources.inputB, "inputB")) {
            return BufferCreationFailed;
        }

        if (!createBuffer(resources.output, "output")) {
            return BufferCreationFailed;
        }

        // ----------------------------------------
        // 5. Допоміжне відображення буфера.
        // ----------------------------------------

        auto mapBuffer = [&](
            cl_mem buffer,
            cl_map_flags mapFlags,
            void*& mapped,
            const string& name
        ) -> bool {

            cl_int status = CL_SUCCESS;

            mapped = clEnqueueMapBuffer(
                resources.queue,
                buffer,
                CL_TRUE,
                mapFlags,
                0,
                bytes,
                0,
                nullptr,
                nullptr,
                &status
            );

            if (
                status != CL_SUCCESS ||
                mapped == nullptr
            ) {

                SetOpenCLError(
                    error,
                    "Failed to map buffer '" + name + "'.",
                    status
                );

                return false;
            }

            return true;
        };

        // ----------------------------------------
        // 6. Допоміжне зняття mapping.
        // ----------------------------------------

        auto unmapBuffer = [&](
            cl_mem buffer,
            void*& mapped,
            const string& name
        ) -> bool {

            if (mapped == nullptr) {
                error = "Buffer '" + name + "' is not mapped.";
                return false;
            }

            cl_int status = clEnqueueUnmapMemObject(
                resources.queue,
                buffer,
                mapped,
                0,
                nullptr,
                nullptr
            );

            if (status != CL_SUCCESS) {

                SetOpenCLError(
                    error,
                    "Failed to unmap buffer '" + name + "'.",
                    status
                );

                return false;
            }

            mapped = nullptr;
            resources.pendingCommands = true;

            return true;
        };

        // ----------------------------------------
        // 7. Записуємо перший вхід.
        // ----------------------------------------

        if (!mapBuffer(
            resources.inputA,
            CL_MAP_WRITE,
            resources.mappedA,
            "inputA"
        )) {
            return InternalError;
        }

        memcpy(
            resources.mappedA,
            inputA,
            bytes
        );

        if (!unmapBuffer(
            resources.inputA,
            resources.mappedA,
            "inputA"
        )) {
            return InternalError;
        }

        // ----------------------------------------
        // 8. Записуємо другий вхід.
        // ----------------------------------------

        if (!mapBuffer(
            resources.inputB,
            CL_MAP_WRITE,
            resources.mappedB,
            "inputB"
        )) {
            return InternalError;
        }

        memcpy(
            resources.mappedB,
            inputB,
            bytes
        );

        if (!unmapBuffer(
            resources.inputB,
            resources.mappedB,
            "inputB"
        )) {
            return InternalError;
        }

        // ----------------------------------------
        // 9. Отримуємо наявне OpenCL-ядро.
        // ----------------------------------------

        cl_kernel kernel = GetKernel(
            *slot,
            "subtract_i32",
            error
        );

        if (kernel == nullptr) {
            return KernelCreationFailed;
        }

        // ----------------------------------------
        // 10. Передаємо аргументи ядру.
        // ----------------------------------------

        const cl_uint aIsScalar = 0;
        const cl_uint bIsScalar = 0;

        const cl_uint workItemCount =
            static_cast<cl_uint>(count);

        vector<KernelArgument> arguments = {

            { sizeof(cl_mem), &resources.inputA },
            { sizeof(cl_uint), &aIsScalar },

            { sizeof(cl_mem), &resources.inputB },
            { sizeof(cl_uint), &bIsScalar },

            { sizeof(cl_mem), &resources.output },
            { sizeof(cl_uint), &workItemCount }
        };

        int status = SetKernelArguments(
            kernel,
            arguments,
            error
        );

        if (status != Success) {
            return status;
        }

        // ----------------------------------------
        // 11. Виконуємо GPU kernel.
        // ----------------------------------------

        const size_t globalSize = count;

        cl_int openCLStatus = clEnqueueNDRangeKernel(
            resources.queue,
            kernel,
            1,
            nullptr,
            &globalSize,
            nullptr,
            0,
            nullptr,
            nullptr
        );

        if (openCLStatus != CL_SUCCESS) {

            SetOpenCLError(
                error,
                "Failed to enqueue mapped-buffer test kernel.",
                openCLStatus
            );

            return KernelEnqueueFailed;
        }

        resources.pendingCommands = true;

        // ----------------------------------------
        // 12. Отримуємо результат через mapping.
        // ----------------------------------------

        if (!mapBuffer(
            resources.output,
            CL_MAP_READ,
            resources.mappedOutput,
            "output"
        )) {
            return BufferReadFailed;
        }

        const auto* actual =
            static_cast<const int32_t*>(
                resources.mappedOutput
            );

        // ----------------------------------------
        // 13. Перевіряємо результат.
        // ----------------------------------------

        for (size_t i = 0; i < count; ++i) {

            if (actual[i] != expected[i]) {

                error =
                    "Mapped-buffer test failed at index " +
                    to_string(i) +
                    ". Expected " +
                    to_string(expected[i]) +
                    ", got " +
                    to_string(actual[i]) +
                    ".";

                return InvalidResult;
            }
        }

        // ----------------------------------------
        // 14. Знімаємо mapping результату.
        // ----------------------------------------

        if (!unmapBuffer(
            resources.output,
            resources.mappedOutput,
            "output"
        )) {
            return InternalError;
        }

        // Очікуємо завершення всіх операцій перед
        // звільненням тимчасових OpenCL-буферів.

        openCLStatus = clFinish(resources.queue);

        if (openCLStatus != CL_SUCCESS) {

            SetOpenCLError(
                error,
                "Failed to finish mapped-buffer test queue.",
                openCLStatus
            );

            return InternalError;
        }

        resources.pendingCommands = false;

        return Success;
    }
    catch (const exception& e) {

        error = e.what();
        return InternalError;
    }
    catch (...) {

        error = "Unknown mapped-buffer test error.";
        return InternalError;
    }
}
