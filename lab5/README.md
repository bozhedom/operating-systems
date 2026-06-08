# Лаба 5 - TCP файловый сервер (C++)

## Цель

Написан кроссплатформенный TCP-сервер на C++, который отдаёт клиенту файл по запрошенному пути. Плюс клиент, который этот файл скачивает и сохраняет к себе.

## Как клиент и сервер общаются

Работает поверх TCP на порту 8080. Клиент подключается, шлёт строку `GET <путь>`, сервер ищет файл внутри своей корневой папки и отдаёт сначала строку с кодом и размером, а потом сами байты файла.

```
Клиент                              Сервер (TCP :8080)
  |                                       |
  |-------- TCP connect ----------------->|
  |-------- "GET reports/q1.csv\r\n" ---->|
  |                                       | (читает <root>/reports/q1.csv)
  |<------- "200 48320\r\n" --------------|
  |<------- 48320 байт данных файла ------|
  |-------- TCP close --------------------|
```

Если что-то не так, вместо `200` приходит строка с ошибкой и соединение закрывается.

Коды ответов:

- `200 <size>` - файл найден, `size` это его размер в байтах, дальше идут бинарные данные
- `400 Bad request` - запрос не в формате `GET <путь>`
- `403 Access denied` - путь содержит `..` или начинается с `/` (это защита, см. ниже)
- `404 File not found` - такого файла нет

## Защита от path traversal

Сервер запускается с указанием корневой папки, и клиент может тянуть файлы только из неё. Без этой проверки запрос вида `GET ../../etc/passwd` увёл бы сервер гулять по всей файловой системе и отдал бы что попало. Поэтому пути с `..` и абсолютные пути сразу отбиваются кодом `403`.

```bash
# нормальные запросы
GET index.html         # отдаст <root>/index.html
GET subdir/data.bin    # отдаст <root>/subdir/data.bin

# эти сервер завернёт с 403
GET ../etc/passwd      # есть ".."
GET /etc/passwd        # абсолютный путь
```

## Сборка

На Linux и macOS проще всего собрать напрямую через g++:

```bash
cd lab5
g++ -std=c++17 -Wall -o server server.cpp
g++ -std=c++17 -Wall -o client client.cpp
```

Либо через CMake (так же работает и на Windows):

```bash
mkdir build && cd build
cmake ..
cmake --build .
```

На Windows под MinGW нужно дополнительно слинковать `ws2_32`:

```cmd
g++ -std=c++17 -Wall -o server.exe server.cpp -lws2_32
g++ -std=c++17 -Wall -o client.exe client.cpp -lws2_32
```

Под MSVC из Developer Command Prompt:

```cmd
cl /std:c++17 /W4 /EHsc server.cpp /link ws2_32.lib /out:server.exe
cl /std:c++17 /W4 /EHsc client.cpp /link ws2_32.lib /out:client.exe
```

## Запуск

Серверу передаётся порт и корневая папка, из которой он раздаёт файлы:

```bash
./server <port> <root_dir>

# примеры:
./server 8080 /var/www/html         # Linux
./server 8080 C:\inetpub\wwwroot    # Windows
./server 8080 .                     # текущая папка
```

Что печатает сервер во время работы:

```
=== TCP File Server ===
Port    : 8080
Root dir: /var/www/html
Press Ctrl+C to stop.

[CONNECT] 127.0.0.1:54321
[127.0.0.1] Request: GET index.html
[127.0.0.1] 200 OK: /var/www/html/index.html (1024 bytes)
[DISCONNECT] 127.0.0.1
```

Клиент умеет два режима. Интерактивный - когда переданы только IP и порт:

```bash
./client 127.0.0.1 8080
```

```
=== TCP File Client ===
Server: 127.0.0.1:8080
Commands:
  GET <remote_path>            download file, save as <filename>
  GET <remote_path> <save_as>  download and save as <save_as>
  quit / exit                  exit
  help                         show this message

> GET index.html
[OK] Saved: index.html (1024 bytes)

> GET docs/manual.pdf saved_manual.pdf
[OK] Saved: saved_manual.pdf (204800 bytes)

> GET nosuchfile.txt
[ERROR] Server: 404 File not found

> quit
```

И режим одного запроса - когда путь к файлу передан аргументом (удобно в скриптах):

```bash
# сохранит под исходным именем файла
./client 127.0.0.1 8080 index.html

# сохранит под своим именем
./client 127.0.0.1 8080 reports/q1.csv myreport.csv
```

## Проверка без клиента

Сервер можно дёрнуть и обычным netcat:

```bash
echo -e "GET index.html\r\n" | nc 127.0.0.1 8080 | head -c 200
```