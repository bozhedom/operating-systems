# Роутер 1 - раздаёт интернет дальше на Роутер 2
# Применить: /import file=router1-config.rsc

# даём интерфейсам понятные имена
/interface set ether1 name=WAN
/interface set ether2 name=LAN1
/interface set ether3 name=LAN2
/interface set ether4 name=LAN3

# собираем порты ether2-ether4 в один мост
/interface bridge add name=bridge-lan
/interface bridge port add bridge=bridge-lan interface=LAN1
/interface bridge port add bridge=bridge-lan interface=LAN2
/interface bridge port add bridge=bridge-lan interface=LAN3

# адрес моста, /30 - на эту подсеть хватает только Роутера 2
/ip address add address=10.0.0.1/30 interface=bridge-lan

# выдаём Роутеру 2 единственный свободный адрес из подсети
/ip pool add name=pool-r1-lan ranges=10.0.0.2-10.0.0.2
/ip dhcp-server network add address=10.0.0.0/30 gateway=10.0.0.1 dns-server=8.8.8.8
/ip dhcp-server add name=dhcp-r1-lan interface=bridge-lan address-pool=pool-r1-lan disabled=no

# сам WAN получаем по DHCP от провайдера
/ip dhcp-client add interface=WAN disabled=no

# заворачиваем локалку в интернет через WAN
/ip firewall nat add chain=srcnat out-interface=WAN action=masquerade

# пропускаем уже установленные соединения
/ip firewall filter add chain=input connection-state=established,related action=accept
/ip firewall filter add chain=forward connection-state=established,related action=accept
