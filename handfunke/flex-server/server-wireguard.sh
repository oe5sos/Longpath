#!/bin/bash
# WireGuard-Tunnel zum Flex: Serverseite. Mehrfach ausfuehrbar; ueberschreibt
# weder Schluessel noch Konfiguration.
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive
# Laufende Dienste (Rendezvous, Relay, coturn) nicht nebenbei neu starten.
export NEEDRESTART_MODE=l

if ! command -v wg >/dev/null; then
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends wireguard-tools
fi

umask 077
mkdir -p /etc/wireguard
cd /etc/wireguard
if [ ! -f wg-flex.key ]; then
    wg genkey > wg-flex.key
fi

if [ ! -f wg-flex.conf ]; then
    cat > wg-flex.conf <<EOF
# Longpath: Tunnel zum Mikrotik (angelegt 2026-11-29)
[Interface]
Address = 10.77.0.1/24
ListenPort = 51820
MTU = 1420
PrivateKey = $(cat wg-flex.key)

# [Peer] Mikrotik folgt, sobald sein oeffentlicher Schluessel da ist.
EOF
fi

ufw allow 51820/udp comment 'WireGuard Flex-Tunnel'
# Aus dem Tunnel darf nur der Flex etwas an den Server schicken (VITA-UDP).
ufw allow in on wg-flex from 172.30.30.12 comment 'Flex durch den Tunnel'

systemctl enable --now wg-quick@wg-flex

echo "--- Oeffentlicher Schluessel des Servers"
wg pubkey < wg-flex.key
