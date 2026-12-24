#pragma once

#include <napi.h>
#include <CL/cl.h>

#include <cstdint>
#include <string>
#include <vector>
#include <any>
#include <cmath>
#include <algorithm>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <cstring>

// OpenCL
// #include <algorithm>
// #include <limits>
// #include <utility>

using namespace std;
using namespace Napi;

// ==================================
// classes
// ==================================

class Input final {

public:
    string operatio;
    string structure;
    Object details;
    vector<any> input;
};

// ==================================
// methods
// ==================================

Value AddArraysOpenCL(const CallbackInfo& info);

bool RunOpenCLAddArrays(
    const vector<int32_t>& inputA,
    const vector<int32_t>& inputB,
    const string& kernelSource,
    vector<int32_t>& output,
    string& error
);

string GetPlatformInfo(
    cl_platform_id platform,
    cl_platform_info parameter
);

string GetDeviceInfo(
    cl_device_id device,
    cl_device_info parameter
);

Value GetOpenCLDevices(const CallbackInfo& info);

Value AddArrays(const CallbackInfo& info);

Object Init(Env env, Object exports);

Value TestPrepareInput(const CallbackInfo& info);

Value TestRestoreInput(const CallbackInfo& info);
