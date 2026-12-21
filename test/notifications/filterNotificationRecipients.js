const assert = require('node:assert/strict')

const {
    dontSendToSelf,
    intersectOnlineRecipients
} = require('../../js/cpu/filterNotificationRecipients')


// =========================================
// 1. Відбір кандидатів
// =========================================

const userList = [
    { id: 'user1' },
    { id: 'user2' },
    { id: 'user3' },
    { id: 'user4' }
]

const candidates = dontSendToSelf(
    userList,
    'user2'
)

assert.deepEqual(
    candidates,
    ['user1', 'user3', 'user4']
)

console.log('Notification candidates filtering passed.')


// =========================================
// 2. Перетин з онлайн-користувачами
// =========================================

const onlineUserIds = [
    'user4',
    'user1'
]

const recipients = intersectOnlineRecipients(
    candidates,
    onlineUserIds
)

assert.deepEqual(
    recipients,
    ['user1', 'user4']
)

console.log('Online recipients intersection passed.')


// =========================================
// 3. Незалежність від порядку онлайн-списку
// =========================================

const reorderedOnlineIds = [
    'user3',
    'user4',
    'user1'
]

assert.deepEqual(
    intersectOnlineRecipients(
        candidates,
        reorderedOnlineIds
    ),
    ['user1', 'user3', 'user4']
)

console.log('Different input order test passed.')


// =========================================
// 4. Дублікати кандидатів
// =========================================

const duplicateCandidates = [
    'user1',
    'user3',
    'user1'
]

assert.deepEqual(
    intersectOnlineRecipients(
        duplicateCandidates,
        ['user3', 'user1']
    ),
    ['user1', 'user3', 'user1']
)

console.log('Duplicate candidates test passed.')


// =========================================
// 5. Порожні масиви
// =========================================

assert.deepEqual(
    dontSendToSelf([], 'user1'),
    []
)

assert.deepEqual(
    intersectOnlineRecipients([], ['user1']),
    []
)

assert.deepEqual(
    intersectOnlineRecipients(['user1'], []),
    []
)

console.log('Empty input tests passed.')


// =========================================
// 6. Некоректні дані
// =========================================

assert.throws(
    () => dontSendToSelf(null, 'user1'),
    TypeError
)

assert.throws(
    () => dontSendToSelf(
        [{ id: '' }],
        'user1'
    ),
    TypeError
)

assert.throws(
    () => intersectOnlineRecipients(
        ['user1'],
        null
    ),
    TypeError
)

console.log('Invalid input tests passed.')

console.log('\nAll notification recipients CPU tests passed.')