#pragma once

#include "PreparedData.h"

#include <napi.h>
#include <string>

#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>
#include <exception>
#include <cstdint>
#include <algorithm>

using namespace std;
using namespace Napi;

// Результати форматування вхідних даних.
enum class FormatterStatus : int {

    Success = 0,

    InvalidTask = 100,
    InvalidStructure = 101,
    InvalidDetails = 102,
    InvalidInput = 103,

    UnsupportedNodeType = 104,
    InvalidValue = 105,

    MissingComparisonField = 106,
    MissingChildrenField = 107,

    NotImplemented = 18,

    InternalError = 900
};

class InputFormatter final {

public:
    // Форматування ComputeTask.
    static FormatterStatus Prepare(
        const Object& task,
        PreparedData& output,
        string& error
    );

    // Відновлення структури результату обчислення.
    static FormatterStatus Restore(
        Env env,
        const PreparedData& prepared,
        const ResultData& result,
        Value& output,
        string& error
    );

private:

    // Форматування масиву простих значень.
    static FormatterStatus PrepareVal(
        const Array& input,
        const Object& details,
        PreparedData& output,
        string& error
    );

    // Форматування масиву об'єктів.
    static FormatterStatus PrepareArray(
        const Array& input,
        const Object& details,
        PreparedData& output,
        string& error
    );

    // Форматування дерева.
    static FormatterStatus PrepareTree(
        const Array& input,
        const Object& details,
        PreparedData& output,
        string& error
    );
};