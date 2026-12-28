const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')

const native = require('../../build/Release/gpu_native.node')

const kernelPath = path.resolve(
    __dirname,
    '../../kernels/compute.cl'
)

const kernelSource = fs.readFileSync(kernelPath, 'utf8')

// ============================================================
// Допоміжні функції
// ============================================================

const createTask = (
    inputs,
    operation,
    outputValueType,
    operandIndexes,
    details = { d: 1 }
) => ({
    inputs,

    instructions: [
        {
            operation,
            input: operandIndexes.map(index => [0, index]),
            outputType: 'array',
            outputValueType
        }
    ],

    result: {
        index: 0,
        type: 'array',
        valueType: outputValueType,
        details
    }
})

const executeComputeTask = task => new Promise((resolve, reject) => {
    native.executeComputeTask(task, (error, result) => {
        if (error) {
            reject(error)
            return
        }
        resolve(result)
    })
})

const runTest = async (name, task, expected) => {

    const result = await executeComputeTask(task)

    assert.deepEqual(
        result,
        expected,
        `${name}: unexpected GPU result`
    )

    console.log(`${name} passed.`)
}

// ============================================================
// Тести операцій
// ============================================================

const tests = [
    // --------------------------------------------------------
    // Comparison
    // --------------------------------------------------------
    [
        'less_i64',
        createTask(
            [
                {
                    data: BigInt64Array.from([1n, 4n, -2n]),
                    type: 'array',
                    valueType: 'int64'
                },
                {
                    data: 2n,
                    type: 'val',
                    valueType: 'int64'
                }
            ],
            'less',
            'boolean',
            [0, 1]
        ),
        [1, 0, 1]
    ],
    [
        'less_f32',
        createTask(
            [
                {
                    data: Float32Array.from([1.5, 2.5, -0.5]),
                    type: 'array',
                    valueType: 'float32'
                },
                {
                    data: 1.5,
                    type: 'val',
                    valueType: 'float32'
                }
            ],
            'less',
            'boolean',
            [0, 1]
        ),
        [0, 0, 1]
    ],
    [
        'bigger_f32',
        createTask(
            [
                {
                    data: Float32Array.from([1.5, 2.5, -0.5]),
                    type: 'array',
                    valueType: 'float32'
                },
                {
                    data: 1.5,
                    type: 'val',
                    valueType: 'float32'
                }
            ],
            'bigger',
            'boolean',
            [0, 1]
        ),
        [0, 1, 0]
    ],
    [
        'max_i32',
        createTask(
            [
                {
                    data: Int32Array.from([1, 7, -4]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    data: 3,
                    type: 'val',
                    valueType: 'int32'
                }
            ],
            'max',
            'int32',
            [0, 1]
        ),
        [3, 7, 3]
    ],
    // --------------------------------------------------------
    // Arithmetic
    // --------------------------------------------------------
    [
        'add_i32_f32',
        createTask(
            [
                {
                    data: Int32Array.from([1, -2, 5]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    data: 0.5,
                    type: 'val',
                    valueType: 'float32'
                }
            ],
            'add',
            'float32',
            [0, 1]
        ),
        [1.5, -1.5, 5.5]
    ],
    [
        'subtract_i32',
        createTask(
            [
                {
                    data: Int32Array.from([5, 2, -3]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    data: 2,
                    type: 'val',
                    valueType: 'int32'
                }
            ],
            'subtract',
            'int32',
            [0, 1]
        ),
        [3, 0, -5]
    ],
    [
        'subtract_i64',
        createTask(
            [
                {
                    data: BigInt64Array.from([5000000000n, 2n, -5n]),
                    type: 'array',
                    valueType: 'int64'
                },
                {
                    data: 2n,
                    type: 'val',
                    valueType: 'int64'
                }
            ],
            'subtract',
            'int64',
            [0, 1]
        ),
        [4999999998n, 0n, -7n]
    ],
    [
        'subtract_f32',
        createTask(
            [
                {
                    data: Float32Array.from([5.5, 2.25, -3.5]),
                    type: 'array',
                    valueType: 'float32'
                },
                {
                    data: 0.5,
                    type: 'val',
                    valueType: 'float32'
                }
            ],
            'subtract',
            'float32',
            [0, 1]
        ),
        [5, 1.75, -4]
    ],
    [
        'multiply_f32_i32',
        createTask(
            [
                {
                    data: Float32Array.from([1.5, -2.5, 0.25]),
                    type: 'array',
                    valueType: 'float32'
                },
                {
                    data: 4,
                    type: 'val',
                    valueType: 'int32'
                }
            ],
            'multiply',
            'float32',
            [0, 1]
        ),
        [6, -10, 1]
    ],
    [
        'divide_i32',
        createTask(
            [
                {
                    data: Int32Array.from([7, 9, -5]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    data: 2,
                    type: 'val',
                    valueType: 'int32'
                }
            ],
            'divide',
            'float32',
            [0, 1]
        ),
        [3.5, 4.5, -2.5]
    ],
    [
        'divide_i64_f32',
        createTask(
            [
                {
                    data: BigInt64Array.from([15000n, 30000n, -6000n]),
                    type: 'array',
                    valueType: 'int64'
                },
                {
                    data: 2,
                    type: 'val',
                    valueType: 'float32'
                }
            ],
            'divide',
            'float32',
            [0, 1]
        ),

        [7500, 15000, -3000]
    ],
    [
        'ceil_f32',
        createTask(
            [
                {
                    data: Float32Array.from([1.25, -1.25, 2]),
                    type: 'array',
                    valueType: 'float32'
                }
            ],
            'ceil',
            'float32',
            [0]
        ),

        [2, -1, 2]
    ],
    // --------------------------------------------------------
    // Logic
    // --------------------------------------------------------
    [
        'and_bool',
        createTask(
            [
                {
                    data: Uint8Array.from([1, 1, 0, 0]),
                    type: 'array',
                    valueType: 'boolean'
                },
                {
                    data: Uint8Array.from([1, 0, 1, 0]),
                    type: 'array',
                    valueType: 'boolean'
                }
            ],
            'and',
            'boolean',
            [0, 1]
        ),

        [1, 0, 0, 0]
    ],
    // --------------------------------------------------------
    // Specialized
    // --------------------------------------------------------
    [
        'has_i32',
        createTask(
            [
                {
                    // Дні кандидатів.
                    data: Int32Array.from([1, 2, 3, 5, 7]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    // Вибрані дні для двох власників.
                    data: Int32Array.from([1, 3, 2, 5]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    // Межі діапазонів у selectedWeekdays.
                    data: Int32Array.from([0, 2, 4]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    // Власник кожного кандидата.
                    data: Int32Array.from([0, 0, 0, 1, 1]),
                    type: 'array',
                    valueType: 'int32'
                }
            ],
            'has',
            'boolean',
            [0, 1, 2, 3]
        ),

        [1, 0, 1, 1, 0]
    ],
    [
        'ancestor_access',
        createTask(
            [
                {
                    // Матриця власних доступів:
                    // node 0: [1, 1]
                    // node 1: [1, 0]
                    // node 2: [0, 1]
                    data: Uint8Array.from([1, 1, 1, 0, 0, 1]),
                    type: 'array',
                    valueType: 'boolean'
                },
                {
                    // node 0 — корінь.
                    // node 1 -> node 0.
                    // node 2 -> node 1.
                    data: Int32Array.from([-1, 0, 1]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    data: 3,
                    type: 'val',
                    valueType: 'int32'
                },
                {
                    data: 2,
                    type: 'val',
                    valueType: 'int32'
                }
            ],
            'ancestorAccess',
            'boolean',
            [0, 1, 2, 3],
            {
                d: 2,
                rows: 3,
                columns: 2
            }
        ),

        // Результат зберігається у плоскому row-major масиві.
        [1, 1, 1, 0, 0, 0]
    ],
    [
        'activity_ancestor_access',
        createTask(
            [
                {
                    // project:  [0, 0]
                    // activity1: [0, -1]
                    // activity2: [-1, 0]
                    data: Int32Array.from([
                        0, 0,
                        0, -1,
                        -1, 0
                    ]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    // node 0 — project.
                    // node 1 -> node 0.
                    // node 2 -> node 0.
                    data: Int32Array.from([-1, 0, 0]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    // Обробляємо тільки activity1 та activity2.
                    data: Int32Array.from([1, 2]),
                    type: 'array',
                    valueType: 'int32'
                },
                {
                    data: 3,
                    type: 'val',
                    valueType: 'int32'
                },
                {
                    data: 2,
                    type: 'val',
                    valueType: 'int32'
                }
            ],
            'activityAncestorAccess',
            'boolean',
            [0, 1, 2, 3, 4],
            {
                d: 2,
                rows: 2,
                columns: 2
            }
        ),

        // activity1: user1 доступний, user2 — ні.
        // activity2: user1 недоступний, user2 — доступний.
        [1, 0, 0, 1]
    ]
]

// ============================================================
// Запуск
// ============================================================

const main = async () => {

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

        for (const [name, task, expected] of tests) {
            await runTest(name, task, expected)
        }

        console.log('')
        console.log(`All ${tests.length} remaining operation tests passed.`)
    }
    finally {
        native.disposeOpenCL()
        console.log('OpenCL session disposed.')
    }
}

main().catch(error => {
    console.error('Operation smoke test failed:', error)
    process.exitCode = 1
})
