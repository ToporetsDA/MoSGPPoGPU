
const compareOnlineUserSnapshot = (
    previousUserIds,
    onlineUsers
) => {

    if (
        previousUserIds !== null &&
        !(previousUserIds instanceof Set)
    ) {
        throw new TypeError(
            'previousUserIds must be a Set or null.'
        )
    }
    if (!Array.isArray(onlineUsers)) {
        throw new TypeError('onlineUsers must be an array.')
    }

    const currentUserIds = new Set()

    for (const user of onlineUsers) {

        if (
            !user ||
            typeof user._id !== 'string' ||
            user._id.length === 0
        ) {
            throw new TypeError(
                'Online user must have a valid _id.'
            )
        }
        if (currentUserIds.has(user._id)) {
            throw new TypeError(
                `Duplicate online User._id: ${user._id}.`
            )
        }

        currentUserIds.add(user._id)
    }

    const newlyOnlineUserIds = []
    const alreadyOnlineUserIds = []
    const disconnectedUserIds = []

    for (const userId of currentUserIds) {

        if (
            previousUserIds === null ||
            !previousUserIds.has(userId)
        ) {
            newlyOnlineUserIds.push(userId)
        }
        else {
            alreadyOnlineUserIds.push(userId)
        }
    }

    if (previousUserIds !== null) {

        for (const userId of previousUserIds) {

            if (!currentUserIds.has(userId)) {
                disconnectedUserIds.push(userId)
            }
        }
    }

    return {
        currentUserIds,
        newlyOnlineUserIds,
        alreadyOnlineUserIds,
        disconnectedUserIds
    }
}

module.exports = {
    compareOnlineUserSnapshot
}
