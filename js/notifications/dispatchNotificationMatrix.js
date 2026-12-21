
// Доставка сформованої матриці сповіщень.
// WebSocket-протокол залишається відповідальністю викликача.

const dispatchNotificationMatrix = async ({
    dispatchMatrix,
    buffer,
    onlineUsers,
    clients,
    isSocketOpen,
    sendNotification
}) => {

    if (!(buffer instanceof Map)) {
        throw new TypeError('buffer must be a Map.')
    }
    if (!Array.isArray(onlineUsers)) {
        throw new TypeError('onlineUsers must be an array.')
    }
    if (!(clients instanceof Map)) {
        throw new TypeError('clients must be a Map.')
    }
    if (typeof isSocketOpen !== 'function') {
        throw new TypeError('isSocketOpen must be a function.')
    }
    if (typeof sendNotification !== 'function') {
        throw new TypeError('sendNotification must be a function.')
    }

    const {
        notificationTypes,
        objectIds,
        actions,
        recipientUserIds
    } = dispatchMatrix ?? {}

    if (
        !Array.isArray(notificationTypes) ||
        !Array.isArray(objectIds) ||
        !Array.isArray(actions) ||
        !Array.isArray(recipientUserIds) ||
        notificationTypes.length !== objectIds.length ||
        notificationTypes.length !== actions.length ||
        notificationTypes.length !== recipientUserIds.length
    ) {
        throw new TypeError('Invalid dispatch matrix.')
    }

    // 1. Індексуємо онлайн-користувачів за User._id.

    const usersById = new Map()

    for (const user of onlineUsers) {

        if (
            !user ||
            typeof user._id !== 'string' ||
            user._id.length === 0 ||
            typeof user.login !== 'string' ||
            user.login.length === 0
        ) {
            throw new TypeError(
                'Online user must have valid _id and login.'
            )
        }
        if (usersById.has(user._id)) {
            throw new TypeError(
                `Duplicate online User._id: ${user._id}.`
            )
        }

        usersById.set(user._id, user)
    }

    // 2. Знаходимо всі WebSocket-сесії користувачів.

    const sessionByLogin = new Map()

    for (const [sessionToken, client] of clients.entries()) {

        if (
            !client ||
            typeof client.login !== 'string' ||
            !client.socket ||
            !isSocketOpen(client.socket)
        ) {
            continue
        }

        if (sessionByLogin.has(client.login)) {
            throw new Error(
                `Multiple active sessions detected for login: ${client.login}.`
            )
        }

        sessionByLogin.set(client.login, {
            sessionToken,
            client
        })
    }

    // 3. Статистика доставки.

    const report = {
        sent: [],
        alreadyNotified: [],
        offline: [],
        failed: []
    }

    // 4. Обробка типів сповіщень.

    const processedTypes = new Set()

    for (let t = 0; t < notificationTypes.length; t++) {

        const type = notificationTypes[t]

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

        const typeObjectIds = objectIds[t]
        const typeActions = actions[t]
        const typeRecipients = recipientUserIds[t]

        if (
            !Array.isArray(typeObjectIds) ||
            !Array.isArray(typeActions) ||
            !Array.isArray(typeRecipients) ||
            typeObjectIds.length !== typeActions.length ||
            typeObjectIds.length !== typeRecipients.length
        ) {
            throw new TypeError(
                `Invalid matrix dimensions for ${type}.`
            )
        }

        const typeBuffer = buffer.get(type)

        // 5. Обробка об'єктів.

        for (let i = 0; i < typeObjectIds.length; i++) {

            const objectId = typeObjectIds[i]
            const action = typeActions[i]
            const recipients = typeRecipients[i]

            if (
                typeof objectId !== 'string' ||
                objectId.length === 0 ||
                !Array.isArray(recipients)
            ) {
                throw new TypeError(
                    `Invalid dispatch entry for ${type}.`
                )
            }

            // Нічого не надсилаємо.
            if (action === 0) {

                if (recipients.length !== 0) {
                    throw new Error(
                        `Inactive object ${objectId} has recipients.`
                    )
                }

                continue
            }

            if (action !== 1 && action !== 2) {
                throw new TypeError(
                    `Invalid action for ${objectId}.`
                )
            }

            const record = typeBuffer?.get(objectId)

            if (
                !record || !(record.notifiedUserIds instanceof Set)) {
                throw new Error(
                    `Missing notification buffer record: ${objectId}.`
                )
            }

            const uniqueRecipients = new Set()

            for (const userId of recipients) {

                if (
                    typeof userId !== 'string' ||
                    userId.length === 0 ||
                    uniqueRecipients.has(userId)
                ) {
                    throw new TypeError(
                        `Invalid or duplicate recipient: ${userId}.`
                    )
                }

                uniqueRecipients.add(userId)
            }

            // 6. Доставка кожному отримувачу.

            for (const userId of uniqueRecipients) {

                if (record.notifiedUserIds.has(userId)) {

                    report.alreadyNotified.push({
                        type,
                        objectId,
                        userId
                    });

                    continue;
                }

                const user = usersById.get(userId);

                if (!user) {

                    report.offline.push({
                        type,
                        objectId,
                        userId
                    });

                    continue;
                }

                const session = sessionByLogin.get(user.login);

                if (!session) {

                    report.offline.push({
                        type,
                        objectId,
                        userId
                    });

                    continue;
                }

                try {

                    await sendNotification({
                        type,
                        objectId,
                        user,
                        sessionToken: session.sessionToken,
                        client: session.client
                    });

                    record.notifiedUserIds.add(userId);

                    report.sent.push({
                        type,
                        objectId,
                        userId,
                        successfulSessions: 1
                    });

                }
                catch (error) {

                    report.failed.push({
                        type,
                        objectId,
                        userId,
                        failedSessions: 1
                    });
                }
            }
        }
    }
    return report
}

module.exports = {
    dispatchNotificationMatrix
}
