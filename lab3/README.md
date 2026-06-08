# Лаба 3 - MikroTik RouterOS Failover

## Цель

Были настроены два роутера MikroTik с отказоустойчивым выходом в интернет (failover). Клиент сохраняет связь с интернетом даже при отключении основного канала.

## 1. Подготовка стенда

Физических роутеров не было, поэтому стенд был собран на виртуальных MikroTik CHR (Cloud Hosted Router):

1. С [mikrotik.com/download](https://mikrotik.com/download) был скачан образ Cloud Hosted Router для VirtualBox
2. В VirtualBox было создано две VM из этого образа - Роутер 1 и Роутер 2
3. Сетевые адаптеры VM были настроены так, чтобы соединить роутеры между собой и дать выход в интернет.

Роутер 1:

- Adapter 1 - NAT, это WAN, выход в интернет
- Adapter 2 - Internal Network `net-r1r2`, связь с Роутером 2 (основной канал)

Роутер 2:

- Adapter 1 - Internal Network `net-r1r2`, основной WAN через Роутер 1
- Adapter 2 - NAT, резервный WAN
- Adapter 3 - Internal Network `net-client`, сеть клиентов

Управление роутерами велось через WinBox (подключение по MAC-адресу), команды вводились в терминале RouterOS.

## 2. Топология

```
                    [Интернет]
                        |
              [Основной роутер / ISP]
              /                      \
       [Роутер 1 WAN]          [Роутер 2 WAN2-backup]  (резервный канал)
              |
       [Роутер 1 LAN] -------- [Роутер 2 WAN1-primary] (основной канал)
              10.0.0.0/30
                                       |
                              [Роутер 2 LAN] -- DHCP 192.168.2.0/24
                                       |
                              [Клиентский ПК]
```

## 3. Настройка Роутера 1

Роутер 1 раздаёт интернет: Eth1 смотрит в интернет (WAN), порты Eth2-Eth4 собраны в мост, на котором поднят DHCP для Роутера 2.

```routeros
# Переименование интерфейсов для удобства
/interface set ether1 name=WAN
/interface set ether2 name=LAN1
/interface set ether3 name=LAN2
/interface set ether4 name=LAN3

# Мост для портов ether2-ether4
/interface bridge add name=bridge-lan
/interface bridge port add bridge=bridge-lan interface=LAN1
/interface bridge port add bridge=bridge-lan interface=LAN2
/interface bridge port add bridge=bridge-lan interface=LAN3

# IP на мосту (подсеть для Роутера 2)
/ip address add address=10.0.0.1/30 interface=bridge-lan

# DHCP-сервер на мосту
/ip pool add name=pool-r1-lan ranges=10.0.0.2-10.0.0.2
/ip dhcp-server network add address=10.0.0.0/30 gateway=10.0.0.1 dns-server=8.8.8.8
/ip dhcp-server add name=dhcp-r1-lan interface=bridge-lan address-pool=pool-r1-lan disabled=no

# WAN - получить IP от провайдера
/ip dhcp-client add interface=WAN disabled=no

# NAT - выпускать LAN в интернет через WAN
/ip firewall nat add chain=srcnat out-interface=WAN action=masquerade

# Firewall - разрешить established/related
/ip firewall filter add chain=input connection-state=established,related action=accept
/ip firewall filter add chain=forward connection-state=established,related action=accept
```

Готовый файл конфигурации: [router1-config.rsc](router1-config.rsc)

## 4. Настройка Роутера 2 (failover)

Роутер 2 имеет два канала в интернет: основной через Роутер 1 (Eth1) и резервный напрямую к ISP (Eth2). Клиентские порты Eth3-Eth4 собраны в мост с DHCP. Переключение между каналами сделано через рекурсивные маршруты с `check-gateway=ping`.

```routeros
# Переименование интерфейсов
/interface set ether1 name=WAN1-primary
/interface set ether2 name=WAN2-backup
/interface set ether3 name=LAN1
/interface set ether4 name=LAN2

# Мост для клиентских портов
/interface bridge add name=bridge-clients
/interface bridge port add bridge=bridge-clients interface=LAN1
/interface bridge port add bridge=bridge-clients interface=LAN2

# IP на клиентском мосту
/ip address add address=192.168.2.1/24 interface=bridge-clients

# DHCP-сервер для клиентов
/ip pool add name=pool-clients ranges=192.168.2.100-192.168.2.200
/ip dhcp-server network add address=192.168.2.0/24 gateway=192.168.2.1 dns-server=8.8.8.8,8.8.4.4
/ip dhcp-server add name=dhcp-clients interface=bridge-clients address-pool=pool-clients disabled=no

# WAN1 (основной) - DHCP от Роутера 1
/ip dhcp-client add interface=WAN1-primary disabled=no

# WAN2 (резервный) - DHCP от ISP
/ip dhcp-client add interface=WAN2-backup disabled=no

# Маршрут по умолчанию через WAN1 (distance=1, приоритетный)
/ip route add dst-address=0.0.0.0/0 gateway=10.0.0.1 distance=1 check-gateway=ping

# Резервный маршрут через WAN2 (distance=2)
/ip route add dst-address=0.0.0.0/0 gateway=192.168.1.1 distance=2 check-gateway=ping

# NAT для обоих WAN
/ip firewall nat add chain=srcnat out-interface=WAN1-primary action=masquerade
/ip firewall nat add chain=srcnat out-interface=WAN2-backup action=masquerade

# Firewall
/ip firewall filter add chain=input connection-state=established,related action=accept
/ip firewall filter add chain=forward connection-state=established,related action=accept
/ip firewall filter add chain=forward in-interface=bridge-clients action=accept
```

Готовый файл конфигурации: [router2-config.rsc](router2-config.rsc)

## 5. Проверка failover

После применения конфигураций была проверена работа отказоустойчивости.

Клиентский ПК получил адрес из `192.168.2.0/24` по DHCP и видел интернет:

```bash
ip addr show        # адрес 192.168.2.10x
ip route show       # шлюз 192.168.2.1
ping 8.8.8.8        # пинг идёт
```

На Роутере 2 в таблице маршрутов активным был основной канал (через Роутер 1):

```routeros
/ip route print     # active маршрут с distance=1, gateway=10.0.0.1
/ping 8.8.8.8 count=5
```

Затем был сымитирован отказ основного канала - отключён Eth1 Роутера 2:

```routeros
/interface disable WAN1-primary
```

После отключения `check-gateway` пометил основной маршрут как недоступный, и трафик автоматически ушёл на резервный канал WAN2. Пинг `8.8.8.8` на клиентском ПК не прерывался.

При восстановлении основного канала роутер вернулся на него (distance=1 приоритетнее):

```routeros
/interface enable WAN1-primary
```

## 6. Экспорт конфигурации

Конфигурации обоих роутеров были выгружены в файлы и сохранены в папку лабы:

```routeros
# На каждом роутере
/export file=router1-config.rsc      # на Роутере 1
/export file=router2-config.rsc      # на Роутере 2
```

Файлы `.rsc` скачивались через WinBox: Files -> выбрать файл -> Download.