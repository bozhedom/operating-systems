# Лаба 1 - Apache2 + Wireshark

## Цель

Была поднята виртуальная машина Ubuntu Server, на ней настроен Apache2 и перехвачен HTTP-трафик через Wireshark.

## 1. Установка ПО на основной компьютер (Windows)

Было установлено четыре программы:

- [Oracle VM VirtualBox](https://www.virtualbox.org/) - гипервизор, в нём работает виртуалка
- [Wireshark](https://www.wireshark.org/) - перехват и разбор сетевых пакетов
- [WinSCP](https://winscp.net/) - SCP/SFTP-клиент для передачи файлов
- [PuTTY](https://www.putty.org/) - SSH-клиент для подключения к VM

## 2. Создание виртуальной машины

Параметры VM были заданы такие:

- ОС: Ubuntu 22.04.4 Server (ISO взят с ubuntu.com)
- RAM: 1024 MB
- Диск: 10 GB
- Сеть: два сетевых адаптера

Адаптеры в VirtualBox настроены так:

- Adapter 1 - NAT, через него виртуалка выходит в интернет
- Adapter 2 - Host-Only (vboxnet0), через него с основного ПК есть доступ к VM

Host-Only сеть создана в VirtualBox -> File -> Host Network Manager -> Create, диапазон оставлен `192.168.56.0/24`.

## 3. Установка Ubuntu 22.04.4 Server

ISO был загружен, VM запущена, пройден инсталлятор. При установке включён OpenSSH Server, логин и пароль сохранены.

После установки проверен IP:

```bash
ip addr show
```

Adapter 2 (Host-Only) получил адрес из диапазона `192.168.56.x`.

## 4. Установка Apache2

Подключение по SSH сделано через PuTTY (`192.168.56.x:22`), после чего установлен Apache:

```bash
sudo apt update
sudo apt install -y apache2

sudo systemctl status apache2
sudo systemctl enable apache2
```

## 5. Создание тестовой страницы

Страница была положена в `/var/www/html/index.html`:

```bash
sudo bash -c 'cat > /var/www/html/index.html << EOF
<!DOCTYPE html>
<html>
<head><meta charset="UTF-8"><title>Тестовая страница</title></head>
<body>
  <h1>Лабораторная работа 1</h1>
  <p>Веб-сервер Apache2 работает на Ubuntu 22.04 Server</p>
  <p>Сервер: <strong>$(hostname)</strong></p>
</body>
</html>
EOF'
```

## 6. Проверка доступа с основного ПК

В браузере на Windows был открыт `http://192.168.56.x/` - тестовая страница загрузилась.

## 7. Перехват пакетов в Wireshark

Дальше был пойман трафик:

1. Открыт Wireshark на Windows
2. Выбран интерфейс VirtualBox Host-Only Network (`vboxnet0`)
3. Поставлен фильтр `http`
4. Нажат Start capture
5. В браузере обновлён `http://192.168.56.x/`
6. Захват остановлен

В захвате найдено два нужных пакета:

- `HTTP GET / HTTP/1.1` - запрос браузера к серверу
- `HTTP 200 OK` - ответ Apache с HTML-страницей

## 8. Сохранение результата

Захват сохранён через File -> Export Specified Packets -> capture.pcap, файл `.pcap` отправлен на проверку.
