
class ComputeManager {

    constructor() {

        // Зареєстровані опції.
        this.optionFactories = []

        // Активна опції.
        this.activeOption = null
        this.activeOptionName = null
    }

    // Реєстрація опції.
    registerOption(name, factory) {

        if (this.activeOption) {
            throw new Error(
                'Cannot register options after initialization.'
            )
        }
        if (typeof name !== 'string' || !name.trim()) {
            throw new TypeError('Option name must be a non-empty string.')
        }
        if (typeof factory !== 'function') {
            throw new TypeError('Option factory must be a function.')
        }
        if (this.optionFactories.some(item => item.name === name)) {
            throw new Error(`Option "${name}" is already registered.`)
        }

        this.optionFactories.push({
            name,
            factory
        })
    }

    // Послідовна спроба ініціалізації опції.
    async initialize() {

        if (this.activeOption) {
            throw new Error('ComputeManager is already initialized.')
        }
        if (this.optionFactories.length === 0) {
            throw new Error('No compute options registered.')
        }

        const failures = []

        for (const entry of this.optionFactories) {

            let option = null
            try {
                // Створюємо екземпляр backend-а.
                option = await entry.factory()
                if (!option) {
                    throw new Error('Option factory returned no instance.')
                }

                // Перевіряємо наявність необхідного інтерфейсу.
                const requiredMethods = [
                    'getInfo',
                    'initialize',
                    'execute',
                    'dispose'
                ]
                for (const method of requiredMethods) {
                    if (typeof option[method] !== 'function') {
                        throw new TypeError(
                            `Option "${entry.name}" does not implement ${method}().`
                        )
                    }
                }

                // Спроба ініціалізації.
                const info = await option.initialize()

                // Зберігаємо успішно ініціалізований backend.
                this.activeOption = option
                this.activeOptionName = entry.name

                return {
                    option: entry.name,
                    info,
                    failedBackends: failures
                }
            }
            catch (error) {

                // Якщо ініціалізація не вдалася,
                // звільняємо можливі частково створені ресурси.
                if (option && typeof option.dispose === 'function') {

                    try {
                        await option.dispose()
                    }
                    catch (disposeError) {
                        failures.push({
                            name: entry.name,
                            error,
                            disposeError
                        })
                        continue
                    }
                }

                failures.push({
                    name: entry.name,
                    error
                })
            }
        }

        // Жоден backend не вдалося ініціалізувати.
        const details = failures
            .map(item =>
                `${item.name}: ${item.error.message}`
            )
            .join('\n')

        const error = new Error(`No available compute backend could be initialized.\n${details}`)
        error.failures = failures
        throw error
    }

    // Передавання завдання активному backend-у.
    async execute(task) {

        if (!this.activeOption) {
            throw new Error('ComputeManager is not initialized.')
        }
        if (!task || typeof task !== 'object' || Array.isArray(task)) {
            throw new TypeError('Expected a ComputeTask object.')
        }

        const { operation, structure, details, input } = task

        if (typeof operation !== 'string' || !operation.trim()) {
            throw new TypeError('Invalid operation.')
        }
        if (!['val', 'array', 'tree'].includes(structure)) {
            throw new TypeError('Invalid input structure.')
        }
        if (!details || typeof details !== 'object' || Array.isArray(details)) {
            throw new TypeError('Expected details object.')
        }
        if (!Array.isArray(input)) {
            throw new TypeError('Input must be an array.')
        }

        return this.activeOption.execute(task)
    }

    // Отримання інформації про активний backend.
    async getInfo() {
        if (!this.activeOption) {
            throw new Error('ComputeManager is not initialized.')
        }
        return this.activeOption.getInfo()
    }

    // Назва активного backend-а.
    getActiveOptionName() {
        return this.activeOptionName
    }

    // Звільнення активного backend-а.
    async dispose() {

        const backend = this.activeOption

        this.activeOption = null
        this.activeOptionName = null

        if (backend) {
            await backend.dispose()
        }
    }
}

module.exports = ComputeManager
