#!/usr/bin/env bash
# Заводит пользователя под виртуальный хостинг: системная учётка, папка сайта,
# база в MySQL и виртуальный хост в Apache.
# Запуск: sudo bash add_user.sh <username> <password>

set -euo pipefail

if [ $# -ne 2 ]; then
    echo "Использование: sudo bash $0 <username> <password>"
    exit 1
fi

USERNAME="$1"
PASSWORD="$2"
HOME_DIR="/home/${USERNAME}"
WEB_DIR="${HOME_DIR}/public_html"
VHOST_FILE="/etc/apache2/sites-available/${USERNAME}.conf"
DB_NAME="${USERNAME}_db"

# без root ни useradd, ни mysql, ни apache не отработают
if [ "$(id -u)" -ne 0 ]; then
    echo "Нужны права root, запусти через sudo"
    exit 1
fi

# если такой юзер уже есть, второй раз заводить не будем
if id "${USERNAME}" &>/dev/null; then
    echo "Пользователь '${USERNAME}' уже существует, выхожу"
    exit 1
fi

# системная учётка с домашней папкой и обычным шеллом
echo "Создаю пользователя ${USERNAME}"
useradd -m -d "${HOME_DIR}" -s /bin/bash "${USERNAME}"
echo "${USERNAME}:${PASSWORD}" | chpasswd

# папка, из которой Apache будет отдавать сайт
mkdir -p "${WEB_DIR}"
chown -R "${USERNAME}:${USERNAME}" "${HOME_DIR}"
chmod 755 "${HOME_DIR}" "${WEB_DIR}"

# простая заглушка, чтобы было что открыть в браузере
cat > "${WEB_DIR}/index.html" <<EOF
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>Сайт пользователя ${USERNAME}</title>
</head>
<body>
  <h1>Добро пожаловать на сайт ${USERNAME}.ru</h1>
  <p>Домашняя директория: ${WEB_DIR}</p>
  <p>Дата создания: $(date)</p>
</body>
</html>
EOF
chown "${USERNAME}:${USERNAME}" "${WEB_DIR}/index.html"

# база + одноимённый mysql-юзер с правами только на свою базу.
# Заодно кладём одну таблицу с записью, чтобы база была не пустой.
echo "Поднимаю базу ${DB_NAME}"
mysql -u root <<SQL
CREATE DATABASE IF NOT EXISTS \`${DB_NAME}\`
  CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;

CREATE USER IF NOT EXISTS '${USERNAME}'@'localhost' IDENTIFIED BY '${PASSWORD}';

GRANT ALL PRIVILEGES ON \`${DB_NAME}\`.* TO '${USERNAME}'@'localhost';

USE \`${DB_NAME}\`;
CREATE TABLE IF NOT EXISTS info (
    id      INT AUTO_INCREMENT PRIMARY KEY,
    key_col VARCHAR(255) NOT NULL,
    val_col TEXT,
    created TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);
INSERT INTO info (key_col, val_col) VALUES ('owner', '${USERNAME}');

FLUSH PRIVILEGES;
SQL

# конфиг виртуального хоста: домен username.ru указывает на папку сайта
echo "Настраиваю виртуальный хост ${USERNAME}.ru"
cat > "${VHOST_FILE}" <<VHOST
<VirtualHost *:80>
    ServerName ${USERNAME}.ru
    ServerAlias www.${USERNAME}.ru

    DocumentRoot ${WEB_DIR}

    <Directory ${WEB_DIR}>
        Options Indexes FollowSymLinks
        AllowOverride All
        Require all granted
    </Directory>

    ErrorLog  \${APACHE_LOG_DIR}/${USERNAME}_error.log
    CustomLog \${APACHE_LOG_DIR}/${USERNAME}_access.log combined
</VirtualHost>
VHOST

# включаем хост и перечитываем конфиг без полного рестарта
a2ensite "${USERNAME}.conf" > /dev/null 2>&1
systemctl reload apache2

echo
echo "Готово. Пользователь ${USERNAME} заведён:"
echo "  домашняя папка : ${HOME_DIR}"
echo "  папка сайта    : ${WEB_DIR}"
echo "  база данных    : ${DB_NAME}"
echo "  юзер MySQL     : ${USERNAME}"
echo "  сайт           : http://${USERNAME}.ru/"
echo
echo "Нужно прописать на клиенте в /etc/hosts:"
echo "  127.0.0.1  ${USERNAME}.ru"
