const fs = require('node:fs')
const path = require('node:path')

// Шлях до скомпільованого нативного плагіна.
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


// Виконання на GPU через нативний плагін.
const addArraysGPU = (gpuPlugin, a, b) => {

    return new Promise((resolve, reject) => {

        gpuPlugin.addArraysOpenCL(
            a,
            b,
            (error, result) => {
                if (error) {
                    reject(error)
                }
                else {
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

    // 1. Завантаження нативного плагіна.
    const gpuPlugin = require(pluginPath)

    // 2. Завантаження OpenCL C ядра.
    const kernelPath = path.resolve(
        __dirname,
        '../kernels/add_arrays.cl'
    )
    const kernelSource = fs.readFileSync(
        kernelPath,
        'utf8'
    )

    // 3. Інформація про OpenCL-пристрої.

    const openclInfo = gpuPlugin.getOpenCLDevices()
    console.log('\nOpenCL status:', openclInfo.status)
    console.dir(openclInfo.platforms, { depth: null })

    // 4. Ініціалізація постійної OpenCL-сесії.
    const initialization = gpuPlugin.initializeOpenCL(
        kernelSource
    )
    if (initialization.status !== 0) {
        throw new Error(
            `${initialization.error} (code: ${initialization.status})`
        )
    }

    console.log('\nOpenCL session initialized.')

    try {
        // Розміри тестових наборів.
        const testSizes = [
            1,
            2,
            17,
            1023,
            4096,
            10000,
            100000
        ]

        // Послідовне тестування різних розмірів.
        for (const count of testSizes) {

            console.log(`\nТестування: ${count} елементів`)

            const { a, b } = generateTestData(count)

            // Результат CPU.
            const expected = addArraysCPU(a, b)
            // Результат OpenCL GPU.
            const actual = await addArraysGPU(
                gpuPlugin,
                a,
                b
            )

            if (!verifyResults(expected, actual)) {
                throw new Error(
                    `Результати не збігаються для набору ${count}`
                )
            }

            console.log('Результати CPU та GPU збігаються.')
        }
    }
    finally {
        gpuPlugin.disposeOpenCL()
        console.log('\nOpenCL session disposed.')
    }
}

main().catch(error => {
    console.error('Помилка виконання:', error)
    process.exitCode = 1
})