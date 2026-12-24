#include "computeTaskWorker.h"

#include "../data/OutputFormatter.h"

#include <utility>

ComputeTaskWorker::ComputeTaskWorker(
    const Function& callback,
    shared_ptr<OpenCLSession> session,
    PreparedComputeTask task
)
    : AsyncWorker(callback),
      session_(move(session)),
      task_(move(task)) {
}

void ComputeTaskWorker::Execute() {

    if (!session_) {
        SetError("OpenCL session is not available.");
        return;
    }

    const OpenCLSession::StatusCode status =
        session_->ExecuteComputeTask(
            task_,
            result_,
            error_
        );

    if (status != OpenCLSession::StatusCode::Success) {

        string message =
            "ComputeTask execution failed (status " +
            to_string(static_cast<int>(status)) + ")";

        if (!error_.empty()) {
            message += ": " + error_;
        }

        SetError(message);
    }
}

void ComputeTaskWorker::OnOK() {

    Napi::Env env = this->Env();

    Value output = env.Undefined();
    string restoreError;

    const FormatterStatus status =
        OutputFormatter::Restore(
            env,
            task_.result,
            result_,
            output,
            restoreError
        );

    if (status != FormatterStatus::Success) {

        Callback().Call({
            Error::New(
                env,
                "Output restoration failed: " + restoreError
            ).Value(),
            env.Null()
        });

        return;
    }

    Callback().Call({
        env.Null(),
        output
    });
}
