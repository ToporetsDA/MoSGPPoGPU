
const assert = require('node:assert/strict')

const {
    selectActivityNotificationRecipients
} = require('../../js/cpu/selectActivityNotificationRecipients')


const now = new Date('2024-10-04T09:00:00')

const nextStart = new Date('2024-10-04T09:15:00').getTime()


// ========================================
// 1. Користувачі та їхні налаштування
// ========================================

const notificationType = 'activityStartsSoon'

const onlineUsers = [
    {
        _id: 'user1',
        currentSettings: {
            notificationsDelay: [
                { type: notificationType, delay: 15 }
            ]
        }
    },
    {
        _id: 'user2',
        currentSettings: {
            notificationsDelay: [
                { type: notificationType, delay: 10 }
            ]
        }
    },
    {
        _id: 'user3',
        currentSettings: {
            notificationsDelay: [
                { type: notificationType, delay: 20 }
            ]
        }
    },
    {
        _id: 'user4',
        currentSettings: {
            notificationsDelay: [
                { type: notificationType, delay: 5 }
            ]
        }
    },
    {
        _id: 'user5',
        currentSettings: {
            notificationsDelay: [
                { type: notificationType, delay: 15 }
            ]
        }
    }
]

// ========================================
// 2. Ієрархія доступу
// ========================================

const projects = [
    {
        _id: 'project1',

        userList: [
            { id: 'user1', access: 0 },
            { id: 'user2', access: 0 },
            { id: 'user3', access: 1 },
            { id: 'user4', access: 0 },
            { id: 'user5', access: 0 }
        ],

        activities: [
            {
                _id: 'root',
                userList: [
                    { id: 'user1', access: 0 },
                    { id: 'user2', access: 0 },
                    { id: 'user3', access: 1 }
                ],

                activities: [
                    {
                        _id: 'child',

                        userList: [
                            { id: 'user1', access: 0 },
                            { id: 'user2', access: 0 }
                        ],

                        activities: [
                            {
                                _id: 'grandchild',

                                userList: [
                                    { id: 'user1', access: 0 },
                                    { id: 'user3', access: 1 }
                                ],

                                activities: []
                            }
                        ]
                    },

                    {
                        _id: 'sibling',

                        userList: [
                            { id: 'user3', access: 1 },
                            { id: 'user4', access: 0 }
                        ],

                        activities: []
                    }
                ]
            }
        ]
    },

    // user1 присутній в userList активності,
    // але не має доступу до самого проєкту.
    {
        _id: 'project2',

        userList: [
            { id: 'user4', access: 0 }
        ],

        activities: [
            {
                _id: 'blocked',

                userList: [
                    { id: 'user1', access: 0 }
                ],

                activities: []
            }
        ]
    }
]

// ========================================
// 3. Результати перевірки умов
// ========================================

const conditionResult = {
    objectIds: [
        'root',
        'child',
        'grandchild',
        'sibling',
        'blocked'
    ],

    conditions: new Uint8Array([
        1,
        1,
        1,
        1,
        1
    ]),

    eventTimes: [
        nextStart,
        nextStart,
        nextStart,
        new Date('2024-10-04T09:16:00').getTime(),
        nextStart
    ]
}

// ========================================
// 4. Виклик методу
// ========================================

// console.log({
//     period: 5,
//     notificationType,
//     delays: onlineUsers.map(user => ({
//         id: user._id,
//         settings: user.currentSettings.notificationsDelay
//     }))
// })
// console.table(
//     onlineUsers.map(user => ({
//         userId: user._id,
//         delay: user.currentSettings.notificationsDelay.find(
//             setting => setting.type === notificationType
//         )?.delay
//     }))
// )

const result = selectActivityNotificationRecipients({
    trees: projects,
    byField: 'activities',
    onlineUsers,
    conditionResult,
    now,
    period: 5,
    notificationType
})

// ========================================
// 5. Перевірка результатів
// ========================================

assert.deepEqual(
    result.objectIds,
    [
        'root',
        'child',
        'grandchild',
        'sibling',
        'blocked'
    ]
)

// root:
// user1: 15 хвилин до початку, його вікно (10, 15].
// user2: 15 хвилин, його вікно (5, 10].
// user3: 15 хвилин, його вікно (15, 20] — нижня межа виключна.
assert.deepEqual(
    result.recipientUserIds[0],
    ['user1']
)

// child:
// user1 має доступ до project, root і child.
// user2 має доступ, але його персональне вікно не збігається.
assert.deepEqual(
    result.recipientUserIds[1],
    ['user1']
)

// grandchild:
// user3 є у власному userList, але не має доступу до child.
assert.deepEqual(
    result.recipientUserIds[2],
    ['user1']
)

// sibling:
// user3 має доступ через project і root.
// user4 не має доступу до root.
assert.deepEqual(
    result.recipientUserIds[3],
    ['user3']
)

// blocked:
// user1 має доступ до активності, але не до project2.
assert.deepEqual(
    result.recipientUserIds[4],
    []
)

console.log('Hierarchical access test passed.')
console.log('Personal notification windows test passed.')
console.log('Online user filtering test passed.')
console.log('All recipient selection tests passed.')
