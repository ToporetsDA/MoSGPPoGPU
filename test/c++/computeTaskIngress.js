const path = require('node:path')
const assert = require('node:assert/strict')

const pluginPath = path.resolve(
    __dirname,
    '../../build/Release/gpu_native.node'
)

const gpuPlugin = require(pluginPath)

const executeComputeTask = (plugin, task) => {

    return new Promise((resolve, reject) => {

        plugin.executeComputeTask(
            task,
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

const main = async () => {

    const task = {
        inputs: [
            {
                data: new BigInt64Array([
                    1766500000000n,
                    1766500060000n,
                    1766500120000n
                ]),
                type: 'array',
                valueType: 'int64'
            },
            {
                data: 1766500000000n,
                type: 'val',
                valueType: 'int64'
            }
        ],
        instructions: [
            {
                operation: 'subtract',
                input: [[0, 0], [0, 1]],
                outputType: 'array',
                outputValueType: 'int64'
            },
            {
                operation: 'divide',
                input: [[1, -1], [0, 1]],
                outputType: 'array',
                outputValueType: 'float32'
            }
        ],
        result: {
            index: 1,
            type: 'array',
            valueType: 'float32',
            details: {
                d: 1
            }
        }
    }

    const receipt = await executeComputeTask(gpuPlugin, task)

    assert.equal(receipt.accepted, true)
    assert.equal(receipt.inputsCount, 2)
    assert.equal(receipt.instructionsCount, 2)
    assert.equal(receipt.resultIndex, 1)
    assert.equal(receipt.resultType, 'array')
    assert.equal(receipt.resultValueType, 'float32')
    assert.equal(receipt.resultDimension, 1)

    console.log('ComputeTask reached the native plugin.')
    console.dir(receipt, { depth: null })
}

main().catch(error => {
    console.error('ComputeTask ingress test failed:', error)
    process.exitCode = 1
})
