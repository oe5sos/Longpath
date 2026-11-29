#!/bin/bash
# Flex-Bruecke und Fernzugriff-Station am Server einrichten (29.11.2026).
# Erwartet flex_tci.py und fernzugriff/ bereits in /opt/longpath-flex.
# Startet nur die Bruecke; die Station erst, wenn ihre Anmeldedaten da sind.
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive NEEDRESTART_MODE=l

ORT=/opt/longpath-flex
DATEN=/var/lib/longpath-flex

if ! python3 -c 'import ensurepip' 2>/dev/null; then
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends python3-venv
fi

id lpflex >/dev/null 2>&1 || useradd --system --home-dir "$DATEN" --shell /usr/sbin/nologin lpflex
install -d -o lpflex -g lpflex -m 700 "$DATEN" "$DATEN/fernzugriff"

[ -x "$ORT/venv/bin/python" ] || python3 -m venv "$ORT/venv"
# Dieselben Fassungen, mit denen die Station am Mac laeuft.
"$ORT/venv/bin/pip" install --quiet --disable-pip-version-check --only-binary=:all: \
    aioice==0.10.2 aiortc==1.15.0 av==17.1.0 cryptography==50.0.2 dnspython==2.9.0 \
    google-crc32c==1.9.0 ifaddr==0.2.0 numpy==2.5.4 pyee==16.0.0 pylibsrtp==1.0.0 \
    pyOpenSSL==26.4.0 websockets==17.3
chown -R root:root "$ORT"
chmod -R go-w "$ORT"

gemeinsam='User=lpflex
Group=lpflex
Restart=always
RestartSec=5
NoNewPrivileges=yes
ProtectSystem=strict
ProtectHome=yes
PrivateTmp=yes
Environment=PYTHONDONTWRITEBYTECODE=1'

cat > /etc/systemd/system/longpath-flex.service <<EOF
[Unit]
Description=Longpath: Flex zum Handy (nur Empfang)
After=network-online.target wg-quick@wg-flex.service
Wants=network-online.target

[Service]
$gemeinsam
ExecStart=/usr/bin/python3 -u $ORT/flex_tci.py --flex 172.30.30.12 --port 50001

[Install]
WantedBy=multi-user.target
EOF

cat > /etc/systemd/system/longpath-station.service <<EOF
[Unit]
Description=Longpath: Fernzugriff-Station
After=network-online.target longpath-flex.service
Wants=network-online.target

[Service]
$gemeinsam
ReadWritePaths=$DATEN
ExecStart=$ORT/venv/bin/python -u $ORT/fernzugriff/fuehren.py --dienst wss://rv.longpath.at/ --longpath ws://127.0.0.1:50001 --ort $DATEN/fernzugriff
# Die Koppelstelle (8790) braucht niemand von aussen.
IPAddressDeny=172.30.30.0/24 10.77.0.0/24

[Install]
WantedBy=multi-user.target
EOF

systemctl daemon-reload
systemctl enable --now --quiet longpath-flex.service
sleep 2
echo "longpath-flex: $(systemctl is-active longpath-flex)"
"$ORT/venv/bin/python" -c 'import aiortc, av, websockets, numpy; print("Pakete laden")'
