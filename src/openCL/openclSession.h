// #pragma once

// #include "../plugin.h"
// #include "openclSession.h"

// #include <cstdint>
// #include <memory>
// #include <string>
// #include <vector>


// class AddArraysOpenCLWorker : public AsyncWorker {
// public:

//     AddArraysOpenCLWorker(
//         const Function& callback,
//         std::shared_ptr<OpenCLSession> session,
//         std::vector<int32_t> inputA,
//         std::vector<int32_t> inputB
//     );


//     void Execute() override;

//     void OnOK() override;

//     void OnError(const Error& error) override;


// private:

//     std::shared_ptr<OpenCLSession> session;

//     std::vector<int32_t> inputA;
//     std::vector<int32_t> inputB;
//     std::vector<int32_t> output;

//     std::string error;

//     int statusCode = OpenCLSession::Success;
// };