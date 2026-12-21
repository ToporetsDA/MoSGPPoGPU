
const isRecord = value =>
    value !== null &&
    typeof value === 'object' &&
    !Array.isArray(value)


// Збирає всі метадані активностей із проєктів.
// Підтримує довільну глибину вкладеності.
// Кожен activity._id потрапляє до результату один раз.
const collectUniqueObjects = (trees, byField, searchByField) => {

    if (!Array.isArray(trees)) {
        throw new TypeError('projects must be an array.')
    }

    const stack = []

    // Додаємо кореневі активності у зворотному порядку,
    // щоб зберегти початковий порядок під час DFS.
    for (let p = trees.length - 1; p >= 0; p--) {

        const rootObject = trees[p]
        if (!isRecord(rootObject)) {
            throw new TypeError(
                `Invalid project at index ${p}.`
            )
        }
        // Активності видаленого проєкту більше не актуальні.
        if (rootObject.deleted === true) {
            continue
        }

        const roots = rootObject[byField]
        if (roots === undefined || roots === null) {
            continue
        }
        if (!Array.isArray(roots)) {
            throw new TypeError(
                `object.byField at index ${p} must be an array.`
            )
        }
        for (let i = roots.length - 1; i >= 0; i--) {
            stack.push(roots[i])
        }
    }

    const result = []
    const seenIds = new Set()
    const seenObjects = new WeakSet()

    while (stack.length > 0) {

        const object = stack.pop()

        if (!isRecord(object)) {
            throw new TypeError(
                'Activity node must be an object.'
            )
        }

        // Захист від циклічних посилань у вхідних об'єктах.
        if (seenObjects.has(object)) {
            continue
        }
        seenObjects.add(object)

        if (typeof object._id !== 'string' || object._id.trim() === '') {
            throw new TypeError(
                'Every activity must have a valid _id.'
            )
        }

        // Додаємо об'єкт лише один раз.
        if (!seenIds.has(object[searchByField])) {
            seenIds.add(object[searchByField])
            result.push(object)
        }

        // Навіть якщо вузол із таким _id уже зустрічався,
        // перевіряємо його дочірні вузли.
        const children = object[byField]
        if (children === undefined || children === null) {
            continue
        }
        if (!Array.isArray(children)) {
            throw new TypeError(
                `activities of node ${object._id} must be an array.`
            )
        }

        for (let i = children.length - 1; i >= 0; i--) {
            stack.push(children[i])
        }
    }

    return result
}

module.exports = {
    collectUniqueObjects
}