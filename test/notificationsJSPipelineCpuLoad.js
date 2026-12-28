const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')

const { Worker } = require('node:worker_threads')
const { performance } = require('node:perf_hooks')

const native = require('../build/Release/gpu_native.node')

const { handleNotifications } = require('../js/handleNotifications')

// ============================================================
// Налаштування
// ============================================================

const kernelPath = path.resolve(
    __dirname,
    '../kernels/compute.cl'
)

const kernelSource = fs.readFileSync(kernelPath, 'utf8')

const TEST_NOW = new Date(2026, 11, 24, 10, 0, 0, 0)
const TEST_PERIOD_MINUTES = 5

// Кількість прогрівальних запусків кожного режиму.
const WARMUP_RUNS = 2

// Кількість вимірюваних запусків кожного режиму.
const MEASUREMENT_RUNS = 10

// Кількість ітерацій одного циклу фонового worker.
// Перевірка сигналу зупинки виконується після кожного циклу.
const CPU_WORKER_CHUNK_ITERATIONS = 100000

// Час на запуск workers перед початком тестування.
const CPU_WORKER_STARTUP_DELAY_MS = 200

// Розміри тестових наборів.
// Обрані великі сценарії, де GPU наближається до CPU.
const SCENARIOS = [
    { activityCount: 5000, userCount: 32 },  // 160 000 пар
    { activityCount: 1000, userCount: 250 }, // 250 000 пар
    { activityCount: 1000, userCount: 300 }, // 300 000 пар
    { activityCount: 1000, userCount: 400 }, // 400 000 пар
    { activityCount: 1000, userCount: 500 }, // 500 000 пар
    { activityCount: 1000, userCount: 600 } // 600 000 пар
]

// Рівні додаткового фонового CPU-навантаження.
const LOAD_LEVELS = [
    {
        name: 'L0',
        workerCount: 0
    },
    {
        name: 'L1',
        workerCount: 1
    },
    {
        name: 'L2',
        workerCount: 2
    },
    {
        name: 'L3',
        workerCount: 3
    }
]

// ============================================================
// Фоновий CPU worker
// ============================================================

// Worker виконує обчислювальний цикл у власному потоці.
// Спільний SharedArrayBuffer використовується для сигналу
// зупинки та збереження проміжного стану обчислень.
//
// Фоновий цикл не використовує дисковий ввід-вивід,
// мережу або додаткові великі масиви.

const CPU_WORKER_SOURCE = `
const {
    parentPort,
    workerData
} = require('node:worker_threads')

const control = new Int32Array(
    workerData.controlBuffer
)

let value = (
    0x6D2B79F5 ^
    (workerData.workerId * 0x9E3779B9)
) | 0

// Повідомляємо основному потоку,
// що worker готовий до роботи.
parentPort.postMessage({
    type: 'ready'
})

// Обчислювальне навантаження.
while (Atomics.load(control, 0) === 0) {

    for (
        let i = 0;
        i < workerData.chunkIterations;
        i++
    ) {
        value = Math.imul(
            value ^ (value >>> 15),
            2246822519
        )

        value = Math.imul(
            value ^ (value >>> 13),
            3266489917
        )

        value ^= value >>> 16
    }

    // Запис проміжного результату у спільну пам'ять.
    // Це також забезпечує наявність спостережуваного
    // результату виконання обчислювального циклу.
    Atomics.store(
        control,
        workerData.workerId + 1,
        value
    )
}
`

// ============================================================
// Допоміжні функції CPU workers
// ============================================================

const delay = milliseconds => new Promise(resolve => {
    setTimeout(resolve, milliseconds)
})

// Очікування повідомлення про готовність worker.
const waitForWorkerReady = worker => new Promise((resolve, reject) => {

    const cleanup = () => {
        worker.off('message', onMessage)
        worker.off('error', onError)
        worker.off('exit', onExit)
    }

    const onMessage = message => {

        if (message?.type !== 'ready') {
            return
        }

        cleanup()
        resolve()
    }

    const onError = error => {
        cleanup()
        reject(error)
    }

    const onExit = code => {

        cleanup()

        reject(
            new Error(
                `CPU worker exited before becoming ready. Exit code: ${code}`
            )
        )
    }

    worker.on('message', onMessage)
    worker.on('error', onError)
    worker.on('exit', onExit)
})

// Запуск заданої кількості фонових CPU workers.
const startCpuLoad = async workerCount => {

    if (
        !Number.isSafeInteger(workerCount) ||
        workerCount < 0
    ) {
        throw new RangeError('Invalid CPU worker count.')
    }

    if (workerCount === 0) {
        return {
            workerCount: 0,
            control: null,
            workerStates: [],
            stopping: false
        }
    }

    // Індекс 0 — сигнал зупинки.
    // Наступні індекси — проміжні результати workers.
    const controlBuffer = new SharedArrayBuffer(
        Int32Array.BYTES_PER_ELEMENT * (workerCount + 1)
    )

    const control = new Int32Array(controlBuffer)

    const load = {
        workerCount,
        control,
        workerStates: [],
        stopping: false
    }

    try {

        const readyPromises = []

        for (
            let workerId = 0;
            workerId < workerCount;
            workerId++
        ) {

            const worker = new Worker(
                CPU_WORKER_SOURCE,
                {
                    eval: true,

                    workerData: {
                        controlBuffer,
                        workerId,
                        chunkIterations: CPU_WORKER_CHUNK_ITERATIONS
                    }
                }
            )

            const state = {
                worker,
                error: null,
                exitCode: null,
                exitPromise: null
            }

            // Фіксуємо помилки worker.
            worker.on('error', error => {
                state.error = error
            })

            // Зберігаємо код завершення потоку.
            state.exitPromise = new Promise(resolve => {

                worker.once('exit', code => {
                    state.exitCode = code
                    resolve(code)
                })
            })

            load.workerStates.push(state)

            readyPromises.push(
                waitForWorkerReady(worker)
            )
        }

        // Чекаємо готовності всіх workers.
        await Promise.all(readyPromises)

        // Даємо потокам почати виконання фонового циклу.
        await delay(CPU_WORKER_STARTUP_DELAY_MS)

        assertCpuLoadHealthy(load)

        return load
    }
    catch (error) {

        // У разі помилки зупиняємо вже створені workers.
        Atomics.store(control, 0, 1)

        await Promise.all(
            load.workerStates.map(
                state => state.worker.terminate().catch(() => 0)
            )
        )

        throw error
    }
}

// Перевірка працездатності фонових workers.
const assertCpuLoadHealthy = load => {

    if (!load || load.workerCount === 0) {
        return
    }

    for (const state of load.workerStates) {

        if (state.error) {
            throw new Error(
                `CPU worker failed: ${state.error.message}`
            )
        }

        if (
            state.exitCode !== null &&
            !load.stopping
        ) {
            throw new Error(
                `CPU worker stopped unexpectedly. Exit code: ${state.exitCode}`
            )
        }
    }
}

// Зупинка фонових CPU workers.
const stopCpuLoad = async load => {

    if (
        !load ||
        load.workerCount === 0
    ) {
        return
    }

    load.stopping = true

    // Передаємо всім workers сигнал зупинки.
    Atomics.store(load.control, 0, 1)

    // Чекаємо фактичного завершення потоків.
    const exitCodes = await Promise.all(
        load.workerStates.map(
            state => state.exitPromise
        )
    )

    for (let i = 0; i < load.workerStates.length; i++) {

        const state = load.workerStates[i]
        const exitCode = exitCodes[i]

        if (state.error) {
            throw new Error(
                `CPU worker failed: ${state.error.message}`
            )
        }

        if (exitCode !== 0) {
            throw new Error(
                `CPU worker exited with code ${exitCode}.`
            )
        }
    }
}

// ============================================================
// Формування тестових даних
// ============================================================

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

// ============================================================
// Запуск повного конвеєра сповіщень
// ============================================================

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

        onTiming: timing => timings.push(timing)
    })

    return {
        result,
        state: fixture.state,
        timings
    }
}

// ============================================================
// Виконання ComputeTask через C++ Native Plugin
// ============================================================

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

// ============================================================
// Перевірка результатів конвеєра
// ============================================================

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

// ============================================================
// Перевірка результатів GPU ComputeTask
// ============================================================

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

// ============================================================
// Один запуск CPU або GPU конвеєра
// ============================================================

const executeRun = async (
    mode,
    activityCount,
    userCount,
    cpuLoad
) => {

    // Перевіряємо, що фонові workers продовжують працювати.
    assertCpuLoadHealthy(cpuLoad)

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

    // Перевіряємо працездатність workers після конвеєра.
    assertCpuLoadHealthy(cpuLoad)

    // Перевірки результатів виконуються поза таймером.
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

// ============================================================
// Допоміжні функції статистики та CSV
// ============================================================

const median = values => {

    assert.ok(
        values.length > 0,
        'Cannot calculate median of an empty array.'
    )

    const sorted = [...values].sort((a, b) => a - b)

    const middle = Math.floor(sorted.length / 2)

    if (sorted.length % 2 === 0) {

        return (
            sorted[middle - 1] +
            sorted[middle]
        ) / 2
    }

    return sorted[middle]
}

const toCsv = (columns, rows) => {

    const escapeCsvValue = value => {

        if (value === null || value === undefined) {
            return ''
        }

        const text = String(value)

        if (
            text.includes(',') ||
            text.includes('"') ||
            text.includes('\n')
        ) {
            return `"${text.replaceAll('"', '""')}"`
        }

        return text
    }

    return [
        columns.join(','),

        ...rows.map(row =>
            columns
                .map(column => escapeCsvValue(row[column]))
                .join(',')
        )
    ].join('\r\n') + '\r\n'
}

// ============================================================
// Основний запуск
// ============================================================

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
        // 2. Сценарії навантаження
        // ========================================

        for (
            let scenarioIndex = 0;
            scenarioIndex < SCENARIOS.length;
            scenarioIndex++
        ) {

            const scenario = SCENARIOS[scenarioIndex]

            const {
                activityCount,
                userCount
            } = scenario

            const pairCount = activityCount * userCount

            console.log('\n========================================')
            console.log(
                `Activities: ${activityCount}, ` +
                `Users: ${userCount}, ` +
                `Pairs: ${pairCount}`
            )
            console.log('========================================')

            // Циклічно змінюємо порядок рівнів навантаження
            // між сценаріями, щоб зменшити вплив постійного
            // порядку L0 -> L1 -> L2 на результати.
            const shift = scenarioIndex % LOAD_LEVELS.length

            const orderedLoadLevels = [
                ...LOAD_LEVELS.slice(shift),
                ...LOAD_LEVELS.slice(0, shift)
            ]

            // ------------------------------------
            // 2.1. Різні рівні фонового навантаження
            // ------------------------------------

            for (const loadLevel of orderedLoadLevels) {

                console.log('\n----------------------------------------')
                console.log(
                    `${loadLevel.name}: ` +
                    `background CPU workers = ${loadLevel.workerCount}`
                )
                console.log('----------------------------------------')

                // Запускаємо фонові потоки до прогріву.
                const cpuLoad = await startCpuLoad(
                    loadLevel.workerCount
                )

                try {

                    // --------------------------------
                    // 2.2. Прогрів
                    // --------------------------------

                    for (
                        let i = 0;
                        i < WARMUP_RUNS;
                        i++
                    ) {

                        const order = (i % 2 === 0)
                            ? ['CPU', 'GPU']
                            : ['GPU', 'CPU']

                        for (const mode of order) {

                            await executeRun(
                                mode,
                                activityCount,
                                userCount,
                                cpuLoad
                            )
                        }
                    }

                    console.log('Warm-up completed.')

                    // --------------------------------
                    // 2.3. Вимірювання
                    // --------------------------------

                    for (
                        let repetition = 1;
                        repetition <= MEASUREMENT_RUNS;
                        repetition++
                    ) {

                        // Чергуємо порядок CPU/GPU.
                        const order = (repetition % 2 === 1)
                            ? ['CPU', 'GPU']
                            : ['GPU', 'CPU']

                        for (const mode of order) {

                            const result = await executeRun(
                                mode,
                                activityCount,
                                userCount,
                                cpuLoad
                            )

                            records.push({
                                loadLevel: loadLevel.name,
                                backgroundWorkers: loadLevel.workerCount,

                                ...result,

                                repetition
                            })
                        }
                    }

                    console.log(
                        `Completed ${MEASUREMENT_RUNS} measurements per mode.`
                    )
                }
                finally {

                    // Фонове навантаження вимикається
                    // після завершення обох режимів.
                    await stopCpuLoad(cpuLoad)

                    console.log(
                        `Background CPU workers stopped (${loadLevel.name}).`
                    )
                }
            }
        }
    }
    finally {

        // ========================================
        // 3. Звільнення OpenCL
        // ========================================

        native.disposeOpenCL()

        console.log('\nOpenCL session disposed.')
    }

    // ========================================
    // 4. Обчислення медіан
    // ========================================

    const summary = []

    for (const scenario of SCENARIOS) {

        const {
            activityCount,
            userCount
        } = scenario

        for (const loadLevel of LOAD_LEVELS) {

            const scenarioRecords = records.filter(
                item =>
                    item.activityCount === activityCount &&
                    item.userCount === userCount &&
                    item.loadLevel === loadLevel.name
            )

            const cpu = scenarioRecords.filter(
                item => item.mode === 'CPU'
            )

            const gpu = scenarioRecords.filter(
                item => item.mode === 'GPU'
            )

            assert.equal(
                cpu.length,
                MEASUREMENT_RUNS,
                `Invalid CPU measurement count for ${loadLevel.name}.`
            )

            assert.equal(
                gpu.length,
                MEASUREMENT_RUNS,
                `Invalid GPU measurement count for ${loadLevel.name}.`
            )

            const cpuTotal = median(
                cpu.map(item => item.totalMs)
            )

            const gpuTotal = median(
                gpu.map(item => item.totalMs)
            )

            const cpuChecker = median(
                cpu.map(item => item.conditionCheckerMs)
            )

            const gpuChecker = median(
                gpu.map(item => item.conditionCheckerMs)
            )

            const cpuRecipients = median(
                cpu.map(item => item.recipientSelectionMs)
            )

            const gpuRecipients = median(
                gpu.map(item => item.recipientSelectionMs)
            )

            summary.push({

                loadLevel: loadLevel.name,
                backgroundWorkers: loadLevel.workerCount,

                activities: activityCount,
                users: userCount,
                pairs: activityCount * userCount,

                cpuTotalMs: Number(cpuTotal.toFixed(3)),
                gpuTotalMs: Number(gpuTotal.toFixed(3)),
                cpuGpuTotalRatio: Number(
                    (cpuTotal / gpuTotal).toFixed(3)
                ),

                cpuCheckerMs: Number(cpuChecker.toFixed(3)),
                gpuCheckerMs: Number(gpuChecker.toFixed(3)),
                cpuGpuCheckerRatio: Number(
                    (cpuChecker / gpuChecker).toFixed(3)
                ),

                cpuRecipientsMs: Number(cpuRecipients.toFixed(3)),
                gpuRecipientsMs: Number(gpuRecipients.toFixed(3)),
                cpuGpuRecipientsRatio: Number(
                    (cpuRecipients / gpuRecipients).toFixed(3)
                )
            })
        }
    }

    // ========================================
    // 5. Виведення результатів
    // ========================================

    console.log('\n========================================')
    console.log('CPU LOAD BENCHMARK SUMMARY (MEDIAN)')
    console.log('========================================')

    console.table(summary)

    // ========================================
    // 6. Збереження підсумкової таблиці у CSV
    // ========================================

    const summaryColumns = [
        'loadLevel',
        'backgroundWorkers',

        'activities',
        'users',
        'pairs',

        'cpuTotalMs',
        'gpuTotalMs',
        'cpuGpuTotalRatio',

        'cpuCheckerMs',
        'gpuCheckerMs',
        'cpuGpuCheckerRatio',

        'cpuRecipientsMs',
        'gpuRecipientsMs',
        'cpuGpuRecipientsRatio'
    ]

    const summaryPath = path.resolve(
        __dirname,
        'notifications-benchmark-cpu-load-summary.csv'
    )

    fs.writeFileSync(
        summaryPath,
        toCsv(summaryColumns, summary),
        'utf8'
    )

    console.log('Summary CSV:', summaryPath)

    // ========================================
    // 7. Збереження окремих вимірювань у CSV
    // ========================================

    const rawColumns = [
        'loadLevel',
        'backgroundWorkers',

        'activityCount',
        'userCount',
        'pairCount',

        'mode',

        'totalMs',
        'conditionCheckerMs',
        'recipientSelectionMs',

        'repetition'
    ]

    const rawPath = path.resolve(
        __dirname,
        'notifications-benchmark-cpu-load-raw.csv'
    )

    fs.writeFileSync(
        rawPath,
        toCsv(rawColumns, records),
        'utf8'
    )

    console.log('Raw measurements CSV:', rawPath)
}

// ============================================================
// Обробка помилок
// ============================================================

main().catch(error => {

    console.error(
        '\nNotification CPU load benchmark failed:',
        error
    )

    process.exitCode = 1
})
