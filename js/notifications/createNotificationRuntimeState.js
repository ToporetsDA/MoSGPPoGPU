
const createNotificationRuntimeState = () => ({
    // Буфер активних сповіщень.
    buffer: new Map(),

    // Попередні матриці результатів перевірок.
    previousMatrices: new Map(),

    // Попередній знімок онлайн-користувачів.
    // null означає перший запуск після старту сервера.
    previousOnlineUserIds: null,

    // Проєкти, які вже потрапляли в обробку.
    previousProjectIds: new Set()
})

module.exports = {
    createNotificationRuntimeState
}
