const assert = require('node:assert/strict')

const ComputeManager = require('../../js/computeManager')
const OpenCLOption = require('../../js/options/openCL')

const main = async () => {

    const manager = new ComputeManager()
    let failedOptionDisposed = false

    // Тестова опція, яка навмисно не ініціалізується.
    const unavailableOption = {
        getInfo() {
            return null
        },
        initialize() {
            throw new Error('Simulated initialization failure.')
        },
        execute() {
            throw new Error('Option is unavailable.')
        },
        dispose() {
            failedOptionDisposed = true
        }
    }

    // Реєструємо спочатку несправну опцію.
    manager.registerOption(
        'Unavailable',
        () => unavailableOption
    )

    // Наступною реєструємо OpenCL.
    manager.registerOption(
        'OpenCL',
        () => new OpenCLOption({
            slotCount: 2
        })
    )

    try {

        // Послідовний вибір та ініціалізація.
        const initialization = await manager.initialize()

        // Перевіряємо, що менеджер перейшов до OpenCL.
        assert.equal(initialization.option, 'OpenCL')
        assert.equal(
            manager.getActiveOptionName(),
            'OpenCL'
        )

        // Перевіряємо, що невдала опція була звільнена.
        assert.equal(failedOptionDisposed, true)

        console.log('Selected option:', initialization.option)
        console.log('Failed option was disposed.')

        // Перевіряємо виконання через обрану опцію.
        const a = new Int32Array([1, 2, 3, 4, 5])
        const b = new Int32Array([10, 20, 30, 40, 50])
        const result = await manager.execute({
            operation: 'addArrays',
            structure: 'array',
            details: {
                nodeType: 'any'
            },
            input: [{ a, b }]
        })

        assert.deepEqual(
            Array.from(result),
            [11, 22, 33, 44, 55]
        )

        console.log('Fallback execution successful.')
    }
    finally {
        await manager.dispose()
        console.log('ComputeManager disposed.')
    }
}

main().catch(error => {
    console.error('Test failed:', error)
    process.exitCode = 1
})
