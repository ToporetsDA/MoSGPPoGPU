#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace std;

// input type
enum class DataStructure {
    Val,
    Array,
    Tree
};

// resulting type
enum class GpuValueType {
    Int32,
    Int64,
    Float32,
    Float64,
    Boolean,
    String
};

// Позиція вузла у початковому дереві.
struct TreeNodePosition {
    uint32_t rootIndex = -1;
    int32_t parentIndex = -1;
    int32_t childIndex = 0;
};

// Підготовлені дані для GPU.
struct PreparedData {

    DataStructure structure = DataStructure::Val;

    GpuValueType valueType = GpuValueType::Int32;

    size_t elementCount = 0;

    // Основний масив даних у вигляді послідовності байтів.
    // Для числових типів містить їх бінарне представлення.
    // Для String містить послідовно розміщені UTF-8 дані.
    vector<uint8_t> valueBytes;

    // Межі рядків у valueBytes.
    // for GpuValueType::String ONLY.
    // Містить elementCount + 1 зміщень.
    vector<size_t> stringOffsets;

    vector<size_t> sourceIndices;

    vector<TreeNodePosition> treePositions;

    // Чи потрібно враховувати батьківські вузли під час обробки дерева.
    bool backTrace = false;
};
