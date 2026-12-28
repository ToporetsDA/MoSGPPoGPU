#include "OperationDispatcher.h"

#include <limits>
#include <utility>

namespace {

struct OperationSignature {
    string operation;
    string kernelName;
    OperationKind kind;
    vector<GpuValueType> inputTypes;
    GpuValueType outputValueType;
};

// Реєстр підтримуваних операцій та комбінацій типів
const vector<OperationSignature>& GetSignatures() {

    static const vector<OperationSignature> signatures = {
        // ========================================
        // Comparison
        // ========================================
        {
            "less",
            "less_i32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Int32, GpuValueType::Int32 },
            GpuValueType::Boolean
        },
        {
            "less",
            "less_i64",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Int64, GpuValueType::Int64 },
            GpuValueType::Boolean
        },
        {
            "less",
            "less_f32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Float32, GpuValueType::Float32 },
            GpuValueType::Boolean
        },
        {
            "bigger",
            "bigger_f32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Float32, GpuValueType::Float32 },
            GpuValueType::Boolean
        },
        {
            "max",
            "max_i32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Int32, GpuValueType::Int32 },
            GpuValueType::Int32
        },
        // ========================================
        // Arithmetic
        // ========================================
        {
            "add",
            "add_i32_f32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Int32, GpuValueType::Float32 },
            GpuValueType::Float32
        },
        {
            "subtract",
            "subtract_i32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Int32, GpuValueType::Int32 },
            GpuValueType::Int32
        },
        {
            "subtract",
            "subtract_i64",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Int64, GpuValueType::Int64 },
            GpuValueType::Int64
        },
        {
            "subtract",
            "subtract_f32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Float32, GpuValueType::Float32 },
            GpuValueType::Float32
        },
        {
            "multiply",
            "multiply_f32_i32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Float32, GpuValueType::Int32 },
            GpuValueType::Float32
        },
        {
            "divide",
            "divide_i32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Int32, GpuValueType::Int32 },
            GpuValueType::Float32
        },
        {
            "divide",
            "divide_i64_f32",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Int64, GpuValueType::Float32 },
            GpuValueType::Float32
        },
        {
            "ceil",
            "ceil_f32",
            OperationKind::ElementwiseUnary,
            { GpuValueType::Float32 },
            GpuValueType::Float32
        },
        // ========================================
        // Logic
        // ========================================
        {
            "invert",
            "invert_bool",
            OperationKind::ElementwiseUnary,
            { GpuValueType::Boolean },
            GpuValueType::Boolean
        },
        {
            "and",
            "and_bool",
            OperationKind::ElementwiseBinary,
            { GpuValueType::Boolean, GpuValueType::Boolean },
            GpuValueType::Boolean
        },
        // ========================================
        // Specialized
        // ========================================
        {
            "has",
            "has_i32",
            OperationKind::HasInt32,
            {
                GpuValueType::Int32,
                GpuValueType::Int32,
                GpuValueType::Int32,
                GpuValueType::Int32
            },
            GpuValueType::Boolean
        },
        {
            "ancestorAccess",
            "ancestor_access",
            OperationKind::AncestorAccess,
            {
                GpuValueType::Boolean,
                GpuValueType::Int32,
                GpuValueType::Int32,
                GpuValueType::Int32
            },
            GpuValueType::Boolean
        },
        {
            "activityAncestorAccess",
            "activity_ancestor_access",
            OperationKind::ActivityAncestorAccess,
            {
                GpuValueType::Int32,
                GpuValueType::Int32,
                GpuValueType::Int32,
                GpuValueType::Int32,
                GpuValueType::Int32
            },
            GpuValueType::Boolean
        }
    };

    return signatures;
}

// Перевірка розмірності скалярного операнда
bool ValidateScalar(
    const OperationOperandInfo& operand,
    size_t index,
    string& error
) {
    if (
        operand.dataType == ComputeDataType::Val &&
        operand.elementCount != 1
    ) {
        error =
            "Scalar operand " + to_string(index) +
            " must contain exactly one element.";

        return false;
    }
    return true;
}


// Визначення кількості work-items для звичайної унарної операції
bool ResolveUnaryWorkItems(
    const PreparedInstruction& instruction,
    const vector<OperationOperandInfo>& operands,
    size_t& outputCount,
    string& error
) {
    if (instruction.outputType != operands[0].dataType) {
        error = "Unary operation output type must match its input structure.";
        return false;
    }
    outputCount = (operands[0].dataType == ComputeDataType::Val)
        ? 1
        : operands[0].elementCount;

    return true;
}

// Визначення кількості work-items для бінарної поелементної операції
//
// Масиви повинні мати однакову довжину.
// Скалярні операнди використовуються через індекс 0
bool ResolveBinaryWorkItems(
    const PreparedInstruction& instruction,
    const vector<OperationOperandInfo>& operands,
    size_t& outputCount,
    string& error
) {
    bool hasArray = false;
    size_t arrayCount = 0;

    for (size_t i = 0; i < operands.size(); ++i) {

        const OperationOperandInfo& operand = operands[i];

        if (operand.dataType == ComputeDataType::Val) {
            continue;
        }
        if (!hasArray) {
            hasArray = true;
            arrayCount = operand.elementCount;
            continue;
        }

        if (operand.elementCount != arrayCount) {
            error = "Array operands of a binary operation " "must have identical lengths.";
            return false;
        }
    }

    const ComputeDataType expectedOutputType = hasArray
        ? ComputeDataType::Array
        : ComputeDataType::Val;

    if (instruction.outputType != expectedOutputType) {
        error = "Binary operation output structure does not match its operands.";
        return false;
    }

    outputCount = hasArray ? arrayCount : 1;

    return true;
}

// Перевірка структури спеціалізованої операції has.
bool ResolveHasWorkItems(
    const PreparedInstruction& instruction,
    const vector<OperationOperandInfo>& operands,
    size_t& outputCount,
    string& error
) {

    if (instruction.outputType != ComputeDataType::Array) {
        error = "has operation must produce an array.";
        return false;
    }

    for (size_t i = 0; i < operands.size(); ++i) {
        if (operands[i].dataType != ComputeDataType::Array) {
            error = "All has operands must be arrays. Invalid operand: " + to_string(i) + ".";
            return false;
        }
    }

    // candidateWeekdays та candidateOwners мають
    // відповідати одним і тим самим кандидатам.
    if (operands[0].elementCount != operands[3].elementCount) {
        error = "has candidateWeekdays and candidateOwners " "must have identical lengths.";
        return false;
    }

    // offsets повинні містити щонайменше початкову межу.
    if (operands[2].elementCount == 0) {
        error = "has selectedWeekdayOffsets must not be empty.";
        return false;
    }

    outputCount = operands[0].elementCount;
    return true;
}

// Перевірка структури спеціалізованої операції ancestorAccess.
bool ResolveAncestorAccessWorkItems(
    const PreparedInstruction& instruction,
    const vector<OperationOperandInfo>& operands,
    size_t& outputCount,
    string& error
) {

    if (instruction.outputType != ComputeDataType::Array) {
        error = "ancestorAccess operation must produce an array.";
        return false;
    }

    // Структура:
    //
    // [0] ownAccess       : Boolean array
    // [1] parentIndices   : Int32 array
    // [2] nodeCount       : Int32 val
    // [3] userCount       : Int32 val

    if (
        operands[0].dataType != ComputeDataType::Array ||
        operands[1].dataType != ComputeDataType::Array ||
        operands[2].dataType != ComputeDataType::Val ||
        operands[3].dataType != ComputeDataType::Val
    ) {
        error = "Invalid ancestorAccess operand structures.";
        return false;
    }
    if (
        !operands[2].hasInt32ScalarValue ||
        !operands[3].hasInt32ScalarValue
    ) {
        error = "ancestorAccess requires readable Int32 scalar dimensions.";
        return false;
    }

    const int32_t nodeCount = operands[2].int32ScalarValue;
    const int32_t userCount = operands[3].int32ScalarValue;

    if (nodeCount <= 0 || userCount <= 0) {
        error = "ancestorAccess nodeCount and userCount must be greater than zero.";
        return false;
    }

    const size_t nodes = static_cast<size_t>(nodeCount);
    const size_t users = static_cast<size_t>(userCount);

    if (nodes > numeric_limits<size_t>::max() / users) {
        error = "ancestorAccess matrix size overflow.";
        return false;
    }

    const size_t matrixSize = nodes * users;

    if (operands[1].elementCount != nodes) {
        error = "ancestorAccess parentIndices length must equal nodeCount.";
        return false;
    }
    if (operands[0].elementCount != matrixSize) {
        error = "ancestorAccess ownAccess length must equal nodeCount * userCount.";
        return false;
    }

    outputCount = matrixSize;

    return true;
}

bool ResolveActivityAncestorAccessWorkItems(
    const PreparedInstruction& instruction,
    const vector<OperationOperandInfo>& operands,
    size_t& outputCount,
    string& error
) {

    if (instruction.outputType != ComputeDataType::Array) {
        error = "activityAncestorAccess operation must produce an array.";
        return false;
    }

    // [0] ownAccess           : Int32 array [nodeCount * userCount]
    // [1] parentIndices       : Int32 array [nodeCount]
    // [2] activityNodeIndices : Int32 array [activityCount]
    // [3] nodeCount           : Int32 val
    // [4] userCount           : Int32 val

    if (
        operands[0].dataType != ComputeDataType::Array ||
        operands[1].dataType != ComputeDataType::Array ||
        operands[2].dataType != ComputeDataType::Array ||
        operands[3].dataType != ComputeDataType::Val ||
        operands[4].dataType != ComputeDataType::Val
    ) {
        error = "Invalid activityAncestorAccess operand structures.";
        return false;
    }
    if (!operands[3].hasInt32ScalarValue || !operands[4].hasInt32ScalarValue) {
        error = "activityAncestorAccess requires readable Int32 scalar dimensions.";
        return false;
    }

    const int32_t nodeCount = operands[3].int32ScalarValue;
    const int32_t userCount = operands[4].int32ScalarValue;
    if (nodeCount <= 0 || userCount <= 0) {
        error = "activityAncestorAccess dimensions must be greater than zero.";
        return false;
    }

    const size_t nodes = static_cast<size_t>(nodeCount);
    const size_t users = static_cast<size_t>(userCount);
    const size_t activities = operands[2].elementCount;

    if (nodes > numeric_limits<size_t>::max() / users) {
        error = "activityAncestorAccess matrix size overflow.";
        return false;
    }
    if (activities == 0 || activities > numeric_limits<size_t>::max() / users) {
        error = "Invalid activityAncestorAccess activity count.";
        return false;
    }
    if (operands[1].elementCount != nodes) {
        error = "activityAncestorAccess parentIndices length must equal nodeCount.";
        return false;
    }
    if (operands[0].elementCount != nodes * users) {
        error = "activityAncestorAccess ownAccess length must equal nodeCount * userCount.";
        return false;
    }

    // Результат: [activityCount, userCount].
    outputCount = activities * users;

    return true;
}

}

// ========================================
// Основний диспетчер
// ========================================

bool OperationDispatcher::Resolve(
    const PreparedInstruction& instruction,
    const vector<OperationOperandInfo>& operands,
    OperationDescriptor& output,
    string& error
) {

    error.clear();
    output = OperationDescriptor{};

    // 1. Кількість операндів повинна відповідати інструкції.
    if (operands.size() != instruction.inputs.size()) {
        error = "Resolved operand count does not match instruction.";
        return false;
    }

    // 2. Перевіряємо структуру скалярних операндів.
    for (size_t i = 0; i < operands.size(); ++i) {
        if (!ValidateScalar(operands[i], i, error)) {
            return false;
        }
    }

    // 3. Шукаємо відповідну сигнатуру операції.

    const OperationSignature* selected = nullptr;

    bool operationFound = false;
    bool operandCountFound = false;

    for (const OperationSignature& signature : GetSignatures()) {

        if (signature.operation != instruction.operation) {
            continue;
        }
        operationFound = true;

        if (signature.inputTypes.size() != operands.size()) {
            continue;
        }
        operandCountFound = true;

        bool typesMatch = true;
        for (size_t i = 0; i < operands.size(); ++i) {
            if (signature.inputTypes[i] != operands[i].valueType) {
                typesMatch = false;
                break;
            }
        }
        if (typesMatch) {
            selected = &signature;
            break;
        }
    }

    if (selected == nullptr) {
        if (!operationFound) {
            error = "Unsupported operation: '" + instruction.operation + "'.";
        }
        else if (!operandCountFound) {
            error = "Invalid operand count for operation '" + instruction.operation + "'.";
        }
        else {
            error = "Unsupported operand value types for operation '" + instruction.operation + "'.";
        }
        return false;
    }

    // 4. Перевіряємо тип вихідних даних.
    if (instruction.outputValueType != selected->outputValueType) {
        error = "Invalid output value type for operation '" + instruction.operation + "'.";
        return false;
    }

    // 5. Визначаємо кількість work-items.

    size_t workItemCount = 0;

    bool valid = false;

    switch (selected->kind) {
        case OperationKind::ElementwiseUnary: {
            valid = ResolveUnaryWorkItems(
                instruction,
                operands,
                workItemCount,
                error
            );
            break;
        }
        case OperationKind::ElementwiseBinary: {
            valid = ResolveBinaryWorkItems(
                instruction,
                operands,
                workItemCount,
                error
            );
            break;
        }
        case OperationKind::HasInt32: {
            valid = ResolveHasWorkItems(
                instruction,
                operands,
                workItemCount,
                error
            );
            break;
        }
        case OperationKind::AncestorAccess: {
            valid = ResolveAncestorAccessWorkItems(
                instruction,
                operands,
                workItemCount,
                error
            );
            break;
        }
        case OperationKind::ActivityAncestorAccess: {
            valid = ResolveActivityAncestorAccessWorkItems(
                instruction,
                operands,
                workItemCount,
                error
            );
            break;
        }
    }

    if (!valid) {
        return false;
    }

    // 6. Формуємо опис виконання.

    output.kernelName = selected->kernelName;
    output.kind = selected->kind;
    output.outputValueType = selected->outputValueType;
    output.workItemCount = workItemCount;

    return true;
}
