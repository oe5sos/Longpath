#!/bin/zsh
# Die App in WebKit (Safaris Engine), offscreen, gegen die Attrappe.
#   ./pruefe-webkit.sh [BILD.png]            zeichnet es, fallen Fehler?
#   FT8=signal.f32 ./pruefe-webkit.sh        dazu: dekodiert FT8 in WebKit?
# Ein FT8-Signal (rohe float32, 12 kHz, 15 s) liegt nicht im Baum.
H=${0:A:h}
T=${TMPDIR:-/tmp}/handfunke-webkit
mkdir -p $T
BILD=${1:-$T/webkit.png}
if [[ ! -x $T/sonde || $H/webkit-sonde.swift -nt $T/sonde ]]; then
  swiftc -O $H/webkit-sonde.swift -o $T/sonde || exit 2
fi
frei() { python3 -c 'import socket;s=socket.socket();s.bind(("127.0.0.1",0));print(s.getsockname()[1])' }
ATT=$(frei); WEB=$(frei)
if [[ -n $FT8 ]]; then
  python3 -I -u $H/attrappe.py --port $ATT --still --ft8 $FT8 > $T/att.log 2>&1 &
else
  python3 -I -u $H/attrappe.py --port $ATT --still > $T/att.log 2>&1 &
fi
P1=$!
python3 -I -u -m http.server $WEB --bind 127.0.0.1 --directory $H > $T/web.log 2>&1 &
P2=$!
trap "kill $P1 $P2 2>/dev/null" EXIT
sleep 2
AUS=$($T/sonde "http://127.0.0.1:$WEB/?att=$ATT&ft8=${FT8:+1}" ${BREITE:-1440} ${HOEHE:-900} $H/pruefe-webkit.js $BILD 2>/dev/null)
print -r -- $AUS
print "Bild: $BILD"
[[ $AUS == *FEHLT* || -z $AUS ]] && exit 1
exit 0
