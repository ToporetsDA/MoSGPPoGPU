// #include "openclSession.h"

// #include <algorithm>
// #include <limits>
// #include <new>


// namespace {

// void SetOpenCLError(
//     std::string& error,
//     const std::string& message,
//     cl_int status
// ) {
//     error = message + " OpenCL error: " + std::to_string(status);
// }

// }


// // Деструктор сесії.
// OpenCLSession::~OpenCLSession() {

//     {
//         std::unique_lock<std::mutex> lock(slotsMutex_);

//         shuttingDown_ = true;

//         slotsAvailable_.notify_all();

//         // Очікуємо завершення всіх активних виконань.
//         slotsAvailable_.wait(lock, [this]() {
//             return std::all_of(
//                 slots_.begin(),
//                 slots_.end(),
//                 [](const std::unique_ptr<ExecutionSlot>& slot) {
//                     return !slot->busy;
//                 }
//             );
//         });
//     }

//     ReleaseResources();
// }


// // Пошук першого доступного OpenCL GPU.
// int OpenCLSession::FindGPU(std::string& error) {

//     cl_uint platformCount = 0;

//     cl_int status = clGetPlatformIDs(
//         0,
//         nullptr,
//         &platformCount
//     );

//     if (status != CL_SUCCESS) {
//         SetOpenCLError(
//             error,
//             "Failed to get OpenCL platform count.",
//             status
//         );

//         return NoOpenCLPlatform;
//     }

//     if (platformCount == 0) {
//         error = "No OpenCL platforms found.";
//         return NoOpenCLPlatform;
//     }


//     std::vector<cl_platform_id> platforms(platformCount);

//     status = clGetPlatformIDs(
//         platformCount,
//         platforms.data(),
//         nullptr
//     );

//     if (status != CL_SUCCESS) {
//         SetOpenCLError(
//             error,
//             "Failed to get OpenCL platforms.",
//             status
//         );

//         return NoOpenCLPlatform;
//     }


//     for (cl_platform_id platform : platforms) {

//         cl_uint deviceCount = 0;

//         status = clGetDeviceIDs(
//             platform,
//             CL_DEVICE_TYPE_GPU,
//             0,
//             nullptr,
//             &deviceCount
//         );

//         if (status == CL_DEVICE_NOT_FOUND || deviceCount == 0) {
//             continue;
//         }

//         if (status != CL_SUCCESS) {
//             continue;
//         }


//         std::vector<cl_device_id> devices(deviceCount);

//         status = clGetDeviceIDs(
//             platform,
//             CL_DEVICE_TYPE_GPU,
//             deviceCount,
//             devices.data(),
//             nullptr
//         );

//         if (status != CL_SUCCESS) {
//             continue;
//         }


//         if (!devices.empty()) {
//             device_ = devices.front();
//             return Success;
//         }
//     }


//     error = "No OpenCL GPU device found.";

//     return NoGPUFound;
// }


// // Створення окремого execution slot.
// int OpenCLSession::CreateExecutionSlot(
//     ExecutionSlot& slot,
//     std::string& error
// ) {

//     cl_int status = CL_SUCCESS;


//     slot.queue = clCreateCommandQueue(
//         context_,
//         device_,
//         0,
//         &status
//     );

//     if (status != CL_SUCCESS || slot.queue == nullptr) {

//         SetOpenCLError(
//             error,
//             "Failed to create OpenCL command queue.",
//             status
//         );

//         return CommandQueueCreationFailed;
//     }


//     slot.kernel = clCreateKernel(
//         program_,
//         "add_arrays",
//         &status
//     );

//     if (status != CL_SUCCESS || slot.kernel == nullptr) {

//         SetOpenCLError(
//             error,
//             "Failed to create OpenCL kernel.",
//             status
//         );

//         return KernelCreationFailed;
//     }


//     return Success;
// }


// // Ініціалізація сесії.
// int OpenCLSession::Initialize(
//     const std::string& kernelSource,
//     std::string& error,
//     size_t slotCount
// ) {

//     error.clear();


//     if (initialized_) {
//         error = "OpenCL session is already initialized.";
//         return AlreadyInitialized;
//     }

//     if (kernelSource.empty()) {
//         error = "OpenCL kernel source is empty.";
//         return InvalidKernelSource;
//     }

//     if (slotCount == 0) {
//         error = "Execution slot count must be greater than zero.";
//         return InvalidSlotCount;
//     }


//     // 1. Знаходимо GPU.

//     int result = FindGPU(error);

//     if (result != Success) {
//         return result;
//     }


//     // 2. Створюємо контекст.

//     cl_int status = CL_SUCCESS;

//     context_ = clCreateContext(
//         nullptr,
//         1,
//         &device_,
//         nullptr,
//         nullptr,
//         &status
//     );

//     if (status != CL_SUCCESS || context_ == nullptr) {

//         SetOpenCLError(
//             error,
//             "Failed to create OpenCL context.",
//             status
//         );

//         return ContextCreationFailed;
//     }


//     // 3. Створюємо OpenCL-програму.

//     const char* source = kernelSource.c_str();
//     const size_t sourceLength = kernelSource.size();

//     program_ = clCreateProgramWithSource(
//         context_,
//         1,
//         &source,
//         &sourceLength,
//         &status
//     );

//     if (status != CL_SUCCESS || program_ == nullptr) {

//         SetOpenCLError(
//             error,
//             "Failed to create OpenCL program.",
//             status
//         );

//         ReleaseResources();

//         return ProgramCreationFailed;
//     }


//     // 4. Компілюємо OpenCL-програму.

//     status = clBuildProgram(
//         program_,
//         1,
//         &device_,
//         "-cl-std=CL1.2",
//         nullptr,
//         nullptr
//     );

//     if (status != CL_SUCCESS) {

//         size_t logSize = 0;

//         clGetProgramBuildInfo(
//             program_,
//             device_,
//             CL_PROGRAM_BUILD_LOG,
//             0,
//             nullptr,
//             &logSize
//         );

//         std::vector<char> buildLog(logSize + 1, '\0');

//         if (logSize > 0) {
//             clGetProgramBuildInfo(
//                 program_,
//                 device_,
//                 CL_PROGRAM_BUILD_LOG,
//                 logSize,
//                 buildLog.data(),
//                 nullptr
//             );
//         }

//         SetOpenCLError(
//             error,
//             "OpenCL kernel compilation failed.",
//             status
//         );

//         error += "\n" + std::string(buildLog.data());

//         ReleaseResources();

//         return ProgramBuildFailed;
//     }


//     // 5. Створюємо execution slots.

//     slots_.reserve(slotCount);

//     for (size_t i = 0; i < slotCount; i++) {

//         auto slot = std::make_unique<ExecutionSlot>();

//         result = CreateExecutionSlot(*slot, error);

//         if (result != Success) {

//             ReleaseSlotResources(*slot);
//             ReleaseResources();

//             return result;
//         }

//         slots_.push_back(std::move(slot));
//     }


//     initialized_ = true;

//     return Success;
// }


// // Звільнення буферів конкретного слота.
// void OpenCLSession::ReleaseSlotBuffers(ExecutionSlot& slot) {

//     if (slot.bufferResult != nullptr) {
//         clReleaseMemObject(slot.bufferResult);
//         slot.bufferResult = nullptr;
//     }

//     if (slot.bufferB != nullptr) {
//         clReleaseMemObject(slot.bufferB);
//         slot.bufferB = nullptr;
//     }

//     if (slot.bufferA != nullptr) {
//         clReleaseMemObject(slot.bufferA);
//         slot.bufferA = nullptr;
//     }

//     slot.capacityElements = 0;
// }


// // Звільнення всіх ресурсів конкретного слота.
// void OpenCLSession::ReleaseSlotResources(ExecutionSlot& slot) {

//     ReleaseSlotBuffers(slot);

//     if (slot.kernel != nullptr) {
//         clReleaseKernel(slot.kernel);
//         slot.kernel = nullptr;
//     }

//     if (slot.queue != nullptr) {
//         clReleaseCommandQueue(slot.queue);
//         slot.queue = nullptr;
//     }
// }


// // Звільнення ресурсів усієї сесії.
// void OpenCLSession::ReleaseResources() {

//     for (auto& slot : slots_) {
//         ReleaseSlotResources(*slot);
//     }

//     slots_.clear();


//     if (program_ != nullptr) {
//         clReleaseProgram(program_);
//         program_ = nullptr;
//     }

//     if (context_ != nullptr) {
//         clReleaseContext(context_);
//         context_ = nullptr;
//     }

//     device_ = nullptr;

//     initialized_ = false;
// }


// // Перевірка та за потреби збільшення буферів execution slot.
// int OpenCLSession::EnsureBuffers(
//     ExecutionSlot& slot,
//     size_t count,
//     std::string& error
// ) {

//     if (count <= slot.capacityElements) {
//         return Success;
//     }


//     const size_t maxElements =
//         std::numeric_limits<size_t>::max() / sizeof(cl_int);

//     if (count > maxElements) {
//         error = "Input array is too large.";
//         return InputTooLarge;
//     }


//     // Збільшуємо місткість поступово, щоб уникнути
//     // частого перевиділення буферів при зростанні наборів.

//     size_t newCapacity = count;

//     if (
//         slot.capacityElements > 0 &&
//         slot.capacityElements <= maxElements / 2
//     ) {
//         newCapacity = std::max(
//             count,
//             slot.capacityElements * 2
//         );
//     }


//     const size_t bytes = newCapacity * sizeof(cl_int);

//     cl_int status = CL_SUCCESS;

//     cl_mem newBufferA = clCreateBuffer(
//         context_,
//         CL_MEM_READ_ONLY,
//         bytes,
//         nullptr,
//         &status
//     );

//     if (status != CL_SUCCESS || newBufferA == nullptr) {

//         SetOpenCLError(
//             error,
//             "Failed to create input buffer A.",
//             status
//         );

//         return BufferACreationFailed;
//     }


//     cl_mem newBufferB = clCreateBuffer(
//         context_,
//         CL_MEM_READ_ONLY,
//         bytes,
//         nullptr,
//         &status
//     );

//     if (status != CL_SUCCESS || newBufferB == nullptr) {

//         SetOpenCLError(
//             error,
//             "Failed to create input buffer B.",
//             status
//         );

//         clReleaseMemObject(newBufferA);

//         return BufferBCreationFailed;
//     }


//     cl_mem newBufferResult = clCreateBuffer(
//         context_,
//         CL_MEM_WRITE_ONLY,
//         bytes,
//         nullptr,
//         &status
//     );

//     if (status != CL_SUCCESS || newBufferResult == nullptr) {

//         SetOpenCLError(
//             error,
//             "Failed to create output buffer.",
//             status
//         );

//         clReleaseMemObject(newBufferA);
//         clReleaseMemObject(newBufferB);

//         return BufferResultCreationFailed;
//     }


//     // Нові буфери створені успішно.
//     // Тепер можна замінити старі.

//     ReleaseSlotBuffers(slot);

//     slot.bufferA = newBufferA;
//     slot.bufferB = newBufferB;
//     slot.bufferResult = newBufferResult;

//     slot.capacityElements = newCapacity;


//     return Success;
// }


// // Отримання вільного execution slot.
// OpenCLSession::ExecutionSlot* OpenCLSession::AcquireSlot() {

//     std::unique_lock<std::mutex> lock(slotsMutex_);

//     slotsAvailable_.wait(lock, [this]() {

//         if (shuttingDown_) {
//             return true;
//         }

//         return std::any_of(
//             slots_.begin(),
//             slots_.end(),
//             [](const std::unique_ptr<ExecutionSlot>& slot) {
//                 return !slot->busy;
//             }
//         );
//     });


//     if (shuttingDown_) {
//         return nullptr;
//     }


//     for (auto& slot : slots_) {

//         if (!slot->busy) {
//             slot->busy = true;
//             return slot.get();
//         }
//     }


//     return nullptr;
// }


// // Повернення execution slot до пулу.
// void OpenCLSession::ReleaseSlot(ExecutionSlot* slot) {

//     if (slot == nullptr) {
//         return;
//     }

//     {
//         std::lock_guard<std::mutex> lock(slotsMutex_);
//         slot->busy = false;
//     }

//     slotsAvailable_.notify_one();
// }


// // Виконання додавання масивів.
// int OpenCLSession::AddArrays(
//     const std::vector<int32_t>& inputA,
//     const std::vector<int32_t>& inputB,
//     std::vector<int32_t>& output,
//     std::string& error
// ) {

//     error.clear();


//     if (!initialized_) {
//         error = "OpenCL session is not initialized.";
//         return SessionNotInitialized;
//     }

//     if (inputA.size() != inputB.size()) {
//         error = "Input arrays have different lengths.";
//         return InvalidInput;
//     }

//     if (inputA.empty()) {
//         output.clear();
//         return Success;
//     }


//     const size_t count = inputA.size();

//     if (count > std::numeric_limits<cl_uint>::max()) {
//         error = "Input array is too large for this kernel.";
//         return InputTooLarge;
//     }


//     // Отримуємо вільний слот.
//     ExecutionSlot* slot = AcquireSlot();

//     if (slot == nullptr) {
//         error = "No available OpenCL execution slot.";
//         return SessionNotInitialized;
//     }


//     // Автоматичне повернення слота незалежно від результату.
//     auto releaseSlot = [this](ExecutionSlot* current) {
//         ReleaseSlot(current);
//     };

//     std::unique_ptr<
//         ExecutionSlot,
//         decltype(releaseSlot)
//     > slotGuard(slot, releaseSlot);


//     // 1. Перевіряємо місткість буферів.

//     int result = EnsureBuffers(
//         *slot,
//         count,
//         error
//     );

//     if (result != Success) {
//         return result;
//     }


//     const size_t bytes = count * sizeof(cl_int);


//     // 2. Копіюємо вхідні дані до GPU.

//     cl_int status = clEnqueueWriteBuffer(
//         slot->queue,
//         slot->bufferA,
//         CL_TRUE,
//         0,
//         bytes,
//         inputA.data(),
//         0,
//         nullptr,
//         nullptr
//     );

//     if (status != CL_SUCCESS) {

//         SetOpenCLError(
//             error,
//             "Failed to write input buffer A.",
//             status
//         );

//         return BufferAWriteFailed;
//     }


//     status = clEnqueueWriteBuffer(
//         slot->queue,
//         slot->bufferB,
//         CL_TRUE,
//         0,
//         bytes,
//         inputB.data(),
//         0,
//         nullptr,
//         nullptr
//     );

//     if (status != CL_SUCCESS) {

//         SetOpenCLError(
//             error,
//             "Failed to write input buffer B.",
//             status
//         );

//         return BufferBWriteFailed;
//     }


//     // 3. Передаємо аргументи ядру.

//     const cl_uint kernelCount = static_cast<cl_uint>(count);


//     status = clSetKernelArg(
//         slot->kernel,
//         0,
//         sizeof(cl_mem),
//         &slot->bufferA
//     );

//     if (status != CL_SUCCESS) {

//         SetOpenCLError(error, "Failed to set kernel argument 0.", status);
//         return KernelArgument0Failed;
//     }


//     status = clSetKernelArg(
//         slot->kernel,
//         1,
//         sizeof(cl_mem),
//         &slot->bufferB
//     );

//     if (status != CL_SUCCESS) {

//         SetOpenCLError(error, "Failed to set kernel argument 1.", status);
//         return KernelArgument1Failed;
//     }


//     status = clSetKernelArg(
//         slot->kernel,
//         2,
//         sizeof(cl_mem),
//         &slot->bufferResult
//     );

//     if (status != CL_SUCCESS) {

//         SetOpenCLError(error, "Failed to set kernel argument 2.", status);
//         return KernelArgument2Failed;
//     }


//     status = clSetKernelArg(
//         slot->kernel,
//         3,
//         sizeof(cl_uint),
//         &kernelCount
//     );

//     if (status != CL_SUCCESS) {

//         SetOpenCLError(error, "Failed to set kernel argument 3.", status);
//         return KernelArgument3Failed;
//     }


//     // 4. Виділяємо місце для результату.

//     try {
//         output.resize(count);
//     }
//     catch (...) {
//         error = "Failed to allocate output array.";
//         return OutputAllocationFailed;
//     }


//     // 5. Запускаємо обчислювальне ядро.

//     const size_t globalSize = count;

//     status = clEnqueueNDRangeKernel(
//         slot->queue,
//         slot->kernel,
//         1,
//         nullptr,
//         &globalSize,
//         nullptr,
//         0,
//         nullptr,
//         nullptr
//     );

//     if (status != CL_SUCCESS) {

//         SetOpenCLError(
//             error,
//             "Failed to enqueue OpenCL kernel.",
//             status
//         );

//         return KernelEnqueueFailed;
//     }


//     // 6. Отримуємо результат.

//     status = clEnqueueReadBuffer(
//         slot->queue,
//         slot->bufferResult,
//         CL_TRUE,
//         0,
//         bytes,
//         output.data(),
//         0,
//         nullptr,
//         nullptr
//     );

//     if (status != CL_SUCCESS) {

//         SetOpenCLError(
//             error,
//             "Failed to read OpenCL result.",
//             status
//         );

//         return ResultReadFailed;
//     }


//     return Success;
// }