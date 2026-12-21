const assert = require('node:assert/strict')

const {
    dispatchNotificationMatrix
} = require('../../js/notifications/dispatchNotificationMatrix')

const buffer = new Map([
    [
        'activityStartsSoon',
        new Map([
            [
                'A',
                {
                    objectId: 'A',
                    notifiedUserIds: new Set()
                }
            ],
            [
                'B',
                {
                    objectId: 'B',
                    notifiedUserIds: new Set(['user1'])
                }
            ]
        ])
    ]
])

// Модель онлайн-користувачів.

const onlineUsers = [
    { _id: 'user1', login: 'login1' },
    { _id: 'user2', login: 'login2' },
    { _id: 'user3', login: 'login3' }
]

// Імітація WebSocket-сесій.
// readyState === 1 означає OPEN.

const clients = new Map([
    [
        'session1',
        {
            login: 'login1',
            socket: { readyState: 1 }
        }
    ],
    [
        'session2',
        {
            login: 'login2',
            socket: { readyState: 1 }
        }
    ]
])

// ========================================
// Матриця розсилки
// ========================================

const dispatchMatrix = {
    notificationTypes: ['activityStartsSoon'],

    objectIds: [
        ['A', 'B']
    ],

    actions: [
        [1, 2]
    ],

    recipientUserIds: [
        [
            ['user1', 'user2'],
            ['user1', 'user2', 'user3']
        ]
    ]
}

// ========================================
// Імітація доставки
// ========================================

const sentMessages = []

const sendNotification = async ({
    type,
    objectId,
    user,
    sessionToken
}) => {

    if (sessionToken === 'session2') {
        throw new Error('Simulated delivery failure.')
    }

    sentMessages.push({
        type,
        objectId,
        userId: user._id,
        sessionToken
    })
}

const main = async () => {

    const report = await dispatchNotificationMatrix({
        dispatchMatrix,
        buffer,
        onlineUsers,
        clients,

        isSocketOpen: socket => socket.readyState === 1,

        sendNotification
    })

    // ========================================
    // 1. Одна сесія на користувача
    // ========================================

    assert.equal(
        sentMessages.filter(
            message => message.userId === 'user1'
        ).length,
        1
    )

    console.log('Single session per user test passed.')

    // ========================================
    // 2. Доставка неуспішного повідомлення
    // ========================================

    assert.equal(
        buffer
            .get('activityStartsSoon')
            .get('A')
            .notifiedUserIds.has('user2'),
        false
    )

    assert.ok(
        report.failed.some(
            item =>
                item.objectId === 'A' &&
                item.userId === 'user2'
        )
    )

    console.log('Failed delivery handling passed.')

    // ========================================
    // 3. Повторно повідомлений користувач
    // ========================================

    assert.ok(
        report.alreadyNotified.some(
            item =>
                item.objectId === 'B' &&
                item.userId === 'user1'
        )
    )

    console.log('Duplicate delivery prevention passed.')

    // ========================================
    // 4. Користувач без активного сокета
    // ========================================

    assert.ok(
        report.offline.some(
            item =>
                item.objectId === 'B' &&
                item.userId === 'user3'
        )
    )

    console.log('Offline recipient handling passed.')

    // ========================================
    // 5. Оновлення notifiedUserIds
    // ========================================

    assert.deepEqual(
        [
            ...buffer
                .get('activityStartsSoon')
                .get('A')
                .notifiedUserIds
        ],
        ['user1']
    )

    console.log('Notification delivery state update passed.')

    // ========================================
    // 6. Кількість успішних доставок
    // ========================================

    assert.equal(report.sent.length, 1)
    assert.equal(report.sent[0].successfulSessions, 1)

    console.log('Delivery report test passed.')

    console.log('\nAll notification dispatch tests passed.')
}

main().catch(error => {
    console.error('Test failed:', error)
    process.exitCode = 1
})