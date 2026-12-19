#pragma once

#include "DataFormatter.h"

class InputFormatter final : public DataFormatter {

public:

    static FormatterStatus Prepare(
        const Object& task,
        PreparedData& output,
        string& error
    );

private:

    static FormatterStatus HandleVal(
        const Array& input,
        const Object& details,
        PreparedData& output,
        string& error
    );

    static FormatterStatus HandleArray(
        const Array& input,
        const Object& details,
        PreparedData& output,
        string& error
    );

    static FormatterStatus HandleTree(
        const Array& input,
        const Object& details,
        PreparedData& output,
        string& error
    );
};
