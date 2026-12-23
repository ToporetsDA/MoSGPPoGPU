#include "OutputFormatter.h"

// Основний метод відновлення ComputeTask.
FormatterStatus OutputFormatter::Restore(
    Env env,
    const PreparedData& prepared,
    const ResultData& result,
    Value& output,
    string& error
) {
    error.clear();
    output = env.Undefined();
    FormatterStatus status = FormatterStatus::Success;

    auto fail = [&](FormatterStatus s, const string& message) {
        error = message;
        output = env.Undefined();
        status = s;
    };

    try {
        // 1. Перевіряємо сумісність структур.

        if (result.structure != prepared.structure) {
            fail(
                FormatterStatus::InvalidStructure,
                "Result structure does not match prepared input structure."
            );
            return status;
        }
        if (result.elementCount != prepared.elementCount) {
            fail(
                FormatterStatus::InvalidInput,
                "Result element count does not match prepared input."
            );
            return status;
        }
        const size_t count = result.elementCount;
        if (count > numeric_limits<uint32_t>::max()) {
            fail(
                FormatterStatus::InvalidInput,
                "Result contains too many elements for a JavaScript array."
            );
            return status;
        }

        // 2. Декодуємо результати в JavaScript-значення.

        vector<Value> values;
        values.reserve(count);

        switch (result.valueType) {
            case GpuValueType::Int32: {

                if (count > numeric_limits<size_t>::max() / sizeof(int32_t) ||
                    result.valueBytes.size() != count * sizeof(int32_t)) {
                        
                    fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Int32 result buffer size."
                    );
                    return status;
                }

                for (size_t i = 0; i < count; ++i) {

                    int32_t value = 0;
                    memcpy(
                        &value,
                        result.valueBytes.data() + i * sizeof(int32_t),
                        sizeof(int32_t)
                    );
                    values.push_back(Number::New(env, value));
                }
                break;
            }
            case GpuValueType::Int64: {

                if (
                    count > numeric_limits<size_t>::max() / sizeof(int64_t) ||
                    result.valueBytes.size() != count * sizeof(int64_t)
                ) {
                    fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Int64 result buffer size."
                    );
                    return status;
                }

                for (size_t i = 0; i < count; ++i) {

                    int64_t value = 0;

                    memcpy(
                        &value,
                        result.valueBytes.data() + i * sizeof(int64_t),
                        sizeof(int64_t)
                    );

                    values.push_back(BigInt::New(env, value));
                }

                break;
            }
            case GpuValueType::Float32: {

                if (
                    count > numeric_limits<size_t>::max() / sizeof(float) ||
                    result.valueBytes.size() != count * sizeof(float)
                ) {
                    fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Float32 result buffer size."
                    );
                    return status;
                }

                for (size_t i = 0; i < count; ++i) {

                    float value = 0.0f;

                    memcpy(
                        &value,
                        result.valueBytes.data() + i * sizeof(float),
                        sizeof(float)
                    );

                    values.push_back(
                        Number::New(env, static_cast<double>(value))
                    );
                }

                break;
            }
            case GpuValueType::Boolean: {

                if (result.valueBytes.size() != count) {
                    fail(
                        FormatterStatus::InvalidValue,
                        "Invalid Boolean result buffer size."
                    );
                    return status;
                }

                for (size_t i = 0; i < count; ++i) {

                    const uint8_t value = result.valueBytes[i];
                    if (value > 1) {
                        fail(
                            FormatterStatus::InvalidValue,
                            "Invalid Boolean value in result buffer."
                        );
                        return status;
                    }
                    values.push_back(Boolean::New(env, value == 1));
                }
                break;
            }
            case GpuValueType::String: {

                if (count == numeric_limits<size_t>::max() ||
                    result.stringOffsets.size() != count + 1) {

                    fail(
                        FormatterStatus::InvalidValue,
                        "Invalid String result offsets."
                    );
                    return status;
                }

                if (result.stringOffsets.front() != 0 ||
                    result.stringOffsets.back() != result.valueBytes.size()) {

                    fail(
                        FormatterStatus::InvalidValue,
                        "Invalid String result boundaries."
                    );
                    return status;
                }

                for (size_t i = 0; i < count; ++i) {

                    const size_t start = result.stringOffsets[i];
                    const size_t end = result.stringOffsets[i + 1];

                    if (start > end || end > result.valueBytes.size()) {
                        fail(
                            FormatterStatus::InvalidValue,
                            "Invalid String offset at index " + to_string(i) + "."
                        );
                        return status;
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
                    values.push_back(String::New(env, value));
                }
                break;
            }
            default: {
                fail(
                    FormatterStatus::NotImplemented,
                    "Restore does not support this GPU value type yet."
                );
                return status;
            }
        }

        // 3. Відновлюємо початкову структуру.

        switch (prepared.structure) {
            case DataStructure::Val: {
                output = OutputFormatter::HandleVal(env, count, values);
                if (!output) {
                    return status;
                }
                return FormatterStatus::Success;
            }
            case DataStructure::Array: {
                output = OutputFormatter::HandleArray(env, count, values, fail, prepared);
                if (!output) {
                    return status;
                }
                return FormatterStatus::Success;
            }
            case DataStructure::Tree: {
                output = OutputFormatter::HandleTree(env, count, values, fail, prepared);
                if (!output) {
                    return status;
                }
                return FormatterStatus::Success;
            }
            default: {
                fail(
                    FormatterStatus::InvalidStructure,
                    "Unsupported prepared data structure."
                );
                return status;
            }
        }
    }
    catch (const exception& e) {
        error = e.what();
        output = env.Undefined();
        return FormatterStatus::InternalError;
    }
}

Value OutputFormatter::HandleVal(
    const Env env,
    const size_t count,
    vector<Value> values
) {

    Array restored = Array::New(env, static_cast<uint32_t>(count));
    for (size_t i = 0; i < count; ++i) {
        restored.Set(
            static_cast<uint32_t>(i),
            values[i]
        );
    }
    return restored;
}

Value OutputFormatter::HandleArray(
    const Env env,
    const size_t count,
    vector<Value> values,
    FailCallback fail,
    const PreparedData& prepared
) {

    if (prepared.comparisonField.empty()) {
        fail(
            FormatterStatus::MissingComparisonField,
            "Prepared comparisonField is empty."
        );
        return Value();
    }
    if (prepared.sourceIndices.size() != count) {
        fail(
            FormatterStatus::InvalidInput,
            "Invalid sourceIndices size."
        );
        return Value();
    }

    const String fieldKey = String::New(env, prepared.comparisonField);
    Array restored = Array::New(env, static_cast<uint32_t>(count));
    vector<bool> assigned(count, false);

    for (size_t i = 0; i < count; ++i) {

        const size_t sourceIndex = prepared.sourceIndices[i];

        if (sourceIndex >= count || assigned[sourceIndex]) {
            fail(
                FormatterStatus::InvalidInput,
                "Invalid or duplicated source index."
            );
            return Value();
        }

        assigned[sourceIndex] = true;

        Object record = Object::New(env);
        record.Set(fieldKey, values[i]);
        restored.Set(
            static_cast<uint32_t>(sourceIndex),
            record
        );
    }

    return restored;
}

Value OutputFormatter::HandleTree(
    const Env env,
    const size_t count,
    vector<Value> values,
    FailCallback fail,
    const PreparedData& prepared
) {

    if (prepared.comparisonField.empty()) {
        fail(
            FormatterStatus::MissingComparisonField,
            "Prepared comparisonField is empty."
        );
        return Value();
    }
    if (prepared.childrenField.empty()) {
        fail(
            FormatterStatus::MissingChildrenField,
            "Prepared childrenField is empty."
        );
        return Value();
    }
    if (prepared.comparisonField == prepared.childrenField) {
        fail(
            FormatterStatus::InvalidDetails,
            "comparisonField and childrenField must be different."
        );
        return Value();
    }
    if (prepared.treePositions.size() != count) {
        fail(
            FormatterStatus::InvalidInput,
            "Invalid treePositions size."
        );
        return Value();
    }

    const String comparisonKey = String::New(env, prepared.comparisonField);
    const String childrenKey   = String::New(env, prepared.childrenField);

    // 3.1. Визначаємо кількість коренів.

    size_t rootCount = 0;
    for (const auto& position : prepared.treePositions) {
        if (position.parentIndex == -1) {
            ++rootCount;
        }
    }

    vector<size_t> rootNodes(rootCount, numeric_limits<size_t>::max());
    vector<vector<pair<int32_t, size_t>>> childNodes(count);

    // 3.2. Перевіряємо позиції вузлів.

    for (size_t i = 0; i < count; ++i) {

        const TreeNodePosition& position = prepared.treePositions[i];
        if (position.parentIndex == -1) {

            // Кореневий вузол.
            if (position.childIndex != -1 ||
                position.rootIndex >= rootCount ||
                rootNodes[position.rootIndex] != numeric_limits<size_t>::max()) {

                fail(
                    FormatterStatus::InvalidInput,
                    "Invalid root node position."
                );
                return Value();
            }
            rootNodes[position.rootIndex] = i;
        }
        else {

            if (position.parentIndex < 0 ||
                static_cast<size_t>(position.parentIndex) >= i ||
                position.childIndex < 0) {

                fail(
                    FormatterStatus::InvalidInput,
                    "Invalid child node position."
                );
                return Value();
            }
            const size_t parentIndex = static_cast<size_t>(position.parentIndex);

            if (prepared.treePositions[parentIndex].rootIndex != position.rootIndex) {
                fail(
                    FormatterStatus::InvalidInput,
                    "Child node belongs to a different root."
                );
                return Value();
            }

            childNodes[parentIndex].push_back({
                position.childIndex,
                i
            });
        }
    }

    // 3.3. Перевіряємо, що всі корені присутні.

    for (size_t i = 0; i < rootCount; ++i) {
        if (rootNodes[i] == numeric_limits<size_t>::max()) {
            fail(
                FormatterStatus::InvalidInput,
                "Missing root node."
            );
            return Value();
        }
    }

    // 3.4. Сортуємо дітей за початковими індексами
    // та перевіряємо відсутність пропусків.

    for (auto& children : childNodes) {

        sort(
            children.begin(),
            children.end(),
            [](const auto& a, const auto& b) {
                return a.first < b.first;
            }
        );

        for (size_t i = 0; i < children.size(); ++i) {
            if (children[i].first != static_cast<int32_t>(i)) {
                fail(
                    FormatterStatus::InvalidInput,
                    "Invalid child indices in tree."
                );
                return Value();
            }
        }
    }

    // 3.5. Створюємо об'єкти вузлів.

    vector<Object> nodes;
    nodes.reserve(count);

    for (size_t i = 0; i < count; ++i) {

        Object node = Object::New(env);
        node.Set(comparisonKey, values[i]);

        // Навіть у листків childrenField буде порожнім масивом.
        node.Set(
            childrenKey,
            Array::New(env)
        );
        nodes.push_back(node);
    }

    // 3.6. Відновлюємо зв'язки між батьками та дітьми.

    for (size_t i = 0; i < count; ++i) {

        const auto& children = childNodes[i];

        if (children.empty()) {
            continue;
        }

        Array restoredChildren = Array::New(
            env,
            static_cast<uint32_t>(children.size())
        );

        for (size_t j = 0; j < children.size(); ++j) {
            const size_t childNodeIndex = children[j].second;
            restoredChildren.Set(
                static_cast<uint32_t>(j),
                nodes[childNodeIndex]
            );
        }

        nodes[i].Set(childrenKey, restoredChildren);
    }

    // 3.7. Відновлюємо масив кореневих вузлів.

    Array restoredRoots = Array::New(
        env,
        static_cast<uint32_t>(rootCount)
    );

    for (size_t i = 0; i < rootCount; ++i) {
        restoredRoots.Set(
            static_cast<uint32_t>(i),
            nodes[rootNodes[i]]
        );
    }

    return restoredRoots;
}
