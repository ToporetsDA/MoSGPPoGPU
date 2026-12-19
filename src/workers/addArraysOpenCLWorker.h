#pragma once
#include "../plugin.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <algorithm>
#include <exception>
#include <utility>

class OpenCLSession;

class AddArraysOpenCLWorker final : public AsyncWorker {

public:

    AddArraysOpenCLWorker(
        const Function& callback,
        shared_ptr<OpenCLSession> session,
        vector<int32_t> inputA,
        vector<int32_t> inputB
    );

    void Execute() override;
    void OnOK() override;
    void OnError(const Error& error) override;

private:

    shared_ptr<OpenCLSession> session_;
    
    vector<int32_t> inputA_;
    vector<int32_t> inputB_;
    vector<int32_t> output_;

    string errorMessage_;

    int statusCode_ = 0;
};