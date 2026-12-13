#pragma once

#include <napi.h>

using namespace std;
using namespace Napi;

class AddArraysOpenCLWorker : public AsyncWorker {
public:
    AddArraysOpenCLWorker(
        const Function& callback,
        vector<int32_t> inputA,
        vector<int32_t> inputB,
        string kernelSource
    );

    void Execute() override;
    void OnOK() override;
    void OnError(const Error& error) override;

private:
    vector<int32_t> inputA;
    vector<int32_t> inputB;
    vector<int32_t> output;

    string kernelSource;
    string error;
};