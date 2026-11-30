#!/bin/sh
# Leitungswaechter (2026-11-30): pingt die Flex alle 10 s durch den Tunnel und
# schreibt nur WECHSEL mit -- wann die Standortleitung weg war, wann wieder da,
# und wie lange. Betreiber: die Leitung .2 <-> .1/Flex fiel am 29./30.11.
# mehrmals 1-3 min aus; hier steht, wie oft und wie lange.
ZIEL=${1:-172.30.30.12}
LOG=${2:-/var/log/longpath-leitung.log}
zustand=da
seit=$(date +%s)
echo "$(date '+%F %T') start, Ziel $ZIEL" >> "$LOG"
while true; do
  if ping -c 1 -W 2 "$ZIEL" >/dev/null 2>&1; then jetzt=da; else jetzt=weg; fi
  if [ "$jetzt" != "$zustand" ]; then
    t=$(date +%s); dauer=$((t - seit))
    echo "$(date '+%F %T') $jetzt (vorher $zustand fuer ${dauer} s)" >> "$LOG"
    zustand=$jetzt; seit=$t
  fi
  sleep 10
done
