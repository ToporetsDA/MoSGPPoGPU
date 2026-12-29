Перед виконанням тестів рекомендується перезібрати нативний модуль. Для цього в кореневому каталозі проекту виконайте:

<pre>
npm run build
</pre>

Для запуску тестів всього конвеєра - використовуйте наступні команди:

<pre>
node test/notificationsJSPipeline.js
node test/notificationsJSPipelineCpuLoad.js
</pre>

Корисними для діагностики можливостей GPU хоста є:

<pre>
node test/options/operationSmoke.js
node test/options/optionSmoke.js
</pre>
