const assert = require('node:assert/strict')

const native = require('../../build/Release/gpu_native.node')


// Отримання сирого бінарного представлення TypedArray.

const bytesOf = (typedArray) => {

    return Array.from(
        new Uint8Array(
            typedArray.buffer,
            typedArray.byteOffset,
            typedArray.byteLength
        )
    )
}


// Створення мінімального ComputeTask.

const createTask = (inputs) => {

    return {
        inputs,

        instructions: [
            {
                operation: 'formatterTest',
                input: [[0, 0]],
                outputType: 'array',
                outputValueType: 'boolean'
            }
        ],

        result: {
            index: 0,
            type: 'array',
            valueType: 'boolean',
            details: {
                d: 1
            }
        }
    }
}


// Перевірка успішного форматування.

const prepare = (task) => {

    const response = native.testPrepareComputeTask(task)

    assert.equal(
        response.success,
        true,
        `InputFormatter failed: ${response.error}`
    )

    assert.ok(response.prepared)

    return response.prepared
}


// Перевірка одного початкового входу.

const assertInput = (
    input,
    {
        type,
        valueType,
        elementCount,
        valueBytes,
        stringOffsets = []
    }
) => {

    assert.equal(input.type, type)
    assert.equal(input.valueType, valueType)
    assert.equal(input.elementCount, elementCount)

    assert.deepEqual(input.valueBytes, valueBytes)
    assert.deepEqual(input.stringOffsets, stringOffsets)
}


// ============================================================
// 1. TypedArray та скалярні значення.
// ============================================================

const int32Array = new Int32Array([
    1,
    -2,
    2147483647
])

const int64Array = new BigInt64Array([
    -1n,
    1234567890123n
])

const float32Array = new Float32Array([
    0.5,
    -1.25,
    12.75
])

const booleanArray = new Uint8Array([
    0,
    1,
    1,
    0
])

const stringArray = [
    'GPU',
    'SciWork',
    ''
]

const timestamp = 1735000000000n

const prepared = prepare(
    createTask([

        {
            data: int32Array,
            type: 'array',
            valueType: 'int32'
        },

        {
            data: int64Array,
            type: 'array',
            valueType: 'int64'
        },

        {
            data: float32Array,
            type: 'array',
            valueType: 'float32'
        },

        {
            data: booleanArray,
            type: 'array',
            valueType: 'boolean'
        },

        {
            data: stringArray,
            type: 'array',
            valueType: 'string'
        },

        {
            data: timestamp,
            type: 'val',
            valueType: 'int64'
        },

        {
            data: 12.5,
            type: 'val',
            valueType: 'float32'
        },

        {
            data: true,
            type: 'val',
            valueType: 'boolean'
        },

        {
            data: 'SciWork',
            type: 'val',
            valueType: 'string'
        }
    ])
)

assert.equal(prepared.inputs.length, 9)

assertInput(prepared.inputs[0], {
    type: 'array',
    valueType: 'int32',
    elementCount: 3,
    valueBytes: bytesOf(int32Array)
})

assertInput(prepared.inputs[1], {
    type: 'array',
    valueType: 'int64',
    elementCount: 2,
    valueBytes: bytesOf(int64Array)
})

assertInput(prepared.inputs[2], {
    type: 'array',
    valueType: 'float32',
    elementCount: 3,
    valueBytes: bytesOf(float32Array)
})

assertInput(prepared.inputs[3], {
    type: 'array',
    valueType: 'boolean',
    elementCount: 4,
    valueBytes: bytesOf(booleanArray)
})

const stringBytes = Array.from(
    Buffer.from('GPUSciWork', 'utf8')
)

assertInput(prepared.inputs[4], {
    type: 'array',
    valueType: 'string',
    elementCount: 3,
    valueBytes: stringBytes,
    stringOffsets: [0, 3, 10, 10]
})

assertInput(prepared.inputs[5], {
    type: 'val',
    valueType: 'int64',
    elementCount: 1,
    valueBytes: bytesOf(
        new BigInt64Array([timestamp])
    )
})

assertInput(prepared.inputs[6], {
    type: 'val',
    valueType: 'float32',
    elementCount: 1,
    valueBytes: bytesOf(
        new Float32Array([12.5])
    )
})

assertInput(prepared.inputs[7], {
    type: 'val',
    valueType: 'boolean',
    elementCount: 1,
    valueBytes: [1]
})

assertInput(prepared.inputs[8], {
    type: 'val',
    valueType: 'string',
    elementCount: 1,
    valueBytes: Array.from(
        Buffer.from('SciWork', 'utf8')
    ),
    stringOffsets: [0, 7]
})

console.log('TypedArray and scalar inputs passed.')


// ============================================================
// 2. Звичайні JavaScript-масиви.
// ============================================================

const regularArrayPrepared = prepare(
    createTask([

        {
            data: [1, -2, 3],
            type: 'array',
            valueType: 'int32'
        },

        {
            data: [1n, -2n, 3n],
            type: 'array',
            valueType: 'int64'
        },

        {
            data: [0.5, -1.25, 2.75],
            type: 'array',
            valueType: 'float32'
        },

        {
            data: [true, false, 1, 0],
            type: 'array',
            valueType: 'boolean'
        },

        {
            data: ['A', 'Б', ''],
            type: 'array',
            valueType: 'string'
        }
    ])
)

const regularInputs = regularArrayPrepared.inputs

assertInput(regularInputs[0], {
    type: 'array',
    valueType: 'int32',
    elementCount: 3,
    valueBytes: bytesOf(
        new Int32Array([1, -2, 3])
    )
})

assertInput(regularInputs[1], {
    type: 'array',
    valueType: 'int64',
    elementCount: 3,
    valueBytes: bytesOf(
        new BigInt64Array([1n, -2n, 3n])
    )
})

assertInput(regularInputs[2], {
    type: 'array',
    valueType: 'float32',
    elementCount: 3,
    valueBytes: bytesOf(
        new Float32Array([0.5, -1.25, 2.75])
    )
})

assertInput(regularInputs[3], {
    type: 'array',
    valueType: 'boolean',
    elementCount: 4,
    valueBytes: [1, 0, 1, 0]
})

assertInput(regularInputs[4], {
    type: 'array',
    valueType: 'string',
    elementCount: 3,
    valueBytes: Array.from(
        Buffer.from('AБ', 'utf8')
    ),
    stringOffsets: [0, 1, 3, 3]
})

console.log('Regular JavaScript arrays passed.')


// ============================================================
// 3. Перевірка інструкцій та посилань на операнди.
// ============================================================

const instructionTask = {
    inputs: [
        {
            data: new Int32Array([1, 2]),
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
        },

        {
            operation: 'and',
            input: [[1, 0], [1, -1]],
            outputType: 'array',
            outputValueType: 'boolean'
        }
    ],

    result: {
        index: 2,
        type: 'array',
        valueType: 'boolean',
        details: {
            d: 1
        }
    }
}

const instructionPrepared = prepare(instructionTask)

assert.equal(instructionPrepared.instructions.length, 3)

assert.deepEqual(
    instructionPrepared.instructions[0].inputs,
    [
        { space: 0, index: 0 },
        { space: 0, index: 1 }
    ]
)

assert.deepEqual(
    instructionPrepared.instructions[1].inputs,
    [
        { space: 1, index: -1 }
    ]
)

assert.deepEqual(
    instructionPrepared.instructions[2].inputs,
    [
        { space: 1, index: 0 },
        { space: 1, index: -1 }
    ]
)

assert.equal(instructionPrepared.result.index, 2)
assert.equal(instructionPrepared.result.dimension, 1)

console.log('Instruction and operand formatting passed.')


// ============================================================
// 4. Двовимірний результат.
// ============================================================

const matrixPrepared = prepare({

    inputs: [
        {
            data: new Int32Array([1]),
            type: 'array',
            valueType: 'int32'
        }
    ],

    instructions: [
        {
            operation: 'test',
            input: [[0, 0]],
            outputType: 'array',
            outputValueType: 'boolean'
        }
    ],

    result: {
        index: 0,
        type: 'array',
        valueType: 'boolean',
        details: {
            d: 2,
            rows: 4,
            columns: 8
        }
    }
})

assert.equal(matrixPrepared.result.dimension, 2)
assert.equal(matrixPrepared.result.rows, 4)
assert.equal(matrixPrepared.result.columns, 8)

console.log('Two-dimensional result descriptor passed.')


// ============================================================
// 5. Негативні тести.
// ============================================================

const expectFailure = (task, expectedStatus) => {

    const response = native.testPrepareComputeTask(task)

    assert.equal(response.success, false)

    if (expectedStatus !== undefined) {
        assert.equal(response.status, expectedStatus)
    }

    assert.equal(typeof response.error, 'string')
    assert.ok(response.error.length > 0)

    return response
}


// float64 не підтримується.

expectFailure(
    createTask([
        {
            data: new Float64Array([1.5]),
            type: 'array',
            valueType: 'float64'
        }
    ]),
    105
)


// Невалідний Int32.

expectFailure(
    createTask([
        {
            data: [2147483648],
            type: 'array',
            valueType: 'int32'
        }
    ]),
    106
)


// Boolean TypedArray містить значення, відмінне від 0/1.

expectFailure(
    createTask([
        {
            data: new Uint8Array([0, 2, 1]),
            type: 'array',
            valueType: 'boolean'
        }
    ]),
    106
)


// Некоректне посилання на початковий вхід.

const invalidOperandTask = createTask([
    {
        data: new Int32Array([1]),
        type: 'array',
        valueType: 'int32'
    }
])

invalidOperandTask.instructions[0].input = [[0, 5]]

expectFailure(
    invalidOperandTask,
    103
)


// Некоректна розмірність результату.

const invalidDimensionTask = createTask([
    {
        data: new Int32Array([1]),
        type: 'array',
        valueType: 'int32'
    }
])

invalidDimensionTask.result.details.d = 3

expectFailure(
    invalidDimensionTask,
    104
)

console.log('Invalid input tests passed.')

console.log('\nAll InputFormatter tests passed.')
