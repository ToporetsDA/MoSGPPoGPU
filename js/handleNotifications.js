const { compareOnlineUserSnapshot } = require('./notifications/compareOnlineUserSnapshot')
const { runActivityNotificationCycle } = require('./runActivityNotificationCycle')

const { evaluateActivityStartConditionsCPU } = require('./cpu/evaluateActivityStartConditions')

const { createActivityStartFingerprint } = require('./notifications/typeSpecific/createActivityStartFingerprint')

/*
clients.set(sessionToken, {
    socket: ws,
    login: parsedMessage.data.login
})
const loginClients = new Map([
    [sessionToken, clients.get(sessionToken)]
])

await handleNotifications({
    clients: loginClients,
    state: notificationState,
    onLogin: true,

    loadUsersByLogins,
    loadProjectsByUserIds,

    now: new Date(),

    isSocketOpen: socket =>
        socket.readyState === WebSocket.OPEN,

    sendNotification
})
*/

/* onLogin == true

const userClients = new Map([
    [sessionToken, clients.get(sessionToken)]
])

await handleNotifications({
    clients: userClients,
    state,
    onLogin: true,
    // решта параметрів
})
*/

const notificationTypes = [
    {
        checker: evaluateActivityStartConditionsCPU(),
        fingerprint: createActivityStartFingerprint(),
        type: 'activityStartsSoon',
        details: {
            delay: 60
        },
        delays: {
            delay: 15,
            delayMax: 60
        }
    }
]

const handleNotifications = async ({
    clients,
    state,

    loadUsersByLogins,
    loadProjectsByUserIds,

    now,
    period = 5,

    isSocketOpen,
    sendNotification,

    onLogin = false
}) => {

    if (!(clients instanceof Map)) {
        throw new TypeError('clients must be a Map.')
    }
    if (
        !state ||
        !(state.buffer instanceof Map) ||
        !(state.previousMatrices instanceof Map) ||
        !(state.previousProjectIds instanceof Set)
    ) {
        throw new TypeError('Invalid notification runtime state.')
    }
    if (typeof loadUsersByLogins !== 'function') {
        throw new TypeError('loadUsersByLogins must be a function.')
    }
    if (typeof loadProjectsByUserIds !== 'function') {
        throw new TypeError('loadProjectsByUserIds must be a function.')
    }
    if (typeof isSocketOpen !== 'function') {
        throw new TypeError('isSocketOpen must be a function.')
    }
    if (typeof sendNotification !== 'function') {
        throw new TypeError('sendNotification must be a function.')
    }
    
    if (typeof onLogin !== 'boolean') {
        throw new TypeError('onLogin must be a boolean.')
    }

    // 1. Отримуємо логіни користувачів з активними сокетами.

    const onlineLogins = new Set()

    for (const client of clients.values()) {

        if (
            client &&
            typeof client.login === 'string' &&
            client.login.length > 0 &&
            client.socket &&
            isSocketOpen(client.socket)
        ) {
            onlineLogins.add(client.login)
        }
    }

    // 2. Завантажуємо документи користувачів.

    const onlineUsers = await loadUsersByLogins(
        [...onlineLogins]
    )

    if (!Array.isArray(onlineUsers)) {
        throw new TypeError(
            'loadUsersByLogins must return an array.'
        )
    }

    // Відкидаємо документи, для яких уже немає
    // активної WebSocket-сесії.

    const onlineUsersFiltered = onlineUsers.filter(
        user => onlineLogins.has(user.login)
    )
    if (onLogin && onlineUsersFiltered.length !== 1) {
        throw new Error(
            'onLogin mode requires exactly one online user.'
        )
    }

    // 3. Порівнюємо знімки онлайн-користувачів.

    const onlineChanges = compareOnlineUserSnapshot(
        onLogin ? null : state.previousOnlineUserIds,
        onlineUsersFiltered
    )

    // 4. Отримуємо всі потрібні проєкти.
    //
    // Передаємо не тільки поточні User._id, а й
    // раніше завантажені project._id.
    //
    // Це не дозволяє втратити історію буфера,
    // якщо всі користувачі з доступом тимчасово offline.

    const projects = await loadProjectsByUserIds(
        [...onlineChanges.currentUserIds],
        onLogin ? [] : [...state.previousProjectIds]
    )
    if (!Array.isArray(projects)) {
        throw new TypeError(
            'loadProjectsByUserIds must return an array.'
        )
    }

    const currentProjectIds = new Set()

    for (const project of projects) {

        if (!project || typeof project._id !== 'string' || project._id.length === 0) {
            throw new TypeError(
                'Project must have a valid _id.'
            )
        }
        if (currentProjectIds.has(project._id)) {
            throw new TypeError(
                `Duplicate project _id: ${project._id}.`
            )
        }

        currentProjectIds.add(project._id)
    }

    // 5. Виконуємо регулярний цикл.
    //
    // Навіть якщо onlineUsersFiltered порожній,
    // раніше відомі проєкти все ще перевіряються.
    // Це дає змогу вчасно очищати прострочені записи.

    const cycleResult = await runActivityNotificationCycle({
        notificationTypes,
        projects,
        onlineUsers: onlineUsersFiltered,
        clients,
        now,
        buffer: state.buffer,
        previousMatrices: state.previousMatrices,
        isSocketOpen,
        sendNotification,
        onLogin
    })

    // 6. Оновлюємо знімки лише після успішного завершення циклу.

    if (!onLogin) {
        state.previousOnlineUserIds = onlineChanges.currentUserIds
        state.previousProjectIds = currentProjectIds
    }

    return {
        onLogin,
        onlineChanges,
        onlineUserCount: onlineUsersFiltered.length,
        projectCount: projects.length,
        cycle: cycleResult
    }
}

module.exports = {
    handleNotifications
}
