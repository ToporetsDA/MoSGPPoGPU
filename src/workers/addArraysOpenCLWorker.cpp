#include "AddArraysOpenCLWorker.h"
#include "../opencl/OpenCLSession.h"

#include <algorithm>
#include <exception>
#include <utility>

AddArraysOpenCLWorker::AddArraysOpenCLWorker(
    const Function& callback,
    shared_ptr<OpenCLSession> session,
    vector<int32_t> inputA,
    vector<int32_t> inputB
)
    : AsyncWorker(callback),
      session_(move(session)),
      inputA_(move(inputA)),
      inputB_(move(inputB)) {}

// Виконується в робочому потоці.
void AddArraysOpenCLWorker::Execute() {

    try {
        statusCode_ = session_->AddArrays(
            inputA_,
            inputB_,
            output_,
            errorMessage_
        );

    }
    catch (const exception& exception) {
        errorMessage_ = exception.what();
        statusCode_ = OpenCLSession::InternalError;
    }
    catch (...) {
        errorMessage_ = "Unknown native execution error.";
        statusCode_ = OpenCLSession::InternalError;
    }
}

// Виконується після завершення Execute().
void AddArraysOpenCLWorker::OnOK() {

    HandleScope scope(Env());

    if (statusCode_ != OpenCLSession::Success) {

        Error jsError = Error::New(
            Env(),
            errorMessage_
        );

        jsError.Value().Set(
            "code",
            Number::New(Env(), statusCode_)
        );

        Callback().Call({
            jsError.Value(),
            Env().Undefined()
        });

        return;
    }

    Int32Array result = Int32Array::New(
        Env(),
        output_.size()
    );

    copy(
        output_.begin(),
        output_.end(),
        result.Data()
    );

    Callback().Call({
        Env().Null(),
        result
    });
}

// AsyncWorker inner error
void AddArraysOpenCLWorker::OnError(const Error& error) {

    HandleScope scope(Env());

    Callback().Call({
        error.Value(),
        Env().Undefined()
    });
}