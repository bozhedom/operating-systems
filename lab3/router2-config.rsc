# Роутер 2 - два канала в интернет, переключается между ними сам
# Применить: /import file=router2-config.rsc

# ether1 - основной канал через Роутер 1, ether2 - запасной напрямую к ISP
/interface set ether1 name=WAN1-primary
/interface set ether2 name=WAN2-backup
/interface set ether3 name=LAN1
/interface set ether4 name=LAN2

# клиентские порты в один мост
/interface bridge add name=bridge-clients
/interface bridge port add bridge=bridge-clients interface=LAN1
/interface bridge port add bridge=bridge-clients interface=LAN2

# адрес, с которого клиенты ходят как со шлюза
/ip address add address=192.168.2.1/24 interface=bridge-clients

# раздаём клиентам адреса из сотни в пуле
/ip pool add name=pool-clients ranges=192.168.2.100-192.168.2.200
/ip dhcp-server network add address=192.168.2.0/24 gateway=192.168.2.1 dns-server=8.8.8.8,8.8.4.4
/ip dhcp-server add name=dhcp-clients interface=bridge-clients address-pool=pool-clients disabled=no

# оба WAN берут адрес по DHCP: первый от Роутера 1, второй от провайдера
/ip dhcp-client add interface=WAN1-primary disabled=no
/ip dhcp-client add interface=WAN2-backup disabled=no

# Тут вся суть failover: два маршрута по умолчанию.
# distance меньше = приоритетнее, поэтому по умолчанию идём через WAN1.
# check-gateway=ping роняет маршрут, если шлюз перестал пинговаться,
# и трафик сам уходит на резервный distance=2.
/ip route add dst-address=0.0.0.0/0 gateway=10.0.0.1 distance=1 check-gateway=ping
/ip route add dst-address=0.0.0.0/0 gateway=192.168.1.1 distance=2 check-gateway=ping

# маскарад нужен на оба канала, иначе после переключения интернет отвалится
/ip firewall nat add chain=srcnat out-interface=WAN1-primary action=masquerade
/ip firewall nat add chain=srcnat out-interface=WAN2-backup action=masquerade

# established/related пропускаем, плюс выпускаем клиентов наружу
/ip firewall filter add chain=input connection-state=established,related action=accept
/ip firewall filter add chain=forward connection-state=established,related action=accept
/ip firewall filter add chain=forward in-interface=bridge-clients action=accept
