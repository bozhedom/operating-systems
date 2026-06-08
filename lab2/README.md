# Лаба 2 - Virtual Hosting PHP + MySQL

## Цель

Был развёрнут LAMP-стек на Ubuntu, управление пользователями автоматизировано через shell-скрипты.

## 1. Установка LAMP-стека

```bash
sudo apt update
sudo apt install -y apache2 php php-mysql mysql-server

sudo systemctl enable --now apache2 mysql

sudo mysql_secure_installation
```

Чтобы проверить, что PHP работает, была создана страница info.php:

```bash
echo "<?php phpinfo(); ?>" | sudo tee /var/www/html/info.php
# открыть в браузере: http://192.168.56.x/info.php
```

Для виртуальных хостов включены нужные модули:

```bash
sudo a2enmod rewrite
sudo a2enmod vhost_alias
sudo systemctl restart apache2
```

## 2. Скрипт добавления пользователя

Файл: [add_user.sh](add_user.sh)

Что делает скрипт:

1. Создаёт системного пользователя `<username>`
2. Ставит ему пароль
3. Создаёт домашнюю директорию `/home/<username>/public_html/`
4. Кладёт туда тестовый `index.html`
5. Создаёт базу данных MySQL `<username>_db`
6. Создаёт пользователя MySQL `<username>` с тем же паролем
7. Поднимает виртуальный хост Apache `<username>.ru`

Запуск:

```bash
sudo bash add_user.sh <username> <password>

# пример:
sudo bash add_user.sh john secretpass123
```

После этого на тестовой машине в `/etc/hosts` добавлялась строка:

```
127.0.0.1  john.ru
```

И сайт открывался в браузере: `http://john.ru/`

## 3. Скрипт удаления пользователя

Файл: [remove_user.sh](remove_user.sh)

Что делает скрипт:

1. Удаляет системного пользователя и его домашнюю директорию
2. Удаляет базу данных MySQL `<username>_db`
3. Удаляет пользователя MySQL `<username>`
4. Отключает и удаляет виртуальный хост Apache

Запуск:

```bash
sudo bash remove_user.sh <username>

# пример:
sudo bash remove_user.sh john
```

## 4. Структура файлов

```
/home/<username>/
  public_html/
    index.html          корень сайта username.ru

/etc/apache2/sites-available/
  <username>.conf        конфиг виртуального хоста

/etc/apache2/sites-enabled/
  <username>.conf        симлинк, создаётся через a2ensite
```

## 5. Проверка

```bash
# пользователи MySQL
sudo mysql -e "SELECT user, host FROM mysql.user;"

# базы данных
sudo mysql -e "SHOW DATABASES;"

# виртуальные хосты Apache
sudo apache2ctl -S

# подключение к БД от имени пользователя
mysql -u john -pSecretpass123 john_db -e "SHOW TABLES;"
```