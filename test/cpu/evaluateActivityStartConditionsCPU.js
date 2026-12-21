
const assert = require('node:assert/strict')

const { collectUniqueActivities } = require('../../js/notifications/collectUniqueActivities')
const { evaluateActivityStartConditionsCPU } = require('../../js/cpu/evaluateActivityStartConditions')

const makeActivity = (overrides = {}) => ({
    _id: 'activity1',
    startDate: '2024-10-04',
    endDate: '2024-10-04',
    startTime: '11:55',
    endTime: '12:55',
    isTimed: true,
    repeat: false,
    ...overrides
})

const makeNow = (date, time) => {
    const normalizedTime = /^\d{2}:\d{2}$/.test(time)
        ? `${time}:00`
        : time

    return new Date(`${date}T${normalizedTime}`)
}

const evaluateOne = (
    activity,
    now,
    maxDelayMinutes = 60
) => evaluateActivityStartConditionsCPU(
    [activity],
    now,
    maxDelayMinutes
)

// ========================================
// 1. Одноразова подія
// ========================================

let result = evaluateOne(
    makeActivity(),
    makeNow('2024-10-04', '11:00')
)

assert.deepEqual([...result.conditions], [1])
assert.equal(result.objectIds[0], 'activity1')
assert.equal(
    result.nextStartTimes[0],
    makeNow('2024-10-04', '11:55').getTime()
)

console.log('Single occurrence test passed.')

// ========================================
// 2. Верхня межа часового горизонту
// ========================================

result = evaluateOne(
    makeActivity(),
    makeNow('2024-10-04', '10:55')
)

assert.deepEqual([...result.conditions], [1])

result = evaluateOne(
    makeActivity(),
    makeNow('2024-10-04', '10:54:59')
)

assert.deepEqual([...result.conditions], [0])
assert.notEqual(result.nextStartTimes[0], null)

console.log('Maximum delay boundary tests passed.')

// ========================================
// 3. Точний момент початку
// ========================================

result = evaluateOne(
    makeActivity(),
    makeNow('2024-10-04', '11:55')
)

assert.deepEqual([...result.conditions], [1])

// Навіть одна мілісекунда після початку.
result = evaluateOne(
    makeActivity(),
    new Date('2024-10-04T11:55:01')
)

assert.deepEqual([...result.conditions], [0])
assert.equal(result.nextStartTimes[0], null)

console.log('Occurrence start boundary tests passed.')

// ========================================
// 4. Багатоденна подія без повторення
// ========================================

result = evaluateOne(
    makeActivity({
        startDate: '2024-10-04',
        endDate: '2024-10-10',
        repeat: false
    }),
    makeNow('2024-10-05', '11:00')
)

assert.deepEqual([...result.conditions], [0])
assert.equal(result.nextStartTimes[0], null)

console.log('Non-repeating multi-day event test passed.')

// ========================================
// 5. Повторення кожні три календарні дні
// ========================================

// 01.10.2024 — вівторок.
// Наступні початки: 01.10, 04.10, 07.10, 10.10...

result = evaluateOne(
    makeActivity({
        startDate: '2024-10-01',
        endDate: '2024-10-15',
        repeat: true,
        days: 3
    }),
    makeNow('2024-10-04', '11:00')
)

assert.deepEqual([...result.conditions], [1])
assert.equal(
    result.nextStartTimes[0],
    makeNow('2024-10-04', '11:55').getTime()
)

// Після початку поточного повторення наступне — 07.10.
result = evaluateOne(
    makeActivity({
        startDate: '2024-10-01',
        endDate: '2024-10-15',
        repeat: true,
        days: 3
    }),
    makeNow('2024-10-04', '12:00')
)

assert.deepEqual([...result.conditions], [0])
assert.equal(
    result.nextStartTimes[0],
    makeNow('2024-10-07', '11:55').getTime()
)

console.log('Numeric repeat test passed.')

// ========================================
// 6. Повторення у визначені дні тижня
// ========================================

// Вівторок 04.10.2024 — ні, тут дата п'ятниця.
// Повтор: понеділок, середа, субота.

result = evaluateOne(
    makeActivity({
        startDate: '2024-10-04',
        endDate: '2024-10-10',
        repeat: true,
        days: ['Mo', 'Wed', 'Sat']
    }),
    makeNow('2024-10-04', '11:00')
)

assert.deepEqual([...result.conditions], [0])
assert.equal(
    result.nextStartTimes[0],
    makeNow('2024-10-05', '11:55').getTime()
)

// У неділю наступний початок — понеділок.
result = evaluateOne(
    makeActivity({
        startDate: '2024-10-04',
        endDate: '2024-10-10',
        repeat: true,
        days: ['Mo', 'Wed', 'Sat']
    }),
    makeNow('2024-10-06', '11:00')
)

assert.deepEqual([...result.conditions], [0])
assert.equal(
    result.nextStartTimes[0],
    makeNow('2024-10-07', '11:55').getTime()
)

console.log('Weekday repeat tests passed.')

// ========================================
// 7. Межа endDate
// ========================================

result = evaluateOne(
    makeActivity({
        startDate: '2024-10-04',
        endDate: '2024-10-05',
        repeat: true,
        days: ['Mo']
    }),
    makeNow('2024-10-04', '11:00')
)

assert.deepEqual([...result.conditions], [0])
assert.equal(result.nextStartTimes[0], null)

console.log('Repeat endDate boundary test passed.')

// ========================================
// 8. Активність без визначеного часу
// ========================================

result = evaluateOne(
    makeActivity({
        startDate: '2024-10-04',
        endDate: '2024-10-10',
        startTime: '00:00',
        isTimed: false,
        repeat: false
    }),
    makeNow('2024-10-04', '11:00')
)

assert.deepEqual([...result.conditions], [0])
assert.equal(result.nextStartTimes[0], null)

console.log('Untimed activity test passed.')

// ========================================
// 9. Видалена активність
// ========================================

result = evaluateOne(
    makeActivity({
        deleted: true
    }),
    makeNow('2024-10-04', '11:00')
)

assert.deepEqual([...result.conditions], [0])
assert.equal(result.nextStartTimes[0], null)

console.log('Deleted activity test passed.')

// ========================================
// 10. Рекурсивний збір і дедуплікація
// ========================================

const projects = [
    {
        _id: 'project1',
        activities: [
            {
                _id: 'project1.0',
                activities: [
                    {
                        _id: 'project1.0.0',
                        activities: [
                            { _id: 'project1.0.0.0' }
                        ]
                    }
                ]
            }
        ]
    },
    {
        _id: 'project2',
        activities: [
            {
                _id: 'project1.0',
                activities: [
                    { _id: 'project1.0.1' }
                ]
            }
        ]
    }
]

const collected = collectUniqueActivities(projects)

assert.deepEqual(
    collected.map(activity => activity._id),
    [
        'project1.0',
        'project1.0.0',
        'project1.0.0.0',
        'project1.0.1'
    ]
)

console.log('Recursive collection and deduplication passed.')

// ========================================
// 11. Некоректні правила повторення
// ========================================

assert.throws(
    () => evaluateOne(
        makeActivity({
            startDate: '2024-10-01',
            endDate: '2024-10-10',
            repeat: true,
            days: 0
        }),
        makeNow('2024-10-01', '10:00')
    ),
    TypeError
)
assert.throws(
    () => evaluateOne(
        makeActivity({
            startDate: '2024-10-01',
            endDate: '2024-10-10',
            repeat: true,
            days: ['Monday']
        }),
        makeNow('2024-10-01', '10:00')
    ),
    TypeError
)

console.log('Invalid repeat rules rejected.')


// ========================================
// 12. Дублікати _id у вхідному масиві
// ========================================

assert.throws(
    () => evaluateActivityStartConditionsCPU(
        [
            makeActivity({ _id: 'same' }),
            makeActivity({ _id: 'same' })
        ],
        makeNow('2024-10-04', '11:00'),
        60
    ),
    TypeError
)

console.log('Duplicate input IDs rejected.')

console.log('\nAll activity start condition CPU tests passed.')
