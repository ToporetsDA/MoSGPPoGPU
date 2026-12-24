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
struct PreparedBuffer {

    GpuValueType valueType = GpuValueType::Int32;

    size_t elementCount = 0;

    vector<uint8_t> valueBytes;
    vector<size_t> stringOffsets;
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

// Опис кінцевого результату.
struct PreparedResult {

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

    PreparedResult result;
};

// Фактично отриманий результат обчислення.
struct ResultData {

    GpuValueType valueType = GpuValueType::Int32;

    size_t elementCount = 0;

    vector<uint8_t> valueBytes;
    vector<size_t> stringOffsets;
};
