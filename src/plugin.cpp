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

namespace {

// Назва типу даних.

const char* GetComputeDataTypeName(
    const ComputeDataType type
) {
    switch (type) {
        case ComputeDataType::Val:
            return "val";

        case ComputeDataType::Array:
            return "array";
    }

    return "unknown";
}


// Назва типу значень.

const char* GetGpuValueTypeName(
    const GpuValueType type
) {
    switch (type) {
        case GpuValueType::Int32:
            return "int32";

        case GpuValueType::Int64:
            return "int64";

        case GpuValueType::Float32:
            return "float32";

        case GpuValueType::Boolean:
            return "boolean";

        case GpuValueType::String:
            return "string";
    }

    return "unknown";
}


// Створення стандартної відповіді тестового методу.

Object MakeFormatterTestResponse(
    Env env,
    const FormatterStatus status,
    const string& error
) {
    Object response = Object::New(env);

    response.Set(
        "success",
        Boolean::New(env, status == FormatterStatus::Success)
    );

    response.Set(
        "status",
        Number::New(env, static_cast<int>(status))
    );

    if (error.empty()) {
        response.Set("error", env.Null());
    }
    else {
        response.Set("error", String::New(env, error));
    }

    return response;
}


// Перетворення бінарних даних у JS-масив байтів.

Array BytesToJsArray(
    Env env,
    const vector<uint8_t>& bytes
) {
    Array result = Array::New(
        env,
        static_cast<uint32_t>(bytes.size())
    );

    for (size_t i = 0; i < bytes.size(); ++i) {
        result.Set(
            static_cast<uint32_t>(i),
            Number::New(env, bytes[i])
        );
    }

    return result;
}

// Перетворення зміщень рядків у JS-масив.

Array OffsetsToJsArray(
    Env env,
    const vector<size_t>& offsets
) {
    Array result = Array::New(
        env,
        static_cast<uint32_t>(offsets.size())
    );

    for (size_t i = 0; i < offsets.size(); ++i) {
        result.Set(
            static_cast<uint32_t>(i),
            Number::New(
                env,
                static_cast<double>(offsets[i])
            )
        );
    }

    return result;
}

// Перевірка невід'ємного цілого числа для тестових даних.

bool ReadTestSize(
    const Value& value,
    size_t& output
) {
    if (!value.IsNumber()) {
        return false;
    }

    const double number = value.As<Number>().DoubleValue();

    if (
        !isfinite(number) ||
        floor(number) != number ||
        number < 0 ||
        number > numeric_limits<uint32_t>::max()
    ) {
        return false;
    }

    output = static_cast<size_t>(number);

    return true;
}

// Читання тестового JS-масиву байтів.

bool ReadTestBytes(
    const Value& value,
    vector<uint8_t>& output
) {
    if (!value.IsArray()) {
        return false;
    }

    Array array = value.As<Array>();

    output.clear();
    output.reserve(array.Length());

    for (uint32_t i = 0; i < array.Length(); ++i) {

        size_t byte = 0;

        if (
            !ReadTestSize(array.Get(i), byte) ||
            byte > numeric_limits<uint8_t>::max()
        ) {
            return false;
        }

        output.push_back(static_cast<uint8_t>(byte));
    }

    return true;
}

// Читання тестового JS-масиву зміщень рядків.

bool ReadTestOffsets(
    const Value& value,
    vector<size_t>& output
) {
    if (!value.IsArray()) {
        return false;
    }

    Array array = value.As<Array>();

    output.clear();
    output.reserve(array.Length());

    for (uint32_t i = 0; i < array.Length(); ++i) {

        size_t offset = 0;

        if (!ReadTestSize(array.Get(i), offset)) {
            return false;
        }

        output.push_back(offset);
    }

    return true;
}

}

// Тест InputFormatter::Prepare().
// Приймає один ComputeTask.
// Повертає діагностичне представлення PreparedComputeTask.

Value TestPrepareComputeTask(const CallbackInfo& info) {

    Env env = info.Env();

    if (
        info.Length() != 1 ||
        !info[0].IsObject() ||
        info[0].IsNull() ||
        info[0].IsArray()
    ) {
        TypeError::New(
            env,
            "Expected one ComputeTask object."
        ).ThrowAsJavaScriptException();
        return env.Null();
    }

    PreparedComputeTask prepared;
    string error;

    const FormatterStatus status = InputFormatter::Prepare(
        info[0].As<Object>(),
        prepared,
        error
    );

    Object response = MakeFormatterTestResponse(
        env,
        status,
        error
    );
    if (status != FormatterStatus::Success) {
        return response;
    }

    // Початкові входи.

    Array inputs = Array::New(
        env,
        static_cast<uint32_t>(prepared.inputs.size())
    );

    for (size_t i = 0; i < prepared.inputs.size(); ++i) {

        const PreparedInput& source = prepared.inputs[i];
        Object input = Object::New(env);

        input.Set(
            "type",
            GetComputeDataTypeName(source.type)
        );
        input.Set(
            "valueType",
            GetGpuValueTypeName(source.data.valueType)
        );
        input.Set(
            "elementCount",
            Number::New(
                env,
                static_cast<double>(source.data.elementCount)
            )
        );
        input.Set(
            "valueBytes",
            BytesToJsArray(env, source.data.valueBytes)
        );
        input.Set(
            "stringOffsets",
            OffsetsToJsArray(env, source.data.stringOffsets)
        );
        inputs.Set(
            static_cast<uint32_t>(i),
            input
        );
    }

    // Інструкції.

    Array instructions = Array::New(
        env,
        static_cast<uint32_t>(prepared.instructions.size())
    );

    for (size_t i = 0; i < prepared.instructions.size(); ++i) {

        const PreparedInstruction& source = prepared.instructions[i];

        Object instruction = Object::New(env);

        instruction.Set("operation", source.operation);

        instruction.Set(
            "outputType",
            GetComputeDataTypeName(source.outputType)
        );
        instruction.Set(
            "outputValueType",
            GetGpuValueTypeName(source.outputValueType)
        );

        Array operands = Array::New(
            env,
            static_cast<uint32_t>(source.inputs.size())
        );

        for (size_t j = 0; j < source.inputs.size(); ++j) {

            const PreparedOperand& sourceOperand = source.inputs[j];
            Object operand = Object::New(env);

            operand.Set(
                "space",
                Number::New(
                    env,
                    static_cast<uint8_t>(sourceOperand.space)
                )
            );
            operand.Set(
                "index",
                Number::New(env, sourceOperand.index)
            );
            operands.Set(
                static_cast<uint32_t>(j),
                operand
            );
        }

        instruction.Set("inputs", operands);
        instructions.Set(
            static_cast<uint32_t>(i),
            instruction
        );
    }

    // Опис кінцевого результату.

    Object result = Object::New(env);

    result.Set(
        "index",
        Number::New(env, prepared.result.index)
    );
    result.Set(
        "type",
        GetComputeDataTypeName(prepared.result.type)
    );
    result.Set(
        "valueType",
        GetGpuValueTypeName(prepared.result.valueType)
    );
    result.Set(
        "dimension",
        Number::New(env, prepared.result.dimension)
    );
    result.Set(
        "rows",
        Number::New(
            env,
            static_cast<double>(prepared.result.rows)
        )
    );
    result.Set(
        "columns",
        Number::New(
            env,
            static_cast<double>(prepared.result.columns)
        )
    );

    // Підсумкове представлення.

    Object diagnostic = Object::New(env);

    diagnostic.Set("inputs", inputs);
    diagnostic.Set("instructions", instructions);
    diagnostic.Set("result", result);

    response.Set("prepared", diagnostic);

    return response;
}

// Тест OutputFormatter::Restore().
// Аргументи:
// 1. ComputeTask, з якого береться опис кінцевого результату.
// 2. { elementCount, valueBytes, stringOffsets }.

Value TestRestoreComputeTask(const CallbackInfo& info) {

    Env env = info.Env();

    if (
        info.Length() != 2 ||
        !info[0].IsObject() ||
        info[0].IsNull() ||
        info[0].IsArray() ||
        !info[1].IsObject() ||
        info[1].IsNull() ||
        info[1].IsArray()
    ) {
        TypeError::New(
            env,
            "Expected a ComputeTask object and a ResultData object."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    // 1. Отримуємо PreparedResult через InputFormatter.

    PreparedComputeTask preparedTask;
    string error;

    FormatterStatus status = InputFormatter::Prepare(
        info[0].As<Object>(),
        preparedTask,
        error
    );

    if (status != FormatterStatus::Success) {
        return MakeFormatterTestResponse(env, status, error);
    }

    // 2. Перевіряємо тестові дані результату.

    Object resultObject = info[1].As<Object>();

    if (
        !resultObject.Has("elementCount") ||
        !resultObject.Has("valueBytes") ||
        !resultObject.Has("stringOffsets")
    ) {
        return MakeFormatterTestResponse(
            env,
            FormatterStatus::InvalidResult,
            "ResultData must contain elementCount, valueBytes and stringOffsets."
        );
    }

    ResultData result;

    result.valueType = preparedTask.result.valueType;

    if (
        !ReadTestSize(
            resultObject.Get("elementCount"),
            result.elementCount
        ) ||
        !ReadTestBytes(
            resultObject.Get("valueBytes"),
            result.valueBytes
        ) ||
        !ReadTestOffsets(
            resultObject.Get("stringOffsets"),
            result.stringOffsets
        )
    ) {
        return MakeFormatterTestResponse(
            env,
            FormatterStatus::InvalidResult,
            "Invalid test ResultData fields."
        );
    }

    // 3. Відновлюємо JS-значення.

    Value output = env.Undefined();

    status = OutputFormatter::Restore(
        env,
        preparedTask.result,
        result,
        output,
        error
    );

    Object response = MakeFormatterTestResponse(
        env,
        status,
        error
    );

    if (status == FormatterStatus::Success) {
        response.Set("output", output);
    }

    return response;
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

// У Init() замінити реєстрацію addArraysOpenCL:
// exports.Set("executeComputeTask", Function::New(env, ExecuteComputeTask));
// Старий AddArraysOpenCL не реєструвати.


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
        "testPrepareComputeTask",
        Function::New(env, TestPrepareComputeTask)
    );
    exports.Set(
        "testRestoreComputeTask",
        Function::New(env, TestRestoreComputeTask)
    );

    return exports;
}

NODE_API_MODULE(gpu_native, Init)
