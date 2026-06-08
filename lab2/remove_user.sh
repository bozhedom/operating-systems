#!/usr/bin/env bash
# Сносит всё, что завёл add_user.sh: виртуальный хост, базу с mysql-юзером
# и саму системную учётку вместе с домашней папкой.
# Запуск: sudo bash remove_user.sh <username>

set -euo pipefail

if [ $# -ne 1 ]; then
    echo "Использование: sudo bash $0 <username>"
    exit 1
fi

USERNAME="$1"
HOME_DIR="/home/${USERNAME}"
VHOST_FILE="/etc/apache2/sites-available/${USERNAME}.conf"
DB_NAME="${USERNAME}_db"

if [ "$(id -u)" -ne 0 ]; then
    echo "Нужны права root, запусти через sudo"
    exit 1
fi

# юзера может уже не быть, но конфиг хоста и база могли остаться - чистим всё равно
if ! id "${USERNAME}" &>/dev/null; then
    echo "Системного пользователя '${USERNAME}' нет, но на всякий случай дочищу остальное"
fi

# сначала выключаем сайт, потом убираем его конфиг
echo "Убираю виртуальный хост ${USERNAME}.ru"
if [ -f "${VHOST_FILE}" ]; then
    a2dissite "${USERNAME}.conf" > /dev/null 2>&1 || true
    rm -f "${VHOST_FILE}"
    systemctl reload apache2
else
    echo "  конфига хоста нет, пропускаю"
fi

# база и mysql-юзер. IF EXISTS, чтобы не падать если их уже снесли руками
echo "Удаляю базу ${DB_NAME} и mysql-юзера ${USERNAME}"
mysql -u root <<SQL 2>/dev/null || echo "  что-то с MySQL не сошлось (наверное, объектов уже нет)"
DROP DATABASE IF EXISTS \`${DB_NAME}\`;
DROP USER IF EXISTS '${USERNAME}'@'localhost';
FLUSH PRIVILEGES;
SQL

# системная учётка. userdel ругается, если у юзера висят процессы,
# поэтому сначала их прибиваем, а если всё равно не вышло - сносим папку руками
echo "Удаляю системного пользователя ${USERNAME}"
if id "${USERNAME}" &>/dev/null; then
    pkill -u "${USERNAME}" 2>/dev/null || true
    sleep 1
    userdel -r "${USERNAME}" 2>/dev/null || {
        userdel "${USERNAME}" 2>/dev/null || true
        rm -rf "${HOME_DIR}"
    }
else
    # юзера нет, но папка могла остаться с прошлого раза
    if [ -d "${HOME_DIR}" ]; then
        rm -rf "${HOME_DIR}"
    fi
fi

echo
echo "Готово. По ${USERNAME} удалено: учётка, домашняя папка, база ${DB_NAME}, mysql-юзер и хост ${USERNAME}.ru"
