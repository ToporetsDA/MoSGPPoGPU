#pragma once

#include <napi.h>
#include <CL/cl.h>

using namespace std;
using namespace Napi;

string GetPlatformInfo(
    cl_platform_id platform,
    cl_platform_info parameter
);

string GetDeviceInfo(
    cl_device_id device,
    cl_device_info parameter
);

Value GetOpenCLDevices(const CallbackInfo& info);