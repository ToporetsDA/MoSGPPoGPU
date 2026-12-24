const { compareOnlineUserSnapshot } = require('./notifications/compareOnlineUserSnapshot')
const { runActivityNotificationCycle } = require('./runActivityNotificationCycle')

const {
    evaluateActivityStartConditionsCPU
} = require('./cpu/evaluateActivityStartConditions')

const {
    evaluateActivityStartConditionsGPU
} = require('./notifications/typeSpecific/evaluateActivityStartConditions')

const {
    createActivityStartFingerprint
} = require('./notifications/typeSpecific/createActivityStartFingerprint')

// Конфігурація типів сповіщень створюється для конкретного виклику.
// Це прибирає залежність від неоголошеної глобальної змінної callGPU
// та дозволяє запускати той самий конвеєр у CPU-режимі.

const createNotificationTypes = (callGPU = null) => {

    const useGPU = typeof callGPU === 'function'

    return [
        {
            checker: useGPU
                ? (objects, details) =>
                    evaluateActivityStartConditionsGPU(
                        objects,
                        details,
                        callGPU
                    )
                : evaluateActivityStartConditionsCPU,

            fingerprint: createActivityStartFingerprint,

            type: 'activityStartsSoon',
            details: { maxDelayMinutes: 60 },
            delays: { delay: 15, delayMax: 60 }
        }
    ]
}

const handleNotifications = async ({
    clients,
    state,

    getUsersByLogins,
    getProjectsByUserIds,

    now = new Date(),
    period = 5,

    // Якщо callGPU не передано, використовується CPU checker.
    // У GPU-режимі ця функція передається до runActivityNotificationCycle
    // для подальшого виклику GPU-селектора отримувачів.
    callGPU = null,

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
    if (typeof getUsersByLogins !== 'function') {
        throw new TypeError('getUsersByLogins must be a function.')
    }
    if (typeof getProjectsByUserIds !== 'function') {
        throw new TypeError('getProjectsByUserIds must be a function.')
    }
    if (typeof onLogin !== 'boolean') {
        throw new TypeError('onLogin must be a boolean.')
    }
    if (callGPU !== null && typeof callGPU !== 'function') {
        throw new TypeError('callGPU must be a function or null.')
    }
    if (!(now instanceof Date) || !Number.isFinite(now.getTime())) {
        throw new TypeError('now must be a valid Date.')
    }

    // 1. Отримуємо логіни користувачів з активними сокетами.
    const onlineLogins = new Set()

    for (const client of clients.values()) {
        onlineLogins.add(client.login)
    }

    // 2. Завантажуємо документи користувачів.
    const onlineUsers = await getUsersByLogins(
        [...onlineLogins]
    )

    if (!Array.isArray(onlineUsers)) {
        throw new TypeError('getUsersByLogins must return an array.')
    }

    // Відкидаємо документи, для яких уже немає активної WebSocket-сесії.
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
    // Раніше завантажені project._id також передаються,
    // щоб не втратити історію буфера за тимчасової відсутності online users.
    const projects = await getProjectsByUserIds(
        [...onlineChanges.currentUserIds],
        onLogin ? [] : [...state.previousProjectIds]
    )

    if (!Array.isArray(projects)) {
        throw new TypeError('getProjectsByUserIds must return an array.')
    }

    const currentProjectIds = new Set()

    for (const project of projects) {
        currentProjectIds.add(project._id)
    }

    // 5. Створюємо конфігурацію checker-ів для поточного режиму.
    // callGPU відсутній — конвеєр працює через CPU checker.
    const notificationTypes = createNotificationTypes(callGPU)

    // 6. Виконуємо регулярний цикл.
    const dispatchMatrix = await runActivityNotificationCycle({
        notificationTypes,

        trees: projects,
        byField: 'activities',
        searchByField: '_id',

        onlineUsers: onlineUsersFiltered,
        now,
        period,

        buffer: state.buffer,
        previousMatrices: state.previousMatrices,

        onLogin,

        // runActivityNotificationCycle має передати callGPU
        // до selectActivityNotificationRecipientsGPU.
        callGPU
    })

    // 7. Оновлюємо знімки лише після успішного завершення циклу.
    if (!onLogin) {
        state.previousOnlineUserIds = onlineChanges.currentUserIds
        state.previousProjectIds = currentProjectIds
    }

    return {
        dispatchMatrix,

        // Контекст, потрібний серверному механізму розсилки.
        dispatchContext: {
            onlineUsers: onlineUsersFiltered
        }
    }
}

module.exports = {
    handleNotifications,
    createNotificationTypes
}
