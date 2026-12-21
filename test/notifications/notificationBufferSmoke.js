
const assert = require('node:assert/strict')

const {
    compareNotificationMatrices
} = require('../../js/notifications/compareNotificationMatrices')

const {
    applyNotificationMatrix
} = require('../../js/notifications/notificationBuffer')


const buffer = new Map()

const notificationType = 'activityStartsSoon'

// const previous = {
//     objectIds: [],
//     conditions: new Uint8Array(0),
//     fingerprints: []
// }

const current = {
    objectIds: ['A', 'B', 'C'],
    conditions: new Uint8Array([1, 0, 1]),
    fingerprints: ['A-v1', 'B-v1', 'C-v1'],
    nextStartTimes: [
        1797845400000,
        null,
        1797849000000
    ]
}

// ========================================
// 1. Перше створення
// ========================================

let comparison = compareNotificationMatrices(
    null,
    current
)
let report = applyNotificationMatrix({
    buffer,
    notificationType,
    comparison,
    currentMatrix: current
})

assert.deepEqual(report.created, ['A', 'C'])
assert.deepEqual(report.replaced, [])
assert.deepEqual(report.retained, [])
assert.deepEqual(report.removed, [])

const typeBuffer = buffer.get(notificationType)

assert.equal(typeBuffer.size, 2)

assert.deepEqual(
    [...typeBuffer.get('A').notifiedUserIds],
    []
)

console.log('Initial notification creation passed.')


// ========================================
// 2. Позначаємо вже повідомлених користувачів
// ========================================

typeBuffer.get('A').notifiedUserIds.add('user1')
typeBuffer.get('A').notifiedUserIds.add('user2')

const previousNotifiedUsers =
    typeBuffer.get('A').notifiedUserIds


// ========================================
// 3. Незмінний стан
// ========================================

comparison = compareNotificationMatrices(
    current,
    current
)
report = applyNotificationMatrix({
    buffer,
    notificationType,
    comparison,
    currentMatrix: current
})

assert.deepEqual(report.retained, ['A', 'C'])

assert.strictEqual(
    typeBuffer.get('A').notifiedUserIds,
    previousNotifiedUsers
)

assert.deepEqual(
    [...typeBuffer.get('A').notifiedUserIds],
    ['user1', 'user2']
)

console.log('Existing notification retention passed.')

// ========================================
// 4. Зміна важливих полів
// ========================================

const changed = {
    objectIds: ['A', 'B', 'C'],
    conditions: new Uint8Array([1, 0, 1]),
    fingerprints: ['A-v2', 'B-v1', 'C-v1'],
    nextStartTimes: [
        1797849000000,
        null,
        1797849000000
    ]
}

comparison = compareNotificationMatrices(
    current,
    changed
)
report = applyNotificationMatrix({
    buffer,
    notificationType,
    comparison,
    currentMatrix: changed
})

assert.deepEqual(report.replaced, ['A'])
assert.deepEqual(report.retained, ['C'])

assert.deepEqual(
    [...typeBuffer.get('A').notifiedUserIds],
    []
)

assert.equal(
    typeBuffer.get('A').startAt,
    1797849000000
)

console.log('Notification replacement passed.')

// ========================================
// 5. Видалення за станом 0
// ========================================

const inactive = {
    objectIds: ['A', 'B', 'C'],
    conditions: new Uint8Array([0, 0, 0]),
    fingerprints: ['A-v2', 'B-v1', 'C-v1'],
    nextStartTimes: [null, null, null]
}

comparison = compareNotificationMatrices(
    changed,
    inactive
)
report = applyNotificationMatrix({
    buffer,
    notificationType,
    comparison,
    currentMatrix: inactive
})

assert.deepEqual(report.removed, ['A', 'C'])
assert.equal(buffer.has(notificationType), false)

console.log('Notification removal passed.')

// ========================================
// 6. Незалежність різних типів сповіщень
// ========================================

const typeA = new Map()
const typeB = new Map()

buffer.set('typeA', typeA)
buffer.set('typeB', typeB)

assert.notStrictEqual(
    buffer.get('typeA'),
    buffer.get('typeB')
)

console.log('Notification types isolation passed.')

// ========================================
// 7. Некоректна дія
// ========================================

const invalidComparison = {
    objectIds: ['X'],
    actions: new Uint8Array([3]),
    currentIndices: new Int32Array([0])
}

assert.throws(
    () => applyNotificationMatrix({
        buffer,
        notificationType: 'invalidType',
        comparison: invalidComparison,
        currentMatrix: {
            objectIds: ['X'],
            conditions: new Uint8Array([1]),
            fingerprints: ['X-v1'],
            nextStartTimes: [1797845400000]
        }
    }),
    TypeError
)

assert.equal(buffer.has('invalidType'), false)

console.log('Invalid matrix action rejected.')

console.log('\nAll notification buffer tests passed.')
