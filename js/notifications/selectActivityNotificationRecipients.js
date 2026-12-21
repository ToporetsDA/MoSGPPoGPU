
const MINUTE_MS = 60_000

// Перевірка звичайного об'єкта.
const isRecord = value =>
    value !== null &&
    typeof value === 'object' &&
    !Array.isArray(value)


// Отримання дозволених User._id з userList.
const getAccessibleUserIds = (userList, sourceName) => {

    if (userList === undefined || userList === null) {
        return new Set()
    }
    if (!Array.isArray(userList)) {
        throw new TypeError(
            `${sourceName} must be an array.`
        )
    }

    const result = new Set()

    for (let i = 0; i < userList.length; i++) {

        const entry = userList[i]

        if (!isRecord(entry)) {
            throw new TypeError(
                `Invalid userList entry in ${sourceName} at index ${i}.`
            )
        }

        if (
            typeof entry.id !== 'string' ||
            entry.id.trim() === ''
        ) {
            throw new TypeError(
                `Invalid User._id in ${sourceName} at index ${i}.`
            )
        }

        // Згідно з наявною логікою getAccess(),
        // відсутній або некоректний рівень доступу означає -1.
        if (typeof entry.access === 'number' && Number.isFinite(entry.access) && entry.access >= 0) {
            result.add(entry.id)
        }
    }

    return result
}

// Отримання персональних налаштувань сповіщень.
const getNotificationSettings = (user, delay, period, delayMax) => {

    const settings = user.currentSettings ?? {}

    if (!isRecord(settings)) {
        throw new TypeError(
            `Invalid currentSettings for user ${user._id}.`
        )
    }

    const delay =  settings.notificationsDelay  ?? delay
    const period = settings.notificationsPeriod ?? period

    if (!Number.isFinite(delay) || delay < 0 || delay > delayMax) {
        throw new RangeError(
            `Invalid notificationsDelay for user ${user._id}.`
        )
    }

    if (!Number.isFinite(period) || period <= 0 || period > delayMax) {
        throw new RangeError(
            `Invalid notificationsPeriod for user ${user._id}.`
        )
    }

    return {
        delay,
        period
    }
}

// Формування індексу онлайн-користувачів за User._id.
const indexOnlineUsers = (onlineUsers, delay, period, delayMax) => {

    if (!Array.isArray(onlineUsers)) {
        throw new TypeError('onlineUsers must be an array.')
    }

    const result = new Map()

    for (const user of onlineUsers) {

        if (!isRecord(user)) {
            throw new TypeError(
                'Online user must be an object.'
            )
        }
        if (typeof user._id !== 'string' || user._id.trim() === '') {
            throw new TypeError(
                'Online user must have a valid _id.'
            )
        }

        // Кілька WebSocket-сесій одного користувача
        // не повинні створювати декілька отримувачів.
        if (result.has(user._id)) {
            continue
        }

        result.set(
            user._id,
            {
                _id: user._id,
                ...getNotificationSettings(user, delay, period, delayMax)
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
    projects,
    onlineUsers,
    conditionResult,
    now,
    delays,
    period
}) => {

    const { delay, delayMax} = delays

    if (!Array.isArray(projects)) {
        throw new TypeError('projects must be an array.')
    }
    if (!(now instanceof Date) || !Number.isFinite(now.getTime())) {
        throw new TypeError('now must be a valid Date.')
    }
    if (!isRecord(conditionResult)) {
        throw new TypeError('Invalid conditionResult.')
    }

    const {
        objectIds,
        conditions,
        more
    } = conditionResult

    if (
        !Array.isArray(objectIds) ||
        !ArrayBuffer.isView(conditions) ||
        !Array.isArray(more) ||
        objectIds.length !== conditions.length ||
        objectIds.length !== more.length
    ) {
        throw new TypeError(
            'Invalid conditionResult arrays.'
        )
    }

    // 1. Індексуємо результати перевірок.

    const objectIndex = new Map()

    for (let i = 0; i < objectIds.length; i++) {

        const objectId = objectIds[i]

        if (
            typeof objectId !== 'string' ||
            objectId.trim() === ''
        ) {
            throw new TypeError(
                `Invalid objectId at index ${i}.`
            )
        }
        if (objectIndex.has(objectId)) {
            throw new TypeError(
                `Duplicate objectId: ${objectId}.`
            )
        }
        if (conditions[i] !== 0 && conditions[i] !== 1) {
            throw new TypeError(
                `Invalid condition value at index ${i}.`
            )
        }
        // if (
        //     more[i] !== null &&
        //     !Number.isFinite(more[i])
        // ) {
        //     throw new TypeError(
        //         `Invalid nextStartTime at index ${i}.`
        //     )
        // }

        objectIndex.set(objectId, i)
    }

    // 2. Індексуємо онлайн-користувачів.

    const onlineUsersById = indexOnlineUsers(onlineUsers, delay, period, delayMax)

    // 3. Готуємо результат.
    // Кожен рядок відповідає одному objectId.

    const recipientUserIds = objectIds.map(() => [])

    const processedActivityIds = new Set()

    const nowTime = now.getTime()

    // 4. Обхід проєктів та дерев активностей.

    for (let p = 0; p < projects.length; p++) {

        const project = projects[p]

        if (!isRecord(project)) {
            throw new TypeError(
                `Invalid project at index ${p}.`
            )
        }

        if (project.deleted === true) {
            continue
        }

        const roots = project.activities

        if (roots === undefined || roots === null) {
            continue
        }

        if (!Array.isArray(roots)) {
            throw new TypeError(
                `project.activities at index ${p} must be an array.`
            )
        }

        // Доступ до проєкту є обов'язковою
        // передумовою доступу до всіх його активностей.

        const projectUserIds = getAccessibleUserIds(
            project.userList,
            `project ${project._id}.userList`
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

            if (!isRecord(activity)) {
                throw new TypeError(
                    'Activity node must be an object.'
                )
            }

            if (
                typeof activity._id !== 'string' ||
                activity._id.trim() === ''
            ) {
                throw new TypeError(
                    'Activity must have a valid _id.'
                )
            }

            const activityId = activity._id

            if (processedActivityIds.has(activityId)) {
                throw new TypeError(
                    `Duplicate activity _id: ${activityId}.`
                )
            }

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

                const nextStartTime = more[index]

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
                            diffMinutes > user.delay - user.period &&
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

            if (!Array.isArray(children)) {
                throw new TypeError(
                    `activities of ${activityId} must be an array.`
                )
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
