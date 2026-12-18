#pragma once

#include <napi.h>
#include <CL/cl.h>

// #include <cstdint>
#include <string>
#include <vector>
#include <cmath>

// OpenCL
#include <algorithm>
#include <limits>
#include <utility>

using namespace std;
using namespace Napi;

// ==================================
// classes
// ==================================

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
