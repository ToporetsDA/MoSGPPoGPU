
const MINUTE_MS = 60_000

// Перевірка звичайного об'єкта.
const isRecord = value => (value !== null && typeof value === 'object' && !Array.isArray(value))

// Отримання дозволених User._id з userList.
const getAccessibleUserIds = (userList, sourceName) => {

    const result = new Set()

    for (let i = 0; i < userList.length; i++) {

        const entry = userList[i]

        // Згідно з наявною логікою getAccess(),
        // відсутній або некоректний рівень доступу означає -1.
        if (entry.access >= 0) {
            result.add(entry.id)
        }
    }

    return result
}

// Отримання персональних налаштувань сповіщень.
const DEFAULT_NOTIFICATION_DELAY = 5

// Отримання персонального часу попередження для конкретного типу.
const getNotificationDelay = (user, notificationType) => {

    const notificationDelays =user.currentSettings?.notificationsDelay ?? []

    const setting = notificationDelays.find(
        item => item?.type === notificationType
    )

    return setting?.delay ?? DEFAULT_NOTIFICATION_DELAY
}

// Формування індексу онлайн-користувачів за User._id.
const indexOnlineUsers = (onlineUsers, notificationType) => {

    const result = new Map()

    for (const user of onlineUsers ?? []) {

        if (!user?._id || result.has(user._id)) {
            continue
        }

        result.set(
            user._id,
            {
                _id: user._id,
                delay: getNotificationDelay(user, notificationType)
            }
        )
    }
    return result
}

// Перетин доступів батьківського та поточного об'єктів.
const intersectAccess = (parentIds, currentIds) => {

    const result = new Set()

    for (const userId of currentIds) {

        if (parentIds.has(userId)) {
            result.add(userId)
        }
    }

    return result
}

// Основний метод відбору отримувачів.
const selectActivityNotificationRecipients = ({
    trees,
    byField,
    onlineUsers,
    conditionResult,
    now,
    period,
    notificationType
}) => {

    if (!(now instanceof Date) || !Number.isFinite(now.getTime())) {
        throw new TypeError('now must be a valid Date.')
    }
    if (!isRecord(conditionResult)) {
        throw new TypeError('Invalid conditionResult.')
    }

    const {
        objectIds,
        conditions,
        eventTimes
    } = conditionResult

    if (
        !Array.isArray(objectIds) ||
        !ArrayBuffer.isView(conditions) ||
        !Array.isArray(eventTimes) ||
        objectIds.length !== conditions.length ||
        objectIds.length !== eventTimes.length
    ) {
        throw new TypeError(
            'Invalid conditionResult arrays.'
        )
    }

    // 1. Індексуємо результати перевірок.

    const objectIndex = new Map()

    for (let i = 0; i < objectIds.length; i++) {

        const objectId = objectIds[i]

        if (conditions[i] !== 0 && conditions[i] !== 1) {
            throw new TypeError(
                `Invalid condition value at index ${i}.`
            )
        }
        if (
            eventTimes[i] !== null &&
            !Number.isFinite(eventTimes[i])
        ) {
            throw new TypeError(
                `Invalid eventTimes at index ${i}.`
            )
        }

        objectIndex.set(objectId, i)
    }

    // 2. Індексуємо онлайн-користувачів.

    const onlineUsersById = indexOnlineUsers(onlineUsers, notificationType)

    // 3. Готуємо результат.
    // Кожен рядок відповідає одному objectId.

    const recipientUserIds = objectIds.map(() => [])
    const processedActivityIds = new Set()
    const nowTime = now.getTime()

    // 4. Обхід проєктів та дерев активностей.

    for (let p = 0; p < trees.length; p++) {

        const projects = trees[p]
        if (projects.deleted === true) {
            continue
        }

        const roots = projects[byField] 

        if (roots === undefined || roots === null || roots == []) {
            continue
        }

        // Доступ до проєкту є обов'язковою
        // передумовою доступу до всіх його активностей.

        const projectUserIds = getAccessibleUserIds(
            projects.userList,
            `project ${projects._id}.userList`
        )

        const stack = []

        // DFS зі збереженням початкового порядку.

        for (let i = roots.length - 1; i >= 0; i--) {
            stack.push({
                activity: roots[i],
                parentUserIds: projectUserIds
            })
        }

        while (stack.length > 0) {

            const {
                activity,
                parentUserIds
            } = stack.pop()

            const activityId = activity._id

            processedActivityIds.add(activityId)

            // Визначаємо, чи має користувач доступ
            // одночасно до всіх батьківських об'єктів
            // і до поточної активності.

            let effectiveUserIds = new Set()

            if (activity.deleted !== true) {

                const ownUserIds = getAccessibleUserIds(
                    activity.userList,
                    `activity ${activityId}.userList`
                )

                effectiveUserIds = intersectAccess(
                    parentUserIds,
                    ownUserIds
                )
            }

            // 5. Перевіряємо результат умови.

            const index = objectIndex.get(activityId)

            if (index === undefined) {
                throw new Error(
                    `Missing condition result for activity ${activityId}.`
                )
            }

            if (conditions[index] === 1) {

                const nextStartTime = eventTimes[index]

                if (nextStartTime === null) {
                    throw new Error(
                        `Missing nextStartTime for activity ${activityId}.`
                    )
                }

                const diffMinutes = (nextStartTime - nowTime) / MINUTE_MS

                // 6. Застосовуємо персональні налаштування.

                if (diffMinutes >= 0) {

                    for (const userId of effectiveUserIds) {

                        const user = onlineUsersById.get(userId)

                        if (!user) {
                            continue
                        }

                        const shouldNotify =
                            diffMinutes > user.delay - period &&
                            diffMinutes <= user.delay

                        if (shouldNotify) {
                            recipientUserIds[index].push(userId)
                        }
                    }
                }
            }

            // 7. Передаємо дітям лише тих користувачів,
            // які мають доступ до всього поточного шляху.

            const children = activity.activities

            if (children === undefined || children === null) {
                continue
            }

            for (let i = children.length - 1; i >= 0; i--) {

                stack.push({
                    activity: children[i],
                    parentUserIds: effectiveUserIds
                })
            }
        }
    }

    // Перевіряємо, що кожен результат має відповідний
    // об'єкт у вхідних деревах.

    if (processedActivityIds.size !== objectIds.length) {
        throw new Error(
            'Condition result and activity tree sizes do not match.'
        )
    }

    return {
        objectIds: [...objectIds],
        recipientUserIds
    }
}

module.exports = {
    selectActivityNotificationRecipients
}
