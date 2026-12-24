const assert = require('node:assert/strict')

const native = require('../../build/Release/gpu_native.node')


// Отримання бінарного представлення TypedArray.

const bytesOf = (typedArray) => {

    return Array.from(
        new Uint8Array(
            typedArray.buffer,
            typedArray.byteOffset,
            typedArray.byteLength
        )
    )
}


// Пакування рядків у UTF-8 буфер.

const encodeStrings = (values) => {

    const bytes = []
    const offsets = [0]

    for (const value of values) {

        const encoded = Buffer.from(value, 'utf8')

        for (const byte of encoded) {
            bytes.push(byte)
        }

        offsets.push(bytes.length)
    }

    return {
        elementCount: values.length,
        valueBytes: bytes,
        stringOffsets: offsets
    }
}


// Мінімальний ComputeTask для опису кінцевого результату.

const createTask = (
    type,
    valueType,
    details = { d: 1 }
) => {

    return {

        inputs: [
            {
                data: 0,
                type: 'val',
                valueType: 'int32'
            }
        ],

        instructions: [
            {
                operation: 'formatterTest',
                input: [[0, 0]],
                outputType: type,
                outputValueType: valueType
            }
        ],

        result: {
            index: 0,
            type,
            valueType,
            details
        }
    }
}


// Перевірка успішного відновлення.

const restore = (
    type,
    valueType,
    resultData,
    expected,
    details = { d: 1 }
) => {

    const response = native.testRestoreComputeTask(
        createTask(type, valueType, details),
        resultData
    )

    assert.equal(
        response.success,
        true,
        `OutputFormatter failed: ${response.error}`
    )

    assert.deepEqual(response.output, expected)

    return response.output
}


// ============================================================
// 1. Скалярні результати.
// ============================================================

restore(
    'val',
    'int32',
    {
        elementCount: 1,
        valueBytes: bytesOf(new Int32Array([42])),
        stringOffsets: []
    },
    42
)

restore(
    'val',
    'int64',
    {
        elementCount: 1,
        valueBytes: bytesOf(
            new BigInt64Array([9007199254740993n])
        ),
        stringOffsets: []
    },
    9007199254740993n
)

restore(
    'val',
    'float32',
    {
        elementCount: 1,
        valueBytes: bytesOf(
            new Float32Array([12.75])
        ),
        stringOffsets: []
    },
    12.75
)

restore(
    'val',
    'boolean',
    {
        elementCount: 1,
        valueBytes: [1],
        stringOffsets: []
    },
    true
)

restore(
    'val',
    'string',
    encodeStrings(['SciWork']),
    'SciWork'
)

console.log('Scalar result restoration passed.')


// ============================================================
// 2. Одновимірні масиви.
// ============================================================

restore(
    'array',
    'int32',
    {
        elementCount: 4,
        valueBytes: bytesOf(
            new Int32Array([1, -2, 3, 2147483647])
        ),
        stringOffsets: []
    },
    [1, -2, 3, 2147483647]
)

restore(
    'array',
    'int64',
    {
        elementCount: 3,
        valueBytes: bytesOf(
            new BigInt64Array([
                -1n,
                9007199254740993n,
                1234567890123n
            ])
        ),
        stringOffsets: []
    },
    [
        -1n,
        9007199254740993n,
        1234567890123n
    ]
)

restore(
    'array',
    'float32',
    {
        elementCount: 3,
        valueBytes: bytesOf(
            new Float32Array([0.5, -1.25, 12.75])
        ),
        stringOffsets: []
    },
    [0.5, -1.25, 12.75]
)

restore(
    'array',
    'boolean',
    {
        elementCount: 5,
        valueBytes: [1, 0, 1, 1, 0],
        stringOffsets: []
    },
    [1, 0, 1, 1, 0]
)

restore(
    'array',
    'string',
    encodeStrings([
        'GPU',
        'SciWork',
        '',
        'Тест'
    ]),
    [
        'GPU',
        'SciWork',
        '',
        'Тест'
    ]
)

console.log('One-dimensional array restoration passed.')


// ============================================================
// 3. Двовимірний результат.
// ============================================================

const matrix = [
    1, 0, 1,
    0, 1, 0
]

restore(
    'array',
    'boolean',
    {
        elementCount: 6,
        valueBytes: matrix,
        stringOffsets: []
    },
    matrix,
    {
        d: 2,
        rows: 2,
        columns: 3
    }
)

console.log('Two-dimensional result restoration passed.')


// ============================================================
// 4. Порожні масиви.
// ============================================================

restore(
    'array',
    'int32',
    {
        elementCount: 0,
        valueBytes: [],
        stringOffsets: []
    },
    []
)

restore(
    'array',
    'string',
    {
        elementCount: 0,
        valueBytes: [],
        stringOffsets: [0]
    },
    []
)

console.log('Empty array restoration passed.')


// ============================================================
// 5. Негативні тести.
// ============================================================

const expectFailure = (
    type,
    valueType,
    resultData,
    details = { d: 1 }
) => {

    const response = native.testRestoreComputeTask(
        createTask(type, valueType, details),
        resultData
    )

    assert.equal(response.success, false)

    assert.equal(typeof response.error, 'string')
    assert.ok(response.error.length > 0)
}


// Скаляр повинен містити рівно один елемент.

expectFailure(
    'val',
    'int32',
    {
        elementCount: 2,
        valueBytes: bytesOf(new Int32Array([1, 2])),
        stringOffsets: []
    }
)


// Бінарний буфер має відповідати elementCount.

expectFailure(
    'array',
    'int32',
    {
        elementCount: 2,
        valueBytes: bytesOf(new Int32Array([1])),
        stringOffsets: []
    }
)


// Boolean повинен містити лише 0 або 1.

expectFailure(
    'array',
    'boolean',
    {
        elementCount: 2,
        valueBytes: [0, 2],
        stringOffsets: []
    }
)


// Некоректні межі рядків.

expectFailure(
    'array',
    'string',
    {
        elementCount: 1,
        valueBytes: [65],
        stringOffsets: [0, 2]
    }
)


// Кількість елементів матриці має дорівнювати rows * columns.

expectFailure(
    'array',
    'int32',
    {
        elementCount: 5,
        valueBytes: bytesOf(new Int32Array([1, 2, 3, 4, 5])),
        stringOffsets: []
    },
    {
        d: 2,
        rows: 2,
        columns: 3
    }
)

console.log('Invalid result tests passed.')

console.log('\nAll OutputFormatter tests passed.')
