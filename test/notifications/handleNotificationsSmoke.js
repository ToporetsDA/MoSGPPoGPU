const assert = require('node:assert/strict')

const { createNotificationRuntimeState } = require('../../js/notifications/createNotificationRuntimeState')

const { handleNotifications } = require('../../js/handleNotifications')

const main = async () => {

    const state = createNotificationRuntimeState()

    const now = new Date('2024-10-04T09:00:00')

    const activity = {
        _id: 'project1.0',
        startDate: '2024-10-04',
        endDate: '2024-10-04',
        startTime: '09:15',
        endTime: '10:00',
        isTimed: true,
        repeat: false,
        deleted: false,

        userList: [
            { id: 'user1', access: 0 },
            { id: 'user2', access: 0 }
        ],

        activities: []
    }

    const project = {
        _id: 'project1',

        userList: [
            { id: 'user1', access: 0 },
            { id: 'user2', access: 0 }
        ],

        activities: [activity]
    }

    const allUsers = [
        {
            _id: 'user1',
            login: 'login1',
            currentSettings: {
                notificationsDelay: [
                    {
                        type: 'activityStartsSoon',
                        delay: 15
                    }
                ]
            }
        },
        {
            _id: 'user2',
            login: 'login2',
            currentSettings: {
                notificationsDelay: [
                    {
                        type: 'activityStartsSoon',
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
        ],
        [
            'session2',
            {
                login: 'login2',
                socket: { readyState: 1 }
            }
        ]
    ])

    const sentMessages = []

    const getUsersByLogins = async logins => allUsers.filter(user => logins.includes(user.login))

    const getProjectsByUserIds = async (
        userIds,
        previousProjectIds
    ) => {

        const isCurrentProject = project.userList.some(
            entry => userIds.includes(entry.id)
        )

        const wasLoaded = previousProjectIds.includes(project._id)

        return isCurrentProject || wasLoaded
            ? [project]
            : []
    }

    const sendNotification = async data => {
        sentMessages.push({
            userId: data.user._id,
            objectId: data.objectId
        })
    }

    const options = {
        clients,
        state,
        getUsersByLogins,
        getProjectsByUserIds,
        now,
        period: 5,

        isSocketOpen: socket => socket.readyState === 1,
        sendNotification
    }

    // 1. Перший запуск.

    let result = await handleNotifications(options)

    assert.deepEqual(
        result.onlineChanges.newlyOnlineUserIds,
        ['user1', 'user2']
    )
    assert.equal(result.projectCount, 1)
    assert.equal(sentMessages.length, 2)

    console.log('Initial online snapshot and delivery passed.')

    // 2. Повторний запуск.

    result = await handleNotifications(options)

    assert.deepEqual(
        result.onlineChanges.newlyOnlineUserIds,
        []
    )
    assert.deepEqual(
        result.onlineChanges.alreadyOnlineUserIds,
        ['user1', 'user2']
    )
    assert.equal(sentMessages.length, 2)

    console.log('Online snapshot update passed.')

    // 3. Користувач відключається.

    clients.delete('session2')

    result = await handleNotifications(options)

    assert.deepEqual(
        result.onlineChanges.disconnectedUserIds,
        ['user2']
    )
    assert.deepEqual(
        result.onlineChanges.alreadyOnlineUserIds,
        ['user1']
    )

    console.log('Disconnected user detection passed.')

    // 4. Проєкт все ще завантажується
    // завдяки previousProjectIds.

    assert.deepEqual(
        state.previousProjectIds,
        new Set(['project1'])
    )

    assert.equal(
        state.buffer
            .get('activityStartsSoon')
            .get('project1.0')
            .notifiedUserIds.has('user2'),
        true
    )

    console.log('Previous project snapshot retention passed.')

    console.log('\nAll handleNotifications tests passed.')

    console.log('Online:', result.onlineUserCount)
    console.log('Projects:', result.projectCount)
    console.log('Activities:', result.cycle.activityCount)
    console.log('Sent:', result.cycle.deliveryReport.sent.length)
}

main().catch(error => {
    console.error('Test failed:', error)
    process.exitCode = 1
})
