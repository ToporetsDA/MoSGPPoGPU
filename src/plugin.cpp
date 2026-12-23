#include "plugin.h"

#include "data/InputFormatter.h"
#include "data/OutputFormatter.h"

#include "opencl/OpenCLSession.h"
#include "opencl/getInfoGPU.h"

#include "workers/AddArraysOpenCLWorker.h"

#include <algorithm>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <cstring>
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

// Тимчасова функція перевірки InputFormatter.
// Тимчасова функція перевірки InputFormatter.
Value TestPrepareInput(const CallbackInfo& info) {

    Env env = info.Env();

    // Перевіряємо аргумент.
    if (
        info.Length() != 1 ||
        !info[0].IsObject() ||
        info[0].IsNull() ||
        info[0].IsArray()
    ) {
        TypeError::New(
            env,
            "Expected a ComputeTask object."
        ).ThrowAsJavaScriptException();
        return env.Null();
    }

    PreparedData prepared;
    string error;

    // Викликаємо форматувальник.
    FormatterStatus status = InputFormatter::Prepare(
        info[0].As<Object>(),
        prepared,
        error
    );

    // Формуємо результат для JavaScript.
    Object result = Object::New(env);
    result.Set(
        "status",
        Number::New(env, static_cast<int>(status))
    );
    result.Set(
        "error",
        error.empty()
            ? env.Null()
            : String::New(env, error)
    );
    if (status != FormatterStatus::Success) {
        return result;
    }

    if (prepared.arrays.empty()) {
        Error::New(
            env,
            "No prepared arrays found."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    const PreparedArray& preparedArray = prepared.arrays.front();

    // Повертаємо інформацію про всі підготовлені масиви.
    Array preparedArrays = Array::New(env, prepared.arrays.size());

    for (size_t i = 0; i < prepared.arrays.size(); ++i) {

        const PreparedArray& source = prepared.arrays[i];

        Object item = Object::New(env);

        item.Set("name", String::New(env, source.name));
        item.Set(
            "byteLength",
            Number::New(env, static_cast<double>(source.valueBytes.size()))
        );

        string typeName;

        switch (source.valueType) {
            case GpuValueType::Int32:
                typeName = "int32";
                break;
            case GpuValueType::Int64:
                typeName = "int64";
                break;
            case GpuValueType::Float32:
                typeName = "float32";
                break;
            case GpuValueType::Boolean:
                typeName = "boolean";
                break;
            case GpuValueType::String:
                typeName = "string";
                break;
            default: {
                Error::New(
                    env,
                    "Unsupported prepared array value type."
                ).ThrowAsJavaScriptException();

                return env.Null();
            }
        }

        item.Set("valueType", String::New(env, typeName));

        // Повертаємо бінарне представлення для діагностичних тестів.
        Uint8Array bytes = Uint8Array::New(
            env,
            source.valueBytes.size()
        );

        if (!source.valueBytes.empty()) {
            memcpy(
                bytes.Data(),
                source.valueBytes.data(),
                source.valueBytes.size()
            );
        }

        item.Set("bytes", bytes);

        // Для рядків додатково повертаємо таблицю зміщень.
        if (source.valueType == GpuValueType::String) {

            Array offsets = Array::New(
                env,
                source.stringOffsets.size()
            );

            for (size_t j = 0; j < source.stringOffsets.size(); ++j) {
                offsets.Set(
                    static_cast<uint32_t>(j),
                    Number::New(
                        env,
                        static_cast<double>(source.stringOffsets[j])
                    )
                );
            }

            item.Set("stringOffsets", offsets);
        }

        preparedArrays.Set(static_cast<uint32_t>(i), item);
    }

    result.Set("arrays", preparedArrays);

    // Повертаємо назву обчислювальної операції.
    result.Set(
        "operation",
        String::New(env, prepared.operation)
    );

    // Повертаємо характеристики підготовлених даних.
    result.Set(
        "elementCount",
        Number::New(
            env,
            static_cast<double>(prepared.elementCount)
        )
    );
    result.Set(
        "byteLength",
        Number::New(
            env,
            static_cast<double>(preparedArray.valueBytes.size())
        )
    );

    // Діагностично декодуємо підготовлені значення.
    switch (preparedArray.valueType) {
        // Int32: чотири байти на елемент.
        case GpuValueType::Int32: {

            const size_t expectedBytes = prepared.elementCount * sizeof(int32_t);

            if (preparedArray.valueBytes.size() != expectedBytes) {
                Error::New(
                    env,
                    "Invalid Int32 data size."
                ).ThrowAsJavaScriptException();
                return env.Null();
            }

            Int32Array values = Int32Array::New(
                env,
                prepared.elementCount
            );

            if (!preparedArray.valueBytes.empty()) {
                memcpy(
                    values.Data(),
                    preparedArray.valueBytes.data(),
                    preparedArray.valueBytes.size()
                );
            }

            result.Set("valueType", String::New(env, "int32"));
            result.Set("values", values);

            break;
        }
        // Int64: вісім байтів на елемент.
        case GpuValueType::Int64: {

            const size_t expectedBytes =
                prepared.elementCount * sizeof(int64_t);

            if (preparedArray.valueBytes.size() != expectedBytes) {
                Error::New(
                    env,
                    "Invalid Int64 data size."
                ).ThrowAsJavaScriptException();
                return env.Null();
            }

            Array values = Array::New(
                env,
                prepared.elementCount
            );

            for (size_t i = 0; i < prepared.elementCount; ++i) {

                int64_t value = 0;

                memcpy(
                    &value,
                    preparedArray.valueBytes.data() + i * sizeof(int64_t),
                    sizeof(int64_t)
                );

                values.Set(
                    static_cast<uint32_t>(i),
                    BigInt::New(env, value)
                );
            }

            result.Set("valueType", String::New(env, "int64"));
            result.Set("values", values);

            break;
        }
        // Float32: чотири байти на елемент.
        case GpuValueType::Float32: {

            const size_t expectedBytes = prepared.elementCount * sizeof(float);

            if (preparedArray.valueBytes.size() != expectedBytes) {
                Error::New(
                    env,
                    "Invalid Float32 data size."
                ).ThrowAsJavaScriptException();
                return env.Null();
            }

            Array values = Array::New(
                env,
                prepared.elementCount
            );

            for (size_t i = 0; i < prepared.elementCount; ++i) {

                float value = 0.0f;

                memcpy(
                    &value,
                    preparedArray.valueBytes.data() + i * sizeof(float),
                    sizeof(float)
                );

                values.Set(
                    static_cast<uint32_t>(i),
                    Number::New(env, static_cast<double>(value))
                );
            }

            result.Set("valueType", String::New(env, "float32"));
            result.Set("values", values);

            break;
        }
        // Boolean: один байт на елемент.
        case GpuValueType::Boolean: {

            if (preparedArray.valueBytes.size() != prepared.elementCount) {
                Error::New(
                    env,
                    "Invalid Boolean data size."
                ).ThrowAsJavaScriptException();
                return env.Null();
            }

            Array values = Array::New(
                env,
                prepared.elementCount
            );

            for (size_t i = 0; i < prepared.elementCount; ++i) {

                const uint8_t value = preparedArray.valueBytes[i];

                if (value > 1) {
                    Error::New(
                        env,
                        "Invalid Boolean value."
                    ).ThrowAsJavaScriptException();
                    return env.Null();
                }

                values.Set(
                    static_cast<uint32_t>(i),
                    Boolean::New(env, value != 0)
                );
            }

            result.Set("valueType", String::New(env, "boolean"));
            result.Set("values", values);

            break;
        }
        // String: UTF-8 байти та таблиця зміщень.
        case GpuValueType::String: {

            if (preparedArray.stringOffsets.size() != prepared.elementCount + 1) {
                Error::New(
                    env,
                    "Invalid string offsets count."
                ).ThrowAsJavaScriptException();
                return env.Null();
            }

            if (
                preparedArray.stringOffsets.empty() ||
                preparedArray.stringOffsets.front() != 0 ||
                preparedArray.stringOffsets.back() != preparedArray.valueBytes.size()
            ) {
                Error::New(
                    env,
                    "Invalid string offsets boundaries."
                ).ThrowAsJavaScriptException();
                return env.Null();
            }

            Array values = Array::New(
                env,
                prepared.elementCount
            );
            Array offsets = Array::New(
                env,
                preparedArray.stringOffsets.size()
            );

            // Відновлюємо кожний рядок за його межами.
            for (size_t i = 0; i < prepared.elementCount; ++i) {

                const size_t start = preparedArray.stringOffsets[i];
                const size_t end = preparedArray.stringOffsets[i + 1];

                if (start > end || end > preparedArray.valueBytes.size()) {
                    Error::New(
                        env,
                        "Invalid string offset."
                    ).ThrowAsJavaScriptException();
                    return env.Null();
                }

                string decoded;
                if (end > start) {
                    decoded.assign(
                        reinterpret_cast<const char*>(
                            preparedArray.valueBytes.data() + start
                        ),
                        end - start
                    );
                }
                values.Set(
                    static_cast<uint32_t>(i),
                    String::New(env, decoded)
                );
            }

            // Повертаємо зміщення для перевірки в тестах.
            for (size_t i = 0; i < preparedArray.stringOffsets.size(); ++i) {
                offsets.Set(
                    static_cast<uint32_t>(i),
                    Number::New(
                        env,
                        static_cast<double>(preparedArray.stringOffsets[i])
                    )
                );
            }

            result.Set("valueType", String::New(env, "string"));
            result.Set("values", values);
            result.Set("stringOffsets", offsets);

            break;
        }
        default: {
            Error::New(
                env,
                "Unsupported diagnostic value type."
            ).ThrowAsJavaScriptException();
            return env.Null();
        }
    }

    // Повертаємо позиції вузлів дерева.
    if (prepared.structure == DataStructure::Tree) {

        Array positions = Array::New(env, prepared.treePositions.size());

        for (size_t i = 0; i < prepared.treePositions.size(); ++i) {

            const auto& position = prepared.treePositions[i];

            Object item = Object::New(env);

            item.Set("rootIndex", Number::New(env, position.rootIndex));
            item.Set("parentIndex", Number::New(env, position.parentIndex));
            item.Set("childIndex", Number::New(env, position.childIndex));

            positions.Set(static_cast<uint32_t>(i), item);
        }

        result.Set("positions", positions);
        result.Set("backTrace", Boolean::New(env, prepared.backTrace));
    }

    return result;
}

// Тимчасова функція перевірки InputFormatter::Restore().
Value TestRestoreInput(const CallbackInfo& info) {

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
            "Expected a ComputeTask object and a result object."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    // Формуємо однакову структуру відповіді для всіх випадків.
    auto makeResponse = [&](
        FormatterStatus status,
        const string& error,
        Value output
    ) {

        Object response = Object::New(env);

        response.Set(
            "status",
            Number::New(env, static_cast<int>(status))
        );
        response.Set(
            "error",
            error.empty() ? env.Null() : String::New(env, error)
        );
        response.Set("output", output);

        return response;
    };

    try {

        // 1. Готуємо початкові дані.

        PreparedData prepared;
        string error;

        FormatterStatus status = InputFormatter::Prepare(
            info[0].As<Object>(),
            prepared,
            error
        );

        if (status != FormatterStatus::Success) {
            return makeResponse(status, error, env.Null());
        }

        // 2. Перевіряємо опис результату.

        Object resultObject = info[1].As<Object>();

        if (
            !resultObject.Has("structure") ||
            !resultObject.Get("structure").IsString()
        ) {
            return makeResponse(
                FormatterStatus::InvalidStructure,
                "Missing or invalid result structure.",
                env.Null()
            );
        }

        if (
            !resultObject.Has("valueType") ||
            !resultObject.Get("valueType").IsString()
        ) {
            return makeResponse(
                FormatterStatus::InvalidDetails,
                "Missing or invalid result valueType.",
                env.Null()
            );
        }

        if (
            !resultObject.Has("values") ||
            !resultObject.Get("values").IsArray()
        ) {
            return makeResponse(
                FormatterStatus::InvalidInput,
                "Result values must be an array.",
                env.Null()
            );
        }

        // 3. Формуємо ResultData.

        ResultData result;

        const string structureName =
            resultObject.Get("structure").As<String>().Utf8Value();

        if (structureName == "val") {
            result.structure = DataStructure::Val;
        }
        else if (structureName == "array") {
            result.structure = DataStructure::Array;
        }
        else if (structureName == "tree") {
            result.structure = DataStructure::Tree;
        }
        else {
            return makeResponse(
                FormatterStatus::InvalidStructure,
                "Unsupported result structure: " + structureName,
                env.Null()
            );
        }

        const string typeName = resultObject.Get("valueType").As<String>().Utf8Value();

        if (typeName == "int32") {
            result.valueType = GpuValueType::Int32;
        }
        else if (typeName == "int64") {
            result.valueType = GpuValueType::Int64;
        }
        else if (typeName == "float32") {
            result.valueType = GpuValueType::Float32;
        }
        else if (typeName == "boolean") {
            result.valueType = GpuValueType::Boolean;
        }
        else if (typeName == "string") {
            result.valueType = GpuValueType::String;
        }
        else if (typeName == "float64") {
            return makeResponse(
                FormatterStatus::NotImplemented,
                "Float64 is not supported.",
                env.Null()
            );
        }
        else {
            return makeResponse(
                FormatterStatus::UnsupportedNodeType,
                "Unsupported result value type: " + typeName,
                env.Null()
            );
        }

        Array values = resultObject.Get("values").As<Array>();

        const size_t count = values.Length();

        result.elementCount = count;

        // 4. Кодуємо значення відповідно до оголошеного типу.

        switch (result.valueType) {
            case GpuValueType::Int32: {

                if (count > numeric_limits<size_t>::max() / sizeof(int32_t)) {
                    return makeResponse(
                        FormatterStatus::InvalidInput,
                        "Result is too large.",
                        env.Null()
                    );
                }

                result.valueBytes.resize(count * sizeof(int32_t));

                for (size_t i = 0; i < count; ++i) {

                    Value item = values.Get(static_cast<uint32_t>(i));

                    if (!item.IsNumber()) {
                        return makeResponse(
                            FormatterStatus::InvalidValue,
                            "Expected Int32 value at index " + to_string(i) + ".",
                            env.Null()
                        );
                    }

                    const double number = item.As<Number>().DoubleValue();

                    if (
                        !isfinite(number) ||
                        trunc(number) != number ||
                        number < numeric_limits<int32_t>::min() ||
                        number > numeric_limits<int32_t>::max()
                    ) {
                        return makeResponse(
                            FormatterStatus::InvalidValue,
                            "Invalid Int32 value at index " + to_string(i) + ".",
                            env.Null()
                        );
                    }

                    const int32_t value = static_cast<int32_t>(number);

                    memcpy(
                        result.valueBytes.data() + i * sizeof(int32_t),
                        &value,
                        sizeof(int32_t)
                    );
                }

                break;
            }
            case GpuValueType::Int64: {

                if (count > numeric_limits<size_t>::max() / sizeof(int64_t)) {
                    return makeResponse(
                        FormatterStatus::InvalidInput,
                        "Result is too large.",
                        env.Null()
                    );
                }

                result.valueBytes.resize(count * sizeof(int64_t));

                for (size_t i = 0; i < count; ++i) {

                    Value item = values.Get(static_cast<uint32_t>(i));

                    if (!item.IsBigInt()) {
                        return makeResponse(
                            FormatterStatus::InvalidValue,
                            "Expected Int64 value at index " + to_string(i) + ".",
                            env.Null()
                        );
                    }

                    bool lossless = false;

                    const int64_t value =
                        item.As<BigInt>().Int64Value(&lossless);

                    if (!lossless) {
                        return makeResponse(
                            FormatterStatus::InvalidValue,
                            "Invalid Int64 value at index " + to_string(i) + ".",
                            env.Null()
                        );
                    }

                    memcpy(
                        result.valueBytes.data() + i * sizeof(int64_t),
                        &value,
                        sizeof(int64_t)
                    );
                }

                break;
            }
            case GpuValueType::Float32: {

                if (count > numeric_limits<size_t>::max() / sizeof(float)) {
                    return makeResponse(
                        FormatterStatus::InvalidInput,
                        "Result is too large.",
                        env.Null()
                    );
                }

                result.valueBytes.resize(count * sizeof(float));

                for (size_t i = 0; i < count; ++i) {

                    Value item = values.Get(static_cast<uint32_t>(i));

                    if (!item.IsNumber()) {
                        return makeResponse(
                            FormatterStatus::InvalidValue,
                            "Expected Float32 value at index " + to_string(i) + ".",
                            env.Null()
                        );
                    }

                    const double number = item.As<Number>().DoubleValue();

                    if (
                        !isfinite(number) ||
                        number < -numeric_limits<float>::max() ||
                        number > numeric_limits<float>::max()
                    ) {
                        return makeResponse(
                            FormatterStatus::InvalidValue,
                            "Invalid Float32 value at index " + to_string(i) + ".",
                            env.Null()
                        );
                    }

                    const float value = static_cast<float>(number);

                    memcpy(
                        result.valueBytes.data() + i * sizeof(float),
                        &value,
                        sizeof(float)
                    );
                }

                break;
            }
            case GpuValueType::Boolean: {

                result.valueBytes.reserve(count);

                for (size_t i = 0; i < count; ++i) {

                    Value item = values.Get(static_cast<uint32_t>(i));

                    if (!item.IsBoolean()) {
                        return makeResponse(
                            FormatterStatus::InvalidValue,
                            "Expected Boolean value at index " + to_string(i) + ".",
                            env.Null()
                        );
                    }

                    result.valueBytes.push_back(
                        item.As<Boolean>().Value() ? 1 : 0
                    );
                }

                break;
            }
            case GpuValueType::String: {

                result.stringOffsets.reserve(count + 1);
                result.stringOffsets.push_back(0);

                for (size_t i = 0; i < count; ++i) {

                    Value item = values.Get(static_cast<uint32_t>(i));

                    if (!item.IsString()) {
                        return makeResponse(
                            FormatterStatus::InvalidValue,
                            "Expected String value at index " + to_string(i) + ".",
                            env.Null()
                        );
                    }

                    const string value = item.As<String>().Utf8Value();

                    if (!value.empty()) {

                        const auto* bytes =
                            reinterpret_cast<const uint8_t*>(value.data());

                        result.valueBytes.insert(
                            result.valueBytes.end(),
                            bytes,
                            bytes + value.size()
                        );
                    }

                    result.stringOffsets.push_back(
                        result.valueBytes.size()
                    );
                }

                break;
            }
            default: {
                return makeResponse(
                    FormatterStatus::NotImplemented,
                    "Unsupported result value type.",
                    env.Null()
                );
            }
        }

        // 5. Відновлюємо JavaScript-структуру.

        Value restored = env.Null();

        status = OutputFormatter::Restore(
            env,
            prepared,
            result,
            restored,
            error
        );

        if (status != FormatterStatus::Success) {
            return makeResponse(status, error, env.Null());
        }

        return makeResponse(
            FormatterStatus::Success,
            "",
            restored
        );
    }
    catch (const exception& e) {

        return makeResponse(
            FormatterStatus::InternalError,
            e.what(),
            env.Null()
        );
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


    exports.Set(
        "testPrepareInput",
        Function::New(env, TestPrepareInput)
    );

    exports.Set(
        "testRestoreInput",
        Function::New(env, TestRestoreInput)
    );

    return exports;
}

NODE_API_MODULE(gpu_native, Init)
