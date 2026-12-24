#pragma once

#include <napi.h>
#include <memory>
#include <string>

#include "../data/PreparedData.h"
#include "../openCL/OpenCLSession.h"
#include "../openCL/OperationDispatcher.h"

using namespace Napi;

class ComputeTaskWorker final : public AsyncWorker {

public:

    ComputeTaskWorker(
        const Function& callback,
        shared_ptr<OpenCLSession> session,
        PreparedComputeTask task
    );

    void Execute() override;
    void OnOK() override;

private:

    shared_ptr<OpenCLSession> session_;

    PreparedComputeTask task_;
    ResultData result_;

    string error_;
};
