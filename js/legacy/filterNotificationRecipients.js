/* ------ */
/* LEGACY */
/* ------ */

// Перетворення ID на нормалізований рядок.
const normalizeId = (value, name) => {

    if (typeof value === 'string' && value.length > 0) {
        return value
    }

    // Підтримка MongoDB ObjectId без залежності від Mongoose.
    if (value && typeof value.toHexString === 'function') {

        const id = value.toHexString()

        if (typeof id === 'string' && id.length > 0) {
            return id
        }
    }

    throw new TypeError(
        `${name} must be a non-empty string or ObjectId.`
    )
}

// 1. Відбір кандидатів із userList.
// Відправник не повинен отримувати власне оновлення.
const dontSendToSelf = (userList, senderId) => {

    if (!Array.isArray(userList)) {
        throw new TypeError('userList must be an array.')
    }

    const normalizedSenderId = normalizeId(senderId, 'senderId')

    const candidates = []

    for (let i = 0; i < userList.length; i++) {

        const user = userList[i]

        if (
            !user ||
            typeof user !== 'object' ||
            Array.isArray(user)
        ) {
            throw new TypeError(
                `Invalid userList entry at index ${i}.`
            )
        }

        const userId = normalizeId(
            user.id,
            `userList[${i}].id`
        )

        if (userId !== normalizedSenderId) {
            candidates.push(userId)
        }
    }

    return candidates
}

// 2. Перетин кандидатів зі списком онлайн-користувачів.
const intersectOnlineRecipients = (
    candidateIds,
    onlineUserIds
) => {

    if (!Array.isArray(candidateIds)) {
        throw new TypeError('candidateIds must be an array.')
    }
    if (!Array.isArray(onlineUserIds)) {
        throw new TypeError('onlineUserIds must be an array.')
    }

    const onlineSet = new Set(
        onlineUserIds.map((id, index) =>
            normalizeId(id, `onlineUserIds[${index}]`)
        )
    )

    return candidateIds
        .map((id, index) =>
            normalizeId(id, `candidateIds[${index}]`)
        )
        .filter(id => onlineSet.has(id))
}

module.exports = {
    dontSendToSelf,
    intersectOnlineRecipients
}
