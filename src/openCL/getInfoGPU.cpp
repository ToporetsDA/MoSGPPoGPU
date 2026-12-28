#include "getInfoGPU.h"

#include <CL/cl.h>
#include <CL/cl_ext.h>

#include <string>
#include <vector>

using namespace std;

// Intel Unified Shared Memory.
// Резервні значення на випадок, якщо SDK не містить
// відповідних визначень у cl_ext.h.

#ifndef CL_DEVICE_SHARED_SYSTEM_MEM_CAPABILITIES_INTEL
#define CL_DEVICE_SHARED_SYSTEM_MEM_CAPABILITIES_INTEL 0x4194
#endif

#ifndef CL_UNIFIED_SHARED_MEMORY_ACCESS_INTEL
#define CL_UNIFIED_SHARED_MEMORY_ACCESS_INTEL (1 << 0)
#endif

#ifndef CL_UNIFIED_SHARED_MEMORY_ATOMIC_ACCESS_INTEL
#define CL_UNIFIED_SHARED_MEMORY_ATOMIC_ACCESS_INTEL (1 << 1)
#endif

#ifndef CL_UNIFIED_SHARED_MEMORY_CONCURRENT_ACCESS_INTEL
#define CL_UNIFIED_SHARED_MEMORY_CONCURRENT_ACCESS_INTEL (1 << 2)
#endif

#ifndef CL_UNIFIED_SHARED_MEMORY_CONCURRENT_ATOMIC_ACCESS_INTEL
#define CL_UNIFIED_SHARED_MEMORY_CONCURRENT_ATOMIC_ACCESS_INTEL (1 << 3)
#endif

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

// Перевірка наявності конкретного OpenCL-розширення.

bool HasExtension(
    const string& extensions,
    const string& extension
) {
    size_t position = 0;

    while (position < extensions.size()) {

        const size_t end = extensions.find(' ', position);
        const size_t length = (end == string::npos)
                ? extensions.size() - position
                : end - position;

        if (
            extensions.compare(
                position,
                length,
                extension
            ) == 0
        ) {
            return true;
        }
        if (end == string::npos) {
            break;
        }
        position = end + 1;
    }
    return false;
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

                // ========================================
                // Shared Virtual Memory (OpenCL 2.0+)
                // ========================================

                Object svmInfo = Object::New(env);

                cl_device_svm_capabilities svmCapabilities = 0;

                const cl_int svmStatus = clGetDeviceInfo(
                    device,
                    CL_DEVICE_SVM_CAPABILITIES,
                    sizeof(svmCapabilities),
                    &svmCapabilities,
                    nullptr
                );

                const bool svmQuerySucceeded = svmStatus == CL_SUCCESS;

                svmInfo.Set(
                    "querySucceeded",
                    Boolean::New(env, svmQuerySucceeded)
                );
                svmInfo.Set(
                    "queryStatus",
                    Number::New(env, svmStatus)
                );
                svmInfo.Set(
                    "capabilitiesMask",
                    Number::New(
                        env,
                        static_cast<double>(svmCapabilities)
                    )
                );
                svmInfo.Set(
                    "coarseGrainBuffer",
                    Boolean::New(
                        env,
                        svmQuerySucceeded &&
                        (svmCapabilities & CL_DEVICE_SVM_COARSE_GRAIN_BUFFER)
                    )
                );
                svmInfo.Set(
                    "fineGrainBuffer",
                    Boolean::New(
                        env,
                        svmQuerySucceeded &&
                        (svmCapabilities & CL_DEVICE_SVM_FINE_GRAIN_BUFFER)
                    )
                );
                svmInfo.Set(
                    "fineGrainSystem",
                    Boolean::New(
                        env,
                        svmQuerySucceeded &&
                        (svmCapabilities & CL_DEVICE_SVM_FINE_GRAIN_SYSTEM)
                    )
                );
                svmInfo.Set(
                    "atomics",
                    Boolean::New(
                        env,
                        svmQuerySucceeded &&
                        (svmCapabilities & CL_DEVICE_SVM_ATOMICS)
                    )
                );

                deviceInfo.Set("svm", svmInfo);

                // ========================================
                // Intel Unified Shared Memory
                // ========================================

                Object usmInfo = Object::New(env);

                const string extensions = GetDeviceInfo(
                    device,
                    CL_DEVICE_EXTENSIONS
                );

                const bool hasIntelUsm = HasExtension(
                    extensions,
                    "cl_intel_unified_shared_memory"
                );

                usmInfo.Set(
                    "extensionSupported",
                    Boolean::New(env, hasIntelUsm)
                );

                cl_bitfield sharedSystemCapabilities = 0;

                cl_int usmStatus = CL_INVALID_VALUE;

                if (hasIntelUsm) {

                    usmStatus = clGetDeviceInfo(
                        device,
                        CL_DEVICE_SHARED_SYSTEM_MEM_CAPABILITIES_INTEL,
                        sizeof(sharedSystemCapabilities),
                        &sharedSystemCapabilities,
                        nullptr
                    );
                }

                const bool usmQuerySucceeded =
                    hasIntelUsm &&
                    usmStatus == CL_SUCCESS;

                usmInfo.Set(
                    "systemMemoryQuerySucceeded",
                    Boolean::New(env, usmQuerySucceeded)
                );

                usmInfo.Set(
                    "systemMemoryQueryStatus",
                    Number::New(env, usmStatus)
                );

                usmInfo.Set(
                    "systemMemoryCapabilitiesMask",
                    Number::New(
                        env,
                        static_cast<double>(sharedSystemCapabilities)
                    )
                );

                usmInfo.Set(
                    "systemMemoryAccess",
                    Boolean::New(
                        env,
                        usmQuerySucceeded &&
                        (sharedSystemCapabilities &
                            CL_UNIFIED_SHARED_MEMORY_ACCESS_INTEL)
                    )
                );

                usmInfo.Set(
                    "systemMemoryAtomicAccess",
                    Boolean::New(
                        env,
                        usmQuerySucceeded &&
                        (sharedSystemCapabilities &
                            CL_UNIFIED_SHARED_MEMORY_ATOMIC_ACCESS_INTEL)
                    )
                );

                usmInfo.Set(
                    "systemMemoryConcurrentAccess",
                    Boolean::New(
                        env,
                        usmQuerySucceeded &&
                        (sharedSystemCapabilities &
                            CL_UNIFIED_SHARED_MEMORY_CONCURRENT_ACCESS_INTEL)
                    )
                );

                usmInfo.Set(
                    "systemMemoryConcurrentAtomicAccess",
                    Boolean::New(
                        env,
                        usmQuerySucceeded &&
                        (sharedSystemCapabilities &
                            CL_UNIFIED_SHARED_MEMORY_CONCURRENT_ATOMIC_ACCESS_INTEL)
                    )
                );

                deviceInfo.Set("usm", usmInfo);

                // ========================================
                // Unified Host / Device Memory
                // ========================================

                cl_bool hostUnifiedMemory = CL_FALSE;

                const cl_int hostUnifiedStatus = clGetDeviceInfo(
                    device,
                    CL_DEVICE_HOST_UNIFIED_MEMORY,
                    sizeof(hostUnifiedMemory),
                    &hostUnifiedMemory,
                    nullptr
                );

                deviceInfo.Set(
                    "hostUnifiedMemoryQuerySucceeded",
                    Boolean::New(env, hostUnifiedStatus == CL_SUCCESS)
                );

                deviceInfo.Set(
                    "hostUnifiedMemory",
                    Boolean::New(
                        env,
                        hostUnifiedStatus == CL_SUCCESS &&
                        hostUnifiedMemory == CL_TRUE
                    )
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

                // ========================================
                // Memory alignment requirements
                // ========================================

                cl_uint memoryBaseAddressAlignBits = 0;

                const cl_int memoryAlignmentStatus = clGetDeviceInfo(
                    device,
                    CL_DEVICE_MEM_BASE_ADDR_ALIGN,
                    sizeof(memoryBaseAddressAlignBits),
                    &memoryBaseAddressAlignBits,
                    nullptr
                );

                deviceInfo.Set(
                    "memoryBaseAddressAlignQuerySucceeded",
                    Boolean::New(env, memoryAlignmentStatus == CL_SUCCESS)
                );

                deviceInfo.Set(
                    "memoryBaseAddressAlignBits",
                    Number::New(
                        env,
                        memoryBaseAddressAlignBits
                    )
                );

                deviceInfo.Set(
                    "memoryBaseAddressAlignBytes",
                    Number::New(
                        env,
                        (memoryBaseAddressAlignBits + 7) / 8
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
