const fs = require('node:fs')
const path = require('node:path')
const assert = require('node:assert/strict')

const ComputeManager = require('../js/computeManager')
const OpenCLOption = require('../js/options/openCL')

/*// Шлях до скомпільованого нативного плагіна.
const pluginPath = path.resolve(
    __dirname,
    '../build/Release/gpu_native.node'
)*/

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

// const runAndVerify = async (gpuPlugin, count) => {

//     const { a, b } = generateTestData(count)
//     const expected = addArraysCPU(a, b)
//     const actual = await addArraysGPU(gpuPlugin, a, b)

//     if (!verifyResults(expected, actual)) {
//         throw new Error(
//             `Результати не збігаються для набору ${count}`
//         )
//     }
//     return count
// }

const main = async () => {

    // Створення менеджера обчислювальних опцій.
    const manager = new ComputeManager()

    // Реєстрація OpenCL.
    manager.registerOption(
        'OpenCL',
        () => new OpenCLOption({
            slotCount: 2
        })
    )

    try {
        // 1. Вибір та ініціалізація обчислювальної опції.
        const initialization = await manager.initialize()
        assert.equal(initialization.option, 'OpenCL')

        console.log('\nActive Option:', manager.getActiveOptionName())

        // 2. Інформація про пристрої.
        console.dir(
            initialization.info,
            { depth: null }
        )

        // 3. Розміри тестових наборів.
        const testSizes = [

            // Поступове збільшення.
            1,
            2,
            17,
            1023,
            4096,
            10000,
            100000,

            // Повернення до менших наборів.
            10000,
            1023,
            4096,

            // Повторне використання найбільшого буфера.
            100000,

            // Перевірка малих наборів після великого.
            1,
            17
        ]

        // 4. Послідовне тестування.
        for (const count of testSizes) {

            console.log(`\nТестування: ${count} елементів`)

            const { a, b } = generateTestData(count)

            // Еталонний CPU-результат.
            const expected = addArraysCPU(a, b)

            // Виконання через ComputeManager.
            const actual = await manager.execute({
                operation: 'addArrays',
                structure: 'array',
                details: {
                    nodeType: 'any'
                },
                input: [{ a, b }]
            })

            // Перевірка результатів.
            if (!verifyResults(expected, actual)) {
                throw new Error(
                    `Результати не збігаються для набору ${count}`
                )
            }
            console.log('Результати CPU та GPU збігаються.')
        }
        console.log('\nУсі тести завершено успішно.')
    }
    finally {
        // 5. Звільнення активної обчислювальної опції.
        await manager.dispose()
        console.log('\nComputeManager disposed.')
    }
}

/*const main = async () => {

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

    //
    // // 4. Ініціалізація постійної OpenCL-сесії.
    // const initialization = gpuPlugin.initializeOpenCL(
    //     kernelSource,
    //     2
    // )
    // assert.equal(initialization.status, 0)
    
    // if (initialization.status !== 0) {
    //     throw new Error(
    //         `${initialization.error} (code: ${initialization.status})`
    //     )
    // }
    //

    console.log('\nOpenCL session initialized.')

    try {

        // =========================================
        // ПЕРЕВІРКА 3.
        // Чотири завдання з одним execution slot.
        // =========================================

        console.log('\n--- Перевірка 3: один слот ---')

        let initialization = gpuPlugin.initializeOpenCL(
            kernelSource,
            1
        )
        assert.equal(initialization.status, 0)

        const concurrentSizes = [
            50000,
            17000,
            100000,
            4096
        ]

        const results3 = await Promise.all(
            concurrentSizes.map(count =>
                runAndVerify(gpuPlugin, count)
            )
        )
        console.log(
            'Чотири завдання з одним слотом завершено:',
            results3
        )

        gpuPlugin.disposeOpenCL()

        // =========================================
        // ПЕРЕВІРКА 4.
        // Два завдання з двома execution slots.
        // =========================================

        console.log('\n--- Перевірка 4: два слоти ---')

        initialization = gpuPlugin.initializeOpenCL(
            kernelSource,
            2
        )
        assert.equal(initialization.status, 0)

        const results4 = await Promise.all([
            runAndVerify(gpuPlugin, 100000),
            runAndVerify(gpuPlugin, 120000)
        ])

        console.log(
            'Два завдання з двома слотами завершено:',
            results4
        )

        // =========================================
        // ПЕРЕВІРКА 5.
        // Чотири завдання з двома execution slots.
        // =========================================

        console.log('\n--- Перевірка 5: завдань більше, ніж слотів ---')

        const taskSizes = [
            50000,
            100000,
            200000,
            300000
        ]

        const results5 = await Promise.all(
            taskSizes.map(count =>
                runAndVerify(gpuPlugin, count)
            )
        )

        console.log(
            'Чотири завдання з двома слотами завершено:',
            results5
        )

        // =========================================
        // ПЕРЕВІРКА 6.
        // disposeOpenCL() під час активних завдань.
        // =========================================

        console.log('\n--- Перевірка 6: dispose під час виконання ---')

        const pendingTasks = [
            500000,
            500000,
            500000,
            500000
        ].map(count =>
            runAndVerify(gpuPlugin, count)
        )

        // Важливо: не очікуємо завершення завдань.
        // Спочатку викликаємо dispose.

        gpuPlugin.disposeOpenCL()

        console.log(
            'disposeOpenCL() викликано під час активних завдань.'
        )

        // Тільки тепер очікуємо завершення Worker-ів.
        const results6 = await Promise.all(pendingTasks)

        console.log(
            'Завдання після dispose завершено:',
            results6
        )

        // =========================================
        // ПЕРЕВІРКА 7.
        // Помилки та граничні випадки.
        // =========================================

        console.log('\n--- Перевірка 7: помилки та граничні випадки ---')

        // -----------------------------------------
        // 7.1. Помилки ініціалізації.
        // -----------------------------------------

        console.log('\n7.1. Некоректні параметри ініціалізації')

        // Нульова кількість слотів.
        let result = gpuPlugin.initializeOpenCL(
            kernelSource,
            0
        )
        assert.equal(result.status, 103)

        // Дробова кількість слотів.
        result = gpuPlugin.initializeOpenCL(
            kernelSource,
            1.5
        )
        assert.equal(result.status, 103)

        // Порожнє ядро.
        result = gpuPlugin.initializeOpenCL(
            '',
            2
        )
        assert.equal(result.status, 102)

        // Некоректний OpenCL C.
        result = gpuPlugin.initializeOpenCL(
            '__kernel void broken( {',
            2
        )
        assert.equal(result.status, 204)

        console.log('Некоректні параметри ініціалізації відхилено.')

        // Після невдалих ініціалізацій створюємо нормальну робочу сесію.
        initialization = gpuPlugin.initializeOpenCL(
            kernelSource,
            1
        )
        assert.equal(initialization.status, 0)

        // -----------------------------------------
        // 7.2. Повторна ініціалізація.
        // -----------------------------------------

        console.log('\n7.2. Повторна ініціалізація')

        result = gpuPlugin.initializeOpenCL(
            kernelSource,
            2
        )
        assert.equal(result.status, 105)

        // -----------------------------------------
        // 7.3. Некоректні вхідні масиви.
        // -----------------------------------------

        console.log('\n7.3. Некоректні вхідні масиви')

        // Масиви різної довжини.
        assert.throws(
            () => {
                gpuPlugin.addArraysOpenCL(
                    new Int32Array(10),
                    new Int32Array(5),
                    () => {}
                )
            },
            error => error.code === 100
        )

        // Неправильний тип масиву.
        assert.throws(
            () => {
                gpuPlugin.addArraysOpenCL(
                    new Float32Array(10),
                    new Int32Array(10),
                    () => {}
                )
            },
            TypeError
        )

        // -----------------------------------------
        // 7.4. Порожні масиви.
        // -----------------------------------------

        console.log('\n7.4. Порожні масиви')

        const emptyResult = await addArraysGPU(
            gpuPlugin,
            new Int32Array(0),
            new Int32Array(0)
        )
        assert.equal(emptyResult.length, 0)

        console.log('Порожні масиви оброблено правильно.')

        // -----------------------------------------
        // 7.5. Виклик після dispose.
        // -----------------------------------------

        console.log('\n7.5. Виклик після dispose')

        gpuPlugin.disposeOpenCL()

        assert.throws(
            () => {
                gpuPlugin.addArraysOpenCL(
                    new Int32Array(10),
                    new Int32Array(10),
                    () => {}
                )
            },
            error => error.code === 600
        )
        console.log('Виклик без активної сесії відхилено.')

        console.log('\nУсі перевірки завершено успішно.')

    }
    finally {
        gpuPlugin.disposeOpenCL()
        console.log('\nOpenCL cleanup requested.')
    }
}*/

main().catch(error => {
    console.error('Помилка виконання:', error)
    process.exitCode = 1
})
