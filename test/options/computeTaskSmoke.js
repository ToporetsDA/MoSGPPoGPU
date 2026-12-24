const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')

const native = require('../../build/Release/gpu_native.node')

const kernelPath = path.resolve(
    __dirname,
    '../../kernels/compute.cl'
)

const kernelSource = fs.readFileSync(kernelPath, 'utf8')

// Початкові входи.
const task = {
    inputs: [
        {
            data: Int32Array.from([1, 2, 3]),
            type: 'array',
            valueType: 'int32'
        },
        {
            data: 2,
            type: 'val',
            valueType: 'int32'
        }
    ],
    instructions: [
        {
            // (1) [1, 2, 3] < 2 = [1, 0, 0]
            operation: 'less',
            input: [[0, 0], [0, 1]],
            outputType: 'array',
            outputValueType: 'boolean'
        },
        {
            // (2) invert([1, 0, 0]) = [0, 1, 1]
            operation: 'invert',
            input: [[1, -1]],
            outputType: 'array',
            outputValueType: 'boolean'
        }
    ],
    result: {
        index: 1,
        type: 'array',
        valueType: 'boolean',
        details: {
            d: 1
        }
    }
}

// 1. Ініціалізація OpenCL.

const init = native.initializeOpenCL(kernelSource, 2)

assert.equal(
    init.status,
    0,
    init.error || 'OpenCL initialization failed.'
)

console.log('OpenCL initialized.')

// 2. Реальне виконання ComputeTask.

try {
    native.executeComputeTask(task, (error, result) => {

        try {
            assert.ifError(error)
            assert.deepEqual(
                result,
                [0, 1, 1]
            )

            console.log('ComputeTask executed successfully.')
            console.log('GPU result:', result)
        }
        catch (error) {
            console.error(error)
            process.exitCode = 1
        }
        finally {
            native.disposeOpenCL()
            console.log('OpenCL session disposed.')
        }
    })
}
catch (error) {
    console.error(error)
    process.exitCode = 1

    native.disposeOpenCL()
}
