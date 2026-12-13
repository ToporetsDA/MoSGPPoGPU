
const fs = require('node:fs')
const path = require('node:path')

// Шлях до майбутнього скомпільованого C++ модуля.
const pluginPath = path.resolve(
    __dirname,
    '../build/Release/gpu_native.node'
)

// Генерація тестових даних.
const generateTestData = (count) => {
    const a = new Int32Array(count)
    const b = new Int32Array(count)

    for (let i = 0; i < count; i++) {
        a[i] = i - 1000
        b[i] = (i % 17) - 8
    }

    return { a, b }
}

// Еталонне виконання на CPU.
const addArraysCPU = (a, b) => {
    const result = new Int32Array(a.length)

    for (let i = 0; i < a.length; i++) {
        result[i] = a[i] + b[i]
    }

    return result
}

const addArraysGPU = (gpuPlugin, a, b, kernelSource) => {
    return new Promise((resolve, reject) => {
        gpuPlugin.addArraysOpenCL(
            a,
            b,
            kernelSource,
            (error, result) => {
                if (error) {
                    reject(error)
                } else {
                    resolve(result)
                }
            }
        )
    })
}

// Перевірка відповідності результатів.
const verifyResults = (expected, actual) => {
    if (expected.length !== actual.length) {
        return false
    }

    for (let i = 0; i < expected.length; i++) {
        if (expected[i] !== actual[i]) {
            console.error(
                `Помилка на індексі ${i}: ` +
                `очікувалося ${expected[i]}, отримано ${actual[i]}`
            )

            return false
        }
    }

    return true
}

const main = async () => {
    // Завантаження нативного плагіна.
    const gpuPlugin = require(pluginPath);

    // Завантаження OpenCL C ядра.
    const kernelPath = path.resolve(
        __dirname,
        '../kernels/add_arrays.cl'
    );

    const kernelSource = fs.readFileSync(kernelPath, 'utf8');

    // Інформація про OpenCL-пристрої.
    const openclInfo = gpuPlugin.getOpenCLDevices();

    console.log('\nOpenCL status:', openclInfo.status);
    console.dir(openclInfo.platforms, { depth: null });

    // Розміри тестових наборів.
    const testSizes = [
        1,
        2,
        17,
        1023,
        4096,
        10000,
        100000
    ];

    // Послідовне тестування різних розмірів.
    for (const count of testSizes) {
        console.log(`\nТестування: ${count} елементів`);

        const { a, b } = generateTestData(count);

        // Еталонний CPU-результат.
        const expected = addArraysCPU(a, b);

        // Результат OpenCL GPU.
        const actual = await addArraysGPU(
            gpuPlugin,
            a,
            b,
            kernelSource
        );

        if (!verifyResults(expected, actual)) {
            throw new Error(
                `Результати не збігаються для набору ${count}`
            );
        }

        console.log('Результати CPU та GPU збігаються.');
    }
};

main().catch(error => {
    console.error('Помилка виконання:', error)
    process.exitCode = 1
})
