const assert = require('node:assert/strict')
const path = require('node:path')

// Завантаження нативного модуля.
const native = require(
    path.resolve(
        __dirname,
        '../../build/Release/gpu_native.node'
    )
)

// Тест 1. Коректний int32.
const validTask = {
    operation: 'sum',
    structure: 'val',
    details: {
        nodeType: 'int32'
    },
    input: [10, 20, 30, 40]
}

const validResult = native.testPrepareInput(validTask)

assert.equal(validResult.status, 0)
assert.equal(validResult.elementCount, 4)
assert.equal(validResult.byteLength, 16)
assert.deepEqual(
    Array.from(validResult.values),
    [10, 20, 30, 40]
)
console.log('Valid int32 formatting successful.')

// Тест 2. Порожній масив.
const emptyResult = native.testPrepareInput({
    operation: 'sum',
    structure: 'val',
    details: {
        nodeType: 'int32'
    },
    input: []
})

assert.equal(emptyResult.status, 0)
assert.equal(emptyResult.elementCount, 0)
assert.equal(emptyResult.byteLength, 0)
assert.equal(emptyResult.values.length, 0)

console.log('Empty input formatting successful.')

// Тест 3. Непідтримуваний тип.

const unsupportedResult = native.testPrepareInput({
    operation: 'sum',
    structure: 'val',
    details: {
        nodeType: 'unsupported'
    },
    input: [10, 20]
})

assert.equal(unsupportedResult.status, 104)

console.log('Unsupported nodeType rejected.')

// Тест 4. Некоректні значення.
const invalidValues = [
    '123',
    1.5,
    NaN,
    Infinity,
    2147483648,
    -2147483649
]

for (const value of invalidValues) {

    const result = native.testPrepareInput({
        operation: 'sum',
        structure: 'val',
        details: {
            nodeType: 'int32'
        },
        input: [value]
    })

    assert.equal(
        result.status,
        105,
        `Expected invalid value rejection for: ${value}`
    )
}

console.log('Invalid int32 values rejected.')

// Тест 5. nodeType: array

const arrayTask = {
    operation: 'filterRecipients',
    structure: 'array',
    details: {
        nodeType: 'any',
        comparisonField: 'age'
    },
    input: [
        { id: 'u1', name: 'Alice', age: 25 },
        { id: 'u2', name: 'Bob', age: 30 },
        { id: 'u3', name: 'Charlie', age: 19 }
    ]
}

const arrayResult = native.testPrepareInput(arrayTask)

assert.strictEqual(arrayResult.status, 0)
assert.strictEqual(arrayResult.elementCount, 3)
assert.deepStrictEqual(
    Array.from(arrayResult.values),
    [25, 30, 19]
)

console.log('Array formatting test passed.')

// Тест 6. nodeType: tree

const treeTask = {
    operation: 'filterActivities',
    structure: 'tree',
    details: {
        nodeType: 'any',
        comparisonField: 'value',
        childrenField: 'activities',
        backTrace: true
    },
    input: [
        {
            id: 'p1',
            value: 1,
            activities: [
                {
                    id: 'p1.1',
                    value: 11,
                    activities: [
                        { id: 'p1.1.0', value: 110, activities: [] }
                    ]
                },
                {
                    id: 'p1.0',
                    value: 10,
                    activities: []
                }
            ]
        },
        {
            id: 'p2',
            value: 2,
            activities: []
        }
    ]
};

const treeResult = native.testPrepareInput(treeTask);
assert.strictEqual(treeResult.status, 0);
assert.strictEqual(treeResult.elementCount, 5);
assert.deepStrictEqual(
    Array.from(treeResult.values),
    [1, 11, 110, 10, 2]
);
assert.deepStrictEqual(
    Array.from(treeResult.positions, position => ({
        rootIndex: position.rootIndex,
        parentIndex: position.parentIndex,
        childIndex: position.childIndex
    })),
    [
        { rootIndex: 0, parentIndex: -1, childIndex: -1 },
        { rootIndex: 0, parentIndex: 0, childIndex: 0 },
        { rootIndex: 0, parentIndex: 1, childIndex: 0 },
        { rootIndex: 0, parentIndex: 0, childIndex: 1 },
        { rootIndex: 1, parentIndex: -1, childIndex: -1 }
    ]
);

assert.strictEqual(treeResult.backTrace, true);

console.log('Tree formatting test passed.');

// Тест 7. Boolean.
const booleanResult = native.testPrepareInput({
    operation: 'test',
    structure: 'val',
    details: {
        nodeType: 'boolean'
    },
    input: [true, false, true, true, false]
})

assert.equal(booleanResult.status, 0)
assert.equal(booleanResult.valueType, 'boolean')
assert.equal(booleanResult.elementCount, 5)
assert.equal(booleanResult.byteLength, 5)

assert.deepEqual(
    Array.from(booleanResult.values),
    [true, false, true, true, false]
)

console.log('Boolean formatting successful.')

// Тест 8. String.

const stringResult = native.testPrepareInput({
    operation: 'test',
    structure: 'val',
    details: {
        nodeType: 'string'
    },
    input: ['Hello', '', 'Привіт']
})

assert.equal(stringResult.status, 0)
assert.equal(stringResult.valueType, 'string')
assert.equal(stringResult.elementCount, 3)
assert.equal(stringResult.byteLength, 17)

assert.deepEqual(
    Array.from(stringResult.values),
    ['Hello', '', 'Привіт']
)

assert.deepEqual(
    Array.from(stringResult.stringOffsets),
    [0, 5, 5, 17]
)

console.log('String formatting successful.')

// Тест 9. Порожній масив String.

const emptyStringResult = native.testPrepareInput({
    operation: 'test',
    structure: 'val',
    details: {
        nodeType: 'string'
    },
    input: []
})

assert.equal(emptyStringResult.status, 0)
assert.equal(emptyStringResult.valueType, 'string')
assert.equal(emptyStringResult.elementCount, 0)
assert.equal(emptyStringResult.byteLength, 0)

assert.deepEqual(
    Array.from(emptyStringResult.stringOffsets),
    [0]
)

console.log('Empty string array formatting successful.')

// Тест 10. Array із Boolean.

const booleanArrayResult = native.testPrepareInput({
    operation: 'test',
    structure: 'array',
    details: {
        nodeType: 'any',
        comparisonField: 'enabled'
    },
    input: [
        { id: 'u1', enabled: true },
        { id: 'u2', enabled: false },
        { id: 'u3', enabled: true }
    ]
})

assert.equal(booleanArrayResult.status, 0)
assert.equal(booleanArrayResult.valueType, 'boolean')
assert.equal(booleanArrayResult.elementCount, 3)
assert.equal(booleanArrayResult.byteLength, 3)

assert.deepEqual(
    Array.from(booleanArrayResult.values),
    [true, false, true]
)

console.log('Boolean array formatting successful.')

// Тест 11. Array із String.

const stringArrayResult = native.testPrepareInput({
    operation: 'test',
    structure: 'array',
    details: {
        nodeType: 'any',
        comparisonField: 'id'
    },
    input: [
        { id: 'user1', enabled: true },
        { id: 'user2', enabled: false },
        { id: '', enabled: true }
    ]
})

assert.equal(stringArrayResult.status, 0)
assert.equal(stringArrayResult.valueType, 'string')
assert.equal(stringArrayResult.elementCount, 3)
assert.equal(stringArrayResult.byteLength, 10)

assert.deepEqual(
    Array.from(stringArrayResult.values),
    ['user1', 'user2', '']
)

assert.deepEqual(
    Array.from(stringArrayResult.stringOffsets),
    [0, 5, 10, 10]
)

console.log('String array formatting successful.')

// Тест 12. Змішані типи в comparisonField.
const mixedArrayResult = native.testPrepareInput({
    operation: 'test',
    structure: 'array',
    details: {
        nodeType: 'any',
        comparisonField: 'value'
    },
    input: [
        { value: 10 },
        { value: '20' }
    ]
})

assert.equal(mixedArrayResult.status, 105)

console.log('Mixed array value types rejected.')

// Тест 13. Tree із Boolean.

const booleanTreeResult = native.testPrepareInput({
    operation: 'test',
    structure: 'tree',
    details: {
        nodeType: 'any',
        comparisonField: 'enabled',
        childrenField: 'activities',
        backTrace: true
    },
    input: [
        {
            enabled: true,
            activities: [
                {
                    enabled: false,
                    activities: [
                        { enabled: true, activities: [] }
                    ]
                },
                {
                    enabled: false,
                    activities: []
                }
            ]
        },
        {
            enabled: true,
            activities: []
        }
    ]
})

assert.equal(booleanTreeResult.status, 0)
assert.equal(booleanTreeResult.valueType, 'boolean')
assert.equal(booleanTreeResult.elementCount, 5)
assert.equal(booleanTreeResult.byteLength, 5)

assert.deepEqual(
    Array.from(booleanTreeResult.values),
    [true, false, true, false, true]
)

assert.equal(booleanTreeResult.backTrace, true)

assert.deepEqual(
    Array.from(booleanTreeResult.positions, position => ({
        rootIndex: position.rootIndex,
        parentIndex: position.parentIndex,
        childIndex: position.childIndex
    })),
    [
        { rootIndex: 0, parentIndex: -1, childIndex: -1 },
        { rootIndex: 0, parentIndex: 0, childIndex: 0 },
        { rootIndex: 0, parentIndex: 1, childIndex: 0 },
        { rootIndex: 0, parentIndex: 0, childIndex: 1 },
        { rootIndex: 1, parentIndex: -1, childIndex: -1 }
    ]
)

console.log('Boolean tree formatting successful.')

// Тест 14. Tree із String.

const stringTreeResult = native.testPrepareInput({
    operation: 'test',
    structure: 'tree',
    details: {
        nodeType: 'any',
        comparisonField: 'name',
        childrenField: 'activities'
    },
    input: [
        {
            name: 'project',
            activities: [
                {
                    name: 'activity',
                    activities: [
                        { name: '', activities: [] }
                    ]
                },
                {
                    name: 'room',
                    activities: []
                }
            ]
        },
        {
            name: 'project2',
            activities: []
        }
    ]
})

assert.equal(stringTreeResult.status, 0)
assert.equal(stringTreeResult.valueType, 'string')
assert.equal(stringTreeResult.elementCount, 5)
assert.equal(stringTreeResult.byteLength, 27)

assert.deepEqual(
    Array.from(stringTreeResult.values),
    ['project', 'activity', '', 'room', 'project2']
)

assert.deepEqual(
    Array.from(stringTreeResult.stringOffsets),
    [0, 7, 15, 15, 19, 27]
)

console.log('String tree formatting successful.')

console.log('\nAll InputFormatter tests passed.')
