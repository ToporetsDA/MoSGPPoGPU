
const DAY_MS = 24 * 60 * 60 * 1000
const MINUTE_MS = 60 * 1000

// Коди днів тижня, які використовуються в SciWork.
const WEEKDAY_INDEX = {
    Sun: 0,
    Mo: 1,
    Tue: 2,
    Wed: 3,
    Thu: 4,
    Fri: 5,
    Sat: 6
}

// isTimed

// Перетворення календарної дати на ціле число днів.
// UTC тут використовується лише для календарної арифметики,
// а не для зміщення часу події.
const dateToOrdinal = (year, month, day) => {

    const date = new Date(0)

    date.setUTCHours(0, 0, 0, 0)
    date.setUTCFullYear(year, month - 1, day)
    if (
        date.getUTCFullYear() !== year ||
        date.getUTCMonth() !== month - 1 ||
        date.getUTCDate() !== day
    ) {
        throw new TypeError('Invalid calendar date.')
    }

    return date.getTime() / DAY_MS
}

// Перевірка та розбір YYYY-MM-DD.
const parseDate = (value, fieldName) => {

    if (typeof value !== 'string') {
        throw new TypeError(`${fieldName} must be a string.`)
    }

    const match = /^(\d{4})-(\d{2})-(\d{2})$/.exec(value)
    if (!match) {
        throw new TypeError(
            `${fieldName} must use YYYY-MM-DD format.`
        )
    }
    const [, year, month, day] = match

    return dateToOrdinal(
        Number(year),
        Number(month),
        Number(day)
    )
}

// Перевірка та розбір HH:mm.
const parseTime = (value) => {

    if (typeof value !== 'string') {
        throw new TypeError('startTime must be a string.')
    }

    const match = /^([01]\d|2[0-3]):([0-5]\d)$/.exec(value)
    if (!match) {
        throw new TypeError(
            'startTime must use HH:mm format.'
        )
    }

    return {
        hour: Number(match[1]),
        minute: Number(match[2])
    }
}


// Перетворення календарної дати та часу на Date.
//
// ISO-рядок без часового зміщення інтерпретується
// у локальній часовій зоні процесу, як DateTime.fromISO()
// у наявному helper SciWork без явно заданої зони.
const createDateTime = (ordinal, time) => {

    const calendarDate = new Date(ordinal * DAY_MS)

    const year = calendarDate.getUTCFullYear()
    const month = String(calendarDate.getUTCMonth() + 1).padStart(2, '0')
    const day = String(calendarDate.getUTCDate()).padStart(2, '0')

    const hours = String(time.hour).padStart(2, '0')
    const minutes = String(time.minute).padStart(2, '0')

    const result = new Date(`${year}-${month}-${day}T${hours}:${minutes}:00`)

    if (!Number.isFinite(result.getTime())) {
        throw new TypeError('Unable to construct activity start time.')
    }

    return result
}

// Календарна дата поточного моменту в локальному часі процесу.
const getNowOrdinal = (now) => {

    return dateToOrdinal(
        now.getFullYear(),
        now.getMonth() + 1,
        now.getDate()
    )
}

// Пошук наступного запланованого початку активності.
// Повертає Date або null.
const findNextOccurrenceStart = (object, now) => {

    if (object.deleted === true) {
        return null
    }

    const startOrdinal = parseDate(object.startDate, 'startDate')
    const endOrdinal = parseDate(object.endDate, 'endDate')

    if (endOrdinal < startOrdinal) {
        throw new TypeError(
            `endDate precedes startDate for activity ${object._id}.`
        )
    }

    let repeat = object.repeat ?? false

    if (typeof repeat !== 'boolean') {
        throw new TypeError(
            `repeat must be boolean for activity ${object._id}.`
        )
    }

    const singleDate = startOrdinal === endOrdinal

    // Час не визначено.
    // Це допускається лише для багатоденної події без повторення.
    if (typeof object.isTimed !== 'boolean') {
        throw new TypeError(
            `isTimed must be boolean for activity ${object._id}.`
        )
    }
    if (object.isTimed === false) {

        if (!singleDate && !repeat) {
            return null
        }

        throw new TypeError(
            `startTime is required for activity ${object._id}.`
        )
    }

    const time = parseTime(object.startTime)
    const startDateTime = createDateTime(startOrdinal, time)

    const nowTime = now.getTime()

    // 1. Одноразова подія.
    // 2. Багатоденна подія без повторення.
    if (singleDate || !repeat) {

        return startDateTime.getTime() >= nowTime
            ? startDateTime
            : null
    }

    // Далі працюємо лише з повторюваними активностями,
    // у яких startDate !== endDate.

    const nowOrdinal = getNowOrdinal(now)
    const firstPossibleOrdinal = Math.max(startOrdinal, nowOrdinal)

    // ========================================
    // repeat every N calendar days
    // ========================================

    if (typeof object.days === 'number') {

        const interval = object.days
        if (!Number.isSafeInteger(interval) || interval < 1) {
            throw new TypeError(
                `days must be a positive integer for activity ${object._id}.`
            )
        }

        const occurrenceNumber = Math.max(
            0,
            Math.ceil(
                (firstPossibleOrdinal - startOrdinal) / interval
            )
        )

        let occurrenceOrdinal = startOrdinal + occurrenceNumber * interval

        while (occurrenceOrdinal <= endOrdinal) {

            const occurrence = createDateTime(occurrenceOrdinal, time)
            if (occurrence.getTime() >= nowTime) {
                return occurrence
            }

            occurrenceOrdinal += interval
        }

        return null
    }

    // ========================================
    // repeat on selected weekdays
    // ========================================

    if (Array.isArray(object.days)) {

        if (object.days.length === 0) {
            throw new TypeError(
                `days cannot be empty for activity ${object._id}.`
            )
        }

        const selectedWeekdays = new Set()

        for (const day of object.days) {

            if (
                typeof day !== 'string' ||
                !Object.prototype.hasOwnProperty.call(
                    WEEKDAY_INDEX,
                    day
                )
            ) {
                throw new TypeError(
                    `Invalid weekday '${day}' for activity ${object._id}.`
                )
            }

            selectedWeekdays.add(WEEKDAY_INDEX[day])
        }

        // Для будь-якого непорожнього набору днів
        // достатньо перевірити поточний день і наступні сім.
        for (let offset = 0; offset <= 7; offset++) {

            const occurrenceOrdinal = firstPossibleOrdinal + offset
            if (occurrenceOrdinal > endOrdinal) {
                break
            }

            const weekday = new Date(
                occurrenceOrdinal * DAY_MS
            ).getUTCDay()

            if (!selectedWeekdays.has(weekday)) {
                continue
            }

            const occurrence = createDateTime(occurrenceOrdinal, time)

            if (occurrence.getTime() >= nowTime) {
                return occurrence
            }
        }
        return null
    }

    throw new TypeError(
        `days must be a number or an array for repeating activity ${object._id}.`
    )
}

// Основна CPU-операція.
//
// Кожен рядок результату відповідає одному activity._id.
const evaluateActivityStartConditionsCPU = (
    objects,
    details
) => {

    const { maxDelayMinutes } = details

    const now = ""; // тут потрібно визначити час

    if (!(now instanceof Date) || !Number.isFinite(now.getTime())) {
        throw new TypeError('now must be a valid Date.')
    }

    if (!Array.isArray(objects)) {
        throw new TypeError('activities must be an array.')
    }
    if (!(now instanceof Date) || !Number.isFinite(now.getTime())) {
        throw new TypeError('now must be a valid Date.')
    }
    if (!Number.isFinite(maxDelayMinutes) || maxDelayMinutes < 0) {
        throw new TypeError(
            'maxDelayMinutes must be a non-negative number.'
        )
    }

    const objectIds = []
    const conditions = new Uint8Array(objects.length)
    const nextStartTimes = new Array(objects.length).fill(null)
    const seenIds = new Set()
    const nowTime = now.getTime()

    for (let i = 0; i < objects.length; i++) {

        const activity = objects[i]

        if ( activity === null || typeof activity !== 'object' || Array.isArray(activity)) {
            throw new TypeError(
                `Invalid activity at index ${i}.`
            )
        }
        if (typeof activity._id !== 'string' || activity._id.trim() === '') {
            throw new TypeError(
                `Activity at index ${i} has invalid _id.`
            )
        }
        if (seenIds.has(activity._id)) {
            throw new TypeError(
                `Duplicate activity _id: ${activity._id}.`
            )
        }

        seenIds.add(activity._id)
        objectIds.push(activity._id)

        const nextStart = findNextOccurrenceStart(activity, now)
        if (nextStart === null) {
            continue
        }

        const nextStartTime = nextStart.getTime()
        nextStartTimes[i] = nextStartTime

        // Аналог diffTime(startDateTime, now, "minutes").
        // Не округлюємо: дробові хвилини зберігаються.
        const diffMinutes = (nextStartTime - nowTime) / MINUTE_MS
        if (diffMinutes >= 0 && diffMinutes <= maxDelayMinutes) {
            conditions[i] = 1
        }
    }

    return {
        objectIds,
        conditions,
        more: nextStartTimes
    }
}

module.exports = {
    evaluateActivityStartConditionsCPU
}
