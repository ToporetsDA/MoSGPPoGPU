const { collectUniqueObjects } = require('./notifications/collectUniqueObjects')
const {
    selectActivityNotificationRecipientsGPU
} = require('./notifications/typeSpecific/selectActivityNotificationRecipients')
const {
    selectActivityNotificationRecipientsCPU
} = require('./cpu/selectActivityNotificationRecipients')
const {
    compareNotificationMatrices,
    reconcileNotificationComparisonWithBuffer
} = require('./notifications/compareNotificationMatrices')
const { applyNotificationMatrix } = require('./notifications/notificationBuffer')
const { buildNotificationDispatchMatrix } = require('./notifications/buildNotificationDispatchMatrix')

const { performance } = require('node:perf_hooks')

// Один повний цикл перевірки сповіщень
const runActivityNotificationCycle = async ({
    notificationTypes,

    trees,
    byField,
    searchByField,
    onlineUsers,

    now,
    period,

    buffer,
    previousMatrices,

    onLogin = false,
    callGPU = null,

    onTiming = null
}) => {

    if (!(previousMatrices instanceof Map)) {
        throw new TypeError('previousMatrices must be a Map.')
    }

    // 1. Збираємо унікальні об'єкти.

    const objects = collectUniqueObjects(trees, byField, searchByField)

    let bufferReport

    const notificationEntries = [] // for matrix
    const typeResults = [] // full info

    for (const notificationType of notificationTypes) {

        // 2. Перевіряємо умови на CPU.
        // це перша дія, яка передається на GPU

        const checkerStart = performance.now()

        const conditionResult = await notificationType.checker(
            objects,
            {
                ...notificationType.details,
                now
            }
        )

        const checkerTime = performance.now() - checkerStart

        onTiming?.({
            stage: 'conditionChecker',
            mode: callGPU ? 'GPU' : 'CPU',
            notificationType: notificationType.type,
            durationMs: checkerTime
        })

        // 3. Формуємо поточну матрицю та відбитки.
        // це результати першої GPU операції

        const currentMatrix = {
            objectIds: conditionResult.objectIds,
            conditions: conditionResult.conditions,
            eventTimes: conditionResult.eventTimes,

            fingerprints: objects.map((object, index) =>
                notificationType.fingerprint(
                    object,
                    conditionResult.eventTimes[index]
                )
            )
        }

        // 4. Визначаємо потенційних отримувачів.
        // це друга GPU операція

        const recipientSelectionStart = performance.now()

        let recipientSelection

        if (callGPU) {

            recipientSelection = await selectActivityNotificationRecipientsGPU({
                    trees,
                    byField,
                    onlineUsers,
                    conditionResult,
                    now,
                    period,
                    notificationType: notificationType.type
                },
                callGPU
            )
        }
        else {
            recipientSelection = await selectActivityNotificationRecipientsCPU({
                trees,
                byField,
                onlineUsers,
                conditionResult,
                now,
                period,
                notificationType: notificationType.type
            })
        }

        const recipientSelectionTime =
            performance.now() - recipientSelectionStart

        onTiming?.({
            stage: 'recipientSelection',
            mode: callGPU ? 'GPU' : 'CPU',
            notificationType: notificationType.type,
            durationMs: recipientSelectionTime
        })

        // 5. Порівнюємо поточний стан.
        //
        // Під час входу одного користувача не використовуємо
        // глобальну попередню матрицю.

        let comparison

        if (onLogin) {

            const count = currentMatrix.objectIds.length

            comparison = {
                objectIds: [...currentMatrix.objectIds],
                actions: new Uint8Array(count),
                currentIndices: Int32Array.from(
                    { length: count },
                    (_, i) => i
                )
            }

        }
        else {

            const previousMatrix = previousMatrices.get(notificationType.type) ?? null

            comparison = compareNotificationMatrices(
                previousMatrix,
                currentMatrix
            )
        }

        // 6. Узгоджуємо результати з фактичним буфером.

        comparison = reconcileNotificationComparisonWithBuffer({
            comparison,
            currentMatrix,
            typeBuffer: buffer.get(notificationType.type)
        })

        // 7. Оновлюємо буфер.

        bufferReport = applyNotificationMatrix({
            buffer,
            notificationType: notificationType.type,
            comparison,
            currentMatrix
        })

        // Накопичуємо запис для загальної матриці доставки.
        notificationEntries.push({
            type: notificationType.type,
            comparison,
            recipientSelection
        })

        // Зберігаємо результати поточного типу.
        typeResults.push({
            type: notificationType.type,
            conditionResult,
            currentMatrix,
            recipientSelection,
            comparison,
            bufferReport
        })
    }

    // 8. Будуємо єдину тривимірну матрицю.

    const dispatchMatrix = buildNotificationDispatchMatrix({
        notificationEntries,
        buffer
    })

    // 9. Зберігаємо матриці після завершення циклу.

    if (!onLogin) {

        for (const result of typeResults) {
            previousMatrices.set(
                result.type,
                result.currentMatrix
            )
        }
    }

    return dispatchMatrix
}

module.exports = {
    runActivityNotificationCycle
}
