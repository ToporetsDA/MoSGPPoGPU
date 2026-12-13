#include "addArraysOpenCLWorker.h"
#include "../runOpenCLAddArrays.h"

AddArraysOpenCLWorker::AddArraysOpenCLWorker(
    const Function& callback,
    vector<int32_t> inputA,
    vector<int32_t> inputB,
    string kernelSource
)
    : AsyncWorker(callback),
      inputA(move(inputA)),
      inputB(move(inputB)),
      kernelSource(move(kernelSource)) {}

void AddArraysOpenCLWorker::Execute() {
    if (RunOpenCLAddArrays(
        inputA,
        inputB,
        kernelSource,
        output,
        error
    ) != 0) {
        SetError(error);
    }
}

void AddArraysOpenCLWorker::OnOK() {
    HandleScope scope(Env());

    Int32Array result = Int32Array::New(
        Env(),
        output.size()
    );

    copy(
        output.begin(),
        output.end(),
        result.Data()
    );

    Callback().Call({
        Env().Null(),
        result
    });
}

void AddArraysOpenCLWorker::OnError(const Error& error) {
    HandleScope scope(Env());

    Callback().Call({
        error.Value(),
        Env().Undefined()
    });
}