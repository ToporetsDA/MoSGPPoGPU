#include "OutputFormatter.h"

#include <cstring>
#include <exception>
#include <limits>

// Допоміжні методи відновлення результатів.
namespace {

// Зчитування одного значення з бінарного буфера.

// Звільнення нативного буфера після збирання JavaScript ArrayBuffer.
//
// finalizeHint містить адресу об'єкта vector<uint8_t>,
// який володіє зовнішньою пам'яттю.

void FinalizeResultBuffer(
    napi_env,
    void*,
    void* finalizeHint
) {
    delete static_cast<vector<uint8_t>*>(finalizeHint);
}

void FinalizeExternalResultBuffer(
    napi_env,
    void*,
    void* finalizeHint
) {
    delete static_cast<shared_ptr<void>*>(finalizeHint);
}

// Створення TypedArray без копіювання результату.
//
// Володіння valueBytes переміщується до зовнішнього ArrayBuffer.
// Якщо runtime не підтримує external buffers, використовується
// звичайний ArrayBuffer із копіюванням як fallback.

FormatterStatus CreateTypedArrayFromResult(
    Env env,
    ResultData& result,
    Value& output,
    string& error
) {

    output = env.Undefined();
    error.clear();

    // ----------------------------------------
    // 1. Визначення типу TypedArray.
    // ----------------------------------------

    napi_typedarray_type arrayType{};
    size_t elementSize = 0;

    switch (result.valueType) {
        case GpuValueType::Int32: {
            arrayType = napi_int32_array;
            elementSize = sizeof(int32_t);
            break;
        }
        case GpuValueType::Int64: {
            arrayType = napi_bigint64_array;
            elementSize = sizeof(int64_t);
            break;
        }
        case GpuValueType::Float32: {
            arrayType = napi_float32_array;
            elementSize = sizeof(float);
            break;
        }
        case GpuValueType::Boolean: {
            arrayType = napi_uint8_array;
            elementSize = sizeof(uint8_t);
            break;
        }
        default: {
            error = "Unsupported TypedArray result type.";
            return FormatterStatus::UnsupportedValueType;
        }
    }

    // ----------------------------------------
    // 2. Перевірка розміру.
    // ----------------------------------------

    if (result.elementCount > numeric_limits<size_t>::max() / elementSize) {
        error = "TypedArray result size overflow.";
        return FormatterStatus::InvalidResult;
    }

    const size_t byteLength = result.elementCount * elementSize;

    if (result.ByteSize() != byteLength) {
        error = "TypedArray result byte count is invalid.";
        return FormatterStatus::InvalidResult;
    }

    const uint8_t* source = result.Data();

    if (byteLength > 0 && source == nullptr) {

        error = "TypedArray result has an invalid data pointer.";
        return FormatterStatus::InvalidResult;
    }

    // ----------------------------------------
    // 3. Створення ArrayBuffer.
    // ----------------------------------------

    napi_value arrayBuffer = nullptr;

    // Порожній результат не потребує зовнішнього сховища.

    if (byteLength == 0) {

        const napi_status status = napi_create_arraybuffer(
                env,
                0,
                nullptr,
                &arrayBuffer
            );

        if (status != napi_ok) {
            error =
                "Failed to create empty ArrayBuffer. N-API status: " +
                to_string(static_cast<int>(status));

            return FormatterStatus::InternalError;
        }
    }
    else {

        if (result.externalData != nullptr) {

            // ========================================
            // OpenCL mapped storage
            // ========================================

            if (!result.externalOwner) {

                error = "External result has no storage owner.";
                return FormatterStatus::InvalidResult;
            }

            auto ownerHint =
                make_unique<shared_ptr<void>>(
                    result.externalOwner
                );

            napi_status status = napi_create_external_arraybuffer(
                env,
                const_cast<uint8_t*>(source),
                byteLength,
                FinalizeExternalResultBuffer,
                ownerHint.get(),
                &arrayBuffer
            );

            if (status == napi_ok) {

                // Тепер володіння OpenCL storage належить
                // JavaScript ArrayBuffer.
                ownerHint.release();

                result.externalOwner.reset();
                result.externalData = nullptr;
                result.externalByteLength = 0;
            }
            else if (status == napi_no_external_buffers_allowed) {

                // Fallback: звичайний ArrayBuffer.
                // Копіюємо, поки externalOwner ще утримує mapping.

                void* destination = nullptr;

                status = napi_create_arraybuffer(
                    env,
                    byteLength,
                    &destination,
                    &arrayBuffer
                );

                if (status != napi_ok || destination == nullptr) {

                    error =
                        "Failed to create fallback ArrayBuffer. N-API status: " +
                        to_string(static_cast<int>(status));

                    return FormatterStatus::InternalError;
                }

                memcpy(
                    destination,
                    source,
                    byteLength
                );

                result.externalOwner.reset();
                result.externalData = nullptr;
                result.externalByteLength = 0;
            }
            else {

                error =
                    "Failed to create external OpenCL ArrayBuffer. N-API status: " +
                    to_string(static_cast<int>(status));

                return FormatterStatus::InternalError;
            }
        }
        else {

            // ========================================
            // Попередній vector-based storage
            // ========================================

            unique_ptr<vector<uint8_t>> ownedBuffer =
                make_unique<vector<uint8_t>>(
                    move(result.valueBytes)
                );

            napi_status status = napi_create_external_arraybuffer(
                env,
                ownedBuffer->data(),
                byteLength,
                FinalizeResultBuffer,
                ownedBuffer.get(),
                &arrayBuffer
            );

            if (status == napi_ok) {

                ownedBuffer.release();
            }
            else if (status == napi_no_external_buffers_allowed) {

                void* destination = nullptr;

                status = napi_create_arraybuffer(
                    env,
                    byteLength,
                    &destination,
                    &arrayBuffer
                );

                if (status != napi_ok || destination == nullptr) {

                    error =
                        "Failed to create fallback ArrayBuffer. N-API status: " +
                        to_string(static_cast<int>(status));

                    return FormatterStatus::InternalError;
                }

                memcpy(
                    destination,
                    ownedBuffer->data(),
                    byteLength
                );
            }
            else {

                error =
                    "Failed to create external ArrayBuffer. N-API status: " +
                    to_string(static_cast<int>(status));

                return FormatterStatus::InternalError;
            }
        }
    }

    // ----------------------------------------
    // 4. Створення TypedArray-представлення.
    // ----------------------------------------

    napi_value typedArray = nullptr;

    const napi_status status = napi_create_typedarray(
        env,
        arrayType,
        result.elementCount,
        arrayBuffer,
        0,
        &typedArray
    );

    if (status != napi_ok) {
        error =
            "Failed to create TypedArray. N-API status: " +
            to_string(static_cast<int>(status));

        return FormatterStatus::InternalError;
    }

    output = Value(env, typedArray);
    return FormatterStatus::Success;
}

template<typename T>
T ReadPod(
    const uint8_t* bytes,
    const size_t index
) {
    T value{};

    memcpy(
        &value,
        bytes + index * sizeof(T),
        sizeof(T)
    );

    return value;
}

// Перевірка точного розміру бінарного буфера.
bool HasValidBufferSize(
    const ResultData& result,
    const size_t elementSize
) {
    if (elementSize == 0) {
        return false;
    }
    if (result.elementCount > numeric_limits<size_t>::max() / elementSize) {
        return false;
    }
    return result.ByteSize() == result.elementCount * elementSize;
}

// Відновлення одного результату.
//
// useTypedArrays:
// true  — числові масиви відновлюються як TypedArray.
// false — зберігається старий формат звичайних Array.

FormatterStatus RestoreResult(
    Env env,
    const PreparedResult& prepared,
    const ResultData& result,
    Value& output,
    string& error,
    const bool useTypedArrays,
    ResultData* transferableResult
) {

    error.clear();
    output = env.Undefined();

    auto fail = [&](
        const FormatterStatus status,
        const string& message
    ) -> FormatterStatus {

        error = message;
        output = env.Undefined();

        return status;
    };

    try {

        // ========================================
        // 1. Перевіряємо опис результату.
        // ========================================

        if (result.valueType != prepared.valueType) {

            return fail(
                FormatterStatus::InvalidResult,
                "Result valueType does not match prepared result."
            );
        }

        const size_t count = result.elementCount;

        if (count > numeric_limits<uint32_t>::max()) {
            return fail(
                FormatterStatus::InvalidResult,
                "Result contains too many elements for a JavaScript array."
            );
        }

        const bool scalar = prepared.type == ComputeDataType::Val;

        if (scalar && count != 1) {
            return fail(
                FormatterStatus::InvalidResult,
                "Scalar result must contain exactly one element."
            );
        }
        if (prepared.dimension != 1 && prepared.dimension != 2) {
            return fail(
                FormatterStatus::InvalidResult,
                "Invalid result dimension."
            );
        }
        if (scalar && prepared.dimension != 1) {
            return fail(
                FormatterStatus::InvalidResult,
                "Scalar result must have dimension 1."
            );
        }

        // Для двовимірного результату перевіряємо
        // відповідність кількості елементів rows * columns.

        if (prepared.dimension == 2) {

            if (
                prepared.columns != 0 &&
                prepared.rows >
                    numeric_limits<size_t>::max() / prepared.columns
            ) {
                return fail(
                    FormatterStatus::InvalidResult,
                    "Result dimensions overflow the supported size."
                );
            }

            const size_t expectedCount =
                prepared.rows * prepared.columns;

            if (count != expectedCount) {
                return fail(
                    FormatterStatus::InvalidResult,
                    "Result element count does not match rows * columns."
                );
            }
        }

        // TypedArray використовується лише для масивів
        // числових типів. Рядки залишаються звичайними Array.

        const bool typedArray =
            useTypedArrays &&
            !scalar &&
            (result.valueType != GpuValueType::String);

        // ========================================
        // 2. Готуємо контейнери результату.
        // ========================================

        Array restored = Array::New(
            env,
            (!scalar && !typedArray)
                ? static_cast<uint32_t>(count)
                : 0
        );

        Value typedRestored = env.Undefined();

        // Скаляр присвоюється безпосередньо output.
        // Звичайні масиви записуються у restored.

        auto emit = [&](
            const size_t index,
            const Value& value
        ) {
            if (scalar) {
                output = value;
            }
            else {
                restored.Set(
                    static_cast<uint32_t>(index),
                    value
                );
            }
        };

        // Створення TypedArray із передаванням володіння буфером.
        auto restoreTypedArray = [&]() -> FormatterStatus {

            if (transferableResult == nullptr) {

                error =
                    "TypedArray restoration requires transferable result storage.";

                return FormatterStatus::InternalError;
            }

            return CreateTypedArrayFromResult(
                env,
                *transferableResult,
                typedRestored,
                error
            );
        };

        // ========================================
        // 3. Перетворюємо бінарні значення.
        // ========================================

        switch (result.valueType) {
            // ------------------------------------
            // Int32
            // ------------------------------------
            case GpuValueType::Int32: {
                if (
                    !HasValidBufferSize(result, sizeof(int32_t)) ||
                    !result.stringOffsets.empty()
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Int32 result buffer."
                    );
                }

                if (typedArray) {

                    const FormatterStatus status = restoreTypedArray();

                    if (status != FormatterStatus::Success) {
                        output = env.Undefined();
                        return status;
                    }
                }
                else {
                    for (size_t i = 0; i < count; ++i) {

                        const int32_t value = ReadPod<int32_t>(
                            result.Data(),
                            i
                        );

                        emit(
                            i,
                            Number::New(env, value)
                        );
                    }
                }
                break;
            }
            // ------------------------------------
            // Int64
            // ------------------------------------
            case GpuValueType::Int64: {
                if (
                    !HasValidBufferSize(result, sizeof(int64_t)) ||
                    !result.stringOffsets.empty()
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Int64 result buffer."
                    );
                }

                if (typedArray) {

                    const FormatterStatus status = restoreTypedArray();

                    if (status != FormatterStatus::Success) {
                        output = env.Undefined();
                        return status;
                    }
                }
                else {

                    for (size_t i = 0; i < count; ++i) {

                        const int64_t value = ReadPod<int64_t>(
                            result.Data(),
                            i
                        );

                        emit(
                            i,
                            BigInt::New(env, value)
                        );
                    }
                }

                break;
            }
            // ------------------------------------
            // Float32
            // ------------------------------------
            case GpuValueType::Float32: {
                if (
                    !HasValidBufferSize(result, sizeof(float)) ||
                    !result.stringOffsets.empty()
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Float32 result buffer."
                    );
                }
                if (typedArray) {

                    const FormatterStatus status = restoreTypedArray();

                    if (status != FormatterStatus::Success) {
                        output = env.Undefined();
                        return status;
                    }
                }
                else {
                    for (size_t i = 0; i < count; ++i) {
                        const float value = ReadPod<float>(
                            result.Data(),
                            i
                        );

                        emit(
                            i,
                            Number::New(
                                env,
                                static_cast<double>(value)
                            )
                        );
                    }
                }

                break;
            }
            // ------------------------------------
            // Boolean
            // ------------------------------------
            case GpuValueType::Boolean: {

                if (
                    result.ByteSize() != count ||
                    !result.stringOffsets.empty()
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Boolean result buffer."
                    );
                }

                // Перевіряємо всі значення незалежно
                // від формату відновлення.

                for (size_t i = 0; i < count; ++i) {

                    if (result.Data()[i] > 1) {

                        return fail(
                            FormatterStatus::InvalidValue,
                            "Boolean result values must be 0 or 1."
                        );
                    }
                }

                if (typedArray) {

                    const FormatterStatus status = restoreTypedArray();

                    if (status != FormatterStatus::Success) {
                        output = env.Undefined();
                        return status;
                    }
                }
                else {

                    for (size_t i = 0; i < count; ++i) {

                        const uint8_t value = result.Data()[i];

                        // Для скаляра повертаємо JS Boolean.
                        // Для звичайного масиву — числові 0/1.

                        if (scalar) {

                            emit(
                                i,
                                Boolean::New(env, value == 1)
                            );
                        }
                        else {

                            emit(
                                i,
                                Number::New(env, value)
                            );
                        }
                    }
                }

                break;
            }
            // ------------------------------------
            // String
            // ------------------------------------
            case GpuValueType::String: {
                if (
                    count == numeric_limits<size_t>::max() ||
                    result.stringOffsets.size() != count + 1
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid String result offsets."
                    );
                }
                if (
                    result.stringOffsets.front() != 0 ||
                    result.stringOffsets.back() != result.valueBytes.size()
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid String result boundaries."
                    );
                }

                for (size_t i = 0; i < count; ++i) {
                    const size_t start = result.stringOffsets[i];
                    const size_t end = result.stringOffsets[i + 1];

                    if (start > end || end > result.valueBytes.size()) {
                        return fail(
                            FormatterStatus::InvalidValue,
                            "Invalid String offset at index " +
                                to_string(i) + "."
                        );
                    }

                    string value;

                    if (end > start) {
                        value.assign(
                            reinterpret_cast<const char*>(
                                result.Data() + start
                            ),
                            end - start
                        );
                    }
                    emit(
                        i,
                        String::New(env, value)
                    );
                }

                break;
            }
            default: {
                return fail(
                    FormatterStatus::UnsupportedValueType,
                    "Unsupported GPU result value type."
                );
            }
        }

        // ========================================
        // 4. Завершуємо формування JS-результату.
        // ========================================

        if (!scalar) {
            output = (typedArray) ? typedRestored : restored;
        }
        return FormatterStatus::Success;
    }
    catch (const exception& e) {
        error = e.what();
        output = env.Undefined();
        return FormatterStatus::InternalError;
    }
}

} // namespace


// ========================================
// Старий API: Restore()
// ========================================

FormatterStatus OutputFormatter::Restore(
    Env env,
    const PreparedResult& prepared,
    const ResultData& result,
    Value& output,
    string& error
) {

    // Зберігаємо попередню поведінку:
    // звичайні JavaScript Array або скаляр.

    return RestoreResult(
        env,
        prepared,
        result,
        output,
        error,
        false,
        nullptr
    );
}


// ========================================
// Відновлення всіх кінцевих результатів.
// ========================================

FormatterStatus OutputFormatter::RestoreAll(
    Env env,
    const PreparedComputeTask& prepared,
    vector<ResultData>& results,
    Value& output,
    string& error
) {

    error.clear();
    output = env.Undefined();

    const size_t expectedCount = 1 + prepared.additionalResults.size();

    if (results.size() != expectedCount) {
        error = "ComputeTask result count does not match prepared descriptors.";
        return FormatterStatus::InvalidResult;
    }

    // Старий API: повертаємо безпосередньо один результат.
    if (!prepared.namedResults) {

        if (!prepared.additionalResults.empty()) {
            error = "Legacy ComputeTask cannot contain additional results.";
            return FormatterStatus::InvalidResult;
        }

        return Restore(
            env,
            prepared.result,
            results[0],
            output,
            error
        );
    }

    try {

        Object restored = Object::New(env);

        auto restoreNamedResult = [&](
            const PreparedResult& descriptor,
            ResultData& result
        ) -> FormatterStatus {

            if (descriptor.name.empty()) {
                error = "Named ComputeTask result has an empty name.";
                return FormatterStatus::InvalidResult;
            }

            Value restoredValue = env.Undefined();
            string restoreError;

            // Новий API: використовуємо TypedArray
            // для числових масивів.

            const FormatterStatus status = RestoreResult(
                env,
                descriptor,
                result,
                restoredValue,
                restoreError,
                true,
                &result
            );

            if (status != FormatterStatus::Success) {
                error = "Failed to restore ComputeTask result '" + descriptor.name + "': " + restoreError;
                return status;
            }

            restored.Set(
                descriptor.name,
                restoredValue
            );

            return FormatterStatus::Success;
        };

        // Перший результат.
        FormatterStatus status = restoreNamedResult(
            prepared.result,
            results[0]
        );
        if (status != FormatterStatus::Success) {
            return status;
        }

        // Решта результатів.
        for (size_t i = 0; i < prepared.additionalResults.size(); ++i) {
            status = restoreNamedResult(
                prepared.additionalResults[i],
                results[i + 1]
            );
            if (status != FormatterStatus::Success) {
                return status;
            }
        }

        output = restored;
        return FormatterStatus::Success;
    }
    catch (const exception& e) {

        output = env.Undefined();
        error = e.what();

        return FormatterStatus::InternalError;
    }
}
