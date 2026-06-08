# Лаба 4 - UDP DNS-сервер (C++)

## Цель

Написан кроссплатформенный UDP-сервер на C++, который по доменному имени отдаёт IP-адрес из файла. Плюс к нему клиент для запросов.

## Как клиент и сервер общаются

Всё крутится поверх UDP на порту 5300. Клиент шлёт строку с доменом, сервер ищет её в файле и отвечает.

```
Клиент                          Сервер (UDP :5300)
  |                                    |
  |--- "yandex.ru" -------------------->|
  |                                    | (ищет в dns_records.txt)
  |<--- "OK 5.255.255.60" -------------|
  |                                    |
  |--- "unknown.xyz" ----------------->|
  |<--- "ERROR NOT_FOUND" -------------|
```

Форматы сообщений простые:

- запрос от клиента - просто доменное имя, например `yandex.ru`
- домен найден - сервер отвечает `OK <ip>`, например `OK 5.255.255.60`
- домена нет - сервер отвечает `ERROR NOT_FOUND`

## Файл записей dns_records.txt

Одна строка - одна запись в формате `домен=ip`. Строки, начинающиеся с `#`, считаются комментариями и пропускаются.

```
# DNS Records File
yandex.ru=5.255.255.60
google.com=142.250.185.46
vk.com=87.240.132.67
mail.ru=217.69.139.200
```

Сервер перечитывает файл на каждый запрос, поэтому записи можно править на лету, не перезапуская его.

## Сборка

На Linux и macOS проще всего собрать напрямую через g++:

```bash
cd lab4
g++ -std=c++17 -Wall -o server server.cpp
g++ -std=c++17 -Wall -o client client.cpp
```

Либо через CMake (так же работает и на Windows):

```bash
mkdir build && cd build
cmake ..
cmake --build .
```

На Windows под MinGW/MSYS2 нужно дополнительно слинковать `ws2_32`:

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

Сервер берёт файл `dns_records.txt` по умолчанию, но можно указать свой и другой порт:

```bash
./server                              # дефолтный файл и порт 5300
./server my_records.txt               # свой файл записей
./server dns_records.txt --port 9000  # другой порт
```

Что печатает сервер при работе:

```
=== UDP DNS Server ===
Port        : 5300
Records file: dns_records.txt
[INFO] Loaded 10 record(s) from dns_records.txt
Press Ctrl+C to stop.

[QUERY] 127.0.0.1:54321 asked for "yandex.ru"
[REPLY] OK 5.255.255.60
[QUERY] 127.0.0.1:54322 asked for "unknown.xyz"
[REPLY] ERROR NOT_FOUND
```

Клиент умеет два режима. Интерактивный - когда передан только IP сервера:

```bash
./client 127.0.0.1
```

```
=== UDP DNS Client ===
Server: 127.0.0.1:5300
Type domain name and press Enter. Type 'quit' to exit.

> yandex.ru
[FOUND] yandex.ru = 5.255.255.60
> google.com
[FOUND] google.com = 142.250.185.46
> unknown.xyz
[NOT FOUND] No record for "unknown.xyz"
> quit
```

И режим одного запроса - когда домен передан аргументом:

```bash
./client 127.0.0.1 yandex.ru
# вывод: yandex.ru -> OK 5.255.255.60

./client 127.0.0.1 --port 9000 yandex.ru
```

## Проверка без клиента

Сервер можно дёрнуть и обычным netcat, клиент для этого не обязателен:

```bash
echo "yandex.ru" | nc -u 127.0.0.1 5300
```