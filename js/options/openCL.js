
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
    async execute(operation, data) {

        if (!this.initialized) {
            throw new Error('OpenCL backend is not initialized.')
        }

        switch (operation) {

            case 'addArrays': {

                if (
                    !data ||
                    !(data.a instanceof Int32Array) ||
                    !(data.b instanceof Int32Array)
                ) {
                    throw new TypeError(
                        'Expected two Int32Array inputs.'
                    )
                }

                return new Promise((resolve, reject) => {

                    this.native.addArraysOpenCL(
                        data.a,
                        data.b,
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
            default: {
                throw new Error(
                    `Unsupported OpenCL operation: ${operation}`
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
