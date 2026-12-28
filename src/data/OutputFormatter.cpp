#include "OutputFormatter.h"

#include <cstring>
#include <exception>
#include <limits>

// Допоміжні методи відновлення результатів.
namespace {

// Зчитування одного значення з бінарного буфера.

template<typename T>
T ReadPod(
    const vector<uint8_t>& bytes,
    const size_t index
) {
    T value{};
    memcpy(
        &value,
        bytes.data() + index * sizeof(T),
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
    return result.valueBytes.size() == result.elementCount * elementSize;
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
    const bool useTypedArrays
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
                    Int32Array array = Int32Array::New(env, count);
                    if (!result.valueBytes.empty()) {
                        memcpy(
                            array.Data(),
                            result.valueBytes.data(),
                            result.valueBytes.size()
                        );
                    }
                    typedRestored = array;
                }
                else {
                    for (size_t i = 0; i < count; ++i) {
                        const int32_t value = ReadPod<int32_t>(
                            result.valueBytes,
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

                    BigInt64Array array = BigInt64Array::New(
                        env,
                        count
                    );

                    if (!result.valueBytes.empty()) {
                        memcpy(
                            array.Data(),
                            result.valueBytes.data(),
                            result.valueBytes.size()
                        );
                    }

                    typedRestored = array;
                }
                else {

                    for (size_t i = 0; i < count; ++i) {

                        const int64_t value = ReadPod<int64_t>(
                            result.valueBytes,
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
                    Float32Array array = Float32Array::New(
                        env,
                        count
                    );

                    if (!result.valueBytes.empty()) {
                        memcpy(
                            array.Data(),
                            result.valueBytes.data(),
                            result.valueBytes.size()
                        );
                    }
                    typedRestored = array;
                }
                else {
                    for (size_t i = 0; i < count; ++i) {
                        const float value = ReadPod<float>(
                            result.valueBytes,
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
                    result.valueBytes.size() != count ||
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
                    if (result.valueBytes[i] > 1) {
                        return fail(
                            FormatterStatus::InvalidValue,
                            "Boolean result values must be 0 or 1."
                        );
                    }
                }

                if (typedArray) {
                    Uint8Array array = Uint8Array::New(
                        env,
                        count
                    );
                    if (!result.valueBytes.empty()) {
                        memcpy(
                            array.Data(),
                            result.valueBytes.data(),
                            result.valueBytes.size()
                        );
                    }
                    typedRestored = array;
                }
                else {
                    for (size_t i = 0; i < count; ++i) {
                        const uint8_t value = result.valueBytes[i];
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
                                result.valueBytes.data() + start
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
            output = typedArray
                ? typedRestored
                : restored;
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
        false
    );
}


// ========================================
// Відновлення всіх кінцевих результатів.
// ========================================

FormatterStatus OutputFormatter::RestoreAll(
    Env env,
    const PreparedComputeTask& prepared,
    const vector<ResultData>& results,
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
            const ResultData& result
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
                true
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
