#pragma once

#include <napi.h>

using namespace std;
using namespace Napi;

int RunOpenCLAddArrays(
    const vector<int32_t>& inputA,
    const vector<int32_t>& inputB,
    const string& kernelSource,
    vector<int32_t>& output,
    string& error
);
