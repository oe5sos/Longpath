#!/usr/bin/env python3
# =================================================================
# handfunke/flex-server/flex-empfangsprobe.py  (Longpath)
# =================================================================
#
# Anmeldefolge und Paketformate der Flex nach Longpaths
# src/core/FlexRadioConnection und src/core/FlexVitaReader, diese nach
# AetherSDR (https://github.com/aethersdr/AetherSDR) at d58e2b8a (GPLv3,
# primary author Jeremy [KK7GWY]) -- project-level citation per
# docs/attribution/HOW-TO-PORT.md rule 6.
#
# Modification history (Longpath):
#   2026-11-29 -- Written for a headless server by Martin Fischer,
#                 AI-assisted via Anthropic Claude (Claude Code).
# =================================================================
"""Empfangsprobe: Kommt Bild und Ton der Flex durch Tunnel und NAT an?

NUR EMPFANG. Es wird nie ein `xmit` oder `transmit` geschickt. Angelegt werden
eine Empfangsscheibe, ein Panadapter und ein Tonstrom; am Ende wird alles
wieder entfernt. Laeuft schon ein anderer Bediener, passiert nichts.
"""
import select
import socket
import struct
import sys
import time
import uuid

FLEX = sys.argv[1] if len(sys.argv) > 1 else "172.30.30.12"
PORT = 4992
MESSZEIT = 12.0


class Flex:
    def __init__(self):
        self.tcp = socket.create_connection((FLEX, PORT), timeout=8)
        self.rest = b""
        self.nr = 0
        self.zeilen = []
        self.antworten = {}
        self.handle = None
        self.lies(1.0)

    def lies(self, dauer):
        ende = time.time() + dauer
        while True:
            frei = max(0.0, ende - time.time())
            r, _, _ = select.select([self.tcp], [], [], frei)
            if not r:
                return
            daten = self.tcp.recv(65536)
            if not daten:
                raise ConnectionError("Flex hat die Verbindung beendet")
            self.rest += daten
            *ganze, self.rest = self.rest.split(b"\n")
            for z in ganze:
                z = z.decode("utf-8", "replace").strip()
                if z.startswith("H"):
                    self.handle = int(z[1:], 16)
                elif z.startswith("R"):
                    t = z[1:].split("|", 2)
                    self.antworten[int(t[0])] = (int(t[1] or "0", 16),
                                                 t[2] if len(t) > 2 else "")
                self.zeilen.append(z)

    def befehl(self, text, warte=4.0):
        assert not text.startswith(("xmit", "transmit", "atu", "cw")), text
        self.nr += 1
        self.tcp.sendall(f"C{self.nr}|{text}\n".encode())
        ende = time.time() + warte
        while self.nr not in self.antworten and time.time() < ende:
            self.lies(0.1)
        code, body = self.antworten.get(self.nr, (None, "keine Antwort"))
        print(f"  {text!r} -> {'ok' if code == 0 else code} {body[:70]}")
        return code, body


def miss(udp, dauer, titel):
    klassen, zaehler, verloren = {}, {}, 0
    ende = time.time() + dauer
    while time.time() < ende:
        r, _, _ = select.select([udp], [], [], 0.2)
        if not r:
            continue
        paket, absender = udp.recvfrom(65536)
        if len(paket) < 16:
            continue
        kopf, strom = struct.unpack(">II", paket[:8])
        klasse = struct.unpack(">H", paket[14:16])[0]
        n = (kopf >> 16) & 0xF
        schluessel = (klasse, strom)
        if schluessel in zaehler:
            sprung = (n - zaehler[schluessel] - 1) & 0xF
            if sprung < 12:
                verloren += sprung
        zaehler[schluessel] = n
        k = klassen.setdefault(klasse, [0, 0, 0, absender[1]])
        k[0] += 1
        k[1] += len(paket) + 28
        k[2] = max(k[2], len(paket) + 28)
    print(f"--- {titel} ({dauer:.0f} s)")
    gesamt = 0
    for klasse, (anz, byte, gross, quelle) in sorted(klassen.items()):
        kbit = byte * 8 / dauer / 1000
        gesamt += kbit
        print(f"  Klasse 0x{klasse:04X}: {anz} Pakete, {kbit:.0f} kbit/s, "
              f"groesstes {gross} B, Quellport {quelle}")
    print(f"  zusammen {gesamt:.0f} kbit/s, verlorene Pakete: {verloren}")
    if not klassen:
        print("  NICHTS angekommen")


def main():
    f = Flex()
    print("verbunden, Handle %08X" % (f.handle or 0))
    f.befehl("sub client all")
    f.lies(1.5)
    andere = [z for z in f.zeilen
              if "|client 0x" in z and " connected" in z
              and int(z.split("|client 0x")[1].split()[0], 16) != f.handle]
    if andere:
        print("ABBRUCH: schon andere Bediener verbunden:")
        for z in andere:
            print("  " + z[:150])
        return

    f.befehl("client program Longpath")
    kennung = str(uuid.uuid5(uuid.NAMESPACE_DNS, "rv.longpath.at/flex")).upper()
    f.befehl(f"client gui {kennung}")
    f.befehl("client station LongpathServer")
    f.befehl("sub slice all")
    f.lies(1.5)

    pan = scheibe = None
    angelegt = []
    stroeme = []
    udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    udp.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
    udp.bind(("0.0.0.0", 0))
    try:
        code, liste = f.befehl("slice list")
        if not liste.strip():
            code, body = f.befehl("display panafall create x=800 y=400")
            if code == 0:
                pan = body.split(",")[0].strip()
                code, nr = f.befehl(f"slice create pan={pan} freq=14.074000 mode=USB")
                if code == 0:
                    scheibe = nr.strip()
        else:
            print("  Scheiben schon da:", liste)
        port = udp.getsockname()[1]
        udp.sendto(b"\x00", (FLEX, PORT))
        f.befehl(f"client udpport {port}")
        if pan:
            f.befehl(f"display pan set {pan} xpixels=800 ypixels=400")
        for art in ("none", "opus"):
            code, sid = f.befehl(
                f"stream create type=remote_audio_rx compression={art}")
            if code == 0:
                stroeme.append(sid.strip())
            udp.sendto(b"\x00", (FLEX, PORT))
            miss(udp, MESSZEIT, f"Bild + Ton, compression={art}, eigener Port {port}")
            if code == 0:
                f.befehl(f"stream remove 0x{sid.strip().replace('0x', '')}")
                stroeme.pop()
    finally:
        print("aufraeumen")
        for sid in stroeme:
            f.befehl(f"stream remove 0x{sid.replace('0x', '')}")
        if scheibe is not None:
            f.befehl(f"slice remove {scheibe}")
        if pan:
            f.befehl(f"display panafall remove {pan}")
        f.tcp.close()


if __name__ == "__main__":
    main()
