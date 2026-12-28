const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')

const native = require('../build/Release/gpu_native.node')

const { handleNotifications } = require('../js/handleNotifications')

const { performance } = require('node:perf_hooks')

const kernelPath = path.resolve(
    __dirname,
    '../kernels/compute.cl'
)

const kernelSource = fs.readFileSync(kernelPath, 'utf8')

const ACTIVITY_COUNT = 1000
const USER_COUNT = 100

const TEST_NOW = new Date(2026, 11, 24, 10, 0, 0, 0)
const TEST_PERIOD_MINUTES = 5

// Розміри тестових наборів.
const SCENARIOS = [
    { activityCount: 1, userCount: 1 },

    // Збільшення кількості активностей.
    { activityCount: 100, userCount: 32 },
    { activityCount: 250, userCount: 32 },
    { activityCount: 500, userCount: 32 },
    { activityCount: 1000, userCount: 32 },
    { activityCount: 2500, userCount: 32 },
    { activityCount: 5000, userCount: 32 },

    // Збільшення кількості онлайн-користувачів.
    { activityCount: 1000, userCount: 100 },
    { activityCount: 1000, userCount: 250 },
    { activityCount: 1000, userCount: 300 },
    { activityCount: 1000, userCount: 400 },
    { activityCount: 1000, userCount: 500 },
    { activityCount: 1000, userCount: 600 }
]

// Кількість прогрівальних запусків кожного режиму.
const WARMUP_RUNS = 2

// Кількість вимірюваних запусків кожного режиму.
const MEASUREMENT_RUNS = 10

// Формування локальної календарної дати YYYY-MM-DD.
const formatLocalDate = date => {

    const year = date.getFullYear()
    const month = String(date.getMonth() + 1).padStart(2, '0')
    const day = String(date.getDate()).padStart(2, '0')

    return `${year}-${month}-${day}`
}

// Створення тестових даних.
const createFixture = ({
    activityCount = 1,
    userCount = 1
} = {}) => {

    if (
        !Number.isSafeInteger(activityCount) ||
        activityCount < 1
    ) {
        throw new RangeError('Invalid activityCount.')
    }

    if (
        !Number.isSafeInteger(userCount) ||
        userCount < 1
    ) {
        throw new RangeError('Invalid userCount.')
    }

    // 1. Створюємо онлайн-користувачів.

    const users = Array.from(
        { length: userCount },
        (_, index) => ({
            _id: `user-${index + 1}`,
            login: `gpu-test-user-${index + 1}`,
            currentSettings: {
                notificationsDelay: []
            }
        })
    )

    // Кожен користувач має доступ до проєкту
    // та всіх його активностей.

    const createUserList = () => users.map(user => ({
        id: user._id,
        access: 0
    }))

    // 2. Створюємо активності.

    const activities = Array.from(
        { length: activityCount },
        (_, index) => {

            const weekdayRepeat = index % 2 === 1

            const endDate = weekdayRepeat
                ? new Date(
                    TEST_NOW.getFullYear(),
                    TEST_NOW.getMonth(),
                    TEST_NOW.getDate() + 14
                )
                : TEST_NOW

            return {
                _id: `activity-${index + 1}`,
                deleted: false,

                startDate: formatLocalDate(TEST_NOW),
                endDate: formatLocalDate(endDate),

                startTime: '10:02',

                isTimed: true,
                repeat: weekdayRepeat,

                ...(weekdayRepeat
                    ? {
                        days: [
                            'Mo', 'Tue', 'Wed', 'Thu',
                            'Fri', 'Sat', 'Sun'
                        ]
                    }
                    : {}
                ),

                userList: createUserList(),

                activities: []
            }
        }
    )

    // 3. Створюємо проєкт.

    const project = {
        _id: 'project-1',
        deleted: false,

        userList: createUserList(),

        activities
    }

    // 4. Створюємо WebSocket-клієнтів.

    const clients = new Map(
        users.map((user, index) => [
            `session-token-${index + 1}`,
            {
                socket: {
                    readyState: 1
                },
                login: user.login
            }
        ])
    )

    // 5. Початковий стан конвеєра.

    const state = {
        buffer: new Map(),
        previousMatrices: new Map(),
        previousOnlineUserIds: null,
        previousProjectIds: new Set()
    }

    return {
        users,
        project,
        clients,
        state
    }
}

// Запуск повного конвеєра сповіщень.
const runPipeline = async ({
    fixture,
    callGPU = null
} = {}) => {

    const timings = []

    const result = await handleNotifications({

        clients: fixture.clients,
        state: fixture.state,

        // Імітація отримання користувачів із БД.
        getUsersByLogins: async logins => {
            assert.deepEqual(
                logins,
                fixture.users.map(user => user.login)
            )

            return fixture.users
        },

        // Імітація отримання проєктів із БД.
        getProjectsByUserIds: async userIds => {
            assert.deepEqual(
                userIds,
                fixture.users.map(user => user._id)
            )

            return [fixture.project]
        },

        now: TEST_NOW,
        period: TEST_PERIOD_MINUTES,

        // null — CPU-режим.
        // function — GPU-режим.
        callGPU,

        onTiming: timing => timings.push(timing),
    })

    return {
        result,
        state: fixture.state,
        timings
    }
}

// Виконання ComputeTask через C++ Native Plugin.
//
// Завдання передається до C++,
// де послідовно виконуються OpenCL-інструкції.
//
// Результат фактичних GPU-обчислень
// повертається до Node.js через callback.

const createNativeCallGPU = results => async task => {

    const result = await new Promise((resolve, reject) => {

        native.executeComputeTask(task, (error, output) => {

            if (error) {
                reject(error)
                return
            }

            resolve(output)
        })
    })

    results.push(result)

    return result
}

const validatePipelineResult = (
    run,
    activityCount,
    userCount
) => {

    const matrix = run.result.dispatchMatrix

    assert.deepEqual(
        matrix.notificationTypes,
        ['activityStartsSoon']
    )

    const objectIds = matrix.objectIds[0]
    const actions = matrix.actions[0]
    const recipients = matrix.recipientUserIds[0]

    assert.equal(objectIds.length, activityCount)
    assert.equal(actions.length, activityCount)
    assert.equal(recipients.length, activityCount)

    assert.equal(
        run.result.dispatchContext.onlineUsers.length,
        userCount
    )

    assert.equal(run.state.previousProjectIds.size, 1)

    for (let i = 0; i < activityCount; i++) {

        assert.equal(
            objectIds[i],
            `activity-${i + 1}`
        )

        assert.equal(actions[i], 1)

        assert.equal(recipients[i].length, userCount)

        assert.equal(recipients[i][0], 'user-1')

        assert.equal(
            recipients[i][userCount - 1],
            `user-${userCount}`
        )
    }
}

const validateGpuResults = (
    results,
    activityCount,
    userCount
) => {

    const simpleCount = Math.ceil(activityCount / 2)
    const weekdayCount = Math.floor(activityCount / 2)

    // Перший ComputeTask завжди виконується.
    // Другий потрібен лише за наявності weekdayItems.
    // Два останні виконуються завжди.

    const expectedTaskCount = weekdayCount > 0 ? 4 : 3

    assert.equal(
        results.length,
        expectedTaskCount,
        'Unexpected number of GPU ComputeTasks.'
    )

    let resultIndex = 0

    // ========================================
    // 1. Одноразові активності та інтервали.
    // ========================================

    const occurrenceResults = results[resultIndex++]

    assert.deepEqual(
        Object.keys(occurrenceResults).sort(),
        ['candidateOrdinals', 'simpleValid']
    )

    const {
        simpleValid,
        candidateOrdinals
    } = occurrenceResults

    assert.ok(
        simpleValid instanceof Uint8Array,
        'simpleValid must be Uint8Array.'
    )

    assert.ok(
        candidateOrdinals instanceof Float32Array,
        'candidateOrdinals must be Float32Array.'
    )

    assert.equal(
        simpleValid.length,
        simpleCount
    )

    // У поточному fixture немає повторень через N днів.
    assert.equal(
        candidateOrdinals.length,
        0
    )

    assert.ok(
        Array.from(simpleValid).every(value => value === 1),
        'Invalid simpleValid values.'
    )

    // ========================================
    // 2. Повторення у вибрані дні тижня.
    // ========================================

    if (weekdayCount > 0) {

        const weekdayMatches = results[resultIndex++]

        assert.ok(
            Array.isArray(weekdayMatches),
            'weekdayMatches must be a regular JavaScript Array.'
        )

        const expectedCandidateCount = weekdayCount * 8

        assert.equal(
            weekdayMatches.length,
            expectedCandidateCount
        )

        assert.ok(
            weekdayMatches.every(value => value === 1),
            'Invalid weekdayMatches values.'
        )
    }

    // ========================================
    // 3. Перевірка часового обмеження.
    // ========================================

    const conditions = results[resultIndex++]

    assert.ok(
        Array.isArray(conditions),
        'Conditions must be a regular JavaScript Array.'
    )

    assert.equal(
        conditions.length,
        activityCount
    )

    assert.ok(
        conditions.every(value => value === 1),
        'Invalid GPU condition values.'
    )

    // ========================================
    // 4. Вибір отримувачів.
    // ========================================

    const recipients = results[resultIndex++]

    assert.equal(
        recipients.length,
        activityCount * userCount,
        'Invalid result length for selectActivityNotificationRecipientsGPU.'
    )

    assert.ok(
        Array.from(recipients).every(value => value === 1),
        'Invalid GPU recipient values.'
    )

    assert.equal(
        resultIndex,
        results.length,
        'Some GPU ComputeTask results were not validated.'
    )
}

const main = async () => {

    const records = []

    // ========================================
    // 1. Ініціалізація OpenCL
    // ========================================

    console.log('\nInitializing OpenCL...')

    const initialization = native.initializeOpenCL(
        kernelSource,
        2
    )
    assert.equal(
        initialization.status,
        0,
        initialization.error || 'OpenCL initialization failed.'
    )

    console.log('OpenCL initialized.')

    try {

        // ========================================
        // 2. Допоміжна функція одного запуску
        // ========================================

        const executeRun = async (
            mode,
            activityCount,
            userCount
        ) => {

            // Fixture створюється поза вимірюванням.
            const fixture = createFixture({
                activityCount,
                userCount
            })

            const gpuResults = []

            const callGPU = (mode === 'GPU')
                ? createNativeCallGPU(gpuResults)
                : null

            const start = performance.now()

            const run = await runPipeline({
                fixture,
                callGPU
            })

            const totalMs = performance.now() - start

            // Перевірки виконуються поза таймером.
            validatePipelineResult(
                run,
                activityCount,
                userCount
            )

            if (mode === 'GPU') {
                validateGpuResults(
                    gpuResults,
                    activityCount,
                    userCount
                )
            }

            const getStageTime = stage => {

                const timing = run.timings.find(
                    item => item.stage === stage
                )

                assert.ok(
                    timing,
                    `Missing timing for stage ${stage}.`
                )

                return timing.durationMs
            }

            return {
                activityCount,
                userCount,
                pairCount: activityCount * userCount,
                mode,

                totalMs,

                conditionCheckerMs: getStageTime('conditionChecker'),
                recipientSelectionMs: getStageTime('recipientSelection')
            }
        }

        // ========================================
        // 3. Експерименти
        // ========================================

        for (const scenario of SCENARIOS) {

            const {
                activityCount,
                userCount
            } = scenario

            const pairCount = activityCount * userCount

            console.log('\n========================================')
            console.log(`Activities: ${activityCount}, Users: ${userCount}, Pairs: ${pairCount}`)
            console.log('========================================')

            // ------------------------------------
            // Прогрів
            // ------------------------------------

            for (let i = 0; i < WARMUP_RUNS; i++) {

                const order = (i % 2 === 0)
                    ? ['CPU', 'GPU']
                    : ['GPU', 'CPU']

                for (const mode of order) {
                    await executeRun(
                        mode,
                        activityCount,
                        userCount
                    )
                }
            }

            console.log('Warm-up completed.')

            // ------------------------------------
            // Вимірювання
            // ------------------------------------

            for (
                let repetition = 1;
                repetition <= MEASUREMENT_RUNS;
                repetition++
            ) {

                // Чергуємо порядок запусків.
                const order = (repetition % 2 === 1)
                    ? ['CPU', 'GPU']
                    : ['GPU', 'CPU']

                for (const mode of order) {

                    const result = await executeRun(
                        mode,
                        activityCount,
                        userCount
                    )

                    records.push({
                        ...result,
                        repetition
                    })
                }
            }

            console.log(`Completed ${MEASUREMENT_RUNS} measurements per mode.`)
        }

    }
    finally {

        // ========================================
        // 4. Звільнення OpenCL
        // ========================================

        native.disposeOpenCL()

        console.log('\nOpenCL session disposed.')
    }

    // ========================================
    // 5. Обчислення медіан
    // ========================================

    const median = values => {
        const sorted = [...values].sort((a, b) => a - b)
        const middle = Math.floor(sorted.length / 2)
        if (sorted.length % 2 === 0) {
            return (sorted[middle - 1] + sorted[middle]) / 2
        }
        return sorted[middle]
    }

    const summary = []

    for (const scenario of SCENARIOS) {

        const {
            activityCount,
            userCount
        } = scenario

        const scenarioRecords = records.filter(
            item =>
                item.activityCount === activityCount &&
                item.userCount === userCount
        )

        const cpu = scenarioRecords.filter(
            item => item.mode === 'CPU'
        )

        const gpu = scenarioRecords.filter(
            item => item.mode === 'GPU'
        )

        const cpuTotal = median(cpu.map(item => item.totalMs))
        const gpuTotal = median(gpu.map(item => item.totalMs))

        const cpuChecker = median(cpu.map(item => item.conditionCheckerMs))
        const gpuChecker = median(gpu.map(item => item.conditionCheckerMs))

        const cpuRecipients = median(cpu.map(item => item.recipientSelectionMs))
        const gpuRecipients = median(gpu.map(item => item.recipientSelectionMs))

        summary.push({
            activities: activityCount,
            users: userCount,
            pairs: activityCount * userCount,

            cpuTotalMs: Number(cpuTotal.toFixed(3)),
            gpuTotalMs: Number(gpuTotal.toFixed(3)),
            cpuGpuTotalRatio: Number((cpuTotal / gpuTotal).toFixed(3)),

            cpuCheckerMs: Number(cpuChecker.toFixed(3)),
            gpuCheckerMs: Number(gpuChecker.toFixed(3)),
            cpuGpuCheckerRatio: Number((cpuChecker / gpuChecker).toFixed(3)),

            cpuRecipientsMs: Number(cpuRecipients.toFixed(3)),
            gpuRecipientsMs: Number(gpuRecipients.toFixed(3)),
            cpuGpuRecipientsRatio: Number((cpuRecipients / gpuRecipients).toFixed(3))
        })
    }

    console.log('\n========================================')
    console.log('BENCHMARK SUMMARY (MEDIAN)')
    console.log('========================================')

    console.table(summary)

    // ========================================
    // 6. Збереження всіх вимірювань у CSV
    // ========================================

    const summaryColumns = [
        'activities',
        'users',
        'pairs',
        'cpuTotalMs',
        'gpuTotalMs',
        'cpuCheckerMs',
        'gpuCheckerMs',
        'cpuRecipientsMs',
        'gpuRecipientsMs',
        'cpuGpuTotalRatio',
        'cpuGpuCheckerRatio',
        'cpuGpuRecipientsRatio'
    ]

    const summaryCsv = [
        summaryColumns.join(','),
        ...summary.map(row =>
            summaryColumns.map(column => row[column]).join(',')
        )
    ].join('\r\n')

    const summaryPath = path.resolve(
        __dirname,
        'notifications-benchmark-summary.csv'
    )

    fs.writeFileSync(summaryPath, summaryCsv + '\r\n', 'utf8')

    console.log('Summary CSV:', summaryPath)
}

main().catch(error => {
    console.error(
        'Notification benchmark failed:',
        error
    )
    process.exitCode = 1
})
