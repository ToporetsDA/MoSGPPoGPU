// Порівняння попередньої та поточної матриць
// одного типу сповіщення.
//
// 0 - нічого не робити / видалити старе
// 1 - створити або замінити
// 2 - залишити наявне

const validateMatrix = (matrix, name) => {

    if (matrix === null) {
        return
    }

    if (
        !matrix ||
        !Array.isArray(matrix.objectIds) ||
        !matrix.conditions ||
        !matrix.fingerprints ||
        matrix.objectIds.length !== matrix.conditions.length ||
        matrix.objectIds.length !== matrix.fingerprints.length
    ) {
        throw new TypeError(`Invalid ${name} notification matrix.`)
    }
    if (
        !Array.isArray(matrix.conditions) &&
        !ArrayBuffer.isView(matrix.conditions)
    ) {
        throw new TypeError(`${name}.conditions must be an array.`)
    }

    const seen = new Set()

    for (let i = 0; i < matrix.objectIds.length; i++) {

        const id = matrix.objectIds[i]

        if (typeof id !== 'string' || id.length === 0) {
            throw new TypeError(`Invalid objectId in ${name}.`)
        }
        if (seen.has(id)) {
            throw new TypeError(`Duplicate objectId in ${name}: ${id}.`)
        }

        seen.add(id)

        if (
            matrix.conditions[i] !== 0 &&
            matrix.conditions[i] !== 1
        ) {
            throw new TypeError(`Invalid condition in ${name} at index ${i}.`)
        }
        if (
            matrix.fingerprints[i] !== null &&
            typeof matrix.fingerprints[i] !== 'string'
        ) {
            throw new TypeError(`Invalid fingerprint in ${name} at index ${i}.`)
        }
    }
}

const compareNotificationMatrices = (previous, current) => {

    validateMatrix(previous, 'previous')
    validateMatrix(current, 'current')

    if (!current) {
        throw new TypeError('Current notification matrix is required.')
    }

    // Індексуємо попередні об'єкти.
    const previousIndex = new Map()

    if (previous) {
        for (let i = 0; i < previous.objectIds.length; i++) {
            previousIndex.set(previous.objectIds[i], i)
        }
    }

    const currentIndex = new Map()

    for (let i = 0; i < current.objectIds.length; i++) {
        currentIndex.set(current.objectIds[i], i)
    }

    // Спочатку поточні об'єкти, потім ті,
    // які були раніше, але тепер відсутні.
    const objectIds = [...current.objectIds]

    for (const id of previous?.objectIds ?? []) {

        if (!currentIndex.has(id)) {
            objectIds.push(id)
        }
    }

    const actions = new Uint8Array(objectIds.length)

    // Індекс поточного об'єкта.
    // -1 означає, що об'єкт більше не існує.
    const currentIndices = new Int32Array(objectIds.length)

    for (let i = 0; i < objectIds.length; i++) {

        const id = objectIds[i]

        const oldIndex = previousIndex.get(id)
        const newIndex = currentIndex.get(id)

        currentIndices[i] =
            (newIndex === undefined) ? -1 : newIndex

        const wasActive =
            (oldIndex !== undefined) &&
            (previous.conditions[oldIndex] === 1)

        const isActive =
            (newIndex !== undefined) &&
            (current.conditions[newIndex] === 1)

        // Умова більше не виконується або об'єкт видалений.
        if (!isActive) {
            actions[i] = 0
            continue
        }

        // Нова умова або новий об'єкт.
        if (!wasActive) {
            actions[i] = 1
            continue
        }

        // Обидва стани активні.
        // Перевіряємо, чи змінилися важливі дані.
        const oldFingerprint = previous.fingerprints[oldIndex]
        const newFingerprint = current.fingerprints[newIndex]

        actions[i] = oldFingerprint === newFingerprint ? 2 : 1
    }

    return {
        objectIds,
        actions,
        currentIndices
    }
}

// Узгодження результату порівняння з фактичним станом буфера.
//
// Буфер є джерелом істини щодо вже створених сповіщень.
// Це важливо, коли onLogin змінив буфер, але не оновлював
// глобальну попередню матрицю.
const reconcileNotificationComparisonWithBuffer = ({
    comparison,
    currentMatrix,
    typeBuffer
}) => {

    if (
        !comparison ||
        !Array.isArray(comparison.objectIds) ||
        !ArrayBuffer.isView(comparison.actions) ||
        !ArrayBuffer.isView(comparison.currentIndices)
    ) {
        throw new TypeError('Invalid comparison.')
    }
    if (
        !currentMatrix ||
        !Array.isArray(currentMatrix.objectIds) ||
        !ArrayBuffer.isView(currentMatrix.conditions) ||
        !Array.isArray(currentMatrix.fingerprints) ||
        !Array.isArray(currentMatrix.eventTimes)
    ) {
        throw new TypeError('Invalid currentMatrix.')
    }
    if (
        comparison.objectIds.length !== comparison.actions.length ||
        comparison.objectIds.length !== comparison.currentIndices.length ||
        currentMatrix.objectIds.length !== currentMatrix.conditions.length ||
        currentMatrix.objectIds.length !== currentMatrix.fingerprints.length ||
        currentMatrix.objectIds.length !== currentMatrix.eventTimes.length
    ) {
        throw new TypeError('Invalid matrix dimensions.')
    }
    if (
        typeBuffer !== undefined &&
        typeBuffer !== null &&
        !(typeBuffer instanceof Map)
    ) {
        throw new TypeError('typeBuffer must be a Map.')
    }

    const actions = new Uint8Array(comparison.actions)

    for (let i = 0; i < comparison.objectIds.length; i++) {

        const objectId = comparison.objectIds[i]
        const currentIndex = comparison.currentIndices[i]

        // Об'єкт більше не присутній у поточних даних.
        if (currentIndex === -1) {
            actions[i] = 0
            continue
        }

        if (
            !Number.isInteger(currentIndex) ||
            currentIndex < 0 ||
            currentIndex >= currentMatrix.objectIds.length ||
            currentMatrix.objectIds[currentIndex] !== objectId
        ) {
            throw new Error(
                `Invalid current index for ${objectId}.`
            )
        }

        const condition = currentMatrix.conditions[currentIndex]

        if (condition === 0) {
            actions[i] = 0
            continue
        }

        if (condition !== 1) {
            throw new Error(
                `Invalid condition for ${objectId}.`
            )
        }

        const existing = typeBuffer?.get(objectId)

        const fingerprint = currentMatrix.fingerprints[currentIndex]
        const eventTime = currentMatrix.eventTimes[currentIndex]

        if (
            typeof fingerprint !== 'string' ||
            !Number.isFinite(eventTime)
        ) {
            throw new Error(
                `Invalid current notification data for ${objectId}.`
            )
        }

        // Якщо в буфері вже є саме актуальне сповіщення,
        // залишаємо його, незалежно від попередньої матриці.

        const unchanged = Boolean(
            existing &&
            existing.fingerprint === fingerprint &&
            existing.eventTime === eventTime
        )

        actions[i] = unchanged ? 2 : 1
    }

    return {
        ...comparison,
        actions
    }
}

module.exports = {
    compareNotificationMatrices,
    reconcileNotificationComparisonWithBuffer
}
