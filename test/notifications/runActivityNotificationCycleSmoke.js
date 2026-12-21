const assert = require('node:assert/strict')

const {
    runActivityNotificationCycle
} = require('../../js/runActivityNotificationCycle')

const {
    evaluateActivityStartConditionsCPU
} = require('../../js/cpu/evaluateActivityStartConditions')

const {
    createActivityStartFingerprint
} = require('../../js/notifications/typeSpecific/createActivityStartFingerprint')

const notificationType = 'activityStartsSoon'

const notificationTypes = [
    {
        checker: evaluateActivityStartConditionsCPU,
        fingerprint: createActivityStartFingerprint,
        type: notificationType,
        details: {
            maxDelayMinutes: 60
        },
        delays: {
            delay: 15,
            delayMax: 60
        }
    }
]

const getComparison = result => {

    const typeResult = result.typeResults.find(
        item => item.type === notificationType
    )

    assert.ok(typeResult)

    return typeResult.comparison
}

// ========================================
// Початкові дані
// ========================================

const activity = {
    _id: 'project1.0',
    name: 'Test activity',
    page: true,

    startDate: '2024-10-04',
    endDate: '2024-10-04',
    startTime: '09:15',
    endTime: '10:00',

    isTimed: true,
    repeat: false,
    deleted: false,

    userList: [
        { id: 'user1', access: 0 }
    ],

    activities: []
}

const projects = [
    {
        _id: 'project1',
        deleted: false,

        userList: [
            { id: 'user1', access: 0 }
        ],

        activities: [activity]
    }
]

const onlineUsers = [
    {
        _id: 'user1',
        login: 'login1',

        currentSettings: {
            notificationsDelay: [
                {
                    type: notificationType,
                    delay: 15
                }
            ]
        }
    }
]

const clients = new Map([
    [
        'session1',
        {
            login: 'login1',
            socket: { readyState: 1 }
        }
    ]
])

const buffer = new Map()
const previousMatrices = new Map()

const sentMessages = []

const isSocketOpen = socket => socket.readyState === 1

const sendNotification = async data => {
    sentMessages.push({
        type: data.type,
        objectId: data.objectId,
        userId: data.user._id
    })
}

// ========================================
// Допоміжний запуск
// ========================================

const runCycle = now => runActivityNotificationCycle({

    notificationTypes,

    trees: projects,
    byField: 'activities',
    searchByField: '_id',

    onlineUsers,
    clients,

    now,
    period: 5,

    buffer,
    previousMatrices,

    isSocketOpen,
    sendNotification
})

// ========================================
// Основні тести
// ========================================

const main = async () => {

    // ------------------------------------
    // 1. Перше створення та доставка
    // ------------------------------------

    let result = await runCycle(
        new Date('2024-10-04T09:00:00')
    )

    assert.equal(result.activityCount, 1)
    assert.deepEqual(
        [...getComparison(result).actions],
        [1]
    )
    assert.deepEqual(
        result.dispatchMatrix.recipientUserIds,
        [[['user1']]]
    )
    assert.equal(sentMessages.length, 1)
    assert.ok(
        buffer
            .get('activityStartsSoon')
            .get('project1.0')
            .notifiedUserIds.has('user1')
    )

    console.log('Initial cycle and delivery passed.')


    // ------------------------------------
    // 2. Повторний цикл без змін
    // ------------------------------------

    result = await runCycle(
        new Date('2024-10-04T09:02:00')
    )

    assert.deepEqual(
        [...getComparison(result).actions],
        [2]
    )
    assert.deepEqual(
        result.dispatchMatrix.recipientUserIds,
        [[[]]]
    )
    assert.equal(sentMessages.length, 1)

    console.log('Repeated cycle without duplicate delivery passed.')


    // ------------------------------------
    // 3. Зміна часу активності
    // ------------------------------------

    activity.startTime = '09:35'

    result = await runCycle(
        new Date('2024-10-04T09:00:00')
    )

    assert.deepEqual(
        [...getComparison(result).actions],
        [1]
    )
    assert.deepEqual(
        [
            ...buffer
                .get('activityStartsSoon')
                .get('project1.0')
                .notifiedUserIds
        ],
        []
    )
    // До персонального вікна ще не дійшли.
    assert.equal(sentMessages.length, 1)

    console.log('Activity modification and notification replacement passed.')


    // ------------------------------------
    // 4. Настання персонального вікна
    // ------------------------------------

    result = await runCycle(
        new Date('2024-10-04T09:20:00')
    )

    assert.deepEqual(
        [...getComparison(result).actions],
        [2]
    )
    assert.deepEqual(
        result.dispatchMatrix.recipientUserIds,
        [[['user1']]]
    )
    assert.equal(sentMessages.length, 2)

    console.log('Personal notification window delivery passed.')


    // ------------------------------------
    // 5. Видалення активності
    // ------------------------------------

    activity.deleted = true

    result = await runCycle(
        new Date('2024-10-04T09:21:00')
    )

    assert.deepEqual(
        [...getComparison(result).actions],
        [0]
    )
    assert.equal(
        buffer.has('activityStartsSoon'),
        false
    )
    assert.equal(sentMessages.length, 2)

    console.log('Inactive activity cleanup passed.')

    console.log('\nAll activity notification cycle tests passed.')
}

main().catch(error => {
    console.error('Test failed:', error)
    process.exitCode = 1
})