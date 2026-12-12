
#include <napi.h>
#include <CL/cl.h>

// #include <cstdint>
#include <string>
#include <vector>

using namespace std;
using namespace Napi;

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

    return exports;
}

NODE_API_MODULE(gpu_native, Init)
