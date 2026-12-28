#include "InputFormatter.h"

// Перевірка об'єкта без масивів та null.

bool IsPlainObject(const Value& value) {
    return value.IsObject() &&
        !value.IsNull() &&
        !value.IsArray() &&
        !value.IsTypedArray();
}

// Перевірка цілого числа з діапазоном Int32.

bool ReadInt32(
    const Value& value,
    int32_t& output
) {

    if (!value.IsNumber()) {
        return false;
    }

    const double number = value.As<Number>().DoubleValue();
    if (
        !isfinite(number) ||
        trunc(number) != number ||
        number < numeric_limits<int32_t>::min() ||
        number > numeric_limits<int32_t>::max()
    ) {
        return false;
    }
    output = static_cast<int32_t>(number);
    return true;
}

// Перевірка розміру, який може бути представлений
// довжиною JavaScript-масиву.

bool ReadSize(
    const Value& value,
    size_t& output
) {

    if (!value.IsNumber()) {
        return false;
    }

    const double number = value.As<Number>().DoubleValue();
    if (
        !isfinite(number) ||
        trunc(number) != number ||
        number < 0 ||
        number > numeric_limits<uint32_t>::max()
    ) {
        return false;
    }
    output = static_cast<size_t>(number);
    return true;
}

// Перетворення "val" / "array".

bool ParseComputeDataType(
    const string& value,
    ComputeDataType& output
) {
    if (value == "val") {
        output = ComputeDataType::Val;
        return true;
    }
    if (value == "array") {
        output = ComputeDataType::Array;
        return true;
    }
    return false;
}

// Перетворення назви типу значень.

bool ParseGpuValueType(
    const string& value,
    GpuValueType& output
) {
    if (value == "int32") {
        output = GpuValueType::Int32;
    }
    else if (value == "int64") {
        output = GpuValueType::Int64;
    }
    else if (value == "float32") {
        output = GpuValueType::Float32;
    }
    else if (value == "boolean") {
        output = GpuValueType::Boolean;
    }
    else if (value == "string") {
        output = GpuValueType::String;
    }
    else {
        return false;
    }
    return true;
}

// Розмір одного елемента у байтах.
// Для String довжина залежить від значення.

size_t GetValueTypeSize(const GpuValueType type) {
    switch (type) {
        case GpuValueType::Int32: {
            return sizeof(int32_t);
        }
        case GpuValueType::Int64: {
            return sizeof(int64_t);
        }
        case GpuValueType::Float32: {
            return sizeof(float);
        }
        case GpuValueType::Boolean: {
            return sizeof(uint8_t);
        }
        case GpuValueType::String: {
            return 0;
        }
    }
    return 0;
}

// ============================================================
// Intel OpenCL host-pointer alignment
//
// Page alignment: 4096 bytes.
// Cache line size: 64 bytes.
//
// CL_MEM_USE_HOST_PTR може використовувати цю пам'ять
// без додаткового копіювання на Intel Processor Graphics.
// ============================================================

// Додавання POD-значення до бінарного буфера.

template<typename T>
void AppendPod(
    PreparedBuffer& output,
    const T& value
) {

    const size_t offset = output.valueBytes.size();

    output.valueBytes.resize(
        offset + sizeof(T)
    );

    memcpy(
        output.valueBytes.data() + offset,
        &value,
        sizeof(T)
    );
}

// Додавання одного значення відповідно до заданого типу.

FormatterStatus AppendValue(
    const Value& value,
    const GpuValueType valueType,
    PreparedBuffer& output,
    const size_t index,
    const bool allowNumericBoolean,
    string& error
) {

    switch (valueType) {
        case GpuValueType::Int32: {

            int32_t converted = 0;

            if (!ReadInt32(value, converted)) {
                error = "Invalid int32 value at index " + to_string(index) + ".";
                return FormatterStatus::InvalidValue;
            }

            AppendPod(output, converted);
            break;
        }
        case GpuValueType::Int64: {

            if (!value.IsBigInt()) {
                error = "Expected BigInt int64 value at index " + to_string(index) + ".";
                return FormatterStatus::InvalidValue;
            }

            bool lossless = false;

            const int64_t converted = value.As<BigInt>().Int64Value(
                &lossless
            );

            if (!lossless) {
                error = "Invalid int64 value at index " + to_string(index) + ".";
                return FormatterStatus::InvalidValue;
            }

            AppendPod(output, converted);
            break;
        }
        case GpuValueType::Float32: {

            if (!value.IsNumber()) {
                error = "Expected Number float32 value at index " + to_string(index) + ".";
                return FormatterStatus::InvalidValue;
            }

            const double number = value.As<Number>().DoubleValue();

            if (
                !isfinite(number) ||
                number < -numeric_limits<float>::max() ||
                number > numeric_limits<float>::max()
            ) {
                error = "Invalid float32 value at index " + to_string(index) + ".";
                return FormatterStatus::InvalidValue;
            }

            const float converted = static_cast<float>(number);

            if (!isfinite(converted)) {
                error = "Invalid float32 value at index " + to_string(index) + ".";
                return FormatterStatus::InvalidValue;
            }

            AppendPod(output, converted);
            break;
        }
        case GpuValueType::Boolean: {

            uint8_t converted = 0;

            if (value.IsBoolean()) {
                converted = value.As<Boolean>().Value() ? 1 : 0;
            }
            else if (allowNumericBoolean && value.IsNumber()) {

                const double number = value.As<Number>().DoubleValue();

                if (number != 0 && number != 1) {
                    error = "Boolean array values must be 0 or 1.";
                    return FormatterStatus::InvalidValue;
                }

                converted = static_cast<uint8_t>(number);

            }
            else {
                error = "Invalid boolean value at index " + to_string(index) + ".";
                return FormatterStatus::InvalidValue;
            }

            AppendPod(output, converted);

            break;
        }
        case GpuValueType::String: {

            if (!value.IsString()) {
                error = "Expected String value at index " + to_string(index) + ".";
                return FormatterStatus::InvalidValue;
            }

            const string converted = value.As<String>().Utf8Value();

            const auto* bytes = reinterpret_cast<const uint8_t*>(
                converted.data()
            );

            if (!converted.empty()) {
                output.valueBytes.insert(
                    output.valueBytes.end(),
                    bytes,
                    bytes + converted.size()
                );
            }

            output.stringOffsets.push_back(
                output.valueBytes.size()
            );

            break;
        }
        default: {
            error = "Unsupported GPU value type.";
            return FormatterStatus::UnsupportedValueType;
        }
    }
    return FormatterStatus::Success;
}

// Форматування TypedArray.
// Тип TypedArray повинен точно відповідати valueType.

// Форматування TypedArray без копіювання.
// Зберігається покажчик на пам'ять JavaScript
// та сильне посилання на backing ArrayBuffer.

FormatterStatus PrepareTypedArray(
    const Value& data,
    const GpuValueType valueType,
    PreparedBuffer& output,
    string& error
) {

    if (!data.IsTypedArray()) {
        error = "Expected a TypedArray.";
        return FormatterStatus::InvalidInput;
    }
    if (valueType == GpuValueType::String) {
        error = "String values cannot use TypedArray.";
        return FormatterStatus::InvalidValue;
    }

    // ----------------------------------------
    // 1. Визначаємо очікуваний тип TypedArray.
    // ----------------------------------------

    napi_typedarray_type expectedType;

    switch (valueType) {
        case GpuValueType::Int32: {
            expectedType = napi_int32_array;
            break;
        }
        case GpuValueType::Int64: {
            expectedType = napi_bigint64_array;
            break;
        }
        case GpuValueType::Float32: {
            expectedType = napi_float32_array;
            break;
        }
        case GpuValueType::Boolean: {
            expectedType = napi_uint8_array;
            break;
        }
        default: {
            error = "Unsupported TypedArray value type.";
            return FormatterStatus::UnsupportedValueType;
        }
    }

    // ----------------------------------------
    // 2. Отримуємо метадані TypedArray.
    // ----------------------------------------

    const Napi::Env env = data.Env();

    napi_typedarray_type actualType{};
    size_t count = 0;

    void* typedArrayData = nullptr;
    napi_value backingBufferValue = nullptr;

    const napi_status typedArrayStatus =
        napi_get_typedarray_info(
            env,
            data,
            &actualType,
            &count,
            &typedArrayData,
            &backingBufferValue,
            nullptr
        );

    if (typedArrayStatus != napi_ok) {
        error = "Failed to retrieve TypedArray information.";
        return FormatterStatus::InvalidInput;
    }
    if (actualType != expectedType) {
        error = "TypedArray type does not match valueType.";
        return FormatterStatus::InvalidValue;
    }

    const size_t elementSize = GetValueTypeSize(valueType);

    if (elementSize == 0) {
        error = "Unsupported TypedArray element size.";
        return FormatterStatus::UnsupportedValueType;
    }
    if (count > numeric_limits<size_t>::max() / elementSize) {
        error = "TypedArray byte length overflow.";
        return FormatterStatus::InvalidInput;
    }

    const size_t byteLength = count * elementSize;
    if (byteLength > 0 && typedArrayData == nullptr) {
        error = "TypedArray contains data but has no valid data pointer.";
        return FormatterStatus::InvalidInput;
    }

    // ----------------------------------------
    // 3. Перевіряємо backing buffer.
    // ----------------------------------------

    bool isArrayBuffer = false;

    if (
        napi_is_arraybuffer(
            env,
            backingBufferValue,
            &isArrayBuffer
        ) != napi_ok ||
        !isArrayBuffer
    ) {
        error =
            "TypedArray must be backed by a regular ArrayBuffer. "
            "SharedArrayBuffer is not supported.";

        return FormatterStatus::InvalidInput;
    }

    // Забороняємо використання вже від'єднаного ArrayBuffer.

    bool isDetached = false;

    if (
        napi_is_detached_arraybuffer(
            env,
            backingBufferValue,
            &isDetached
        ) != napi_ok ||
        isDetached
    ) {
        error = "TypedArray backing ArrayBuffer is detached.";
        return FormatterStatus::InvalidInput;
    }

    // Resizable ArrayBuffer не можна використовувати,
    // оскільки його розширення або скорочення може
    // змінити адресу зовнішніх даних під час виконання Worker.

    Object backingBufferObject(env, backingBufferValue);

    Value resizableValue = backingBufferObject.Get("resizable");

    if (
        resizableValue.IsBoolean() &&
        resizableValue.As<Boolean>().Value()
    ) {
        error = "Resizable ArrayBuffer is not supported " "for asynchronous zero-copy input.";
        return FormatterStatus::InvalidInput;
    }

    // ----------------------------------------
    // 4. Перевіряємо Boolean.
    // ----------------------------------------

    // Boolean передається як Uint8Array зі значеннями 0 або 1.

    if (valueType == GpuValueType::Boolean) {

        const auto* values = static_cast<const uint8_t*>(typedArrayData);

        for (size_t i = 0; i < count; ++i) {
            if (values[i] > 1) {
                error = "Boolean TypedArray values must be 0 or 1.";
                return FormatterStatus::InvalidValue;
            }
        }
    }

    // ----------------------------------------
    // 5. Створюємо сильне посилання.
    // ----------------------------------------

    // Після завершення InputFormatter локальні Napi::Value
    // більше не гарантують життя backing ArrayBuffer.
    //
    // Reference із лічильником 1 утримує його до завершення
    // життєвого циклу PreparedComputeTask.

    Reference<Object> backingBufferReference = Reference<Object>::New(
        backingBufferObject,
        1
    );

    // ----------------------------------------
    // 6. Зберігаємо зовнішні дані.
    // ----------------------------------------

    output.elementCount = count;

    // napi_get_typedarray_info повертає адресу вже
    // з урахуванням byteOffset.
    //
    // Тому додатково застосовувати ByteOffset не потрібно.

    output.externalData = static_cast<const uint8_t*>(typedArrayData);

    output.externalByteLength = byteLength;
    output.backingBuffer = move(backingBufferReference);
    output.usesExternalData = true;

    // Копіювання в valueBytes не виконується.

    output.valueBytes.clear();
    output.stringOffsets.clear();

    return FormatterStatus::Success;
}

// Форматування одного початкового входу.

FormatterStatus InputFormatter::PrepareInput(
    const Object& input,
    PreparedInput& output,
    string& error
) {

    output = PreparedInput{};
    error.clear();

    try {

        if (
            !input.Has("data") ||
            !input.Has("type") ||
            !input.Has("valueType")
        ) {
            error = "Input must contain data, type and valueType.";

            return FormatterStatus::InvalidInput;
        }

        Value data = input.Get("data");
        Value typeValue = input.Get("type");
        Value valueTypeValue = input.Get("valueType");

        if (
            data.IsUndefined() ||
            data.IsNull() ||
            !typeValue.IsString() ||
            !valueTypeValue.IsString()
        ) {
            error = "Input contains invalid field values.";

            return FormatterStatus::InvalidInput;
        }

        const string typeName = typeValue.As<String>().Utf8Value();
        const string valueTypeName = valueTypeValue.As<String>().Utf8Value();

        if (!ParseComputeDataType(typeName, output.type)) {
            error = "Unsupported input type: " + typeName;
            return FormatterStatus::InvalidInput;
        }
        if (!ParseGpuValueType(valueTypeName, output.data.valueType)) {
            error = "Unsupported input valueType: " + valueTypeName;
            return FormatterStatus::UnsupportedValueType;
        }

        // Для рядків перший offset завжди дорівнює нулю.

        if (output.data.valueType == GpuValueType::String) {
            output.data.stringOffsets.push_back(0);
        }

        // Скалярне значення.

        if (output.type == ComputeDataType::Val) {

            if (data.IsArray() || data.IsTypedArray()) {
                error = "Scalar input data must not be an array.";
                return FormatterStatus::InvalidInput;
            }

            FormatterStatus status = AppendValue(
                data,
                output.data.valueType,
                output.data,
                0,
                false,
                error
            );
            if (status != FormatterStatus::Success) {
                output = PreparedInput{};
                return status;
            }

            output.data.elementCount = 1;

            return FormatterStatus::Success;
        }

        // Масив значень.

        if (data.IsTypedArray()) {

            FormatterStatus status = PrepareTypedArray(
                data,
                output.data.valueType,
                output.data,
                error
            );

            if (status != FormatterStatus::Success) {
                output = PreparedInput{};
                return status;
            }

            return FormatterStatus::Success;
        }

        if (!data.IsArray()) {
            error = "Array input data must be a JavaScript Array or TypedArray.";
            return FormatterStatus::InvalidInput;
        }

        Array inputArray = data.As<Array>();

        const size_t count = inputArray.Length();
        for (size_t i = 0; i < count; ++i) {

            Value element = inputArray.Get(
                static_cast<uint32_t>(i)
            );

            FormatterStatus status = AppendValue(
                element,
                output.data.valueType,
                output.data,
                i,
                true,
                error
            );
            if (status != FormatterStatus::Success) {
                output = PreparedInput{};
                return status;
            }
        }
        output.data.elementCount = count;

        return FormatterStatus::Success;
    }
    catch (const exception& e) {
        output = PreparedInput{};
        error = e.what();
        return FormatterStatus::InternalError;
    }
}

// Форматування однієї інструкції.

FormatterStatus InputFormatter::PrepareInstruction(
    const Object& instruction,
    PreparedInstruction& output,
    const size_t instructionIndex,
    const size_t inputsCount,
    string& error
) {

    output = PreparedInstruction{};
    error.clear();

    if (
        !instruction.Has("operation") ||
        !instruction.Has("input") ||
        !instruction.Has("outputType") ||
        !instruction.Has("outputValueType")
    ) {
        error = "Instruction must contain operation, input, outputType and outputValueType.";
        return FormatterStatus::InvalidInstruction;
    }

    Value operationValue = instruction.Get("operation");
    Value inputValue = instruction.Get("input");
    Value outputTypeValue = instruction.Get("outputType");
    Value outputValueTypeValue = instruction.Get("outputValueType");

    if (
        !operationValue.IsString() ||
        !inputValue.IsArray() ||
        !outputTypeValue.IsString() ||
        !outputValueTypeValue.IsString()
    ) {
        error = "Instruction contains invalid field types.";
        return FormatterStatus::InvalidInstruction;
    }

    output.operation = operationValue.As<String>().Utf8Value();
    if (output.operation.empty()) {
        error = "Instruction operation must not be empty.";
        return FormatterStatus::InvalidInstruction;
    }

    const string outputTypeName = outputTypeValue.As<String>().Utf8Value();
    const string outputValueTypeName = outputValueTypeValue.As<String>().Utf8Value();

    if (!ParseComputeDataType(outputTypeName, output.outputType)) {
        error = "Invalid instruction outputType.";
        return FormatterStatus::InvalidInstruction;
    }
    if (!ParseGpuValueType(outputValueTypeName, output.outputValueType)) {
        error = "Unsupported instruction outputValueType.";
        return FormatterStatus::UnsupportedValueType;
    }

    Array operands = inputValue.As<Array>();

    if (operands.Length() == 0) {
        error = "Instruction input must contain at least one operand.";
        return FormatterStatus::InvalidOperand;
    }

    output.inputs.reserve(operands.Length());

    for (uint32_t i = 0; i < operands.Length(); ++i) {

        Value operandValue = operands.Get(i);

        if (!operandValue.IsArray()) {
            error = "Each operand reference must be a two-element array.";
            return FormatterStatus::InvalidOperand;
        }

        Array operand = operandValue.As<Array>();

        if (operand.Length() != 2) {
            error = "Each operand reference must contain [space, index].";
            return FormatterStatus::InvalidOperand;
        }

        int32_t space = 0;
        int32_t index = 0;

        if (
            !ReadInt32(operand.Get(uint32_t(0)), space) ||
            !ReadInt32(operand.Get(uint32_t(1)), index)
        ) {
            error = "Operand space and index must be Int32 integers.";
            return FormatterStatus::InvalidOperand;
        }

        PreparedOperand preparedOperand;

        if (space == 0) {

            if (
                index < 0 ||
                static_cast<size_t>(index) >= inputsCount
            ) {
                error = "Operand references an invalid initial input index.";
                return FormatterStatus::InvalidOperand;
            }

            preparedOperand.space = OperandSpace::Input;
            preparedOperand.index = index;
        }
        else if (space == 1) {

            if (index < 0) {
                const int64_t targetIndex = static_cast<int64_t>(instructionIndex) + index;
                if (targetIndex < 0) {
                    error = "Relative operand references an instruction before the task start.";
                    return FormatterStatus::InvalidOperand;
                }
            }
            else if (static_cast<size_t>(index) >= instructionIndex) {
                error = "Instruction may reference only an earlier instruction output.";
                return FormatterStatus::InvalidOperand;
            }

            preparedOperand.space = OperandSpace::InstructionOutput;
            preparedOperand.index = index;
        }
        else {
            error = "Operand space must be 0 (input) or 1 (instruction output).";
            return FormatterStatus::InvalidOperand;
        }

        output.inputs.push_back(preparedOperand);
    }

    return FormatterStatus::Success;
}

// Форматування опису кінцевого результату.

FormatterStatus InputFormatter::PrepareResult(
    const Object& result,
    PreparedResult& output,
    const size_t instructionsCount,
    string& error
) {

    output = PreparedResult{};
    error.clear();

    if (
        !result.Has("index") ||
        !result.Has("type") ||
        !result.Has("valueType") ||
        !result.Has("details")
    ) {
        error = "ComputeTask result must contain index, type, valueType and details.";
        return FormatterStatus::InvalidResult;
    }

    Value indexValue = result.Get("index");
    Value typeValue = result.Get("type");
    Value valueTypeValue = result.Get("valueType");
    Value detailsValue = result.Get("details");

    if (
        !typeValue.IsString() ||
        !valueTypeValue.IsString() ||
        !IsPlainObject(detailsValue)
    ) {
        error = "ComputeTask result contains invalid field types.";
        return FormatterStatus::InvalidResult;
    }
    if (!ReadInt32(indexValue, output.index)) {
        error = "Result index must be a non-negative Int32 integer.";
        return FormatterStatus::InvalidResult;
    }
    if (
        output.index < 0 ||
        static_cast<size_t>(output.index) >= instructionsCount
    ) {
        error = "ComputeTask result index is outside the instructions array.";
        return FormatterStatus::InvalidResult;
    }

    const string typeName = typeValue.As<String>().Utf8Value();
    const string valueTypeName = valueTypeValue.As<String>().Utf8Value();

    if (!ParseComputeDataType(typeName, output.type)) {
        error = "Invalid result type.";
        return FormatterStatus::InvalidResult;
    }
    if (!ParseGpuValueType(valueTypeName, output.valueType)) {
        error = "Unsupported result valueType.";
        return FormatterStatus::UnsupportedValueType;
    }

    Object details = detailsValue.As<Object>();

    if (!details.Has("d")) {
        error = "Result details must contain dimension d.";
        return FormatterStatus::InvalidResult;
    }

    int32_t dimension = 0;

    if (!ReadInt32(details.Get("d"), dimension)) {
        error = "Result dimension must be an integer.";
        return FormatterStatus::InvalidResult;
    }

    if (dimension != 1 && dimension != 2) {
        error = "Currently supported result dimensions are 1 and 2.";
        return FormatterStatus::InvalidResult;
    }
    if (
        output.type == ComputeDataType::Val &&
        dimension != 1
    ) {
        error = "Scalar result must have dimension 1.";
        return FormatterStatus::InvalidResult;
    }

    output.dimension = static_cast<uint8_t>(dimension);

    if (dimension == 2) {
        if (
            !details.Has("rows") ||
            !details.Has("columns") ||
            !ReadSize(details.Get("rows"), output.rows) ||
            !ReadSize(details.Get("columns"), output.columns)
        ) {
            error = "A two-dimensional result must contain non-negative integer rows and columns.";
            return FormatterStatus::InvalidResult;
        }
        if (
            output.columns != 0 &&
            output.rows > numeric_limits<size_t>::max() / output.columns
        ) {
            error = "Result dimensions overflow the supported size.";
            return FormatterStatus::InvalidResult;
        }
    }

    return FormatterStatus::Success;
}

// Основний метод форматування ComputeTask.

FormatterStatus InputFormatter::Prepare(
    const Object& task,
    PreparedComputeTask& output,
    string& error
) {

    output = PreparedComputeTask{};
    error.clear();

    try {

        const bool hasSingleResult = task.Has("result");
        const bool hasMultipleResults = task.Has("results");
        if (
            !task.Has("inputs") ||
            !task.Has("instructions") ||
            hasSingleResult == hasMultipleResults
        ) {
            error =
                "ComputeTask must contain inputs, instructions and either result or results.";

            return FormatterStatus::InvalidTask;
        }

        Value inputsValue = task.Get("inputs");
        Value instructionsValue = task.Get("instructions");

        if (!inputsValue.IsArray() || !instructionsValue.IsArray()) {
            error = "ComputeTask contains invalid top-level field types.";
            return FormatterStatus::InvalidTask;
        }
        if (hasSingleResult && !IsPlainObject(task.Get("result"))) {
            error = "ComputeTask result must be an object.";
            return FormatterStatus::InvalidResult;
        }
        if (hasMultipleResults && !task.Get("results").IsArray()) {
            error = "ComputeTask results must be an array.";
            return FormatterStatus::InvalidResult;
        }

        Array inputs = inputsValue.As<Array>();
        Array instructions = instructionsValue.As<Array>();

        if (inputs.Length() == 0) {
            error = "ComputeTask inputs must not be empty.";
            return FormatterStatus::InvalidInput;
        }
        if (instructions.Length() == 0) {
            error = "ComputeTask instructions must not be empty.";
            return FormatterStatus::InvalidInstruction;
        }

        // 1. Початкові входи.

        output.inputs.reserve(inputs.Length());

        for (uint32_t i = 0; i < inputs.Length(); ++i) {

            Value inputValue = inputs.Get(i);

            if (!IsPlainObject(inputValue)) {
                error = "Each ComputeTask input must be an object.";
                output = PreparedComputeTask{};
                return FormatterStatus::InvalidInput;
            }

            PreparedInput& preparedInput = output.inputs.emplace_back();

            FormatterStatus status = PrepareInput(
                inputValue.As<Object>(),
                preparedInput,
                error
            );

            if (status != FormatterStatus::Success) {
                output = PreparedComputeTask{};
                return status;
            }
        }

        // 2. Інструкції.

        output.instructions.reserve(instructions.Length());

        for (uint32_t i = 0; i < instructions.Length(); ++i) {

            Value instructionValue = instructions.Get(i);

            if (!IsPlainObject(instructionValue)) {
                error = "Each ComputeTask instruction must be an object.";
                output = PreparedComputeTask{};
                return FormatterStatus::InvalidInstruction;
            }

            PreparedInstruction& preparedInstruction = output.instructions.emplace_back();

            FormatterStatus status = PrepareInstruction(
                instructionValue.As<Object>(),
                preparedInstruction,
                i,
                output.inputs.size(),
                error
            );

            if (status != FormatterStatus::Success) {
                output = PreparedComputeTask{};
                return status;
            }
        }

        // 3. Опис кінцевих результатів.

        auto prepareAndValidateResult = [&](
            const Object& resultObject,
            PreparedResult& preparedResult
        ) -> FormatterStatus {

            FormatterStatus status = PrepareResult(
                resultObject,
                preparedResult,
                output.instructions.size(),
                error
            );
            if (status != FormatterStatus::Success) {
                return status;
            }

            // Тип результату повинен відповідати виходу
            // інструкції, на яку посилається його index.

            const PreparedInstruction& resultInstruction = output.instructions[preparedResult.index];
            if (
                preparedResult.type != resultInstruction.outputType ||
                preparedResult.valueType != resultInstruction.outputValueType
            ) {
                error = "ComputeTask result type must match the referenced instruction output.";
                return FormatterStatus::InvalidResult;
            }
            return FormatterStatus::Success;
        };

        // --------------------------------------------------------
        // Старий формат: result
        // --------------------------------------------------------

        if (hasSingleResult) {

            PreparedResult& preparedResult = output.result;

            FormatterStatus status = prepareAndValidateResult(
                task.Get("result").As<Object>(),
                preparedResult
            );

            if (status != FormatterStatus::Success) {
                output = PreparedComputeTask{};
                return status;
            }
            return FormatterStatus::Success;
        }

        // --------------------------------------------------------
        // Новий формат: results[]
        // --------------------------------------------------------

        Array results = task.Get("results").As<Array>();

        if (results.Length() == 0) {
            error = "ComputeTask results must not be empty.";
            output = PreparedComputeTask{};
            return FormatterStatus::InvalidResult;
        }

        unordered_set<string> resultNames;

        output.additionalResults.reserve(results.Length() - 1);
        output.namedResults = true;

        for (uint32_t i = 0; i < results.Length(); ++i) {

            Value resultValue = results.Get(i);

            if (!IsPlainObject(resultValue)) {
                error = "Each ComputeTask result must be an object.";
                output = PreparedComputeTask{};
                return FormatterStatus::InvalidResult;
            }

            Object resultObject = resultValue.As<Object>();

            // Кожен результат нового формату повинен мати назву.

            if (!resultObject.Has("name") || !resultObject.Get("name").IsString()) {
                error = "Each named result must contain a string name.";
                output = PreparedComputeTask{};
                return FormatterStatus::InvalidResult;
            }

            const string name = resultObject.Get("name").As<String>().Utf8Value();

            if (name.empty() || name == "__proto__" || name == "constructor" || name == "prototype") {
                error = "Invalid ComputeTask result name.";
                output = PreparedComputeTask{};
                return FormatterStatus::InvalidResult;
            }

            if (!resultNames.insert(name).second) {
                error = "Duplicate ComputeTask result name: " + name + ".";
                output = PreparedComputeTask{};
                return FormatterStatus::InvalidResult;
            }

            PreparedResult preparedResult;

            FormatterStatus status = prepareAndValidateResult(
                resultObject,
                preparedResult
            );

            if (status != FormatterStatus::Success) {
                output = PreparedComputeTask{};
                return status;
            }

            preparedResult.name = name;

            if (i == 0) {
                // Перший результат зберігаємо в result
                // для сумісності з наявною структурою.
                output.result = move(preparedResult);
            }
            else {
                output.additionalResults.push_back(
                    move(preparedResult)
                );
            }
        }

        return FormatterStatus::Success;
    }
    catch (const exception& e) {
        output = PreparedComputeTask{};
        error = e.what();
        return FormatterStatus::InternalError;
    }
}
