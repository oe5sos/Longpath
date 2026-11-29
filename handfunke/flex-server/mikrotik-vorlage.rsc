# Flex-Tunnel fuer einen MikroTik (RouterOS 7). VORLAGE -- erst ausfuellen:
#   <ROUTER-PRIVATKEY>   eigener Schluessel (wg genkey), nie einchecken
#   <SERVER-PUBKEY>      oeffentlicher Schluessel des Servers
#   <SERVER-IP>          oeffentliche IPv4 des Servers
#   172.30.30.12 / .2    Flex / dieser Router im Netz der Flex
#   hambridge            Schnittstelle, ueber die der Flex erreichbar ist
# Einspielen: Files -> hochladen, im Terminal `import flex.rsc`, dann die
# Datei auf dem Router loeschen. Vorher eine Sicherung anlegen.

# alte eigene Eintraege entfernen (nur "LP Flex")
/ip firewall filter remove [find where comment~"^LP Flex"]
/ip firewall nat remove [find where comment~"^LP Flex"]
/interface wireguard peers remove [find where comment~"^LP Flex"]
/ip address remove [find where comment~"^LP Flex"]
/interface wireguard remove [find where name=wg-flex]

# Tunnel zum eigenen Server
/interface wireguard add name=wg-flex listen-port=13255 mtu=1420 private-key="<ROUTER-PRIVATKEY>" comment="LP Flex"
/ip address add address=10.77.0.2/24 interface=wg-flex comment="LP Flex"
/interface wireguard peers add interface=wg-flex name=longpath-server public-key="<SERVER-PUBKEY>" endpoint-address=<SERVER-IP> endpoint-port=51820 allowed-address=10.77.0.1/32 persistent-keepalive=25s comment="LP Flex"

# Der Server darf nur zum Flex, nicht auf den Router und sonst nirgends hin
/ip firewall filter add chain=forward action=accept in-interface=wg-flex dst-address=172.30.30.12 comment="LP Flex: Server zum Flex"
/ip firewall filter add chain=forward action=drop in-interface=wg-flex comment="LP Flex: sonst nichts"
/ip firewall filter add chain=input action=drop in-interface=wg-flex protocol=!icmp comment="LP Flex: kein Zugriff auf den Router"
/ip firewall filter move [find where comment~"^LP Flex"] destination=[:pick [/ip firewall filter find where dynamic=no] 0]

# Der Flex sieht diesen Router als Gegenstelle (am Router beim Flex ist nichts
# zu tun, wenn beide im selben Netz liegen)
/ip firewall nat add chain=srcnat action=src-nat to-addresses=172.30.30.2 src-address=10.77.0.1 dst-address=172.30.30.12 comment="LP Flex: Absender"
/ip firewall nat add chain=dstnat action=dst-nat to-addresses=10.77.0.1 in-interface=hambridge src-address=172.30.30.12 dst-address=172.30.30.2 protocol=udp dst-port=32768-60999 comment="LP Flex: Bild und Ton"

:put "LP FLEX FERTIG"
