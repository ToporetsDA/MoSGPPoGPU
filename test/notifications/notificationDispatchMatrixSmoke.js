const assert = require('node:assert/strict')

const {
    buildNotificationDispatchMatrix
} = require('../../js/notifications/buildNotificationDispatchMatrix')

const notificationType = 'activityStartsSoon'

// Буфер після застосування попередньої матриці.
const buffer = new Map([
    [
        notificationType,
        new Map([
            [
                'A',
                {
                    objectId: 'A',
                    notifiedUserIds: new Set([
                        'user1'
                    ])
                }
            ],
            [
                'B',
                {
                    objectId: 'B',
                    notifiedUserIds: new Set()
                }
            ],
            [
                'D',
                {
                    objectId: 'D',
                    notifiedUserIds: new Set([
                        'user4'
                    ])
                }
            ]
        ])
    ]
])

// ========================================
// 1. Вхідні матриці
// ========================================

const comparison = {
    objectIds: ['A', 'B', 'C', 'D'],
    actions: new Uint8Array([2, 1, 0, 2]),
    currentIndices: new Int32Array([0, 1, 2, 3])
}

const recipientSelection = {
    objectIds: ['A', 'B', 'C', 'D'],

    recipientUserIds: [
        ['user1', 'user2', 'user3'],
        ['user2', 'user3'],
        [],
        ['user4', 'user5']
    ]
}


// ========================================
// 2. Формування тривимірної матриці
// ========================================

const result = buildNotificationDispatchMatrix({
    notificationEntries: [
        {
            type: notificationType,
            comparison,
            recipientSelection
        }
    ],
    buffer
})

// ========================================
// 3. Перевірка структури
// ========================================

assert.deepEqual(
    result.notificationTypes,
    ['activityStartsSoon']
)
assert.deepEqual(
    result.objectIds,
    [['A', 'B', 'C', 'D']]
)
assert.deepEqual(
    result.actions,
    [[2, 1, 0, 2]]
)
assert.deepEqual(
    result.recipientUserIds,
    [[
        ['user2', 'user3'],
        ['user2', 'user3'],
        [],
        ['user5']
    ]]
)

console.log('3D dispatch matrix test passed.')

// ========================================
// 4. Перевірка відсутності змін у буфері
// ========================================

assert.deepEqual(
    [...buffer.get(notificationType).get('A').notifiedUserIds],
    ['user1']
)
assert.deepEqual(
    [...buffer.get(notificationType).get('B').notifiedUserIds],
    []
)

console.log('Buffer immutability test passed.')

// ========================================
// 5. Повторне формування матриці
// ========================================

const repeated = buildNotificationDispatchMatrix({
    notificationEntries: [
        {
            type: notificationType,
            comparison,
            recipientSelection
        }
    ],
    buffer
})
assert.deepEqual(
    repeated.recipientUserIds,
    result.recipientUserIds
)

console.log('Repeated matrix generation test passed.')


// ========================================
// 6. Кілька типів сповіщень
// ========================================

const secondTypeBuffer = new Map([
    [
        'projectNotification',
        new Map([
            [
                'P1',
                {
                    objectId: 'P1',
                    notifiedUserIds: new Set(['user1'])
                }
            ]
        ])
    ]
])

const multipleBuffer = new Map([
    ...buffer,
    ...secondTypeBuffer
])

const multipleResult = buildNotificationDispatchMatrix({
    notificationEntries: [
        {
            type: notificationType,
            comparison,
            recipientSelection
        },
        {
            type: 'projectNotification',
            comparison: {
                objectIds: ['P1'],
                actions: new Uint8Array([2]),
                currentIndices: new Int32Array([0])
            },
            recipientSelection: {
                objectIds: ['P1'],
                recipientUserIds: [
                    ['user1', 'user2']
                ]
            }
        }
    ],
    buffer: multipleBuffer
})

assert.deepEqual(
    multipleResult.notificationTypes,
    [
        'activityStartsSoon',
        'projectNotification'
    ]
)
assert.deepEqual(
    multipleResult.recipientUserIds[1],
    [['user2']]
)

console.log('Multiple notification types test passed.')

// ========================================
// 7. Некоректна дія
// ========================================

assert.throws(
    () => buildNotificationDispatchMatrix({
        notificationEntries: [
            {
                type: notificationType,
                comparison: {
                    objectIds: ['A'],
                    actions: new Uint8Array([3]),
                    currentIndices: new Int32Array([0])
                },
                recipientSelection: {
                    objectIds: ['A'],
                    recipientUserIds: [['user1']]
                }
            }
        ],
        buffer
    }),
    TypeError
)

console.log('Invalid action rejected.')

console.log('\nAll notification dispatch matrix tests passed.')