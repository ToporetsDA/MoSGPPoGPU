const DAY_MS = 24 * 60 * 60 * 1000
const MINUTE_MS = 60 * 1000
const INT32_MAX = 0x7fffffff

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
// UTC використовується лише для календарної арифметики.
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
// Час інтерпретується в локальній часовій зоні процесу.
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
// Date.getUTCDay() повертає 0 для неділі, SciWork використовує 7.
const getWeekdayIndex = (ordinal) => {

    const weekday = new Date(
        ordinal * DAY_MS
    ).getUTCDay()

    return weekday === 0 ? 7 : weekday
}

// Date#getTime() повертає безпечне ціле число мілісекунд.
// Для передачі часових міток у C++ використовується BigInt/Int64.
const toInt64Timestamp = (value, fieldName) => {

    if (!Number.isSafeInteger(value)) {
        throw new TypeError(`${fieldName} must be a safe integer timestamp.`)
    }

    return BigInt(value)
}

// Пошук наступних запланованих початків активностей.
//
// CPU готує календарні групи та виконує постобробку.
// Пакетні порівняння й арифметика над масивами передаються через callGPU.
// eventTimes залишається BigInt64Array лише у JS: Date timestamps є
// безпечними цілими Number. На межі C++ timestamps передаються як Int64.
// Значення 0 означає, що наступного входження немає.
const findNextOccurrenceStarts = async (
    objects,
    now,
    callGPU
) => {

    if (!Array.isArray(objects)) {
        throw new TypeError('objects must be an array.')
    }
    if (!(now instanceof Date) || !Number.isFinite(now.getTime())) {
        throw new TypeError('now must be a valid Date.')
    }
    if (typeof callGPU !== 'function') {
        throw new TypeError('callGPU must be a function.')
    }

    const nowTime = now.getTime()
    const nowOrdinal = getNowOrdinal(now)

    const eventTimes = new BigInt64Array(objects.length)

    // 1. Одноразові та неповторювані активності.
    const simpleIndexes = []
    const simpleStartTimes = []

    // 2. Повторення через N календарних днів.
    const intervalIndexes = []
    const intervalStartOrdinals = []
    const intervalEndOrdinals = []
    const intervalValues = []
    const intervalTimes = []

    // 3. Повторення у вибрані дні тижня.
    const weekdayItems = []

    // ========================================
    // 1. Розподіляємо активності за групами.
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
                interval < 1 ||
                interval > INT32_MAX
            ) {
                throw new TypeError(
                    `days must be a positive Int32 integer for activity ${activity._id}.`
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
    // 2. Одноразові активності та повторення через N днів.
    // ========================================

    // Результати GPU.
    // Якщо відповідна група порожня, результат теж буде порожнім.
    let simpleValid = new Uint8Array(simpleIndexes.length)
    let candidateOrdinals = new Float32Array(intervalIndexes.length)

    if (
        simpleIndexes.length > 0 ||
        intervalIndexes.length > 0
    ) {

        // ----------------------------------------
        // 2.1. Формуємо спільний набір входів.
        // ----------------------------------------

        const inputsGPU = [
            // [0] Початкові timestamps одноразових активностей.
            {
                data: BigInt64Array.from(
                    simpleStartTimes,
                    value => toInt64Timestamp(value, 'startDateTime')
                ),
                type: 'array',
                valueType: 'int64'
            },
            // [1] Поточний timestamp.
            {
                data: toInt64Timestamp(nowTime, 'nowTime'),
                type: 'val',
                valueType: 'int64'
            },
            // [2] Початкові календарні дні повторюваних активностей.
            {
                data: Int32Array.from(intervalStartOrdinals),
                type: 'array',
                valueType: 'int32'
            },
            // [3] Поточний календарний день.
            {
                data: nowOrdinal,
                type: 'val',
                valueType: 'int32'
            },
            // [4] Інтервал повторення у календарних днях.
            {
                data: Int32Array.from(intervalValues),
                type: 'array',
                valueType: 'int32'
            }
        ]

        // ----------------------------------------
        // 2.2. Формуємо обидві послідовності інструкцій.
        // ----------------------------------------

        const instructionsGPU = [
            // ====================================
            // Послідовність 1. Одноразові активності.
            // ====================================
            {
                // (1) less: startDateTimes < nowTime.
                operation: 'less',
                input: [[0, 0], [0, 1]],
                outputType: 'array',
                outputValueType: 'boolean'
            },
            {
                // (2) invert: !(1) = startDateTimes >= nowTime.
                operation: 'invert',
                input: [[1, -1]],
                outputType: 'array',
                outputValueType: 'boolean'
            },
            // ====================================
            // Послідовність 2. Повторення через N днів.
            // ====================================
            {
                // (3) max: max(startOrdinal, nowOrdinal)
                // = firstPossibleOrdinal.
                operation: 'max',
                input: [[0, 2], [0, 3]],
                outputType: 'array',
                outputValueType: 'int32'
            },
            {
                // (4) subtract: firstPossibleOrdinal - startOrdinal.
                operation: 'subtract',
                input: [[1, -1], [0, 2]],
                outputType: 'array',
                outputValueType: 'int32'
            },
            {
                // (5) divide: difference / interval.
                // Результат переходить у Float32 для операції ceil.
                operation: 'divide',
                input: [[1, -1], [0, 4]],
                outputType: 'array',
                outputValueType: 'float32'
            },
            {
                // (6) ceil: ceil((5)) = occurrenceNumber.
                operation: 'ceil',
                input: [[1, -1]],
                outputType: 'array',
                outputValueType: 'float32'
            },
            {
                // (7) multiply: occurrenceNumber * interval.
                operation: 'multiply',
                input: [[1, -1], [0, 4]],
                outputType: 'array',
                outputValueType: 'float32'
            },
            {
                // (8) add: startOrdinal + (7) = occurrenceOrdinal.
                operation: 'add',
                input: [[0, 2], [1, -1]],
                outputType: 'array',
                outputValueType: 'float32'
            }
        ]

        // ----------------------------------------
        // 2.3. Описуємо обидва кінцеві результати.
        // ----------------------------------------

        const resultsGPU = [
            // Результат першої послідовності.
            {
                name: 'simpleValid',
                index: 1,
                type: 'array',
                valueType: 'boolean',
                details: {
                    d: 1
                }
            },
            // Результат другої послідовності.
            {
                name: 'candidateOrdinals',
                index: 7,
                type: 'array',
                valueType: 'float32',
                details: {
                    d: 1
                }
            }
        ]

        // ----------------------------------------
        // 2.4. Один виклик GPU для обох послідовностей.
        // ----------------------------------------

        const gpuResults = await callGPU({
            inputs: inputsGPU,
            instructions: instructionsGPU,
            results: resultsGPU
        })

        simpleValid = gpuResults.simpleValid
        candidateOrdinals = gpuResults.candidateOrdinals
    }

    // ========================================
    // 3. CPU post-processing.
    // ========================================

    // ----------------------------------------
    // 3.1. Одноразові активності.
    // ----------------------------------------

    // Відновлюємо початковий порядок активностей.
    // Події, час яких уже минув, залишаються з маркером 0.

    for (let i = 0; i < simpleIndexes.length; i++) {
        if (simpleValid[i] !== 0) {
            eventTimes[simpleIndexes[i]] = BigInt(simpleStartTimes[i])
        }
    }

    // ----------------------------------------
    // 3.2. Повторення через N календарних днів.
    // ----------------------------------------

    // Календарний день перетворюється на локальний Date.
    // GPU усередині циклу не викликається.

    for (let i = 0; i < intervalIndexes.length; i++) {

        const originalIndex = intervalIndexes[i]
        const endOrdinal = intervalEndOrdinals[i]
        const interval = intervalValues[i]
        const time = intervalTimes[i]

        let occurrenceOrdinal = candidateOrdinals[i]

        if (occurrenceOrdinal > endOrdinal) {
            continue
        }

        let occurrence = createDateTime(occurrenceOrdinal, time)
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
            eventTimes[originalIndex] = BigInt(occurrence.getTime())
        }
    }

    // ========================================
    // 4. Повторення у вибрані дні тижня.
    // ========================================

    if (weekdayItems.length > 0) {

        const selectedWeekdays = []
        const selectedWeekdayOffsets = [0]

        const candidateWeekdays = []
        const candidateOwners = []
        const candidateOrdinals = []

        // Для кожної активності готується 8 кандидатів:
        // поточний календарний день і наступні сім.
        
        // CPU post-processing. Can NOT be moved to GPU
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
                candidateOwners.push(i)
            }
        }

        const inputsGPU = [
            {
                data: Int32Array.from(candidateWeekdays),
                type: 'array',
                valueType: 'int32'
            },
            {
                data: Int32Array.from(selectedWeekdays),
                type: 'array',
                valueType: 'int32'
            },
            {
                data: Int32Array.from(selectedWeekdayOffsets),
                type: 'array',
                valueType: 'int32'
            },
            {
                data: Int32Array.from(candidateOwners),
                type: 'array',
                valueType: 'int32'
            }
        ]

        const instructionsGPU = [
            {
                // candidateWeekdays[i] шукається у відповідному діапазоні selectedWeekdays.
                operation: 'has',
                input: [[0, 0], [0, 1], [0, 2], [0, 3]],
                outputType: 'array',
                outputValueType: 'boolean'
            }
        ]

        const resultGPU = {
            index: 0,
            type: 'array',
            valueType: 'boolean',
            details: {
                d: 1
            }
        }

        const weekdayMatches = await callGPU({
            inputs: inputsGPU,
            instructions: instructionsGPU,
            result: resultGPU
        })

        // GPU перевіряє день тижня. CPU перевіряє endDate та локальний час.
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
                    eventTimes[item.objectIndex] = BigInt(occurrence.getTime())
                    break
                }
            }
        }
    }

    return eventTimes
}

// GPU-реалізація перевірки загального часового обмеження.
const evaluateActivityStartConditionsGPU = async (
    objects,
    details,
    callGPU
) => {

    const {
        now,
        maxDelayMinutes
    } = details
    if (!Number.isFinite(maxDelayMinutes) || maxDelayMinutes < 0) {
        throw new TypeError('maxDelayMinutes must be a non-negative finite number.')
    }

    const objectIds = objects.map(activity => activity._id)

    const nowTime = toInt64Timestamp(now.getTime(), 'nowTime')

    // 1. Пакетно знаходимо наступні входження.
    const eventTimesBuffer = await findNextOccurrenceStarts(
        objects,
        now,
        callGPU
    )

    // JS BigInt64Array тут лише проміжне CPU-представлення timestamps.
    // До C++ усі timestamps передаються BigInt64Array / BigInt.
    const eventTimesInt64 = eventTimesBuffer

    const inputsGPU = [
        {
            data: eventTimesInt64,
            type: 'array',
            valueType: 'int64'
        },
        {
            data: nowTime,
            type: 'val',
            valueType: 'int64'
        },
        {
            data: Math.fround(MINUTE_MS),
            type: 'val',
            valueType: 'float32'
        },
        {
            data: Math.fround(maxDelayMinutes),
            type: 'val',
            valueType: 'float32'
        },
        {
            data: Math.fround(0),
            type: 'val',
            valueType: 'float32'
        }
    ]

    const instructionsGPU = [
        {
            // (1) subtract: eventTimes - nowTime -> Int64.
            operation: 'subtract',
            input: [[0, 0], [0, 1]],
            outputType: 'array',
            outputValueType: 'int64'
        },
        {
            // (2) divide: diff / MINUTE_MS -> Float32 minutes.
            operation: 'divide',
            input: [[1, -1], [0, 2]],
            outputType: 'array',
            outputValueType: 'float32'
        },
        {
            // (3) less: diffMinutes < 0.
            operation: 'less',
            input: [[1, -1], [0, 4]],
            outputType: 'array',
            outputValueType: 'boolean'
        },
        {
            // (4) bigger: diffMinutes > maxDelayMinutes.
            operation: 'bigger',
            input: [[1, -2], [0, 3]],
            outputType: 'array',
            outputValueType: 'boolean'
        },
        {
            // (5) invert: diffMinutes >= 0.
            operation: 'invert',
            input: [[1, -2]],
            outputType: 'array',
            outputValueType: 'boolean'
        },
        {
            // (6) invert: diffMinutes <= maxDelayMinutes.
            operation: 'invert',
            input: [[1, -2]],
            outputType: 'array',
            outputValueType: 'boolean'
        },
        {
            // (7) and: обидві часові межі виконуються.
            operation: 'and',
            input: [[1, -2], [1, -1]],
            outputType: 'array',
            outputValueType: 'boolean'
        }
    ]

    const resultGPU = {
        index: 6,
        type: 'array',
        valueType: 'boolean',
        details: {
            d: 1
        }
    }

    const gpuConditions = await callGPU({
        inputs: inputsGPU,
        instructions: instructionsGPU,
        result: resultGPU
    })

    const conditions = Uint8Array.from(gpuConditions)

    return {
        objectIds,
        conditions,
        eventTimes: Array.from(eventTimesBuffer, Number)
    }
}

module.exports = {
    evaluateActivityStartConditionsGPU,
    findNextOccurrenceStarts
}
