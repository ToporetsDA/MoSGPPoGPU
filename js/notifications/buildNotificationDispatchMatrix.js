// Формування тривимірної матриці розсилки.
//
// Виміри:
// 1. Тип сповіщення.
// 2. Об'єкт.
// 3. User._id отримувачів.
//
// 0 - нічого не надсилати.
// 1 - нове або замінене сповіщення.
// 2 - наявне сповіщення, нові отримувачі.

const buildNotificationDispatchMatrix = ({
    notificationEntries,
    buffer
}) => {

    if (!Array.isArray(notificationEntries)) {
        throw new TypeError(
            'notificationEntries must be an array.'
        )
    }

    if (!(buffer instanceof Map)) {
        throw new TypeError('buffer must be a Map.')
    }

    const notificationTypes = []
    const objectIdsByType = []
    const actionsByType = []
    const recipientIdsByType = []

    const processedTypes = new Set()

    for (const entry of notificationEntries) {

        if (!entry || typeof entry !== 'object') {
            throw new TypeError('Invalid notification entry.')
        }

        const {
            type,
            comparison,
            recipientSelection
        } = entry

        if (
            typeof type !== 'string' ||
            type.length === 0 ||
            processedTypes.has(type)
        ) {
            throw new TypeError(
                `Invalid or duplicate notification type: ${type}.`
            )
        }

        processedTypes.add(type)

        if (!comparison || !recipientSelection) {
            throw new TypeError(
                `Missing data for notification type ${type}.`
            )
        }

        const {
            objectIds,
            actions,
            currentIndices
        } = comparison
        const {
            objectIds: currentObjectIds,
            recipientUserIds
        } = recipientSelection

        if (
            !Array.isArray(objectIds) ||
            !ArrayBuffer.isView(actions) ||
            !ArrayBuffer.isView(currentIndices) ||
            !Array.isArray(currentObjectIds) ||
            !Array.isArray(recipientUserIds) ||
            currentObjectIds.length !== recipientUserIds.length ||
            objectIds.length !== actions.length ||
            objectIds.length !== currentIndices.length
        ) {
            throw new TypeError(
                `Invalid matrix dimensions for ${type}.`
            )
        }

        const currentIndexMap = new Map()

        for (let i = 0; i < currentObjectIds.length; i++) {

            const id = currentObjectIds[i]

            if (
                typeof id !== 'string' ||
                id.length === 0 ||
                currentIndexMap.has(id)
            ) {
                throw new TypeError(
                    `Invalid or duplicate current object ID: ${id}.`
                )
            }
            if (!Array.isArray(recipientUserIds[i])) {
                throw new TypeError(
                    `Invalid recipient list at index ${i}.`
                )
            }

            currentIndexMap.set(id, i)
        }

        const typeBuffer = buffer.get(type)

        const typeObjectIds = [...objectIds]
        const typeActions = [...actions]
        const typeRecipients = []

        const seenObjects = new Set()

        for (let i = 0; i < objectIds.length; i++) {

            const objectId = objectIds[i]
            const action = actions[i]
            const currentIndex = currentIndices[i]

            if (
                typeof objectId !== 'string' ||
                objectId.length === 0 ||
                seenObjects.has(objectId)
            ) {
                throw new TypeError(
                    `Invalid or duplicate object ID: ${objectId}.`
                )
            }

            seenObjects.add(objectId)

            // 0: нічого не надсилаємо.

            if (action === 0) {

                if (currentIndex !== -1) {

                    if (
                        !Number.isInteger(currentIndex) ||
                        currentIndex < 0 ||
                        currentIndex >= currentObjectIds.length ||
                        currentObjectIds[currentIndex] !== objectId
                    ) {
                        throw new Error(
                            `Invalid current index for ${objectId}.`
                        )
                    }

                    if (recipientUserIds[currentIndex].length !== 0) {
                        throw new Error(
                            `Inactive object ${objectId} has recipients.`
                        )
                    }
                }

                typeRecipients.push([])
                continue
            }

            // Для активних дій об'єкт повинен існувати
            // у поточній матриці.

            if (
                !Number.isInteger(currentIndex) ||
                currentIndex < 0 ||
                currentIndex >= currentObjectIds.length ||
                currentObjectIds[currentIndex] !== objectId
            ) {
                throw new Error(
                    `Missing current object: ${objectId}.`
                )
            }
            if (!typeBuffer) {
                throw new Error(
                    `Missing buffer for notification type ${type}.`
                )
            }

            const record = typeBuffer.get(objectId)

            if (!record || !(record.notifiedUserIds instanceof Set)) {
                throw new Error(
                    `Missing or invalid notification record: ${objectId}.`
                )
            }

            const candidates = recipientUserIds[currentIndex]
            const uniqueCandidates = new Set()

            for (const userId of candidates) {

                if (
                    typeof userId !== 'string' ||
                    userId.length === 0 ||
                    uniqueCandidates.has(userId)
                ) {
                    throw new TypeError(
                        `Invalid or duplicate recipient ID for ${objectId}.`
                    )
                }

                uniqueCandidates.add(userId)
            }

            // 1: нове або замінене сповіщення.
            // Усі поточні кандидати стають отримувачами.

            if (action === 1) {
                typeRecipients.push([...candidates])
                continue
            }

            // 2: залишаємо сповіщення.
            // Відбираємо тільки тих, хто ще не був повідомлений.

            if (action === 2) {
                const newRecipients = candidates.filter(
                    userId => !record.notifiedUserIds.has(userId)
                )
                typeRecipients.push(newRecipients)
                continue
            }

            throw new TypeError(
                `Unsupported notification action: ${action}.`
            )
        }

        notificationTypes.push(type)
        objectIdsByType.push(typeObjectIds)
        actionsByType.push(typeActions)
        recipientIdsByType.push(typeRecipients)
    }

    return {
        notificationTypes,
        objectIds: objectIdsByType,
        actions: actionsByType,
        recipientUserIds: recipientIdsByType
    }
}

module.exports = {
    buildNotificationDispatchMatrix
}
