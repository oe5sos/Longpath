# Flex am Handy, ohne Rechner an der Station

Stand 29.11.2026. **Nur Empfang.** Am iPhone vom Betreiber bestätigt.

```
Handy ── Vermittler + Station + flex_tci.py (Server) ── WireGuard ── MikroTik ── Flex
```

An der Station laufen nur Router und Funkgerät. SmartLink wird nicht benutzt.

## Teile

| Datei | Zweck |
| --- | --- |
| `flex_tci.py` | Brücke Flex → TCI-Teilmenge für die Handyseite, nur 127.0.0.1:50001. Nur Standardbibliothek. |
| `server-einrichten.sh` | Nutzer `lpflex`, venv für die Station, die beiden systemd-Dienste |
| `server-wireguard.sh` | Tunnel am Server (`wg-flex`, 10.77.0.1, UDP 51820) |
| `mikrotik-vorlage.rsc` | Gegenstück am MikroTik (Platzhalter ausfüllen) |
| `probe_tci.py` | spielt am Server die Handyseite gegen die Brücke |
| `probe_ferne.py` | ganzer Weg über den Vermittler, mit eigenem gekoppeltem Prüfschlüssel |
| `flex-empfangsprobe.py` | misst, ob Bild und Ton durch Tunnel und NAT kommen |

## Aufbau von vorn

1. `server-wireguard.sh` am Server ausführen, Router-Schlüssel erzeugen, beim
   Server als `[Peer]` eintragen:
   `AllowedIPs = 10.77.0.2/32, <Flex-IP>/32`.
2. Am Router eine Sicherung anlegen, dann die ausgefüllte Vorlage einspielen.
3. `flex_tci.py`, `server-einrichten.sh` und `../fernzugriff/` nach
   `/opt/longpath-flex/` kopieren, `server-einrichten.sh` ausführen.
4. `station.pem` und `geraete.json` nach
   `/var/lib/longpath-flex/fernzugriff/` (Eigentümer `lpflex`, Rechte 600),
   dann `systemctl enable --now longpath-station`.

Dieselbe Stations-Id darf nur an **einer** Stelle angemeldet sein. Läuft sie
am Server, bleibt die Station am Mac aus.

Der Server zieht neuen Code **nicht** von selbst nach.

## Gerät koppeln

In der App „NICHT VERBUNDEN“ antippen → „Schlüssel dieses Telefons zeigen“,
am Server als `lpflex`:

```
fuehren.py --ort /var/lib/longpath-flex/fernzugriff --koppeln <Schlüssel> --name <Name>
```

In der App steht als Adresse die Stations-Id, das Token bleibt leer.

## Gemessen

- Tunnel: rund 47 ms bis zur Flex, ohne Verlust; Leitung zwischen den beiden
  Standorten stockte einmal etwa zwei Minuten.
- Ton unkomprimiert von der Flex ≈ 1,6 Mbit/s, Opus ≈ 0,1 Mbit/s.
- Brücke: Ton 12 kHz, Bild 12/s mit 373 Punkten, rund 6 % CPU, 24 MB.

## Fallen

- Die Flex meldet selbst gesetzte Frequenz, Bildmitte und -breite nicht
  zurück; die Brücke führt sie nach angenommenem Befehl selbst nach.
- Die Flex wird erst bei der ersten Verbindung belegt und 20 s nach der
  letzten losgelassen. Solange ein Tonstrom besteht, bleibt ihr
  Lautsprecher stumm.

## Offen

Senden (bewusst gesperrt; vorher klären, was bei einem Leitungsabriss
passiert), Opus statt unkomprimiertem Ton auf der Standortleitung, Logbuch,
Rotor und Spots (die App bekommt dort leere Antworten).
