# NexOS — Deploy to Netlify

В папке `netlify/` уже лежит всё: сайт + ISO образ.

## Как задеплоить (30 секунд)

1. Зайди на https://app.netlify.com/drop
2. Перетащи папку **netlify/** в окно браузера
3. Готово! Сайт на `https://случайное-имя.netlify.app`

Всё работает сразу — и сайт, и скачивание ISO.

## Если ISO не загрузился (> 10 MB)

Иногда у Netlify лимит на размер файла. Если `nexos.iso` не загрузился:
1. Залей ISO на Google Drive / Dropbox
2. Получи прямую ссылку
3. Открой `public/index.html` и замени:
   ```
   href="/nexos.iso"  →  href="https://твоя-ссылка"
   ```

## Структура

```
netlify/
├── netlify.toml       # конфиг (хедеры, кеш)
└── public/
    ├── index.html     # сайт
    └── nexos.iso      # ISO образ (27 MB)
```
