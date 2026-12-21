
const assert = require('node:assert/strict')

const {
    compareNotificationMatrices
} = require('../../js/notifications/compareNotificationMatrices')

const previous = {
    objectIds: ['A', 'B', 'C', 'D', 'E'],

    conditions: new Uint8Array([
        1, 1, 0, 1, 1
    ]),

    fingerprints: [
        'A-v1',
        'B-v1',
        'C-v1',
        'D-v1',
        'E-v1'
    ]
}

const current = {
    objectIds: ['A', 'B', 'C', 'D', 'F'],

    conditions: new Uint8Array([
        1, 1, 1, 0, 1
    ]),

    fingerprints: [
        'A-v1', // без змін
        'B-v2', // змінено важливе поле
        'C-v1', // раніше умова була false
        'D-v1', // умова більше не виконується
        'F-v1'  // новий об'єкт
    ]
}

const result = compareNotificationMatrices(
    previous,
    current
)

assert.deepEqual(
    result.objectIds,
    ['A', 'B', 'C', 'D', 'F', 'E']
)
assert.deepEqual(
    [...result.actions],
    [2, 1, 1, 0, 1, 0]
)
assert.deepEqual(
    [...result.currentIndices],
    [0, 1, 2, 3, 4, -1]
)

console.log('Matrix comparison test passed.')

// ========================================
// Перше виконання: немає попередньої матриці
// ========================================

const firstRun = compareNotificationMatrices(
    null,
    current
)

assert.deepEqual(
    [...firstRun.actions],
    [1, 1, 1, 0, 1]
)

console.log('First execution test passed.')


// ========================================
// Повністю незмінний стан
// ========================================

const unchanged = compareNotificationMatrices(
    current,
    current
)

assert.deepEqual(
    [...unchanged.actions],
    [2, 2, 2, 0, 2]
)

console.log('Unchanged matrix test passed.')


// ========================================
// Некоректні дані
// ========================================

assert.throws(
    () => compareNotificationMatrices(
        previous,
        {
            objectIds: ['A'],
            conditions: new Uint8Array([1, 1]),
            fingerprints: ['A-v1']
        }
    ),
    TypeError
)

console.log('Invalid matrix test passed.')

console.log('\nAll notification matrix tests passed.')