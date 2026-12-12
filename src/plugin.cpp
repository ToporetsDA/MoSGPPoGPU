#include "plugin.h"

class AddArraysOpenCLWorker : public AsyncWorker {
public:
    AddArraysOpenCLWorker(
        const Function& callback,
        vector<int32_t> inputA,
        vector<int32_t> inputB,
        string kernelSource
    )
        : AsyncWorker(callback),
          inputA(move(inputA)),
          inputB(move(inputB)),
          kernelSource(move(kernelSource)) {}

    // Виконується в окремому потоці.
    void Execute() override {
        if (!RunOpenCLAddArrays(
            inputA,
            inputB,
            kernelSource,
            output,
            error
        )) {
            SetError(error);
        }
    }

    // Виконується в основному потоці Node.js.
    void OnOK() override {
        HandleScope scope(Env());

        Int32Array result = Int32Array::New(
            Env(),
            output.size()
        );

        copy(
            output.begin(),
            output.end(),
            result.Data()
        );

        Callback().Call({
            Env().Null(),
            result
        });
    }

    void OnError(const Error& error) override {
        HandleScope scope(Env());

        Callback().Call({
            error.Value(),
            Env().Undefined()
        });
    }

private:
    vector<int32_t> inputA;
    vector<int32_t> inputB;
    vector<int32_t> output;

    string kernelSource;
    string error;
};


Value AddArraysOpenCL(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() != 4 ||
        !info[0].IsTypedArray() ||
        !info[1].IsTypedArray() ||
        !info[2].IsString() ||
        !info[3].IsFunction()) {

        TypeError::New(
            env,
            "Expected Int32Array, Int32Array, kernel source and callback."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    auto first = info[0].As<Int32Array>();
    auto second = info[1].As<Int32Array>();

    if (first.ElementLength() != second.ElementLength()) {
        RangeError::New(
            env,
            "Input arrays must have equal lengths."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    if (first.ElementLength() > numeric_limits<cl_uint>::max()) {
        RangeError::New(
            env,
            "Input arrays are too large."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    vector<int32_t> inputA(first.ElementLength());
    vector<int32_t> inputB(second.ElementLength());

    if (!inputA.empty()) {
        copy_n(
            first.Data(),
            inputA.size(),
            inputA.begin()
        );

        copy_n(
            second.Data(),
            inputB.size(),
            inputB.begin()
        );
    }

    string kernelSource =
        info[2].As<String>().Utf8Value();

    if (kernelSource.empty()) {
        TypeError::New(
            env,
            "OpenCL kernel source is empty."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    Function callback = info[3].As<Function>();

    auto* worker = new AddArraysOpenCLWorker(
        callback,
        move(inputA),
        move(inputB),
        move(kernelSource)
    );

    worker->Queue();

    return env.Undefined();
}

bool RunOpenCLAddArrays(
    const vector<int32_t>& inputA,
    const vector<int32_t>& inputB,
    const string& kernelSource,
    vector<int32_t>& output,
    string& error
) {
    if (inputA.size() != inputB.size()) {
        error = "Input arrays have different lengths.";
        return false;
    }

    if (inputA.empty()) {
        output.clear();
        return true;
    }

    const size_t count = inputA.size();

    if (count > numeric_limits<cl_uint>::max()) {
        error = "Input array is too large for this kernel.";
        return false;
    }

    // 1. Знаходимо Intel GPU.

    cl_uint platformCount = 0;

    cl_int status = clGetPlatformIDs(
        0,
        nullptr,
        &platformCount
    );

    if (status != CL_SUCCESS || platformCount == 0) {
        error = "No OpenCL platforms found.";
        return false;
    }

    vector<cl_platform_id> platforms(platformCount);

    status = clGetPlatformIDs(
        platformCount,
        platforms.data(),
        nullptr
    );

    if (status != CL_SUCCESS) {
        error = "Failed to get OpenCL platforms.";
        return false;
    }

    cl_device_id device = nullptr;

    // get devices info
    for (cl_platform_id platform : platforms) {
        cl_uint deviceCount = 0;

        status = clGetDeviceIDs(
            platform,
            CL_DEVICE_TYPE_GPU,
            0,
            nullptr,
            &deviceCount
        );

        if (status != CL_SUCCESS || deviceCount == 0) {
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

        for (cl_device_id candidate : devices) {
            string vendor = GetDeviceInfo(
                candidate,
                CL_DEVICE_VENDOR
            );

            if (vendor.find("Intel") != string::npos) {
                device = candidate;
                break;
            }
        }

        if (device != nullptr) {
            break;
        }
    }

    if (device == nullptr) {
        error = "Intel GPU was not found.";
        return false;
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

    auto fail = [&](const string& message, cl_int code) {
        error = message + " OpenCL error: " + to_string(code);
        releaseResources();
        return false;
    };

    context = clCreateContext(
        nullptr,
        1,
        &device,
        nullptr,
        nullptr,
        &status
    );

    if (status != CL_SUCCESS || context == nullptr) {
        return fail("Failed to create OpenCL context.", status);
    }

    queue = clCreateCommandQueue(
        context,
        device,
        0,
        &status
    );

    if (status != CL_SUCCESS || queue == nullptr) {
        return fail("Failed to create command queue.", status);
    }

    // 3. Створюємо та компілюємо OpenCL-програму.

    const char* source = kernelSource.c_str();
    const size_t sourceLength = kernelSource.size();

    program = clCreateProgramWithSource(
        context,
        1,
        &source,
        &sourceLength,
        &status
    );

    if (status != CL_SUCCESS || program == nullptr) {
        return fail("Failed to create OpenCL program.", status);
    }

    status = clBuildProgram(
        program,
        1,
        &device,
        "-cl-std=CL1.2",
        nullptr,
        nullptr
    );

    if (status != CL_SUCCESS) {
        size_t logSize = 0;

        clGetProgramBuildInfo(
            program,
            device,
            CL_PROGRAM_BUILD_LOG,
            0,
            nullptr,
            &logSize
        );

        vector<char> buildLog(logSize + 1, '\0');

        if (logSize > 0) {
            clGetProgramBuildInfo(
                program,
                device,
                CL_PROGRAM_BUILD_LOG,
                logSize,
                buildLog.data(),
                nullptr
            );
        }

        string message =
            "OpenCL kernel compilation failed:\n" +
            string(buildLog.data());

        releaseResources();
        error = message;

        return false;
    }

    kernel = clCreateKernel(
        program,
        "add_arrays",
        &status
    );

    if (status != CL_SUCCESS || kernel == nullptr) {
        return fail("Failed to create OpenCL kernel.", status);
    }

    // 4. Створюємо буфери та передаємо вхідні дані.

    const size_t bytes = count * sizeof(cl_int);

    bufferA = clCreateBuffer(
        context,
        CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
        bytes,
        const_cast<int32_t*>(inputA.data()),
        &status
    );

    if (status != CL_SUCCESS || bufferA == nullptr) {
        return fail("Failed to create input buffer A.", status);
    }

    bufferB = clCreateBuffer(
        context,
        CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
        bytes,
        const_cast<int32_t*>(inputB.data()),
        &status
    );

    if (status != CL_SUCCESS || bufferB == nullptr) {
        return fail("Failed to create input buffer B.", status);
    }

    bufferResult = clCreateBuffer(
        context,
        CL_MEM_WRITE_ONLY,
        bytes,
        nullptr,
        &status
    );

    if (status != CL_SUCCESS || bufferResult == nullptr) {
        return fail("Failed to create output buffer.", status);
    }

    // 5. Передаємо аргументи обчислювальному ядру.

    const cl_uint kernelCount = static_cast<cl_uint>(count);

    status = clSetKernelArg(
        kernel,
        0,
        sizeof(cl_mem),
        &bufferA
    );

    if (status != CL_SUCCESS) {
        return fail("Failed to set kernel argument 0.", status);
    }

    status = clSetKernelArg(
        kernel,
        1,
        sizeof(cl_mem),
        &bufferB
    );

    if (status != CL_SUCCESS) {
        return fail("Failed to set kernel argument 1.", status);
    }

    status = clSetKernelArg(
        kernel,
        2,
        sizeof(cl_mem),
        &bufferResult
    );

    if (status != CL_SUCCESS) {
        return fail("Failed to set kernel argument 2.", status);
    }

    status = clSetKernelArg(
        kernel,
        3,
        sizeof(cl_uint),
        &kernelCount
    );

    if (status != CL_SUCCESS) {
        return fail("Failed to set kernel argument 3.", status);
    }

    // 6. Запускаємо обчислювальне ядро на GPU.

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
        return fail("Failed to enqueue OpenCL kernel.", status);
    }

    // 7. Отримуємо результат обчислень.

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
        return fail("Failed to read OpenCL result.", status);
    }

    releaseResources();

    return true;
}

// Отримання текстової характеристики OpenCL-платформи.
string GetPlatformInfo(
    cl_platform_id platform,
    cl_platform_info parameter
) {
    size_t size = 0;

    cl_int status = clGetPlatformInfo(
        platform,
        parameter,
        0,
        nullptr,
        &size
    );

    if (status != CL_SUCCESS || size == 0) {
        return {};
    }

    vector<char> buffer(size);

    status = clGetPlatformInfo(
        platform,
        parameter,
        size,
        buffer.data(),
        nullptr
    );

    if (status != CL_SUCCESS) {
        return {};
    }

    return string(buffer.data());
}

// Отримання текстової характеристики GPU-пристрою.
string GetDeviceInfo(
    cl_device_id device,
    cl_device_info parameter
) {
    size_t size = 0;

    cl_int status = clGetDeviceInfo(
        device,
        parameter,
        0,
        nullptr,
        &size
    );

    if (status != CL_SUCCESS || size == 0) {
        return {};
    }

    vector<char> buffer(size);

    status = clGetDeviceInfo(
        device,
        parameter,
        size,
        buffer.data(),
        nullptr
    );

    if (status != CL_SUCCESS) {
        return {};
    }

    return string(buffer.data());
}

// Отримання списку OpenCL-платформ та GPU-пристроїв.
Value GetOpenCLDevices(const CallbackInfo& info) {
    Env env = info.Env();

    cl_uint platformCount = 0;

    cl_int status = clGetPlatformIDs(
        0,
        nullptr,
        &platformCount
    );

    Object result = Object::New(env);
    Array platforms = Array::New(env);

    if (status != CL_SUCCESS || platformCount == 0) {
        result.Set("platforms", platforms);
        result.Set("status", Number::New(env, status));

        return result;
    }

    vector<cl_platform_id> platformIDs(platformCount);

    status = clGetPlatformIDs(
        platformCount,
        platformIDs.data(),
        nullptr
    );

    if (status != CL_SUCCESS) {
        Error::New(
            env,
            "Failed to get OpenCL platforms."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    for (cl_platform_id platform : platformIDs) {
        Object platformInfo = Object::New(env);

        platformInfo.Set(
            "name",
            GetPlatformInfo(platform, CL_PLATFORM_NAME)
        );

        platformInfo.Set(
            "vendor",
            GetPlatformInfo(platform, CL_PLATFORM_VENDOR)
        );

        platformInfo.Set(
            "version",
            GetPlatformInfo(platform, CL_PLATFORM_VERSION)
        );

        cl_uint deviceCount = 0;

        status = clGetDeviceIDs(
            platform,
            CL_DEVICE_TYPE_GPU,
            0,
            nullptr,
            &deviceCount
        );

        Array devices = Array::New(env);

        if (status == CL_SUCCESS && deviceCount > 0) {
            vector<cl_device_id> deviceIDs(deviceCount);

            status = clGetDeviceIDs(
                platform,
                CL_DEVICE_TYPE_GPU,
                deviceCount,
                deviceIDs.data(),
                nullptr
            );

            if (status != CL_SUCCESS) {
                Error::New(
                    env,
                    "Failed to get OpenCL GPU devices."
                ).ThrowAsJavaScriptException();

                return env.Null();
            }

            for (cl_device_id device : deviceIDs) {
                Object deviceInfo = Object::New(env);

                deviceInfo.Set(
                    "name",
                    GetDeviceInfo(device, CL_DEVICE_NAME)
                );

                deviceInfo.Set(
                    "vendor",
                    GetDeviceInfo(device, CL_DEVICE_VENDOR)
                );

                deviceInfo.Set(
                    "driverVersion",
                    GetDeviceInfo(device, CL_DRIVER_VERSION)
                );

                deviceInfo.Set(
                    "deviceVersion",
                    GetDeviceInfo(device, CL_DEVICE_VERSION)
                );

                deviceInfo.Set(
                    "openclCVersion",
                    GetDeviceInfo(device, CL_DEVICE_OPENCL_C_VERSION)
                );

                cl_uint computeUnits = 0;

                clGetDeviceInfo(
                    device,
                    CL_DEVICE_MAX_COMPUTE_UNITS,
                    sizeof(computeUnits),
                    &computeUnits,
                    nullptr
                );

                deviceInfo.Set(
                    "computeUnits",
                    Number::New(env, computeUnits)
                );

                cl_ulong globalMemory = 0;

                clGetDeviceInfo(
                    device,
                    CL_DEVICE_GLOBAL_MEM_SIZE,
                    sizeof(globalMemory),
                    &globalMemory,
                    nullptr
                );

                deviceInfo.Set(
                    "globalMemoryBytes",
                    Number::New(
                        env,
                        static_cast<double>(globalMemory)
                    )
                );

                devices.Set(
                    devices.Length(),
                    deviceInfo
                );
            }
        }

        platformInfo.Set("devices", devices);

        platforms.Set(
            platforms.Length(),
            platformInfo
        );
    }

    result.Set("platforms", platforms);
    result.Set("status", Number::New(env, CL_SUCCESS));

    return result;
}

// Тимчасова CPU-реалізація для перевірки передачі даних.
Value AddArrays(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() != 2 ||
        !info[0].IsTypedArray() ||
        !info[1].IsTypedArray()) {

        TypeError::New(
            env,
            "Expected two Int32Array arguments."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    auto a = info[0].As<TypedArray>();
    auto b = info[1].As<TypedArray>();

    if (a.TypedArrayType() != napi_int32_array ||
        b.TypedArrayType() != napi_int32_array) {

        TypeError::New(
            env,
            "Both arguments must be Int32Array."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    auto first = info[0].As<Int32Array>();
    auto second = info[1].As<Int32Array>();

    if (first.ElementLength() != second.ElementLength()) {
        RangeError::New(
            env,
            "Input arrays must have equal lengths."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    size_t count = first.ElementLength();

    Int32Array output =
        Int32Array::New(env, count);

    for (size_t i = 0; i < count; ++i) {
        output[i] = first[i] + second[i];
    }

    return output;
}

// Реєстрація функцій плагіна.
Object Init(Env env, Object exports) {
    exports.Set(
        "addArrays",
        Function::New(env, AddArrays)
    );

    exports.Set(
        "getOpenCLDevices",
        Function::New(env, GetOpenCLDevices)
    );

    exports.Set(
        "addArraysOpenCL",
        Function::New(env, AddArraysOpenCL)
    );

    return exports;
}

NODE_API_MODULE(gpu_native, Init)
