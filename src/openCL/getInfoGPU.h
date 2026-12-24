#pragma once

#include <napi.h>

using namespace Napi;

Value GetOpenCLDevices(
    const CallbackInfo& info
);
