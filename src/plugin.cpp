#include "plugin.h"
#include "workers/addArraysOpenCLWorker.h"


Value AddArraysOpenCL(const CallbackInfo& info) {
    Env env = info.Env();

    if (info.Length() != 4 ||
        !info[0].IsTypedArray() ||
        !info[1].IsTypedArray() ||
        !info[2].IsString() ||
        !info[3].IsFunction()) {

        TypeError::New(
            env,
            "Expected Int32Array, Int32Array, kernel source and callback."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    auto first = info[0].As<Int32Array>();
    auto second = info[1].As<Int32Array>();

    if (first.ElementLength() != second.ElementLength()) {
        RangeError::New(
            env,
            "Input arrays must have equal lengths."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    if (first.ElementLength() > numeric_limits<cl_uint>::max()) {
        RangeError::New(
            env,
            "Input arrays are too large."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    vector<int32_t> inputA(first.ElementLength());
    vector<int32_t> inputB(second.ElementLength());

    if (!inputA.empty()) {
        copy_n(
            first.Data(),
            inputA.size(),
            inputA.begin()
        );

        copy_n(
            second.Data(),
            inputB.size(),
            inputB.begin()
        );
    }

    string kernelSource =
        info[2].As<String>().Utf8Value();

    if (kernelSource.empty()) {
        TypeError::New(
            env,
            "OpenCL kernel source is empty."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    Function callback = info[3].As<Function>();

    auto* worker = new AddArraysOpenCLWorker(
        callback,
        move(inputA),
        move(inputB),
        move(kernelSource)
    );

    worker->Queue();

    return env.Undefined();
}

// Реєстрація функцій плагіна.
Object Init(Env env, Object exports) {

    exports.Set(
        "getOpenCLDevices",
        Function::New(env, GetOpenCLDevices)
    );

    exports.Set(
        "addArraysOpenCL",
        Function::New(env, AddArraysOpenCL)
    );

    return exports;
}

NODE_API_MODULE(gpu_native, Init)
