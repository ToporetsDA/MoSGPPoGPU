#include "plugin.h"

#include "opencl/OpenCLSession.h"
#include "opencl/getInfoGPU.h"

#include "workers/AddArraysOpenCLWorker.h"

#include <algorithm>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

    // Actile OpenCL-session
    shared_ptr<OpenCLSession> activeOpenCLSession;

    // Protect global link
    mutex sessionMutex;

    // Create init. result
    Object MakeInitializationResult(
        Env env,
        int status,
        const string& error
    ) {

        Object result = Object::New(env);
        result.Set(
            "status",
            Number::New(env, status)
        );

        if (error.empty()) {
            result.Set("error", env.Null());
        }
        else {
            result.Set(
                "error",
                String::New(env, error)
            );
        }

        return result;
    }


    // Create JS-error with code
    void ThrowErrorWithCode(
        Env env,
        const string& message,
        int code
    ) {
        
        Error error = Error::New(
            env,
            message
        );
        error.Value().Set(
            "code",
            Number::New(env, code)
        );
        error.ThrowAsJavaScriptException();
    }

}

// One-time init. OpenCL
Value InitializeOpenCL(const CallbackInfo& info) {

    Env env = info.Env();

    if (
        (info.Length() != 1 && info.Length() != 2) ||
        !info[0].IsString() ||
        (info.Length() == 2 && !info[1].IsNumber())
    ) {
        TypeError::New(
            env,
            "Expected kernel source and optional execution slot count."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    const string kernelSource = info[0].As<String>().Utf8Value();

    // Init is done sync.
    // Mutex -> one session at a time
    lock_guard<mutex> lock(sessionMutex);

    if (activeOpenCLSession) {
        return MakeInitializationResult(
            env,
            OpenCLSession::AlreadyInitialized,
            "OpenCL session is already initialized."
        );
    }

    size_t slotCount = 1;

    if (info.Length() == 2) {

        const double requestedCount = info[1].As<Number>().DoubleValue();

        if (
            !isfinite(requestedCount) ||
            requestedCount < 0 ||
            floor(requestedCount) != requestedCount ||
            requestedCount > numeric_limits<cl_uint>::max()
        ) {
            return MakeInitializationResult(
                env,
                OpenCLSession::InvalidSlotCount,
                "Invalid execution slot count."
            );
        }

        slotCount = static_cast<size_t>(requestedCount);
    }

    shared_ptr<OpenCLSession> session;
    string error;
    int status = OpenCLSession::InternalError;

    try {
        session = make_shared<OpenCLSession>();
        status = session->Initialize(
            kernelSource,
            error,
            slotCount
        );

    }
    catch (const exception& exception) {
        error = exception.what();
        status = OpenCLSession::InternalError;
    }
    catch (...) {
        error = "Unknown OpenCL initialization error.";
        status = OpenCLSession::InternalError;
    }

    if (status == OpenCLSession::Success) {
        activeOpenCLSession = move(session);
    }

    return MakeInitializationResult(
        env,
        status,
        error
    );
}

// Add arrays
Value AddArraysOpenCL(const CallbackInfo& info) {

    Env env = info.Env();

    if (
        info.Length() != 3 ||
        !info[0].IsTypedArray() ||
        !info[1].IsTypedArray() ||
        !info[2].IsFunction()
    ) {
        TypeError::New(
            env,
            "Expected Int32Array, Int32Array and callback."
        ).ThrowAsJavaScriptException();
        return env.Null();
    }

    // Both must be Int32Array
    if (
        info[0].As<TypedArray>().TypedArrayType() != napi_int32_array ||
        info[1].As<TypedArray>().TypedArrayType() != napi_int32_array
    ) {
        TypeError::New(
            env,
            "Expected two Int32Array arguments."
        ).ThrowAsJavaScriptException();
        return env.Null();
    }

    Int32Array first = info[0].As<Int32Array>();
    Int32Array second = info[1].As<Int32Array>();

    if (first.ElementLength() != second.ElementLength()) {
        ThrowErrorWithCode(
            env,
            "Input arrays must have equal lengths.",
            OpenCLSession::InvalidInput
        );
        return env.Null();
    }

    if (
        first.ElementLength() >
        numeric_limits<cl_uint>::max()
    ) {
        ThrowErrorWithCode(
            env,
            "Input arrays are too large.",
            OpenCLSession::InputTooLarge
        );
        return env.Null();
    }

    // Get active session link
    shared_ptr<OpenCLSession> session;
    {
        lock_guard<mutex> lock(sessionMutex);
        session = activeOpenCLSession;
    }

    if (!session) {
        ThrowErrorWithCode(
            env,
            "OpenCL session is not initialized.",
            OpenCLSession::SessionNotInitialized
        );
        return env.Null();
    }

    // Input -> Worker buffers
    vector<int32_t> inputA;
    vector<int32_t> inputB;

    try {
        inputA.resize(first.ElementLength());
        inputB.resize(second.ElementLength());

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

    }
    catch (const exception& exception) {

        ThrowErrorWithCode(
            env,
            exception.what(),
            OpenCLSession::OutputAllocationFailed
        );
        return env.Null();
    }

    Function callback = info[2].As<Function>();

    // Create async task
    auto* worker = new AddArraysOpenCLWorker(
        callback,
        move(session),
        move(inputA),
        move(inputB)
    );
    worker->Queue();

    return env.Undefined();
}

// Remove session global link
Value DisposeOpenCL(const CallbackInfo& info) {

    shared_ptr<OpenCLSession> oldSession;

    {
        lock_guard<mutex> lock(sessionMutex);
        oldSession = move(activeOpenCLSession);
    }

    // await till all is done

    return info.Env().Undefined();
}

// Reg. methods
Object Init(
    Env env,
    Object exports
) {

    exports.Set(
        "getOpenCLDevices",
        Function::New(env, GetOpenCLDevices)
    );
    exports.Set(
        "initializeOpenCL",
        Function::New(env, InitializeOpenCL)
    );
    exports.Set(
        "addArraysOpenCL",
        Function::New(env, AddArraysOpenCL)
    );
    exports.Set(
        "disposeOpenCL",
        Function::New(env, DisposeOpenCL)
    );

    return exports;
}

NODE_API_MODULE(gpu_native, Init)
