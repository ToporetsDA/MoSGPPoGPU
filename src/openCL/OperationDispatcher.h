#pragma once

#include "../data/PreparedData.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Тип виконання операції
enum class OperationKind : uint8_t {
    // Поелементні операції.
    ElementwiseUnary,
    ElementwiseBinary,
    // Спеціалізовані операції.
    HasInt32,
    AncestorAccess,
    ActivityAncestorAccess
};

// Інформація про вже визначений операнд
struct OperationOperandInfo {

    ComputeDataType dataType = ComputeDataType::Array;
    GpuValueType valueType = GpuValueType::Int32;

    size_t elementCount = 0;

    // Потрібне для перевірки розмірності ancestorAccess
    bool hasInt32ScalarValue = false;
    int32_t int32ScalarValue = 0;
};

// Опис способу виконання інструкції
struct OperationDescriptor {

    string kernelName;

    OperationKind kind = OperationKind::ElementwiseBinary;

    GpuValueType outputValueType = GpuValueType::Int32;

    // Кількість work-items для OpenCL NDRange
    size_t workItemCount = 0;
};

class OperationDispatcher final {

public:

    static bool Resolve(
        const PreparedInstruction& instruction,
        const vector<OperationOperandInfo>& operands,
        OperationDescriptor& output,
        string& error
    );
};
