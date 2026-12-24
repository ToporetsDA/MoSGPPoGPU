
const MINUTE_MS = 60_000

// Отримання дозволених User._id з userList.
const getAccessibleUserIds = (userList) => {

    const result = new Set()

    for (let i = 0; i < userList.length; i++) {
        const entry = userList[i]
        if (entry.access >= 0) {
            result.add(entry.id)
        }
    }

    // GPU
    // (1) less than (array < value) (userLIst < 0)
    // (2) invert (array) ( (1) ) = result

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

    // GPU
    // and (array and array (поелементно)) (parentIds and currentIds) = result

    return result
}

// Основний метод відбору отримувачів.
const selectActivityNotificationRecipientsCPU = ({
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

        const project = trees[p]
        if (project.deleted === true) {
            continue
        }

        const roots = project[byField] 
        if (roots === undefined || roots === null || roots == []) {
            continue
        }

        // Доступ до проєкту є обов'язковою
        // передумовою доступу до всіх його активностей.

        const rootUserIds = getAccessibleUserIds( // GPU is used in here
            project.userList,
            `project ${project._id}.userList`
        )

        const stack = []

        // DFS зі збереженням початкового порядку.

        for (let i = roots.length - 1; i >= 0; i--) {
            stack.push({
                activity: roots[i],
                parentUserIds: rootUserIds // ERROR: activities can have nested activities! Whole chain required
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

                const ownUserIds = getAccessibleUserIds( // GPU is used in here
                    activity.userList,
                    `activity ${activityId}.userList`
                )

                effectiveUserIds = intersectAccess( // GPU is used in here
                    parentUserIds,
                    ownUserIds
                )

            }

            // 5. Перевіряємо результат умови.

            const index = objectIndex.get(activityId)

            if (conditions[index] === 1) {

                const nextStartTime = eventTimes[index]

                const diffMinutes = (nextStartTime - nowTime) / MINUTE_MS

                // GPU
                // (1) reduce (array - val) ( nextStartTime - nowTime ) = diff
                // (2) divide (array - val) ( diff / MINUTE_MS ) = diffMinutes

                // 6. Застосовуємо персональні налаштування.
                if (diffMinutes >= 0) {
                    // (3) less than (array - value) ( diffMinutes < 0 )
                    // (4) -> !(3)

                    for (const userId of effectiveUserIds) {

                        const user = onlineUsersById.get(userId)
                        if (!user) {
                            continue
                        }
                        // (5) has (array has value) (onlineUsersById has userId)

                        const shouldNotify =
                            diffMinutes > user.delay - period &&
                            diffMinutes <= user.delay
                        // (6) reduce (array - val) (effectiveUserIds[].delay - val)
                        // (7) bigger than (array > array (поелементно)) (diffMinutes > (6) )
                        // (8) bigger than (array > array (поелементно)) (diffMinutes > effectiveUserIds[].delay)
                        // (9) invert (array) ( (8) )
                        // (9) and (array and array (поелементно)) ( (7) and (9) ) = shouldNotify[]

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
        recipientUserIds // тепер тут буде масив не тільки тих кому треба, а всіх з [0 - не треба, 1 - треба]
    }
}

module.exports = {
    selectActivityNotificationRecipientsCPU
}
