const assert = require('node:assert/strict')

const native = require('../../build/Release/gpu_native.node')

const task = {
    inputs: [
        {
            data: new Int32Array([1, 2, 3, 4]),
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
            operation: 'less',
            input: [[0, 0], [0, 1]],
            outputType: 'array',
            outputValueType: 'boolean'
        },
        {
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

let callbackCalled = false

native.executeComputeTask(task, (error, result) => {

    assert.equal(error, null)
    assert.ok(result)

    assert.equal(result.accepted, true)
    assert.equal(result.inputsCount, 2)
    assert.equal(result.instructionsCount, 2)

    assert.equal(result.resultIndex, 1)
    assert.equal(result.resultType, 'array')
    assert.equal(result.resultValueType, 'boolean')
    assert.equal(result.resultDimension, 1)

    callbackCalled = true
})

assert.equal(callbackCalled, true)

console.log('ExecuteComputeTask preparation passed.')
