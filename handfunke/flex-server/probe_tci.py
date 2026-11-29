#!/usr/bin/env python3
"""Spielt die Handyseite: verbinden, Bild und Ton zaehlen, abstimmen."""
import base64, math, os, select, socket, struct, sys, time

port = int(sys.argv[1]) if len(sys.argv) > 1 else 50001
s = socket.create_connection(("127.0.0.1", port), timeout=10)
s.sendall(b"GET / HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
          b"Sec-WebSocket-Key: " + base64.b64encode(os.urandom(16)) +
          b"\r\nSec-WebSocket-Version: 13\r\n\r\n")
puf = b""
while b"\r\n\r\n" not in puf:
    puf += s.recv(4096)
puf = puf.split(b"\r\n\r\n", 1)[1]


def sende(t, art=1):
    d = t.encode(); m = os.urandom(4)
    kopf = bytes([0x80 | art, 0x80 | len(d)]) if len(d) < 126 else \
        bytes([0x80 | art, 0xFE]) + struct.pack(">H", len(d))
    s.sendall(kopf + m + bytes(c ^ m[i % 4] for i, c in enumerate(d)))


def sammle(dauer):
    global puf
    texte, bilder, ton, pong = [], [], [], 0
    ende = time.time() + dauer
    while True:
        while len(puf) >= 2:
            n, o = puf[1] & 0x7F, 2
            if n == 126:
                if len(puf) < 4: break
                n, o = struct.unpack(">H", puf[2:4])[0], 4
            if len(puf) < o + n: break
            art, d, puf = puf[0] & 15, puf[o:o + n], puf[o + n:]
            if art == 1: texte.append(d.decode())
            elif art == 10: pong += 1
            elif art == 2:
                h = struct.unpack("<16I", d[:64])
                (bilder if h[6] == 100 else ton).append((h, d[64:]))
        frei = ende - time.time()
        if frei <= 0: return texte, bilder, ton, pong
        if select.select([s], [], [], frei)[0]:
            neu = s.recv(65536)
            if not neu: raise SystemExit("Programm hat getrennt")
            puf += neu


def bericht(titel, dauer):
    texte, bilder, ton, pong = sammle(dauer)
    print(f"--- {titel}")
    meter = [t for t in texte if t.startswith("rx_sensors")]
    for t in texte:
        if not t.startswith("rx_sensors"): print("   ", t)
    if meter: print(f"    S-Meter {len(meter)}x, zuletzt {meter[-1]}")
    if bilder:
        v = [b - 200 for b in bilder[-1][1]]
        print(f"    Bild: {len(bilder) / dauer:.1f}/s, {len(v)} Punkte, "
              f"dBm von {min(v)} bis {max(v)}")
    if ton:
        h = ton[-1][0]
        roh = b"".join(d for _, d in ton)
        zahlen = [h2[5] for h2, _ in ton]
        text = f"    Ton: {sum(zahlen) / dauer:.0f} Werte/s, Rate {h[1]}, Typ {h[2]}"
        if h[2] == 0:
            w = struct.unpack(f"<{len(roh) // 2}h", roh)
            text += f", Pegel eff {math.sqrt(sum(x * x for x in w) / len(w)):.0f}, Spitze {max(map(abs, w))}"
        print(text)
    return texte, pong


bericht("Begruessung", 6)
for c in ("rx_sensors_enable:true,200;", "audio_samplerate:12000;",
          "audio_stream_channels:1;", "audio_stream_sample_type:int16;",
          "audio_start:0;", "spectrum_start:0,373,12,48000;"):
    sende(c)
bericht("Empfang 20 m", 10)
sende("vfo:0,0,7100000;"); sende("modulation:0,lsb;"); sende("rx_filter_band:0,-2700,-100;")
bericht("abgestimmt auf 40 m LSB", 8)
sende("audio_stream_sample_type:mulaw8;")
bericht("mu-law", 4)
sende("trx:0,true;"); sende("tune:0,true;")
sende("", 9)
t, pong = bericht("Sendeversuch (muss abgelehnt werden) + Ping", 3)
print("Pong erhalten:", pong)
sende("vfo:0,0,14074000;"); sende("modulation:0,usb;"); sende("rx_filter_band:0,100,2800;")
bericht("zurueck auf 20 m", 3)
