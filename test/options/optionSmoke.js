const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')

// Безпосереднє підключення C++ Native Plugin.
const native = require('../../build/Release/gpu_native.node')

// Шлях до OpenCL C ядер.
const kernelPath = path.resolve(
    __dirname,
    '../../kernels/compute.cl'
)

const kernelSource = fs.readFileSync(
    kernelPath,
    'utf8'
)

const aboutSVM = native.getOpenCLDevices()

console.log("About SVM")
console.dir(aboutSVM, { depth: null })
console.log("---")

// 1. Перевіряємо доступні OpenCL-пристрої.

const info = native.getOpenCLDevices()

console.dir(info, { depth: null })

assert.equal(
    info.status,
    0,
    'Failed to retrieve OpenCL platform information.'
)

const devices = info.platforms.flatMap(
    platform => platform.devices
)

assert.ok(
    devices.length > 0,
    'No OpenCL GPU devices found.'
)

console.log('OpenCL GPU devices detected.')

// 2. Ініціалізуємо OpenCL-сесію.

let initialized = false

try {
    const result = native.initializeOpenCL(
        kernelSource,
        2
    )

    assert.equal(
        result.status,
        0,
        result.error || 'OpenCL initialization failed.'
    )

    initialized = true

    console.log('OpenCL session initialized.')
    console.log('Execution slots: 2')
    console.log('OpenCL kernels compiled successfully.')

    // 3. Перевіряємо mapped OpenCL buffers.

    const mappedResult = native.runMappedBufferSmokeTest()

    console.log('Mapped buffer test:')
    console.dir(mappedResult, { depth: null })

    assert.equal(
        mappedResult.status,
        0,
        mappedResult.error || 'Mapped buffer test failed.'
    )

    console.log('Mapped OpenCL buffers passed.')
}
finally {
    // 4. Звільняємо ресурси.

    if (initialized) {
        native.disposeOpenCL()
        console.log('OpenCL session disposed.')
    }
}
