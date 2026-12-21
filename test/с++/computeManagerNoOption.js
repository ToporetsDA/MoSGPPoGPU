const assert = require('node:assert/strict')

const ComputeManager = require('../../js/computeManager')

const main = async () => {

    const manager = new ComputeManager()
    const attempts = []
    const disposed = []

    // Створюємо дві тестові опції,
    // кожна з яких навмисно відмовляє в ініціалізації.

    const createUnavailableOption = (name) => ({

        getInfo() {
            return null
        },
        initialize() {
            attempts.push(name)
            throw new Error(`${name} initialization failed.`)
        },
        execute() {
            throw new Error(`${name} is unavailable.`)
        },
        dispose() {
            disposed.push(name)
        }
    })

    manager.registerOption(
        'OptionA',
        () => createUnavailableOption('OptionA')
    )
    manager.registerOption(
        'OptionB',
        () => createUnavailableOption('OptionB')
    )

    try {
        // Очікуємо, що initialize() завершиться помилкою.
        await assert.rejects(
            manager.initialize(),
            error => {
                assert.equal(error.failures.length, 2)
                assert.deepEqual(
                    error.failures.map(item => item.name),
                    ['OptionA', 'OptionB']
                )
                return true
            }
        )

        // Перевіряємо послідовність спроб.
        assert.deepEqual(
            attempts,
            ['OptionA', 'OptionB']
        )
        // Перевіряємо звільнення обох невдалих опцій.
        assert.deepEqual(
            disposed,
            ['OptionA', 'OptionB']
        )
        // Активної опції бути не повинно.
        assert.equal(manager.getActiveOptionName(), null)

        console.log('All options failed as expected.')
        console.log('Initialization attempts:', attempts)
        console.log('Disposed options:', disposed)
        console.log('No active option.')
    }
    finally {
        await manager.dispose()
    }
}

main().catch(error => {
    console.error('Test failed:', error)
    process.exitCode = 1
})