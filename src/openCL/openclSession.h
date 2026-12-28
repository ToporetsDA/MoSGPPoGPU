#pragma once

#include "ExecutionSlot.h"
#include "../data/PreparedData.h"
#include "OperationDispatcher.h"

#include <cstring>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

using namespace std;

class OpenCLSession final {

public:

    enum StatusCode : int {

        Success = 0,
        // Некоректні вхідні дані та параметри.
        InvalidInput = 100,
        InputTooLarge = 101,
        InvalidKernelSource = 102,
        InvalidSlotCount = 103,
        OutputAllocationFailed = 104,
        AlreadyInitialized = 105,
        // Перевірка структури ComputeTask.
        InvalidInstruction = 106,
        InvalidOperand = 107,
        InvalidResult = 108,
        // Ініціалізація OpenCL.
        NoOpenCLPlatform = 200,
        NoGPUFound = 201,
        ContextCreationFailed = 202,
        ProgramCreationFailed = 203,
        ProgramBuildFailed = 204,
        CommandQueueCreationFailed = 205,
        KernelCreationFailed = 206,
        // Створення буферів.
        BufferACreationFailed = 300,
        BufferBCreationFailed = 301,
        BufferResultCreationFailed = 302,
        BufferCreationFailed = 303,
        // Передавання вхідних даних.
        BufferAWriteFailed = 400,
        BufferBWriteFailed = 401,
        BufferWriteFailed = 402,
        // Передавання аргументів ядру.
        KernelArgument0Failed = 410,
        KernelArgumentsFailed = 411,
        // Виконання.
        KernelEnqueueFailed = 500,
        ResultReadFailed = 501,
        BufferReadFailed = 502,
        // Стан сесії.
        SessionNotInitialized = 600,
        ExecutionSlotUnavailable = 601,
        // Інші помилки.
        InternalError = 900
    };

    OpenCLSession() = default;
    ~OpenCLSession();

    // Забороняємо копіювання сесії та її ресурсів.
    OpenCLSession(const OpenCLSession&) = delete;
    OpenCLSession& operator=(const OpenCLSession&) = delete;

    // Одноразова ініціалізація OpenCL-сесії.
    int Initialize(
        const string& kernelSource,
        string& error,
        size_t slotCount = 1
    );

    // Виконання операції додавання масивів.
    int AddArrays(
        const vector<int32_t>& inputA,
        const vector<int32_t>& inputB,
        vector<int32_t>& output,
        string& error
    );

    StatusCode ExecuteComputeTask(
        const PreparedComputeTask& task,
        vector<ResultData>& results,
        string& error
    );

    // Перевірка mapped OpenCL buffers.
    int RunMappedBufferSmokeTest(
        string& error
    );

private:

    // невласницький покажчик
    struct KernelArgument {

        size_t size = 0;

        // Адреса значення, яке потрібно передати OpenCL.
        const void* value = nullptr;
    };

    // Пошук доступного GPU.
    int FindGPU(string& error);

    // Створення одного execution slot.
    int CreateExecutionSlot(
        ExecutionSlot& slot,
        string& error
    );

    // Отримання ядра OpenCL за назвою.
    // Якщо ядро ще не створене для цього слота,
    // воно створюється та зберігається.
    cl_kernel GetKernel(
        ExecutionSlot& slot,
        const string& kernelName,
        string& error
    );

    // Передавання набору аргументів OpenCL-ядру.
    int SetKernelArguments(
        cl_kernel kernel,
        const vector<KernelArgument>& arguments,
        string& error
    );

    // Перевірка та за потреби створення або збільшення буфера.
    int EnsureBuffer(
        ExecutionSlot& slot,
        size_t index,
        size_t requiredBytes,
        cl_mem_flags flags,
        string& error
    );

    // Передавання даних із CPU у буфер GPU.
    int WriteBuffer(
        ExecutionSlot& slot,
        size_t index,
        size_t bytes,
        const void* data,
        string& error
    );

    // Отримання даних із буфера GPU.
    int ReadBuffer(
        ExecutionSlot& slot,
        size_t index,
        size_t bytes,
        void* data,
        string& error
    );

    // Отримання вільного слота.
    ExecutionSlot* AcquireSlot();

    // Повернення слота до пулу.
    void ReleaseSlot(ExecutionSlot* slot);

    // Звільнення ресурсів одного слота.
    void ReleaseSlotBuffers(ExecutionSlot& slot);
    void ReleaseSlotResources(ExecutionSlot& slot);

    // Звільнення всіх ресурсів сесії.
    void ReleaseResources();

    // Спільні ресурси сесії.
    cl_device_id device_ = nullptr;
    cl_context context_ = nullptr;
    cl_program program_ = nullptr;

    // Пул execution slots.
    vector<unique_ptr<ExecutionSlot>> slots_;

    // Синхронізація доступу до пулу.
    mutex slotsMutex_;
    condition_variable slotsAvailable_;

    bool initialized_ = false;
};
