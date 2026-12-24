const MINUTE_MS = 60_000

// Отримання персональних налаштувань сповіщень.
const DEFAULT_NOTIFICATION_DELAY = 5

// Отримання персонального часу попередження для конкретного типу.
const getNotificationDelay = (user, notificationType) => {

    const notificationDelays = user.currentSettings?.notificationsDelay ?? []

    const setting = notificationDelays.find(
        item => item?.type === notificationType
    )

    return setting?.delay ?? DEFAULT_NOTIFICATION_DELAY
}

// Формування єдиного індексу онлайн-користувачів.
//
// Порядок userIds є спільним для всіх рядків матриць доступу.
// Він не залежить від порядку користувачів у userList окремих об'єктів.
const indexOnlineUsers = (onlineUsers, notificationType) => {

    const userIds = []
    const userDelays = []
    const userIndexById = new Map()

    for (const user of onlineUsers ?? []) {

        if (!user?._id || userIndexById.has(user._id)) {
            continue
        }

        const index = userIds.length

        userIndexById.set(user._id, index)

        userIds.push(user._id)
        userDelays.push(
            getNotificationDelay(user, notificationType)
        )
    }

    return {
        userIds,
        userDelays: Float64Array.from(userDelays),
        userIndexById
    }
}

// Формування лінійного представлення дерева.
//
// До кожного проєкту додається окремий вузол.
// Кореневі активності посилаються на нього через parentIndex.
//
// Усі вкладені активності посилаються на індекс батьківської
// активності. Таким чином зберігається весь ланцюг предків.
const collectAccessNodes = ({
    trees,
    byField,
    objectIndex,
    objectCount
}) => {

    const nodes = []
    const activityNodeIndices = new Int32Array(objectCount)

    activityNodeIndices.fill(-1)

    const processedActivityIds = new Set()

    for (let p = 0; p < trees.length; p++) {

        const project = trees[p]
        if (project.deleted === true) {
            continue
        }

        const roots = project[byField]

        if (
            !Array.isArray(roots) ||
            roots.length === 0
        ) {
            continue
        }

        // Додаємо проєкт як батьківський вузол.
        const projectNodeIndex = nodes.length

        nodes.push({
            parentIndex: -1,
            userList: project.userList ?? [],
            deleted: false
        })

        const stack = []

        // DFS зі збереженням початкового порядку.
        for (let i = roots.length - 1; i >= 0; i--) {
            stack.push({
                activity: roots[i],
                parentIndex: projectNodeIndex
            })
        }

        while (stack.length > 0) {

            const {
                activity,
                parentIndex
            } = stack.pop()

            const activityId = activity._id
            processedActivityIds.add(activityId)
            const activityIndex = objectIndex.get(activityId)
            const activityNodeIndex = nodes.length

            nodes.push({
                parentIndex,
                userList: activity.userList ?? [],
                deleted: activity.deleted === true
            })

            if (activityIndex !== undefined) {
                activityNodeIndices[activityIndex] =
                    activityNodeIndex
            }

            // Навіть якщо активність видалена, її діти
            // залишаються в дереві. Власна маска доступу
            // такого вузла буде нульовою, тому доступ
            // до всіх його нащадків також буде нульовим.

            const children = activity.activities

            if (!Array.isArray(children)) {
                continue
            }

            for (let i = children.length - 1; i >= 0; i--) {

                stack.push({
                    activity: children[i],
                    parentIndex: activityNodeIndex
                })
            }
        }
    }

    // Перевіряємо відповідність дерева та conditionResult.
    if (processedActivityIds.size !== objectCount) {
        throw new Error(
            'Condition result and activity tree sizes do not match.'
        )
    }
    for (let i = 0; i < activityNodeIndices.length; i++) {
        if (activityNodeIndices[i] < 0) {
            throw new Error(
                `Activity node not found for condition result index ${i}.`
            )
        }
    }

    return {
        nodes,
        activityNodeIndices
    }
}

// Формування матриці власних доступів.
//
// Рядок - вузол дерева.
// Стовпець - онлайн-користувач.
//
//  0  - access >= 0
// -1  - користувача немає в userList або access < 0
//
// Рядки користувачів зіставляються через userIndexById.
// Тому початковий порядок userList не має значення.
const prepareOwnAccessMatrix = (
    nodes,
    userCount,
    userIndexById
) => {

    const values = new Int32Array(nodes.length * userCount)
    values.fill(-1)

    for (let nodeIndex = 0; nodeIndex < nodes.length; nodeIndex++) {

        const node = nodes[nodeIndex]
        if (node.deleted === true) {
            continue
        }

        const userList = node.userList
        if (!Array.isArray(userList)) {
            continue
        }

        for (let i = 0; i < userList.length; i++) {

            const entry = userList[i]
            const userIndex = userIndexById.get(entry.id)
            if (userIndex === undefined) {
                continue
            }

            if (entry.access >= 0) {
                values[nodeIndex * userCount + userIndex] = 0
            }
        }
    }
    return values
}

// Основний метод відбору отримувачів.
//
// Вхідні eventTimes та conditions відповідають objectIds.
// GPU повертає матрицю [objectCount, onlineUserCount].
//
// Після цього JS відновлює User._id за індексами стовпців.
const selectActivityNotificationRecipientsGPU = async ({
    trees,
    byField,
    onlineUsers,
    conditionResult,
    now,
    period,
    notificationType
}, callGPU) => {

    const {
        objectIds,
        conditions,
        eventTimes
    } = conditionResult

    // 1. Індексуємо результати перевірок

    const objectIndex = new Map()

    for (let i = 0; i < objectIds.length; i++) {
        objectIndex.set(objectIds[i], i)
    }

    // 2. Формуємо єдиний порядок онлайн-користувачів

    const {
        userIds,
        userDelays,
        userIndexById
    } = indexOnlineUsers(
        onlineUsers,
        notificationType
    )

    const objectCount = objectIds.length
    const userCount = userIds.length

    // Кінцевий результат
    // На кожен об'єкт буде окремий список User._id
    const recipientUserIds = objectIds.map(() => [])

    // 3. дерева -> масив

    const {
        nodes,
        activityNodeIndices
    } = collectAccessNodes({
        trees,
        byField,
        objectIndex,
        objectCount
    })

    const nodeCount = nodes.length

    // Якщо немає онлайн-користувачів або вузлів,
    // обчислення доступів та отримувачів не потрібне.
    if (userCount === 0 || objectCount === 0) {
        return {
            objectIds: [...objectIds],
            recipientUserIds
        }
    }

    // 4. Готуємо матрицю власних доступів.
    //
    // На цьому етапі всі масиви вже вирівняні
    // за єдиним порядком онлайн-користувачів.

    const ownAccessValues = prepareOwnAccessMatrix(
        nodes,
        userCount,
        userIndexById
    )

    const parentIndices = Int32Array.from(
        nodes,
        node => node.parentIndex
    )

    // 5. GPU: визначення власного доступу та
    // перетин доступів усього ланцюга предків.
    //
    // (1) less: ownAccessValues < 0
    //
    // (2) invert: !(1) = ownAccess
    //
    // (3) ancestorAccess: ownAccess поточного вузла  AND  ownAccess кожного його предка.
    //
    // ancestorAccess отримує:
    // - власну маску доступу всіх вузлів;
    // - parentIndices;
    // - кількість вузлів;
    // - кількість користувачів.
    //
    // Один work-item обробляє одну пару
    // "вузол - користувач" і проходить її parentIndices
    // до кореня.

    const accessInputsGPU = [
        {
            data: ownAccessValues,
            type: "array",
            valueType: "int32"
        },
        {
            data: parentIndices,
            type: "array",
            valueType: "int32"
        },
        {
            data: 0,
            type: "val",
            valueType: "int32"
        },
        {
            data: nodeCount,
            type: "val",
            valueType: "int32"
        },
        {
            data: userCount,
            type: "val",
            valueType: "int32"
        }
    ]

    const accessInstructionsGPU = [
        {
            // (1) less: access < 0
            operation: "less",
            input: [[0,0], [0,2]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (2) invert: access >= 0
            operation: "invert",
            input: [[1,-1]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (3) ancestorAccess:
            // перетин власного доступу з усіма предками.
            operation: "ancestorAccess",
            input: [
                [1,-1],
                [0,1],
                [0,3],
                [0,4]
            ],
            outputType: "array",
            outputValueType: "boolean"
        }
    ]

    const accessResultGPU = {
        index: 2,
        type: "array",
        valueType: "boolean",
        details: {
            d: 2,
            rows: nodeCount,
            columns: userCount
        }
    }

    const effectiveAccessMatrix = await callGPU({
        inputs: accessInputsGPU,
        instructions: accessInstructionsGPU,
        result: accessResultGPU
    })

    // 6. Формуємо масиви для всіх пар
    // "активність - онлайн-користувач"
    //
    // Всі масиви мають однакову довжину: objectCount * userCount
    //
    // Порядок:
    // activity 0: user 0, user 1, ... user U-1
    // activity 1: user 0, user 1, ... user U-1
    // ...

    const pairCount = objectCount * userCount
    const pairEventTimes = new BigInt64Array(pairCount)
    const pairDelays = new Float32Array(pairCount)
    const pairConditions = new Uint8Array(pairCount)
    const pairAccess = new Uint8Array(pairCount)

    for (let i = 0; i < objectCount; i++) {

        const eventTime = eventTimes[i] ?? 0

        if (!Number.isSafeInteger(eventTime)) {
            throw new TypeError(
                `Invalid event timestamp at index ${i}.`
            )
        }

        const eventTimeInt64 = BigInt(eventTime)

        const condition = conditions[i]

        const nodeIndex = activityNodeIndices[i]

        for (let u = 0; u < userCount; u++) {

            const pairIndex = i * userCount + u

            pairEventTimes[pairIndex] = eventTimeInt64
            pairDelays[pairIndex] = userDelays[u]
            pairConditions[pairIndex] = condition
            pairAccess[pairIndex] =
                effectiveAccessMatrix[
                    nodeIndex * userCount + u
                ]
        }
    }

    // 7. GPU: персональні часові обмеження та
    // остаточна перевірка доступу.
    //
    // (1) subtract: eventTimes - nowTime = diff
    //
    // (2) divide: diff / MINUTE_MS = diffMinutes
    //
    // (3) less: diffMinutes < 0
    //
    // (4) invert: diffMinutes >= 0
    //
    // (5) subtract: userDelays - period = lowerBounds
    //
    // (6) bigger: diffMinutes > lowerBounds
    //
    // (7) bigger: diffMinutes > userDelays
    //
    // (8) invert: diffMinutes <= userDelays
    //
    // (9) and: (6) && (8) = personalTimeConditions
    //
    // (10) and: (4) && (9)
    //
    // (11) and: (10) && conditions
    //
    // (12) and: (11) && effectiveAccess = recipientMatrix

    const inputsGPU = [
        {
            data: pairEventTimes,
            type: "array",
            valueType: "int64"
        },
        {
            data: BigInt(now.getTime()),
            type: "val",
            valueType: "int64"
        },
        {
            data: Math.fround(MINUTE_MS),
            type: "val",
            valueType: "float32"
        },
        {
            data: pairDelays,
            type: "array",
            valueType: "float32"
        },
        {
            data: Math.fround(period),
            type: "val",
            valueType: "float32"
        },
        {
            data: pairConditions,
            type: "array",
            valueType: "boolean"
        },
        {
            data: pairAccess,
            type: "array",
            valueType: "boolean"
        },
        {
            // Нуль для перевірки diffMinutes < 0.
            data: Math.fround(0),
            type: "val",
            valueType: "float32"
        }
    ]

    const instructionsGPU = [
        {
            // (1) subtract: eventTime - nowTime -> Int64.
            operation: "subtract",
            input: [[0,0], [0,1]],
            outputType: "array",
            outputValueType: "int64"
        },
        {
            // (2) divide: diff / MINUTE_MS -> Float32 minutes.
            operation: "divide",
            input: [[1,-1], [0,2]],
            outputType: "array",
            outputValueType: "float32"
        },
        {
            // (3) less: diffMinutes < 0.
            operation: "less",
            input: [[1,-1], [0,7]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (4) invert: diffMinutes >= 0
            operation: "invert",
            input: [[1,-1]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (5) subtract: userDelay - period.
            operation: "subtract",
            input: [[0,3], [0,4]],
            outputType: "array",
            outputValueType: "float32"
        },
        {
            // (6) bigger: diffMinutes > lowerBound
            operation: "bigger",
            input: [[1,-4], [1,-1]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (7) bigger: diffMinutes > userDelay
            operation: "bigger",
            input: [[1,-5], [0,3]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (8) invert: diffMinutes <= userDelay
            operation: "invert",
            input: [[1,-1]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (9) and: обидві межі персонального інтервалу
            operation: "and",
            input: [[1,-3], [1,-1]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (10) and: час до події не від'ємний
            operation: "and",
            input: [[1,3], [1,-1]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (11) and: виконується загальна умова події
            operation: "and",
            input: [[1,-1], [0,5]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (12) and: користувач має доступ
            operation: "and",
            input: [[1,-1], [0,6]],
            outputType: "array",
            outputValueType: "boolean"
        }
    ]

    const resultGPU = {
        index: 11,
        type: "array",
        valueType: "boolean",
        details: {
            d: 2,
            rows: objectCount,
            columns: userCount
        }
    }

    const recipientMatrix = await callGPU({
        inputs: inputsGPU,
        instructions: instructionsGPU,
        result: resultGPU
    })

    // 8. Відновлюємо User._id за індексами стовпців.
    //
    // recipientMatrix має розмірність [objectCount, userCount]
    // і зберігається у лінійному row-major порядку.

    for (let i = 0; i < objectCount; i++) {

        for (let u = 0; u < userCount; u++) {

            const pairIndex = i * userCount + u

            if (recipientMatrix[pairIndex] !== 0) {
                recipientUserIds[i].push(userIds[u])
            }
        }
    }

    return {
        objectIds: [...objectIds],
        recipientUserIds
    }
}

module.exports = {
    selectActivityNotificationRecipientsGPU
}
