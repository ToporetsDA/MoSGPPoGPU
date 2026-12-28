#pragma once

#include "DataFormatter.h"

#include <unordered_set>
#include <cstring>
#include <limits>
#include <memory>

#ifdef _WIN32
#include <malloc.h>
#endif

class InputFormatter final {

public:

    static FormatterStatus Prepare(
        const Object& task,
        PreparedComputeTask& output,
        string& error
    );

private:

    static FormatterStatus PrepareInput(
        const Object& input,
        PreparedInput& output,
        string& error
    );

    static FormatterStatus PrepareInstruction(
        const Object& instruction,
        PreparedInstruction& output,
        size_t instructionIndex,
        size_t inputsCount,
        string& error
    );

    static FormatterStatus PrepareResult(
        const Object& result,
        PreparedResult& output,
        size_t instructionsCount,
        string& error
    );
};
