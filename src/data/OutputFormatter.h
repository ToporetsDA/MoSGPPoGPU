#pragma once

#include "DataFormatter.h"

#include <memory>
#include <utility>

class OutputFormatter final {

public:

    static FormatterStatus Restore(
        Env env,
        const PreparedResult& prepared,
        const ResultData& result,
        Value& output,
        string& error
    );

    // Відновлення одного або декількох результатів ComputeTask.
    static FormatterStatus RestoreAll(
        Env env,
        const PreparedComputeTask& prepared,
        vector<ResultData>& results,
        Value& output,
        string& error
    );
};
