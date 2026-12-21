const { collectUniqueObjects } = require('./notifications/collectUniqueObjects')
const { selectActivityNotificationRecipients } = require('./notifications/selectActivityNotificationRecipients')
const {
    compareNotificationMatrices,
    reconcileNotificationComparisonWithBuffer
} = require('./notifications/compareNotificationMatrices')
const { applyNotificationMatrix } = require('./notifications/notificationBuffer')
const { buildNotificationDispatchMatrix } = require('./notifications/buildNotificationDispatchMatrix')
const { dispatchNotificationMatrix } = require('./notifications/dispatchNotificationMatrix')

// Один повний цикл перевірки сповіщень
const runActivityNotificationCycle = async ({
    notificationTypes,

    trees,
    byField,
    searchByField,

    onlineUsers,
    clients,

    now,
    period,

    buffer,
    previousMatrices,

    isSocketOpen,
    sendNotification,

    onLogin = false
}) => {

    if (!(previousMatrices instanceof Map)) {
        throw new TypeError('previousMatrices must be a Map.')
    }

    // 1. Збираємо унікальні об'єкти.

    const objects = collectUniqueObjects(trees, byField, searchByField)

    for (type in notificationTypes) {

        // 2. Перевіряємо умови на CPU.

        const conditionResult = type.checker(
            objects,
            type.details
        )

        // 3. Формуємо поточну матрицю та відбитки.

        const currentMatrix = {
            objectIds: conditionResult.objectIds,
            conditions: conditionResult.conditions,
            more: conditionResult.more,

            fingerprints: objects.map((object, index) =>
                type.fingerprint(
                    object,
                    conditionResult.more[index]
                )
            )
        }

        // 4. Визначаємо потенційних отримувачів.

        const delays = type.delays

        const recipientSelection = selectActivityNotificationRecipients({
            trees,
            onlineUsers,
            conditionResult,
            now,
            delays,
            period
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

            const previousMatrix = previousMatrices.get(type.type) ?? null

            comparison = compareNotificationMatrices(
                previousMatrix,
                currentMatrix
            )
        }

        // 6. Узгоджуємо результати з фактичним буфером.

        comparison = reconcileNotificationComparisonWithBuffer({
            comparison,
            currentMatrix,
            typeBuffer: buffer.get(type.type)
        })

        // 7. Оновлюємо буфер.

        const bufferReport = applyNotificationMatrix({
            buffer,
            notificationType: type.type,
            comparison,
            currentMatrix
        })

        // 8. Формуємо тривимірну матрицю розсилки.

        const dispatchMatrix = buildNotificationDispatchMatrix({
            notificationEntries: [{
                type: type.type,
                comparison,
                recipientSelection
            }],
            buffer
        })

        // !!! 9. Виконуємо доставку.

        const deliveryReport = await dispatchNotificationMatrix({
            dispatchMatrix,
            buffer,
            onlineUsers,
            clients,
            isSocketOpen,
            sendNotification
        })

    }

    // 10. Зберігаємо поточний стан після завершення циклу.

    if (!onLogin) {
        previousMatrices.set(
            NOTIFICATION_TYPE,
            currentMatrix
        )
    }

    return {
        activityCount: objects.length,
        conditionResult,
        recipientSelection,
        comparison,
        bufferReport,
        dispatchMatrix,
        deliveryReport,
        onLogin
    }
}

module.exports = {
    runActivityNotificationCycle
}
