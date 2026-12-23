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

    const result = new Date(
        `${year}-${month}-${day}T${hours}:${minutes}:00`
    )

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

// Перетворення дня тижня UTC на коди SciWork.
// Date.getUTCDay() повертає 0 для неділі,
// а SciWork використовує 7.
const getWeekdayIndex = (ordinal) => {

    const weekday = new Date(
        ordinal * DAY_MS
    ).getUTCDay()

    return weekday === 0 ? 7 : weekday
}


// Пошук наступних запланованих початків активностей.
//
// На відміну від CPU-версії, приймає одразу масив об'єктів.
// Повертає Float64Array timestamps у початковому порядку.
// 0 означає, що наступного входження немає.
const findNextOccurrenceStarts = async (
    objects,
    now,
    callGPU
) => {

    const nowTime = now.getTime()
    const nowOrdinal = getNowOrdinal(now)

    const eventTimes = new Float64Array(objects.length)

    // 1. Одноразові та неповторювані активності

    const simpleIndexes = []
    const simpleStartTimes = []

    // 2. Повторення через N календарних днів

    const intervalIndexes = []
    const intervalStartOrdinals = []
    const intervalEndOrdinals = []
    const intervalValues = []
    const intervalTimes = []

    // 3. Повторення у вибрані дні тижня

    const weekdayItems = []

    // ========================================
    // 1. Розподіляємо активності за групами
    // ========================================

    for (let i = 0; i < objects.length; i++) {

        const activity = objects[i]

        if (activity.deleted === true) {
            continue
        }

        const startOrdinal = parseDate(activity.startDate, 'startDate')
        const endOrdinal = parseDate(activity.endDate, 'endDate')

        const repeat = activity.repeat ?? false
        const singleDate = startOrdinal === endOrdinal

        const time = parseTime(activity.startTime)

        // Одноразова подія або багатоденна без повторення.
        if (singleDate || !repeat) {
            simpleIndexes.push(i)
            simpleStartTimes.push(
                createDateTime(startOrdinal, time).getTime()
            )
            continue
        }

        // Повторення через N календарних днів.
        if (typeof activity.days === 'number') {

            const interval = activity.days

            if (
                !Number.isSafeInteger(interval) ||
                interval < 1
            ) {
                throw new TypeError(
                    `days must be a positive integer for activity ${activity._id}.`
                )
            }

            intervalIndexes.push(i)
            intervalStartOrdinals.push(startOrdinal)
            intervalEndOrdinals.push(endOrdinal)
            intervalValues.push(interval)
            intervalTimes.push(time)

            continue
        }

        // Повторення у вибрані дні тижня.
        if (Array.isArray(activity.days)) {

            const selectedWeekdays = new Set()

            for (const day of activity.days) {

                if (
                    typeof day !== 'string' ||
                    !Object.prototype.hasOwnProperty.call(
                        WEEKDAY_INDEX,
                        day
                    )
                ) {
                    throw new TypeError(
                        `Invalid weekday '${day}' for activity ${activity._id}.`
                    )
                }

                selectedWeekdays.add(WEEKDAY_INDEX[day])
            }

            weekdayItems.push({
                objectIndex: i,
                startOrdinal,
                endOrdinal,
                time,
                selectedWeekdays: [...selectedWeekdays]
            })

            continue
        }

        throw new TypeError(
            `days must be a number or an array for repeating activity ${activity._id}.`
        )
    }

    // ========================================
    // 2. Одноразові активності
    // ========================================

    if (simpleIndexes.length > 0) {

        const inputsGPU = [
            {
                data: Float64Array.from(simpleStartTimes),
                type: "array",
                valueType: "float64"
            },
            {
                data: nowTime,
                type: "val",
                valueType: "float64"
            }
        ]

        const instructionsGPU = [
            {
                // (1) less: startDateTimes < nowTime
                operation: "less",
                input: [[0,0], [0,1]],
                outputType: "array",
                outputValueType: "boolean"
            },
            {
                // (2) invert: !(1) = startDateTimes >= nowTime
                operation: "invert",
                input: [[1,-1]],
                outputType: "array",
                outputValueType: "boolean"
            }
        ]

        const resultGPU = {
            index: 1,
            type: "array",
            valueType: "boolean",
            details: {
                d: 1
            }
        }

        const resultGPUData = await callGPU({
            inputs: inputsGPU,
            instructions: instructionsGPU,
            result: resultGPU
        })

        // Відновлюємо початковий порядок активностей.
        // Дати, які вже минули, залишаються з маркером 0.

        for (let i = 0; i < simpleIndexes.length; i++) {

            if (resultGPUData[i] !== 0) {
                eventTimes[simpleIndexes[i]] = simpleStartTimes[i]
            }
        }
    }

    // ========================================
    // 3. Повторення через N календарних днів
    // ========================================

    if (intervalIndexes.length > 0) {

        const inputsGPU = [
            {
                data: Int32Array.from(intervalStartOrdinals),
                type: "array",
                valueType: "int32"
            },
            {
                data: nowOrdinal,
                type: "val",
                valueType: "int32"
            },
            {
                data: Float64Array.from(intervalValues),
                type: "array",
                valueType: "float64"
            }
        ]

        const instructionsGPU = [
            {
                // (1) max: max(startOrdinal, nowOrdinal) = firstPossibleOrdinal
                operation: "max",
                input: [[0,0], [0,1]],
                outputType: "array",
                outputValueType: "int32"
            },
            {
                // (2) subtract: firstPossibleOrdinal - startOrdinal
                operation: "subtract",
                input: [[1,-1], [0,0]],
                outputType: "array",
                outputValueType: "int32"
            },
            {
                // (3) divide: (2) / interval
                operation: "divide",
                input: [[1,-1], [0,2]],
                outputType: "array",
                outputValueType: "float64"
            },
            {
                // (4) ceil: ceil((3)) = occurrenceNumber
                operation: "ceil",
                input: [[1,-1]],
                outputType: "array",
                outputValueType: "float64"
            },
            {
                // (5) multiply: occurrenceNumber * interval
                operation: "multiply",
                input: [[1,-1], [0,2]],
                outputType: "array",
                outputValueType: "float64"
            },
            {
                // (6) add: startOrdinal + (5) = occurrenceOrdinal
                operation: "add",
                input: [[0,0], [1,-1]],
                outputType: "array",
                outputValueType: "float64"
            }
        ]

        const resultGPU = {
            index: 5,
            type: "array",
            valueType: "float64",
            details: {
                d: 1
            }
        }

        const candidateOrdinals = await callGPU({
            inputs: inputsGPU,
            instructions: instructionsGPU,
            result: resultGPU
        })

        // CPU post-processing:
        //
        // candidateOrdinals - це календарні дні, а не timestamps
        //
        // Тут вони перетворюються на Date з урахуванням локальної часової зони процесу
        //
        // Якщо час сьогоднішнього входження вже минув, перевіряємо наступне входження через interval днів
        //
        // Усі перевірки виконуються над вже отриманим масивом
        // 
        // GPU всередині циклу не викликається

        for (let i = 0; i < intervalIndexes.length; i++) {

            const originalIndex = intervalIndexes[i]

            const endOrdinal = intervalEndOrdinals[i]
            const interval = intervalValues[i]
            const time = intervalTimes[i]

            let occurrenceOrdinal = candidateOrdinals[i]
            if (occurrenceOrdinal > endOrdinal) {
                continue
            }

            let occurrence = createDateTime(
                occurrenceOrdinal,
                time
            )

            if (occurrence.getTime() < nowTime) {

                occurrenceOrdinal += interval
                if (occurrenceOrdinal > endOrdinal) {
                    continue
                }

                occurrence = createDateTime(
                    occurrenceOrdinal,
                    time
                )
            }

            if (occurrence.getTime() >= nowTime) {
                eventTimes[originalIndex] = occurrence.getTime()
            }
        }
    }

    // ========================================
    // 4. Повторення у вибрані дні тижня
    // ========================================

    if (weekdayItems.length > 0) {

        const selectedWeekdays = []
        const selectedWeekdayOffsets = [0]

        const candidateWeekdays = []
        const candidateOwners = []
        const candidateOrdinals = []

        // Готуємо списки вибраних днів і кандидатів.
        //
        // Для кожної активності є рівно 8 кандидатів:
        // поточний календарний день і наступні сім.
        //
        // selectedWeekdayOffsets визначає межі списку днів
        // кожної активності у спільному масиві selectedWeekdays.

        for (let i = 0; i < weekdayItems.length; i++) {

            const item = weekdayItems[i]

            selectedWeekdays.push(
                ...item.selectedWeekdays
            )
            selectedWeekdayOffsets.push(
                selectedWeekdays.length
            )

            const firstPossibleOrdinal = Math.max(
                item.startOrdinal,
                nowOrdinal
            )

            for (let offset = 0; offset <= 7; offset++) {

                const ordinal = firstPossibleOrdinal + offset

                candidateOrdinals.push(ordinal)
                candidateWeekdays.push(
                    getWeekdayIndex(ordinal)
                )

                // Індекс списку, у якому шукати candidateWeekdays.
                candidateOwners.push(i)
            }
        }

        const inputsGPU = [
            {
                data: Int32Array.from(candidateWeekdays),
                type: "array",
                valueType: "int32"
            },
            {
                data: Int32Array.from(selectedWeekdays),
                type: "array",
                valueType: "int32"
            },
            {
                data: Int32Array.from(selectedWeekdayOffsets),
                type: "array",
                valueType: "int32"
            },
            {
                data: Int32Array.from(candidateOwners),
                type: "array",
                valueType: "int32"
            }
        ]

        const instructionsGPU = [
            {
                // (1) has:
                // candidateWeekdays[i] є у списку
                // selectedWeekdays[offsets[owner]:offsets[owner+1]].
                //
                // Кожен work-item перевіряє один кандидат.
                operation: "has",
                input: [[0,0], [0,1], [0,2], [0,3]],
                outputType: "array",
                outputValueType: "boolean"
            }
        ]

        const resultGPU = {
            index: 0,
            type: "array",
            valueType: "boolean",
            details: {
                d: 1
            }
        }

        const weekdayMatches = await callGPU({
            inputs: inputsGPU,
            instructions: instructionsGPU,
            result: resultGPU
        })

        // Вибираємо перше відповідне входження.
        //
        // GPU перевірив належність дня тижня.
        // CPU перевіряє межу endDate і перетворює відповідний календарний день на timestamp.
        //
        // Усі кандидати кожної активності розташовані послідовно, від offset 0 до offset 7.

        for (let i = 0; i < weekdayItems.length; i++) {

            const item = weekdayItems[i]
            const candidateStart = i * 8

            for (let offset = 0; offset <= 7; offset++) {

                const candidateIndex = candidateStart + offset
                const occurrenceOrdinal = candidateOrdinals[candidateIndex]

                if (occurrenceOrdinal > item.endOrdinal) {
                    break
                }
                if (weekdayMatches[candidateIndex] === 0) {
                    continue
                }

                const occurrence = createDateTime(
                    occurrenceOrdinal,
                    item.time
                )

                if (occurrence.getTime() >= nowTime) {
                    eventTimes[item.objectIndex] = occurrence.getTime()
                    break
                }
            }
        }
    }

    return eventTimes
}

// GPU-реалізація основної операції.
//
// Кожен рядок результату відповідає одному activity._id.
//
// Визначення наступного входження виконується пакетно.
// Перевірка загального часового обмеження також виконується
// одним GPU-завданням для всіх активностей.
const evaluateActivityStartConditionsGPU = async (
    objects,
    details,
    callGPU
) => {

    const {
        now,
        maxDelayMinutes
    } = details

    const objectIds = objects.map(
        activity => activity._id
    )

    // 1. Пакетно знаходимо наступні входження.
    const eventTimesBuffer = await findNextOccurrenceStarts(
        objects,
        now,
        callGPU
    )

    const nowTime = now.getTime()

    // 2. Перевіряємо загальне часове обмеження.
    //
    // (1) subtract: eventTimes - nowTime = diff
    //
    // (2) divide: diff / MINUTE_MS = diffMinutes
    //
    // (3) less: diffMinutes < 0
    //
    // (4) bigger: diffMinutes > maxDelayMinutes
    //
    // (5) invert: !(3) = diffMinutes >= 0
    //
    // (6) invert: !(4) = diffMinutes <= maxDelayMinutes
    //
    // (7) and: (5) && (6) = conditions

    const inputsGPU = [
        {
            data: eventTimesBuffer,
            type: "array",
            valueType: "float64"
        },
        {
            data: nowTime,
            type: "val",
            valueType: "float64"
        },
        {
            data: MINUTE_MS,
            type: "val",
            valueType: "float64"
        },
        {
            data: maxDelayMinutes,
            type: "val",
            valueType: "float64"
        },
        {
            data: 0,
            type: "val",
            valueType: "float64"
        }
    ]

    const instructionsGPU = [
        {
            // (1) subtract: eventTimes - nowTime
            operation: "subtract",
            input: [[0,0], [0,1]],
            outputType: "array",
            outputValueType: "float64"
        },
        {
            // (2) divide: (1) / MINUTE_MS
            operation: "divide",
            input: [[1,-1], [0,2]],
            outputType: "array",
            outputValueType: "float64"
        },
        {
            // (3) less: diffMinutes < 0
            operation: "less",
            input: [[1,-1], [0,4]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (4) bigger: diffMinutes > maxDelayMinutes
            operation: "bigger",
            input: [[1,-2], [0,3]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (5) invert: diffMinutes >= 0
            operation: "invert",
            input: [[1,-2]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (6) invert: diffMinutes <= maxDelayMinutes
            operation: "invert",
            input: [[1,-2]],
            outputType: "array",
            outputValueType: "boolean"
        },
        {
            // (7) and: обидві умови виконуються
            operation: "and",
            input: [[1,-2], [1,-1]],
            outputType: "array",
            outputValueType: "boolean"
        }
    ]

    const resultGPU = {
        index: 6,
        type: "array",
        valueType: "boolean",
        details: {
            d: 1
        }
    }

    const conditions = await callGPU({
        inputs: inputsGPU,
        instructions: instructionsGPU,
        result: resultGPU
    })

    // eventTimes повертаємо звичайним Array,
    // щоб зберегти чинний контракт conditionResult.
    return {
        objectIds,
        conditions,
        eventTimes: Array.from(eventTimesBuffer)
    }
}

module.exports = {
    evaluateActivityStartConditionsGPU
}
