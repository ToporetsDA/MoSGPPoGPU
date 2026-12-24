#include "OutputFormatter.h"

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
    if (
        result.elementCount >
        numeric_limits<size_t>::max() / elementSize
    ) {
        return false;
    }

    return result.valueBytes.size() == result.elementCount * elementSize;
}

}

// Основний метод відновлення кінцевого результату.

FormatterStatus OutputFormatter::Restore(
    Env env,
    const PreparedResult& prepared,
    const ResultData& result,
    Value& output,
    string& error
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

        // 1. Перевіряємо опис результату.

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

        if (
            prepared.dimension != 1 &&
            prepared.dimension != 2
        ) {
            return fail(
                FormatterStatus::InvalidResult,
                "Invalid result dimension."
            );
        }
        if (
            scalar &&
            prepared.dimension != 1
        ) {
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

            const size_t expectedCount = prepared.rows * prepared.columns;

            if (count != expectedCount) {
                return fail(
                    FormatterStatus::InvalidResult,
                    "Result element count does not match rows * columns."
                );
            }
        }

        // 2. Готуємо контейнер результату.

        Array restored = Array::New(
            env,
            scalar ? 0 : static_cast<uint32_t>(count)
        );

        // Скаляр присвоюється безпосередньо output.
        // Масивні значення записуються у restored.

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

        // 3. Перетворюємо бінарні значення.

        switch (result.valueType) {
            case GpuValueType::Int32: {

                if (
                    !HasValidBufferSize(
                        result,
                        sizeof(int32_t)
                    ) ||
                    !result.stringOffsets.empty()
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Int32 result buffer."
                    );
                }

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

                break;
            }
            case GpuValueType::Int64: {

                if (
                    !HasValidBufferSize(
                        result,
                        sizeof(int64_t)
                    ) ||
                    !result.stringOffsets.empty()
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Int64 result buffer."
                    );
                }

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

                break;
            }
            case GpuValueType::Float32: {

                if (
                    !HasValidBufferSize(
                        result,
                        sizeof(float)
                    ) ||
                    !result.stringOffsets.empty()
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Float32 result buffer."
                    );
                }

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

                break;
            }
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

                for (size_t i = 0; i < count; ++i) {

                    const uint8_t value = result.valueBytes[i];

                    if (value > 1) {
                        return fail(
                            FormatterStatus::InvalidValue,
                            "Boolean result values must be 0 or 1."
                        );
                    }

                    // Для масиву зберігаємо числові 0/1,
                    // оскільки поточний JS-код перевіряє
                    // саме ці значення.
                    //
                    // Для скаляра повертаємо JS Boolean.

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

                break;
            }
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
                    result.stringOffsets.back() !=
                        result.valueBytes.size()
                ) {
                    return fail(
                        FormatterStatus::InvalidValue,
                        "Invalid String result boundaries."
                    );
                }

                for (size_t i = 0; i < count; ++i) {

                    const size_t start = result.stringOffsets[i];
                    const size_t end = result.stringOffsets[i + 1];

                    if (
                        start > end ||
                        end > result.valueBytes.size()
                    ) {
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

        // 4. Завершуємо формування JS-результату.

        if (!scalar) {
            output = restored;
        }

        return FormatterStatus::Success;
    }
    catch (const exception& e) {
        error = e.what();
        output = env.Undefined();
        return FormatterStatus::InternalError;
    }
}
