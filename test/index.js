
const fs = require('node:fs');
const path = require('node:path');

// Шлях до майбутнього скомпільованого C++ модуля.
const addonPath = path.resolve(
    __dirname,
    '../build/Release/gpu_native.node'
);

// Генерація тестових даних.
function generateTestData(count) {
    const a = new Int32Array(count);
    const b = new Int32Array(count);

    for (let i = 0; i < count; i++) {
        a[i] = i - 1000;
        b[i] = (i % 17) - 8;
    }

    return { a, b };
}

// Еталонне виконання на CPU.
function addArraysCPU(a, b) {
    const result = new Int32Array(a.length);

    for (let i = 0; i < a.length; i++) {
        result[i] = a[i] + b[i];
    }

    return result;
}

// Перевірка відповідності результатів.
function verifyResults(expected, actual) {
    if (expected.length !== actual.length) {
        return false;
    }

    for (let i = 0; i < expected.length; i++) {
        if (expected[i] !== actual[i]) {
            console.error(
                `Помилка на індексі ${i}: ` +
                `очікувалося ${expected[i]}, отримано ${actual[i]}`
            );

            return false;
        }
    }

    return true;
}

async function main() {
    // Кількість елементів тестового набору.
    const count = 4096;

    console.log(`Створення тестового набору: ${count} елементів`);

    const { a, b } = generateTestData(count);

    // Обчислення еталонного результату.
    const expected = addArraysCPU(a, b);

    console.log('Тестові дані згенеровано.');
    console.log('CPU-обчислення виконано.');

    // Перевіряємо наявність скомпільованого C++ модуля.
    if (!fs.existsSync(addonPath)) {
        console.log(
            'C++ модуль ще не зібрано. ' +
            'Виклик GPU поки пропущено.'
        );

        return;
    }

    // Завантаження нативного модуля.
    const gpuPlugin = require(addonPath);

    // Виклик OpenCL-обчислення через C++.
    const actual = await gpuPlugin.addArrays(a, b);

    // Перевірка результату GPU.
    if (verifyResults(expected, actual)) {
        console.log('Результат GPU відповідає еталонному CPU.');
    } else {
        console.error('Результати CPU та GPU відрізняються.');
        process.exitCode = 1;
    }
}

main().catch(error => {
    console.error('Помилка виконання:', error);
    process.exitCode = 1;
});
