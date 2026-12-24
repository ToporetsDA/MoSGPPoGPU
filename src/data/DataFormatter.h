#pragma once

#include "PreparedData.h"

#include <napi.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <exception>
#include <string>
#include <vector>

using namespace std;
using namespace Napi;

enum class FormatterStatus : int {

    Success = 0,

    InvalidTask = 100,
    InvalidInput = 101,
    InvalidInstruction = 102,
    InvalidOperand = 103,
    InvalidResult = 104,

    UnsupportedValueType = 105,
    InvalidValue = 106,

    InternalError = 900
};
