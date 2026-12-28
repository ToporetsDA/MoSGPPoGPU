#include "plugin.h"

#include "data/InputFormatter.h"
#include "data/OutputFormatter.h"

#include "opencl/OpenCLSession.h"
#include "opencl/getInfoGPU.h"

#include "workers/computeTaskWorker.h"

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

// Приймання ComputeTask із JavaScript.
// Поточний етап: перевірка структури та підтвердження приймання.
//
// Виконання інструкцій і передавання підготовлених буферів у OpenCL
// буде додано після реалізації PreparedComputeTask та PrepareComputeTask().
// Приймання та підготовка ComputeTask із JavaScript.
// На цьому етапі OpenCL-обчислення ще не запускаються.

Value ExecuteComputeTask(const CallbackInfo& info) {

    Env env = info.Env();

    auto fail = [&](const string& message) -> Value {
        TypeError::New(env, message)
            .ThrowAsJavaScriptException();

        return env.Null();
    };

    if (
        info.Length() != 2 ||
        !info[0].IsObject() ||
        info[0].IsNull() ||
        info[0].IsArray() ||
        !info[1].IsFunction()
    ) {
        return fail(
            "Expected a ComputeTask object and a callback."
        );
    }

    // 1. Форматуємо ComputeTask.

    PreparedComputeTask prepared;
    string error;

    const FormatterStatus status =
        InputFormatter::Prepare(
            info[0].As<Object>(),
            prepared,
            error
        );

    if (status != FormatterStatus::Success) {

        return fail(
            "ComputeTask preparation failed (" +
            to_string(static_cast<int>(status)) +
            "): " + error
        );
    }

    // 2. Отримуємо активну OpenCL-сесію.

    shared_ptr<OpenCLSession> session;

    {
        lock_guard<mutex> lock(sessionMutex);
        session = activeOpenCLSession;
    }

    if (!session) {
        return fail("OpenCL is not initialized.");
    }

    // 3. Передаємо задачу універсальному worker-у.

    Function callback = info[1].As<Function>();

    auto* worker = new ComputeTaskWorker(
        callback,
        std::move(session),
        std::move(prepared)
    );

    worker->Queue();

    return env.Undefined();
}

// Перевірка mapped OpenCL buffers.

Value RunMappedBufferSmokeTest(
    const CallbackInfo& info
) {

    Env env = info.Env();

    if (info.Length() != 0) {
        TypeError::New(
            env,
            "Expected no arguments."
        ).ThrowAsJavaScriptException();
        return env.Null();
    }

    shared_ptr<OpenCLSession> session;

    {
        lock_guard<mutex> lock(sessionMutex);
        session = activeOpenCLSession;
    }

    if (!session) {
        return MakeInitializationResult(
            env,
            OpenCLSession::SessionNotInitialized,
            "OpenCL is not initialized."
        );
    }

    string error;

    const int status = session->RunMappedBufferSmokeTest(error);

    return MakeInitializationResult(
        env,
        status,
        error
    );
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
        "disposeOpenCL",
        Function::New(env, DisposeOpenCL)
    );
    exports.Set(
        "executeComputeTask",
        Function::New(env, ExecuteComputeTask)
    );

    exports.Set(
        "runMappedBufferSmokeTest",
        Function::New(env, RunMappedBufferSmokeTest)
    );

    return exports;
}

NODE_API_MODULE(gpu_native, Init)
