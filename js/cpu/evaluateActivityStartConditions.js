
const DAY_MS = 24 * 60 * 60 * 1000
const MINUTE_MS = 60 * 1000

// Коди днів тижня, які використовуються в SciWork.
const WEEKDAY_INDEX = {
    Mo: 1,
    Tue: 2,
    Wed: 3,
    Thu: 4,
    Fri: 5,
    Sat: 6,
    Sun: 7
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
        throw new TypeError('Unable to construct startTime.')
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

    let repeat = object.repeat ?? false

    const singleDate = startOrdinal === endOrdinal

    // Час не визначено -> Це допускається лише для багатоденної події без повторення.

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

// Основна операція.
//
// Кожен рядок результату відповідає одному activity._id.
const evaluateActivityStartConditionsCPU = (
    objects,
    details
) => {

    const { now, maxDelayMinutes } = details

    const objectIds = []
    const conditions = new Uint8Array(objects.length)
    const eventTimes = new Array(objects.length).fill(null)
    const nowTime = now.getTime()

    for (let i = 0; i < objects.length; i++) {

        const activity = objects[i]

        objectIds.push(activity._id)

        const nextStart = findNextOccurrenceStart(activity, now)
        if (nextStart === null) {
            continue
        }

        const nextStartTime = nextStart.getTime()
        eventTimes[i] = nextStartTime

        // Аналог diffTime(startDateTime, now, "minutes").
        // Не округлюємо: дробові хвилини зберігаються.

        // TO CPU
        const diffMinutes = (nextStartTime - nowTime) / MINUTE_MS
        if (diffMinutes >= 0 && diffMinutes <= maxDelayMinutes) {
            conditions[i] = 1
        }
    }

    // TO GPU (масова перевірка умов)
    // робити тут 1 раз. ніякого циклу. Це відбувається паралельно для кожного типу сповіщень (розпаралелювання на CPU)

    // (1) reduce (array - val) ( nextStartTime - nowTime ) = diff
    // (2) divide (array / val) ( diff / MINUTE_MS ) = diffMinutes
    
    // (3) less than (array < value) ( diffMinutes < 0 )
    // (4) bigger than (array > value) ( diffMinutes > maxDelayMinutes )

    // (5) and (array && array (поелементно)) ( !(3) && !(4) )



    // return conditions

    return {
        objectIds,
        conditions,
        eventTimes
    }
}

module.exports = {
    evaluateActivityStartConditionsCPU
}
