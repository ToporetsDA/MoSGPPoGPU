
// Застосування матриці дій до буфера сповіщень.
//
// 0 - видалити наявне сповіщення;
// 1 - створити або замінити;
// 2 - залишити без змін.

// Готуємо всі зміни до буфера перед їх застосуванням.
// Це дозволяє не залишити частково оновлений стан
// при помилці в одному з рядків матриці.
const prepareChanges = (comparison, currentMatrix, typeBuffer) => {

    const {
        objectIds,
        actions,
        currentIndices
    } = comparison

    const {
        objectIds: currentObjectIds,
        conditions,
        fingerprints,
        nextStartTimes
    } = currentMatrix

    const operations = []

    const seenIds = new Set()

    for (let i = 0; i < objectIds.length; i++) {

        const objectId = objectIds[i]
        const action = actions[i]
        const currentIndex = currentIndices[i]

        if (typeof objectId !== 'string' || objectId.length === 0 || seenIds.has(objectId)) {
            throw new TypeError(`Invalid or duplicate objectId: ${objectId}.`)
        }

        seenIds.add(objectId)

        const existing = typeBuffer?.get(objectId)

        // 0: умова більше не виконується або об'єкт видалений.

        if (action === 0) {

            if (currentIndex !== -1) {

                if (
                    currentIndex < 0 ||
                    currentObjectIds[currentIndex] !== objectId ||
                    conditions[currentIndex] !== 0
                ) {
                    throw new Error(
                        `Inconsistent inactive matrix entry: ${objectId}.`
                    )
                }
            }

            operations.push({
                action,
                objectId,
                existing
            })

            continue
        }

        // Для дій 1 і 2 поточний об'єкт обов'язково має існувати.

        if (
            !Number.isInteger(currentIndex) ||
            currentIndex < 0 ||
            currentIndex >= currentObjectIds.length ||
            currentObjectIds[currentIndex] !== objectId ||
            conditions[currentIndex] !== 1
        ) {
            throw new Error(
                `Missing active matrix entry: ${objectId}.`
            )
        }

        const fingerprint = fingerprints[currentIndex]
        const startAt = nextStartTimes[currentIndex]

        if (typeof fingerprint !== 'string' || !Number.isFinite(startAt)) {
            throw new TypeError(
                `Invalid notification data for object ${objectId}.`
            )
        }

        // 1: створити або замінити.

        if (action === 1) {

            operations.push({
                action,
                objectId,
                fingerprint,
                startAt,
                existing
            })

            continue
        }

        // 2: залишити існуюче сповіщення.

        if (action === 2) {

            if (!existing) {
                throw new Error(
                    `Cannot retain missing notification: ${objectId}.`
                )
            }
            if (existing.fingerprint !== fingerprint || existing.startAt !== startAt) {
                throw new Error(
                    `Retained notification data differs: ${objectId}.`
                )
            }
            if (!(existing.notifiedUserIds instanceof Set)) {
                throw new TypeError(
                    `Invalid notifiedUserIds for ${objectId}.`
                )
            }

            operations.push({
                action,
                objectId,
                existing
            })

            continue
        }

        throw new TypeError(
            `Unsupported matrix action: ${action}.`
        )
    }

    return operations
}

const applyNotificationMatrix = ({
    buffer,
    notificationType,
    comparison,
    currentMatrix
}) => {

    if (!(buffer instanceof Map)) {
        throw new TypeError('buffer must be a Map.')
    }
    if (typeof notificationType !== 'string' || notificationType.length === 0) {
        throw new TypeError('Invalid notificationType.')
    }
    if (!comparison || !currentMatrix) {
        throw new TypeError('Comparison and currentMatrix are required.')
    }

    const {
        objectIds,
        actions,
        currentIndices
    } = comparison

    const {
        objectIds: currentObjectIds,
        conditions,
        fingerprints,
        nextStartTimes
    } = currentMatrix

    if (
        !Array.isArray(objectIds) ||
        !ArrayBuffer.isView(actions) ||
        !ArrayBuffer.isView(currentIndices) ||
        !Array.isArray(currentObjectIds) ||
        !ArrayBuffer.isView(conditions) ||
        !Array.isArray(fingerprints) ||
        !Array.isArray(nextStartTimes) ||
        objectIds.length !== actions.length ||
        objectIds.length !== currentIndices.length ||
        currentObjectIds.length !== conditions.length ||
        currentObjectIds.length !== fingerprints.length ||
        currentObjectIds.length !== nextStartTimes.length
    ) {
        throw new TypeError('Invalid notification matrix data.')
    }

    let typeBuffer = buffer.get(notificationType)

    const operations = prepareChanges(comparison, currentMatrix, typeBuffer)

    // Усі перевірки пройшли. Тепер застосовуємо зміни.

    if (!typeBuffer && operations.some(op => op.action === 1)) {
        typeBuffer = new Map()
        buffer.set(notificationType, typeBuffer)
    }

    const report = {
        created: [],
        replaced: [],
        retained: [],
        removed: []
    }

    for (const operation of operations) {

        const {
            action,
            objectId,
            existing
        } = operation

        if (action === 0) {

            if (existing) {
                typeBuffer.delete(objectId)
                report.removed.push(objectId)
            }

            continue
        }

        if (action === 1) {

            const record = {
                objectId,
                fingerprint: operation.fingerprint,
                startAt: operation.startAt,
                notifiedUserIds: new Set()
            }

            typeBuffer.set(objectId, record)

            if (existing) {
                report.replaced.push(objectId)
            }
            else {
                report.created.push(objectId)
            }

            continue
        }

        // action === 2: запис не змінюємо.
        report.retained.push(objectId)
    }

    // Не залишаємо порожні групи типів сповіщень.

    if (typeBuffer && typeBuffer.size === 0) {
        buffer.delete(notificationType)
    }

    return report
}


module.exports = {
    applyNotificationMatrix
}