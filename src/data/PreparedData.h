#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <string>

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
    uint32_t rootIndex = 0;
    int32_t parentIndex = -1;
    int32_t childIndex = -1;
};

// Один типізований масив підготовлених даних.
// Один типізований масив результатів обчислення.
struct PreparedArray {

    // Назва поля початкових об'єктів.
    // Для структури val використовується "input".
    string name;

    GpuValueType valueType = GpuValueType::Int32;

    vector<uint8_t> valueBytes;
    vector<size_t> stringOffsets;
};


// Підготовлені дані для GPU.
struct PreparedData {

    DataStructure structure = DataStructure::Val;

    // Назва обчислювальної операції.
    string operation;

    size_t elementCount = 0;

    // Типізовані масиви для передавання на GPU.
    vector<PreparedArray> arrays;

    vector<size_t> sourceIndices;
    vector<TreeNodePosition> treePositions;

    string comparisonField;
    string childrenField;

    bool backTrace = false;
};
// structure - очікуваний формат результату (val, array або tree);
// valueType - тип значень результату, незалежний від типу вхідних даних;
// elementCount - кількість результатних значень;
// valueBytes - їхнє бінарне представлення;
// stringOffsets - межі рядків, якщо результат рядковий.

// Результат обчислення.
struct ResultData {

    DataStructure structure = DataStructure::Val;

    size_t elementCount = 0;

    // Типізовані масиви результатів.
    vector<PreparedArray> arrays;

    // Тимчасові поля старого формату.
    // Видалимо після переходу OutputFormatter на arrays.
    GpuValueType valueType = GpuValueType::Int32;

    vector<uint8_t> valueBytes;
    vector<size_t> stringOffsets;
};
