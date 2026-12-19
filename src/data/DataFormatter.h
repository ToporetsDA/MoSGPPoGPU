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

using FailCallback = function<void(FormatterStatus, const string&)>;

// Батьківський клас
class DataFormatter {

public:

    virtual ~DataFormatter() = default;

protected:

    // virtual FormatterStatus HandleVal(
    //     const Array& input,
    //     const Object& details,
    //     PreparedData& output,
    //     string& error
    // );

    // virtual FormatterStatus HandleArray(
    //     const Array& input,
    //     const Object& details,
    //     PreparedData& output,
    //     string& error
    // );

    // virtual FormatterStatus HandleTree(
    //     const Array& input,
    //     const Object& details,
    //     PreparedData& output,
    //     string& error
    // );
};
