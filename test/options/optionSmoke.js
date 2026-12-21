
const assert = require('node:assert/strict')

const OpenCLOption = require('../../js/options/openCL')

const main = async () => {

    const option = new OpenCLOption({
        slotCount: 2
    })
    try {
        // Інформація про пристрої.
        console.dir(option.getInfo(), { depth: null })

        // Ініціалізація.
        const devices = option.initialize()
        assert.ok(devices.platforms.length > 0)
        console.log('OpenCLBackend initialized.')

        // Тестові дані.
        const a = new Int32Array([1, 2, 3, 4, 5])
        const b = new Int32Array([10, 20, 30, 40, 50])

        // Виконання через загальний інтерфейс.
        const result = await option.execute({
            operation: 'addArrays',
            structure: 'array',
            details: {
                nodeType: 'any'
            },
            input: [
                { a, b }
            ]
        })

        // Перевірка.
        assert.deepEqual(
            Array.from(result),
            [11, 22, 33, 44, 55]
        )

        console.log('OpenCLBackend execution successful.')
    }
    finally {
        option.dispose()
        console.log('OpenCLBackend disposed.')
    }
}

main().catch(error => {
    console.error('Test failed:', error)
    process.exitCode = 1
})
