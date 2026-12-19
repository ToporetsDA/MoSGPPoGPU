
const fs = require('node:fs')
const path = require('node:path')


class OpenCLOption {

    constructor(options = {}) {
        // Шлях до скомпільованого нативного модуля.
        const pluginPath = options.pluginPath ?? path.resolve(
            __dirname,
            '../../build/Release/gpu_native.node'
        )
        // Шлях до OpenCL C ядра.
        const kernelPath = options.kernelPath ?? path.resolve(
            __dirname,
            '../../kernels/add_arrays.cl'
        )
        // Завантаження нативного модуля.
        this.native = require(pluginPath)
        // Завантаження вихідного коду ядра.
        this.kernelSource = fs.readFileSync(
            kernelPath,
            'utf8'
        )
        // Кількість execution slots.
        this.slotCount = options.slotCount ?? 1
        // Стан backend-а.
        this.initialized = false
    }

    // Інформація про доступні OpenCL-пристрої.
    getInfo() {
        return this.native.getOpenCLDevices()
    }

    // Ініціалізація OpenCL-сесії.
    initialize(slotCount = this.slotCount) {

        const result = this.native.initializeOpenCL(
            this.kernelSource,
            slotCount
        )

        if (result.status !== 0) {
            const error = new Error(
                result.error ?? 'OpenCL initialization failed.'
            )
            error.code = result.status
            throw error
        }

        this.initialized = true
        return this.getInfo()
    }

    // Виконання обчислювальної операції.
    async execute(task) {

        if (!this.initialized) {
            throw new Error('OpenCL option is not initialized.')
        }

        switch (task.operation) {
            case 'addArrays': {
                // Тимчасовий адаптер для наявного тестового ядра.
                // Воно приймає два Int32Array.

                if (task.structure !== 'array') {
                    throw new TypeError(
                        'addArrays requires array structure.'
                    )
                }
                if (task.details.nodeType !== 'any') {
                    throw new TypeError(
                        'addArrays requires nodeType "any".'
                    )
                }
                if (
                    task.input.length !== 1 ||
                    !task.input[0] ||
                    !(task.input[0].a instanceof Int32Array) ||
                    !(task.input[0].b instanceof Int32Array)
                ) {
                    throw new TypeError(
                        'Expected input containing a record with Int32Array fields a and b.'
                    )
                }

                const { a, b } = task.input[0]

                return new Promise((resolve, reject) => {
                    this.native.addArraysOpenCL(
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
            //
            default: {
                throw new Error(
                    `Unsupported OpenCL operation: ${task.operation}`
                )
            }
        }
    }

    // Звільнення OpenCL-сесії.
    dispose() {

        if (!this.initialized) {
            return
        }

        this.native.disposeOpenCL()
        this.initialized = false
    }
}

module.exports = OpenCLOption
