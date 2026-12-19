#pragma once

#include "DataFormatter.h"

class OutputFormatter final : public DataFormatter {

public:

    static FormatterStatus Restore(
        Env env,
        const PreparedData& prepared,
        const ResultData& result,
        Value& output,
        string& error
    );

private:

    static Value HandleVal(
        const Env env,
        const size_t count,
        vector<Value> values
    );

    static Value HandleArray(
        const Env env,
        const size_t count,
        vector<Value> values,
        FailCallback fail,
        const PreparedData& prepared
    );

    static Value HandleTree(
        const Env env,
        const size_t count,
        vector<Value> values,
        FailCallback fail,
        const PreparedData& prepared
    );
};
