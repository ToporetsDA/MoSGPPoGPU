
#include <napi.h>
#include <cstdint>

// Тимчасова перевірка взаємодії JavaScript та C++.
// На цьому етапі обчислення виконує CPU, не GPU.
Napi::Value AddArrays(const Napi::CallbackInfo& info) {
    Napi::Env env = info.Env();

    // Перевірка кількості аргументів.
    if (info.Length() != 2) {
        Napi::TypeError::New(
            env,
            "Expected exactly two arguments."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    // Перевірка типу вхідних даних.
    if (!info[0].IsTypedArray() || !info[1].IsTypedArray()) {
        Napi::TypeError::New(
            env,
            "Expected two Int32Array arguments."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    auto first = info[0].As<Napi::TypedArray>();
    auto second = info[1].As<Napi::TypedArray>();

    // Перевірка конкретного типу TypedArray.
    if (first.TypedArrayType() != napi_int32_array ||
        second.TypedArrayType() != napi_int32_array) {

        Napi::TypeError::New(
            env,
            "Both arguments must be Int32Array."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    auto a = info[0].As<Napi::Int32Array>();
    auto b = info[1].As<Napi::Int32Array>();

    // Перевірка однакової довжини масивів.
    if (a.ElementLength() != b.ElementLength()) {
        Napi::RangeError::New(
            env,
            "Input arrays must have equal lengths."
        ).ThrowAsJavaScriptException();

        return env.Null();
    }

    const size_t count = a.ElementLength();

    // Створення вихідного масиву.
    Napi::Int32Array result =
        Napi::Int32Array::New(env, count);

    const int32_t* dataA = a.Data();
    const int32_t* dataB = b.Data();
    int32_t* output = result.Data();

    // Тимчасове виконання обчислень на CPU.
    for (size_t i = 0; i < count; ++i) {
        output[i] = dataA[i] + dataB[i];
    }

    return result;
}

// Реєстрація функцій, доступних із JavaScript.
Napi::Object Init(Napi::Env env, Napi::Object exports) {
    exports.Set(
        "addArrays",
        Napi::Function::New(env, AddArrays)
    );

    return exports;
}

NODE_API_MODULE(gpu_native, Init)
