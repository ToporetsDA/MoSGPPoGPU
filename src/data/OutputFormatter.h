#pragma once

#include "DataFormatter.h"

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
        const vector<ResultData>& results,
        Value& output,
        string& error
    );
};
