#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <napi.h>

using namespace std;
using namespace Napi;

// Тип вхідних даних або результату: скаляр чи масив.
enum class ComputeDataType : uint8_t {
    Val,
    Array
};

// Тип значень для передавання в OpenCL.
enum class GpuValueType : uint8_t {
    Int32,
    Int64,
    Float32,
    Boolean,
    String
};

// Підготовлений бінарний буфер.
// Підготовлений бінарний буфер.
struct PreparedBuffer {

    GpuValueType valueType = GpuValueType::Int32;

    size_t elementCount = 0;

    // Власне сховище для скалярів, звичайних масивів і рядків.
    vector<uint8_t> valueBytes;

    // Невласницьке посилання на пам'ять JavaScript TypedArray.
    const uint8_t* externalData = nullptr;

    // Розмір зовнішнього буфера.
    size_t externalByteLength = 0;

    // Сильне посилання на backing ArrayBuffer.
    // Утримує зовнішню пам'ять живою до завершення Worker.
    Napi::Reference<Napi::Object> backingBuffer;

    // true — використовується зовнішня пам'ять.
    // false — використовується valueBytes.
    bool usesExternalData = false;

    // Метадані рядкових значень.
    vector<size_t> stringOffsets;

    // Забороняємо копіювання через невласницький покажчик
    // і N-API reference.
    PreparedBuffer() = default;

    PreparedBuffer(const PreparedBuffer&) = delete;

    PreparedBuffer& operator=(const PreparedBuffer&) = delete;

    // Дозволяємо переміщення між структурами ComputeTask.
    PreparedBuffer(PreparedBuffer&&) = default;

    PreparedBuffer& operator=(PreparedBuffer&&) = default;

    // Отримання адреси даних без копіювання.
    const uint8_t* Data() const noexcept {
        return usesExternalData
            ? externalData
            : valueBytes.data();
    }

    // Фактичний розмір даних.
    size_t ByteSize() const noexcept {
        return usesExternalData
            ? externalByteLength
            : valueBytes.size();
    }
};

// Початковий вхід ComputeTask.
struct PreparedInput {
    ComputeDataType type = ComputeDataType::Array;
    PreparedBuffer data;
};

// Простір посилання на операнд.
enum class OperandSpace : uint8_t {
    Input = 0,
    InstructionOutput = 1
};

// Посилання на початковий вхід або результат інструкції.
struct PreparedOperand {
    OperandSpace space = OperandSpace::Input;
    // Для Input — індекс початкового входу.
    // Для InstructionOutput — абсолютний або відносний індекс.
    int32_t index = 0;
};

// Підготовлена інструкція.
struct PreparedInstruction {
    string operation;

    vector<PreparedOperand> inputs;

    ComputeDataType outputType = ComputeDataType::Array;
    GpuValueType outputValueType = GpuValueType::Int32;
};

// Опис одного кінцевого результату.
struct PreparedResult {
    // Назва результату для JavaScript.
    // Для старого формату result залишається порожньою.
    string name;

    int32_t index = 0;

    ComputeDataType type = ComputeDataType::Array;
    GpuValueType valueType = GpuValueType::Int32;

    uint8_t dimension = 1;

    size_t rows = 0;
    size_t columns = 0;
};

// Підготовлене обчислювальне завдання.
struct PreparedComputeTask {
    vector<PreparedInput> inputs;
    vector<PreparedInstruction> instructions;

    // Основний результат.
    //
    // Для старого API — єдиний результат.
    // Для нового API — перший результат із results[].
    PreparedResult result;

    // Решта результатів нового API.
    vector<PreparedResult> additionalResults;

    // true — використано новий формат results[].
    // false — використано старий формат result.
    bool namedResults = false;
};

// Фактично отриманий результат обчислення.
struct ResultData {

    GpuValueType valueType = GpuValueType::Int32;

    size_t elementCount = 0;

    vector<uint8_t> valueBytes;
    vector<size_t> stringOffsets;
};
