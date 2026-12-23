const path = require('node:path')
const assert = require('node:assert/strict')

const native = require(
    path.resolve(__dirname, '../../build/Release/gpu_native.node')
)

// Універсальна перевірка відновлення.
const testRestore = (name, task, result, expected) => {

    const response = native.testRestoreInput(task, result)

    assert.equal(
        response.status,
        0,
        `${name}: ${response.error}`
    )

    assert.deepEqual(
        response.output,
        expected,
        `${name}: restored output differs`
    )

    console.log(`${name} passed.`)
}

// Перевірка очікуваної помилки.
const testRestoreError = (name, task, result, expectedStatus) => {

    const response = native.testRestoreInput(task, result)

    assert.equal(
        response.status,
        expectedStatus,
        `${name}: unexpected status. Error: ${response.error}`
    )

    assert.equal(response.output, null)

    console.log(`${name} rejected correctly.`)
}

// =========================================
// VAL
// =========================================

// VAL: Int32 -> Int32

testRestore(
    'VAL Int32',
    {
        operation: 'test',
        structure: 'val',
        details: { nodeType: 'int32' },
        input: [10, 20, 30]
    },
    {
        structure: 'val',
        valueType: 'int32',
        values: [-10, 0, 42]
    },
    [-10, 0, 42]
)

// VAL: Int64

testRestore(
    'VAL Int64',
    {
        operation: 'test',
        structure: 'val',
        details: { nodeType: 'int64' },
        input: [
            1735000000000n,
            1735000300000n,
            0n
        ]
    },
    {
        structure: 'val',
        valueType: 'int64',
        values: [
            1735000300000n,
            1735000600000n,
            0n
        ]
    },
    [
        1735000300000n,
        1735000600000n,
        0n
    ]
)


// VAL: Float32

testRestore(
    'VAL Float32',
    {
        operation: 'test',
        structure: 'val',
        details: { nodeType: 'float32' },
        input: [0.1, 5.25, 15.75]
    },
    {
        structure: 'val',
        valueType: 'float32',
        values: [0.1, 5.25, 15.75]
    },
    [0.1, 5.25, 15.75].map(Math.fround)
)

// VAL: Int32 -> Boolean

testRestore(
    'VAL Boolean',
    {
        operation: 'test',
        structure: 'val',
        details: { nodeType: 'int32' },
        input: [10, 20, 30]
    },
    {
        structure: 'val',
        valueType: 'boolean',
        values: [true, false, true]
    },
    [true, false, true]
)


// VAL: Int32 -> String

testRestore(
    'VAL String',
    {
        operation: 'test',
        structure: 'val',
        details: { nodeType: 'int32' },
        input: [10, 20, 30]
    },
    {
        structure: 'val',
        valueType: 'string',
        values: ['GPU', 'Привіт', '']
    },
    ['GPU', 'Привіт', '']
)


// =========================================
// ARRAY
// =========================================

// ARRAY: Int32

testRestore(
    'ARRAY Int32',
    {
        operation: 'test',
        structure: 'array',
        details: {
            nodeType: 'any',
            comparisonField: 'value'
        },
        input: [
            { id: 'a', value: 10 },
            { id: 'b', value: 20 },
            { id: 'c', value: 30 }
        ]
    },
    {
        structure: 'array',
        valueType: 'int32',
        values: [100, 200, 300]
    },
    [
        { value: 100 },
        { value: 200 },
        { value: 300 }
    ]
)


// ARRAY: Boolean

testRestore(
    'ARRAY Boolean',
    {
        operation: 'test',
        structure: 'array',
        details: {
            nodeType: 'any',
            comparisonField: 'enabled'
        },
        input: [
            { id: 'u1', enabled: true },
            { id: 'u2', enabled: false }
        ]
    },
    {
        structure: 'array',
        valueType: 'boolean',
        values: [false, true]
    },
    [
        { enabled: false },
        { enabled: true }
    ]
)


// ARRAY: String

testRestore(
    'ARRAY String',
    {
        operation: 'test',
        structure: 'array',
        details: {
            nodeType: 'any',
            comparisonField: 'name'
        },
        input: [
            { id: 1, name: 'Teacher' },
            { id: 2, name: 'Student' },
            { id: 3, name: 'Admin' }
        ]
    },
    {
        structure: 'array',
        valueType: 'string',
        values: ['Викладач', 'Студент', 'Адміністратор']
    },
    [
        { name: 'Викладач' },
        { name: 'Студент' },
        { name: 'Адміністратор' }
    ]
)


// =========================================
// TREE
// =========================================

const treeInput = [
    {
        value: 1,
        children: [
            {
                value: 2,
                children: [
                    { value: 3 }
                ]
            },
            {
                value: 4
            }
        ]
    },
    {
        value: 5,
        children: [
            { value: 6 }
        ]
    }
]

const makeTreeTask = () => ({
    operation: 'test',
    structure: 'tree',
    details: {
        nodeType: 'any',
        comparisonField: 'value',
        childrenField: 'children',
        backTrace: true
    },
    input: treeInput
})


// TREE: Int32

testRestore(
    'TREE Int32',
    makeTreeTask(),
    {
        structure: 'tree',
        valueType: 'int32',
        values: [100, 200, 300, 400, 500, 600]
    },
    [
        {
            value: 100,
            children: [
                {
                    value: 200,
                    children: [
                        { value: 300, children: [] }
                    ]
                },
                {
                    value: 400,
                    children: []
                }
            ]
        },
        {
            value: 500,
            children: [
                { value: 600, children: [] }
            ]
        }
    ]
)


// TREE: Boolean

testRestore(
    'TREE Boolean',
    makeTreeTask(),
    {
        structure: 'tree',
        valueType: 'boolean',
        values: [true, false, true, false, false, true]
    },
    [
        {
            value: true,
            children: [
                {
                    value: false,
                    children: [
                        { value: true, children: [] }
                    ]
                },
                {
                    value: false,
                    children: []
                }
            ]
        },
        {
            value: false,
            children: [
                { value: true, children: [] }
            ]
        }
    ]
)


// TREE: String

testRestore(
    'TREE String',
    makeTreeTask(),
    {
        structure: 'tree',
        valueType: 'string',
        values: [
            'Root A',
            'Child A1',
            'Leaf A1.1',
            'Child A2',
            'Root B',
            'Child B1'
        ]
    },
    [
        {
            value: 'Root A',
            children: [
                {
                    value: 'Child A1',
                    children: [
                        { value: 'Leaf A1.1', children: [] }
                    ]
                },
                {
                    value: 'Child A2',
                    children: []
                }
            ]
        },
        {
            value: 'Root B',
            children: [
                { value: 'Child B1', children: [] }
            ]
        }
    ]
)


// =========================================
// EMPTY STRUCTURES
// =========================================

// Порожній VAL.

testRestore(
    'Empty VAL',
    {
        operation: 'test',
        structure: 'val',
        details: { nodeType: 'int32' },
        input: []
    },
    {
        structure: 'val',
        valueType: 'int32',
        values: []
    },
    []
)


// Порожній ARRAY.

testRestore(
    'Empty ARRAY',
    {
        operation: 'test',
        structure: 'array',
        details: {
            nodeType: 'any',
            comparisonField: 'value'
        },
        input: []
    },
    {
        structure: 'array',
        valueType: 'string',
        values: []
    },
    []
)


// Порожній TREE.

testRestore(
    'Empty TREE',
    {
        operation: 'test',
        structure: 'tree',
        details: {
            nodeType: 'any',
            comparisonField: 'value',
            childrenField: 'children'
        },
        input: []
    },
    {
        structure: 'tree',
        valueType: 'boolean',
        values: []
    },
    []
)


// =========================================
// INVALID RESULTS
// =========================================

// Невідповідність структур.

testRestoreError(
    'Structure mismatch',
    {
        operation: 'test',
        structure: 'val',
        details: { nodeType: 'int32' },
        input: [1, 2, 3]
    },
    {
        structure: 'array',
        valueType: 'int32',
        values: [1, 2, 3]
    },
    101
)


// Невідповідність кількості елементів.

testRestoreError(
    'Element count mismatch',
    {
        operation: 'test',
        structure: 'val',
        details: { nodeType: 'int32' },
        input: [1, 2, 3]
    },
    {
        structure: 'val',
        valueType: 'boolean',
        values: [true, false]
    },
    103
)


// Некоректне значення Int32 у результаті.

testRestoreError(
    'Invalid Int32 result',
    {
        operation: 'test',
        structure: 'val',
        details: { nodeType: 'int32' },
        input: [1]
    },
    {
        structure: 'val',
        valueType: 'int32',
        values: [1.5]
    },
    105
)



console.log('\nAll InputFormatter Restore tests passed.')
