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
};
