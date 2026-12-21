const assert = require('node:assert/strict')

const {
    createNotificationRuntimeState
} = require('../../js/notifications/createNotificationRuntimeState')

const {
    handleNotifications
} = require('../../js/handleNotifications')


const main = async () => {

    const state = createNotificationRuntimeState()

    const notificationType = 'activityStartsSoon'

    // ========================================
    // 1. Імітуємо попередній глобальний стан
    // ========================================

    const previousOnline = new Set(['oldUser'])
    const previousProjects = new Set(['oldProject'])

    state.previousOnlineUserIds = previousOnline
    state.previousProjectIds = previousProjects

    // Глобальна матриця ще містить застарілі дані
    // про активність користувача, який входить.

    const oldMatrix = {
        objectIds: ['loginProject.0'],
        conditions: new Uint8Array([1]),
        fingerprints: ['old-fingerprint'],
        eventTimes: [
            new Date('2024-10-04T09:10:00').getTime()
        ]
    }

    state.previousMatrices.set(
        notificationType,
        oldMatrix
    )

    // Сповіщення іншого об'єкта, яке не повинно зникнути.

    const otherRecord = {
        objectId: 'otherProject.0',
        fingerprint: 'other-fingerprint',
        eventTime: new Date('2024-10-04T09:20:00').getTime(),
        notifiedUserIds: new Set(['oldUser'])
    }

    state.buffer.set(
        notificationType,
        new Map([
            ['otherProject.0', otherRecord]
        ])
    )

    // ========================================
    // 2. Дані користувача, який входить
    // ========================================

    const user = {
        _id: 'loginUser',
        login: 'loginUser',

        currentSettings: {
            notificationsDelay: [
                {
                    type: notificationType,
                    delay: 15
                }
            ]
        }
    }

    const activity = {
        _id: 'loginProject.0',

        startDate: '2024-10-04',
        endDate: '2024-10-04',

        startTime: '09:15',
        endTime: '10:00',

        isTimed: true,
        repeat: false,
        deleted: false,

        userList: [
            { id: 'loginUser', access: 0 }
        ],

        activities: []
    }

    const project = {
        _id: 'loginProject',

        userList: [
            { id: 'loginUser', access: 0 }
        ],

        activities: [activity]
    }

    const clients = new Map([
        [
            'loginSession',
            {
                login: 'loginUser',
                socket: { readyState: 1 }
            }
        ]
    ])

    const projectLoadCalls = []
    const sentMessages = []

    const getUsersByLogins = async logins =>
        logins.includes('loginUser')
            ? [user]
            : []

    const getProjectsByUserIds = async (
        userIds,
        previousProjectIds
    ) => {

        projectLoadCalls.push({
            userIds,
            previousProjectIds
        })

        return userIds.includes('loginUser')
            ? [project]
            : []
    }

    const sendNotification = async data => {
        sentMessages.push({
            objectId: data.objectId,
            userId: data.user._id
        })
    }

    const options = {
        clients,
        state,

        getUsersByLogins,
        getProjectsByUserIds,

        now: new Date('2024-10-04T09:00:00'),

        isSocketOpen: socket => socket.readyState === 1,
        sendNotification,

        onLogin: false
    }

    // ========================================
    // 3. Обробка входу
    // ========================================

    const loginResult = await handleNotifications({
        ...options,
        onLogin: true
    })

    // console.dir(loginResult.cycle, { depth: null })
    // console.log('Sent messages:', sentMessages)

    assert.equal(loginResult.onLogin, true)
    assert.deepEqual(
        loginResult.onlineChanges.newlyOnlineUserIds,
        ['loginUser']
    )
    assert.deepEqual(
        projectLoadCalls[0].userIds,
        ['loginUser']
    )
    assert.deepEqual(
        projectLoadCalls[0].previousProjectIds,
        []
    )
    assert.equal(sentMessages.length, 1)
    assert.deepEqual(
        sentMessages[0],
        {
            objectId: 'loginProject.0',
            userId: 'loginUser'
        }
    )

    console.log('Login notification delivery passed.')

    // ========================================
    // 4. Перевірка незмінності глобального стану
    // ========================================

    assert.strictEqual(
        state.previousOnlineUserIds,
        previousOnline
    )
    assert.strictEqual(
        state.previousProjectIds,
        previousProjects
    )
    assert.strictEqual(
        state.previousMatrices.get(notificationType),
        oldMatrix
    )
    assert.strictEqual(
        state.buffer.get(notificationType).get('otherProject.0'),
        otherRecord
    )

    console.log('Global snapshots preservation passed.')

    // ========================================
    // 5. Користувач уже повідомлений
    // ========================================

    assert.ok(
        state.buffer
            .get(notificationType)
            .get('loginProject.0')
            .notifiedUserIds
            .has('loginUser')
    )

    console.log('Login notification state update passed.')

    // ========================================
    // 6. Наступний регулярний цикл
    // ========================================

    const regularResult = await handleNotifications(options)

    assert.equal(regularResult.onLogin, false)

    // Через застарілий глобальний знімок
    // користувач ще визначається як новий.
    assert.deepEqual(
        regularResult.onlineChanges.newlyOnlineUserIds,
        ['loginUser']
    )

    // Але фактичний запис у буфері вже відповідає
    // поточному стану, тому матриця дій містить 2.

    const regularTypeResult = regularResult.cycle.typeResults.find(
        result => result.type === notificationType
    )

    assert.ok(regularTypeResult)

    assert.deepEqual(
        [...regularTypeResult.comparison.actions],
        [2]
    )

    // Повторної доставки немає.
    assert.equal(sentMessages.length, 1)

    console.log('Regular cycle after login passed.')
    
    console.log('\nAll handleNotifications onLogin tests passed.')
}

main().catch(error => {
    console.error('Test failed:', error)
    process.exitCode = 1
})
