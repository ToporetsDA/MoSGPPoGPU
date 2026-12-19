#include "InputFormatter.h"

namespace {

FormatterStatus AppendValue(
    const Value& value,
    PreparedData& output,
    bool& typeInitialized,
    size_t index,
    string& error
) {
    GpuValueType detectedType;

    int32_t intValue = 0;
    uint8_t booleanValue = 0;
    string stringValue;

    // Визначаємо тип і перевіряємо значення.
    if (value.IsNumber()) {
        const double number = value.As<Number>().DoubleValue();

        if (
            !isfinite(number) ||
            trunc(number) != number ||
            number < numeric_limits<int32_t>::min() ||
            number > numeric_limits<int32_t>::max()
        ) {
            error = "Invalid int32 value at index " +
                to_string(index) + ".";

            return FormatterStatus::InvalidValue;
        }

        intValue = static_cast<int32_t>(number);
        detectedType = GpuValueType::Int32;
    }
    else if (value.IsBoolean()) {
        booleanValue = value.As<Boolean>().Value() ? 1 : 0;
        detectedType = GpuValueType::Boolean;
    }
    else if (value.IsString()) {
        stringValue = value.As<String>().Utf8Value();
        detectedType = GpuValueType::String;
    }
    else {
        error = "Unsupported value type at index " + to_string(index) + ".";
        return FormatterStatus::InvalidValue;
    }

    // Визначаємо тип за першим значенням,
    // якщо він ще не був заданий.
    if (!typeInitialized) {
        output.valueType = detectedType;
        typeInitialized = true;

        if (detectedType == GpuValueType::String) {
            output.stringOffsets.push_back(0);
        }
    }

    // В одному PreparedData зберігається один тип значень.
    if (output.valueType != detectedType) {
        error = "Mixed value types are not supported. " "Invalid value at index " + to_string(index) + ".";
        return FormatterStatus::InvalidValue;
    }

    // Додаємо бінарне представлення.
    switch (detectedType) {
        case GpuValueType::Int32: {

            const size_t offset = output.valueBytes.size();
            output.valueBytes.resize(offset + sizeof(int32_t));
            memcpy(
                output.valueBytes.data() + offset,
                &intValue,
                sizeof(int32_t)
            );
            break;
        }
        case GpuValueType::Boolean: {
            output.valueBytes.push_back(booleanValue);
            break;
        }
        case GpuValueType::String: {
            const auto* bytes = reinterpret_cast<const uint8_t*>(stringValue.data());

            output.valueBytes.insert(
                output.valueBytes.end(),
                bytes,
                bytes + stringValue.size()
            );

            output.stringOffsets.push_back(output.valueBytes.size());
            break;
        }
        default: {
            error = "Unsupported GPU value type.";
            return FormatterStatus::UnsupportedNodeType;
        }
    }
    return FormatterStatus::Success;
}

}

// Основний метод форматування ComputeTask.
FormatterStatus InputFormatter::Prepare(
    const Object& task,
    PreparedData& output,
    string& error
) {

    error.clear();
    output = PreparedData{};

    // 1. Перевіряємо operation.
    if (!task.Has("operation") || !task.Get("operation").IsString()) {
        error = "Missing or invalid operation.";
        return FormatterStatus::InvalidTask;
    }
    const string operation = task.Get("operation").As<String>().Utf8Value();
    if (operation.empty()) {
        error = "Operation name is empty.";
        return FormatterStatus::InvalidTask;
    }

    // 2. Перевіряємо structure.
    if (!task.Has("structure") || !task.Get("structure").IsString()) {
        error = "Missing or invalid structure.";
        return FormatterStatus::InvalidStructure;
    }

    const string structure = task.Get("structure").As<String>().Utf8Value();

    // 3. Перевіряємо details.
    if (!task.Has("details")) {
        error = "Missing task details.";
        return FormatterStatus::InvalidDetails;
    }

    Value detailsValue = task.Get("details");
    if (
        !detailsValue.IsObject() ||
        detailsValue.IsNull() ||
        detailsValue.IsArray()
    ) {
        error = "Task details must be an object.";
        return FormatterStatus::InvalidDetails;
    }

    Object details = detailsValue.As<Object>();

    // 4. Перевіряємо input.
    if (!task.Has("input") || !task.Get("input").IsArray()) {
        error = "Task input must be an array.";
        return FormatterStatus::InvalidInput;
    }

    Array input = task.Get("input").As<Array>();

    // 5. Визначаємо тип структури.

    if (structure == "val") {
        return HandleVal(
            input,
            details,
            output,
            error
        );
    }

    if (structure == "array") {

        return HandleArray(
            input,
            details,
            output,
            error
        );
    }

    if (structure == "tree") {
        return HandleTree(
            input,
            details,
            output,
            error
        );
    }

    error = "Unsupported input structure: " + structure;
    return FormatterStatus::InvalidStructure;
}

// Форматування масиву простих значень.
FormatterStatus InputFormatter::HandleVal(
    const Array& input,
    const Object& details,
    PreparedData& output,
    string& error
) {
    output = PreparedData{};
    error.clear();

    try {
        if (!details.Has("nodeType") || !details.Get("nodeType").IsString()) {
            error = "Missing or invalid nodeType.";
            return FormatterStatus::InvalidDetails;
        }

        const string nodeType = details.Get("nodeType").As<String>().Utf8Value();

        // Для val тип задається явно.
        if (nodeType == "int32") {
            output.valueType = GpuValueType::Int32;
        }
        else if (nodeType == "boolean") {
            output.valueType = GpuValueType::Boolean;
        }
        else if (nodeType == "string") {
            output.valueType = GpuValueType::String;
            output.stringOffsets.push_back(0);
        }
        else {
            error = "Unsupported val nodeType: " + nodeType;
            return FormatterStatus::UnsupportedNodeType;
        }

        bool typeInitialized = true;

        const size_t count = input.Length();

        for (size_t i = 0; i < count; ++i) {

            Value element = input.Get(static_cast<uint32_t>(i));

            FormatterStatus status = AppendValue(
                element,
                output,
                typeInitialized,
                i,
                error
            );

            if (status != FormatterStatus::Success) {
                output = PreparedData{};
                return status;
            }
        }

        output.structure = DataStructure::Val;
        output.elementCount = count;
        output.sourceIndices.resize(count);

        iota(
            output.sourceIndices.begin(),
            output.sourceIndices.end(),
            0
        );

        return FormatterStatus::Success;
    }
    catch (const exception& e) {
        output = PreparedData{};
        error = e.what();
        return FormatterStatus::InternalError;
    }
}

// Форматування масиву об'єктів.
FormatterStatus InputFormatter::HandleArray(
    const Array& input,
    const Object& details,
    PreparedData& output,
    string& error
) {
    output = PreparedData{};
    error.clear();

    try {
        Env env = input.Env();

        // Перевірка типу вузлів.

        Value nodeTypeValue = details.Get("nodeType");
        if (!nodeTypeValue.IsString()) {
            error = "Missing or invalid nodeType.";
            return FormatterStatus::UnsupportedNodeType;
        }

        const string nodeType = nodeTypeValue.As<String>().Utf8Value();
        if (nodeType != "any") {
            error = "Only nodeType 'any' is supported for array structures.";
            return FormatterStatus::UnsupportedNodeType;
        }

        // Отримання назви поля, яке потрібно передати на GPU.
        Value fieldValue = details.Get("comparisonField");

        if (!fieldValue.IsString()) {
            error = "Missing or invalid comparisonField.";
            return FormatterStatus::MissingComparisonField;
        }

        const string comparisonField = fieldValue.As<String>().Utf8Value();

        if (comparisonField.empty()) {
            error = "comparisonField cannot be empty.";
            return FormatterStatus::MissingComparisonField;
        }

        const String fieldKey = String::New(env, comparisonField);

        output.sourceIndices.reserve(input.Length());

        bool typeInitialized = false;

        // Обробка початкового масиву об'єктів.
        for (uint32_t i = 0; i < input.Length(); ++i) {

            Value item = input.Get(i);

            if (!item.IsObject() || item.IsNull() || item.IsArray()) {
                error = "Input element at index " + to_string(i) + " is not a valid object.";

                output = PreparedData{};
                return FormatterStatus::InvalidInput;
            }

            Object record = item.As<Object>();

            if (!record.Has(fieldKey)) {
                error = "Field '" + comparisonField + "' is missing in input element at index " + to_string(i) + ".";
                output = PreparedData{};
                return FormatterStatus::InvalidValue;
            }

            Value field = record.Get(fieldKey);

            // 4. Перетворюємо значення через спільний механізм.

            FormatterStatus status = AppendValue(
                field,
                output,
                typeInitialized,
                i,
                error
            );
            if (status != FormatterStatus::Success) {
                output = PreparedData{};
                return status;
            }
            // Зберігаємо індекс початкового об'єкта.
            output.sourceIndices.push_back(i);
        }

        // Формування PreparedData.
        output.structure = DataStructure::Array;
        output.elementCount = input.Length();

        output.comparisonField = comparisonField;

        return FormatterStatus::Success;
    }
    catch (const exception& e) {
        output = PreparedData{};
        error = e.what();
        return FormatterStatus::InternalError;
    }
}

// Форматування дерева.
FormatterStatus InputFormatter::HandleTree(
    const Array& input,
    const Object& details,
    PreparedData& output,
    string& error
) {
    output = PreparedData{};
    error.clear();

    try {
        Env env = input.Env();

        // 1. Перевіряємо nodeType.

        Value nodeTypeValue = details.Get("nodeType");

        if (!nodeTypeValue.IsString() ||
            nodeTypeValue.As<String>().Utf8Value() != "any") {
            error = "Only nodeType 'any' is supported for tree structures.";
            return FormatterStatus::UnsupportedNodeType;
        }

        // 2. Отримуємо comparisonField.

        Value comparisonFieldValue = details.Get("comparisonField");

        if (!comparisonFieldValue.IsString()) {
            error = "Missing or invalid comparisonField.";
            return FormatterStatus::MissingComparisonField;
        }

        const string comparisonField = comparisonFieldValue.As<String>().Utf8Value();

        if (comparisonField.empty()) {
            error = "comparisonField cannot be empty.";
            return FormatterStatus::MissingComparisonField;
        }

        // 3. Отримуємо childrenField.

        Value childrenFieldValue = details.Get("childrenField");
        if (!childrenFieldValue.IsString()) {
            error = "Missing or invalid childrenField.";
            return FormatterStatus::MissingChildrenField;
        }

        const string childrenField = childrenFieldValue.As<String>().Utf8Value();
        if (childrenField.empty()) {
            error = "childrenField cannot be empty.";
            return FormatterStatus::MissingChildrenField;
        }

        // 4. Отримуємо backTrace.

        bool backTrace = false;
        if (details.Has("backTrace")) {

            Value backTraceValue = details.Get("backTrace");
            if (!backTraceValue.IsBoolean()) {
                error = "backTrace must be a boolean.";
                return FormatterStatus::InvalidDetails;
            }
            backTrace = backTraceValue.As<Boolean>().Value();
        }

        const String comparisonKey = String::New(env, comparisonField);
        const String childrenKey = String::New(env, childrenField);
        struct PendingNode {
            Object node;
            uint32_t rootIndex;
            int32_t parentIndex;
            int32_t childIndex;
        };
        vector<PendingNode> stack;
        vector<Object> processedNodes;

        // Тип визначається за першим значенням.
        bool typeInitialized = false;
        const uint32_t rootCount = input.Length();

        // 5. Додаємо корені у зворотному порядку.

        for (uint32_t i = rootCount; i > 0; --i) {

            Value rootValue = input.Get(i - 1);

            if (!rootValue.IsObject() ||
                rootValue.IsNull() ||
                rootValue.IsArray()) {

                error = "Root element at index " + to_string(i - 1) + " is not a valid object.";

                return FormatterStatus::InvalidInput;
            }

            stack.push_back({
                rootValue.As<Object>(),
                i - 1,
                -1,
                -1
            });
        }

        // 6. Обхід дерева у DFS pre-order.

        while (!stack.empty()) {

            PendingNode current = stack.back();
            stack.pop_back();

            // Перевіряємо циклічні посилання на предків.

            int32_t ancestorIndex = current.parentIndex;

            while (ancestorIndex >= 0) {

                if (processedNodes[ancestorIndex].StrictEquals(current.node)) {
                    error = "Cyclic reference detected in tree input.";
                    output = PreparedData{};
                    return FormatterStatus::InvalidInput;
                }
                ancestorIndex = output.treePositions[ancestorIndex].parentIndex;
            }

            if (output.treePositions.size() >
                static_cast<size_t>(numeric_limits<int32_t>::max())) {
                error = "Tree contains too many nodes.";
                output = PreparedData{};
                return FormatterStatus::InvalidInput;
            }

            const int32_t currentIndex = static_cast<int32_t>(output.treePositions.size());

            // 7. Отримуємо comparisonField.

            if (!current.node.Has(comparisonKey)) {
                error = "Field '" + comparisonField + "' is missing in a tree node.";
                output = PreparedData{};
                return FormatterStatus::InvalidValue;
            }

            Value field = current.node.Get(comparisonKey);

            // 8. Кодуємо значення через спільний механізм.

            FormatterStatus status = AppendValue(
                field,
                output,
                typeInitialized,
                output.treePositions.size(),
                error
            );

            if (status != FormatterStatus::Success) {
                output = PreparedData{};
                return status;
            }

            // Зберігаємо оброблений вузол.

            processedNodes.push_back(current.node);

            // 9. Зберігаємо його початкову позицію.

            TreeNodePosition position;

            position.rootIndex = current.rootIndex;
            position.parentIndex = current.parentIndex;
            position.childIndex = current.childIndex;

            output.treePositions.push_back(position);

            // 10. Отримуємо дочірні вузли.

            Value childrenValue = current.node.Get(childrenKey);

            if (childrenValue.IsUndefined() || childrenValue.IsNull()) {
                continue;
            }
            if (!childrenValue.IsArray()) {
                error = "Field '" + childrenField + "' must contain an array or be null.";
                output = PreparedData{};
                return FormatterStatus::InvalidInput;
            }

            Array children = childrenValue.As<Array>();

            if (children.Length() >
                static_cast<uint32_t>(numeric_limits<int32_t>::max())) {
                error = "A node contains too many children.";
                output = PreparedData{};
                return FormatterStatus::InvalidInput;
            }

            // Додаємо дітей у зворотному порядку.

            for (uint32_t i = children.Length(); i > 0; --i) {

                Value childValue = children.Get(i - 1);

                if (!childValue.IsObject() ||
                    childValue.IsNull() ||
                    childValue.IsArray()) {

                    error = "Child at index " + to_string(i - 1) + " is not a valid object.";

                    output = PreparedData{};
                    return FormatterStatus::InvalidInput;
                }

                stack.push_back({
                    childValue.As<Object>(),
                    current.rootIndex,
                    currentIndex,
                    static_cast<int32_t>(i - 1)
                });
            }
        }

        // 11. Завершуємо формування PreparedData.

        if (comparisonField == childrenField) {
            error = "comparisonField and childrenField must be different.";
            return FormatterStatus::InvalidDetails;
        }

        output.structure = DataStructure::Tree;
        output.elementCount = output.treePositions.size();
        output.backTrace = backTrace;

        output.comparisonField = comparisonField;
        output.childrenField = childrenField;

        return FormatterStatus::Success;
    }
    catch (const exception& e) {
        output = PreparedData{};
        error = e.what();
        return FormatterStatus::InternalError;
    }
}
