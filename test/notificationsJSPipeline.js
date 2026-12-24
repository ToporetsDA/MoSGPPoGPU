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

const TEST_NOW = new Date(2026, 11, 24, 10, 0, 0, 0)
const TEST_PERIOD_MINUTES = 5

// Формування локальної календарної дати YYYY-MM-DD.
const formatLocalDate = date => {

    const year = date.getFullYear()
    const month = String(date.getMonth() + 1).padStart(2, '0')
    const day = String(date.getDate()).padStart(2, '0')

    return `${year}-${month}-${day}`
}

// Створення тестових даних.
const createFixture = () => {

    const user = {
        _id: 'user-1',
        login: 'gpu-test-user',
        currentSettings: {
            notificationsDelay: []
        }
    }

    // Подія починається через дві хвилини після TEST_NOW.
    //
    // За стандартної затримки 5 хвилин вона потрапляє
    // у персональне вікно:
    //
    // (delay - period, delay] = (0, 5].

    const activity = {
        _id: 'activity-1',
        deleted: false,

        startDate: formatLocalDate(TEST_NOW),
        endDate: formatLocalDate(TEST_NOW),

        startTime: '10:02',

        isTimed: true,
        repeat: false,

        userList: [
            {
                id: user._id,
                access: 0
            }
        ],

        activities: []
    }

    const project = {
        _id: 'project-1',
        deleted: false,

        userList: [
            {
                id: user._id,
                access: 0
            }
        ],

        activities: [activity]
    }

    const socket = {
        readyState: 1
    }

    const clients = new Map([
        [
            'session-token-1',
            {
                socket,
                login: user.login
            }
        ]
    ])

    const state = {
        buffer: new Map(),
        previousMatrices: new Map(),
        previousOnlineUserIds: null,
        previousProjectIds: new Set()
    }

    return {
        user,
        project,
        socket,
        clients,
        state
    }
}

// Запуск повного конвеєра сповіщень.
const runPipeline = async ({ callGPU = null } = {}) => {

    const timings = []
    
    const fixture = createFixture()

    const result = await handleNotifications({

        clients: fixture.clients,
        state: fixture.state,

        // Імітація отримання користувачів із БД.
        getUsersByLogins: async logins => {
            assert.deepEqual(
                logins,
                [fixture.user.login]
            )
            return [fixture.user]
        },

        // Імітація отримання проєктів із БД.
        getProjectsByUserIds: async userIds => {
            assert.deepEqual(
                userIds,
                [fixture.user._id]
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

const createNativeCallGPU = (executedTasks) => async task => {

    const result = await new Promise((resolve, reject) => {

        native.executeComputeTask(task, (error, output) => {

            if (error) {
                reject(error)
                return
            }

            resolve(output)
        })
    })

    executedTasks.push({
        task,
        result
    })

    return result
}

const main = async () => {

    // ========================================
    // 1. Повний конвеєр у CPU-режимі
    // ========================================

    console.log('\n--- CPU notification pipeline ---')

    const cpuStart = performance.now()
    const cpuRun = await runPipeline()
    const cpuTotalTime = performance.now() - cpuStart

    const expectedDispatchMatrix = {
    notificationTypes: ['activityStartsSoon'],
    objectIds: [['activity-1']],
    actions: [[1]],
    recipientUserIds: [[['user-1']]]
}

    assert.deepEqual(
        cpuRun.result.dispatchMatrix,
        expectedDispatchMatrix
    )

    // Кількість онлайн-користувачів
    assert.equal(
        cpuRun.result.dispatchContext.onlineUsers.length,
        1
    )
    // Кількість отриманих проєктів
    // handleNotifications зберігає їхні ID у state
    assert.equal(
        cpuRun.state.previousProjectIds.size,
        1
    )

    console.log('CPU notification pipeline passed.')

    // ========================================
    // 2. Ініціалізація C++ / OpenCL
    // ========================================

    console.log('\n--- GPU notification pipeline ---')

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
        // 3. Повний конвеєр через handleNotifications
        // ========================================

        const executedTasks = []

        const gpuStart = performance.now()
        const gpuRun = await runPipeline({
            callGPU: createNativeCallGPU(executedTasks)
        })
        const gpuTotalTime = performance.now() - gpuStart

        // ========================================
        // 4. Перевірка фактичних GPU-результатів
        // ========================================

        assert.equal(executedTasks.length, 4)
        assert.deepEqual(
            executedTasks.map(item => item.result),
            [
                [1],
                [1],
                [1, 1],
                [1]
            ]
        )

        console.log('All four ComputeTasks executed on GPU.')

        // ========================================
        // 5. Перевірка результату конвеєра
        // ========================================

        assert.deepEqual(
            gpuRun.result.dispatchMatrix,
            expectedDispatchMatrix
        )

        console.log('GPU notification pipeline passed.')
        console.log('ComputeTasks executed:', executedTasks.length)
        console.log('Dispatch matrix validated.')

        console.log(`Total pipeline CPU: ${cpuTotalTime.toFixed(3)} ms`)
        console.table(cpuRun.timings)
        console.log(`Total pipeline GPU: ${gpuTotalTime.toFixed(3)} ms`)
        console.table(gpuRun.timings)

    }
    finally {
        native.disposeOpenCL()
        console.log('OpenCL session disposed.')
    }

    console.log('\nNotification pipeline integration tests passed.')
}


main().catch(error => {

    console.error(
        'Notification pipeline test failed:',
        error
    )

    process.exitCode = 1
})
