#!/usr/bin/env python3
"""Pruefstand fuer flex_tci.py mit nachgestellter Flex, nur auf 127.0.0.1.

    python3 pruefe_flex_tci.py [anderes/flex_tci.py]

Das Argument dient der Gegenprobe gegen eine aeltere Fassung.
"""
import asyncio
import base64
import importlib.util
import os
import struct
import sys
from pathlib import Path

PFAD = Path(sys.argv[1] if len(sys.argv) > 1
            else Path(__file__).with_name("flex_tci.py"))
spec = importlib.util.spec_from_file_location("flex_tci", PFAD)
bruecke = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bruecke)
# Der Bandspeicher schreibt in eine Datei; im Pruefstand eine eigene.
import tempfile
SPEICHER = os.path.join(tempfile.mkdtemp(), "bandspeicher.json")
bruecke.BANDSPEICHER_DATEI = SPEICHER

MAC = ("client 0x5AFE0001 connected local_ptt=1 "
       "client_id=00000000-1111-2222-3333-444444444444 program=Longpath station=Shackrechner")
fehler = []


def pruefe(gut, was):
    print(("  ok     " if gut else "  FEHLER ") + was)
    if not gut:
        fehler.append(was)


class FalscheFlex:
    def __init__(self, beim_anmelden=(), anfang_mode="USB", ablehnen=()):
        self.ablehnen = set(ablehnen)
        self.beim_anmelden = beim_anmelden
        self.anfang_mode = anfang_mode
        self.befehle = []
        self.udp_port = None
        self.w = None

    def melde(self, zeile):
        self.w.write(f"S1A2B|{zeile}\n".encode())

    async def bediene(self, r, w):
        self.w = w
        w.write(b"V1.4.0.0\nH1A2B\n")
        while True:
            z = await r.readline()
            if not z:
                return
            nr, befehl = z.decode().strip()[1:].split("|", 1)
            self.befehle.append(befehl)
            antwort = ""
            if befehl.startswith("display panafall create"):
                antwort = "0x40000000,0x42000000"
            elif befehl.startswith("slice create"):
                antwort = "0"
            elif befehl.startswith("stream create"):
                antwort = "4000008"
            elif befehl.startswith("client udpport"):
                self.udp_port = int(befehl.split()[-1])
            code = "5000002D" if befehl in self.ablehnen else "0"
            w.write(f"R{nr}|{code}|{antwort}\n".encode())
            if befehl == "sub client all":
                for m in self.beim_anmelden:
                    self.melde(m)
            if befehl.startswith("slice create"):
                self.melde("slice 0 in_use=1 RF_frequency=14.074000 "
                           f"mode={self.anfang_mode} filter_lo=100 filter_hi=2800 "
                           "client_handle=0x00001A2B pan=0x40000000")

    def hat(self, anfang):
        return any(b.startswith(anfang) for b in self.befehle)


class Telefon:
    async def verbinde(self, port):
        self.r, self.w = await asyncio.open_connection("127.0.0.1", port)
        self.w.write(b"GET / HTTP/1.1\r\nUpgrade: websocket\r\nSec-WebSocket-Key: "
                     + base64.b64encode(os.urandom(16)) + b"\r\n\r\n")
        await self.r.readuntil(b"\r\n\r\n")
        self.texte, self.binaer, self.zu = [], [], False
        self.aufgabe = asyncio.ensure_future(self._lies())

    async def _lies(self):
        try:
            while True:
                a, b = await self.r.readexactly(2)
                n = b & 0x7F
                if n == 126:
                    n = struct.unpack(">H", await self.r.readexactly(2))[0]
                d = await self.r.readexactly(n)
                (self.texte.append(d.decode()) if a & 15 == 1
                 else self.binaer.append(d))
        except (asyncio.IncompleteReadError, OSError):
            self.zu = True

    def sende(self, text):
        d, m = text.encode(), os.urandom(4)
        self.w.write(bytes([0x81, 0x80 | len(d)]) + m
                     + bytes(c ^ m[i % 4] for i, c in enumerate(d)))


    def sende_binaer(self, d):
        m = os.urandom(4)
        kopf = (bytes([0x82, 0x80 | len(d)]) if len(d) < 126
                else bytes([0x82, 0xFE]) + struct.pack(">H", len(d)))
        self.w.write(kopf + m + bytes(c ^ m[i % 4] for i, c in enumerate(d)))


async def warte(bedingung, frist=6.0):
    for _ in range(int(frist / 0.05)):
        if bedingung():
            return True
        await asyncio.sleep(0.05)
    return False


def tonpaket(strom, wert):
    nutz = struct.pack(">256f", *([wert] * 256))
    return struct.pack(">II4sHHII I".replace(" ", ""), 0x18000000, strom,
                       b"\x00\x00\x1c\x2d", 0x534C, 0x03E3, 0, 0, 0) + nutz


async def fall(titel, flex, dann):
    print(titel)
    dienst_flex = await asyncio.start_server(flex.bediene, "127.0.0.1", 0)
    flex_port = dienst_flex.sockets[0].getsockname()[1]
    echt = asyncio.open_connection

    async def umgeleitet(host, port, **kw):
        return await echt(host, flex_port if port == 4992 else port, **kw)

    bruecke.asyncio.open_connection = umgeleitet
    hub = bruecke.Hub("127.0.0.1", "Pruefstand")
    dienst = await asyncio.start_server(hub.bediene, "127.0.0.1", 0)
    takt = asyncio.ensure_future(hub.takt())
    telefon = Telefon()
    try:
        await telefon.verbinde(dienst.sockets[0].getsockname()[1])
        await dann(flex, telefon)
    finally:
        takt.cancel()
        telefon.w.close()
        if hub.flex:
            await hub.flex.schliesse()
        dienst.close()
        dienst_flex.close()
        bruecke.asyncio.open_connection = echt
        await asyncio.sleep(0.3)


async def schon_da(flex, t):
    pruefe(await warte(lambda: t.zu), "das Telefon wird abgewiesen")
    pruefe(any("tx_err:Flex ist am Mac" in x for x in t.texte), "mit Grund")
    pruefe(not flex.hat("client gui"), "keine Anmeldung als Bediener")
    pruefe(not flex.hat("slice create"), "keine Scheibe angelegt")


async def kommt_dazu(flex, t):
    pruefe(await warte(lambda: "ready;" in t.texte), "freie Flex: verbunden")
    flex.melde(MAC)
    pruefe(await warte(lambda: flex.hat("slice remove 0"), 2), "eigene Scheibe entfernt")
    pruefe(await warte(lambda: flex.hat("display panafall remove 0x40000000"), 2),
           "eigenes Bild entfernt")
    pruefe(await warte(lambda: t.zu, 3), "das Telefon wird getrennt")


async def harmlose(flex, t):
    pruefe(await warte(lambda: "ready;" in t.texte),
           "eigene alte Sitzung und Zubehoer stoeren nicht")


async def ton(flex, t):
    pruefe(await warte(lambda: "ready;" in t.texte and flex.udp_port), "verbunden")
    await asyncio.sleep(0.3)
    t.sende("audio_stream_sample_type:int16;")
    t.sende("audio_start:0;")
    await asyncio.sleep(0.3)
    udp, _ = await asyncio.get_running_loop().create_datagram_endpoint(
        asyncio.DatagramProtocol, local_addr=("127.0.0.1", 0))
    ziel = ("127.0.0.1", flex.udp_port)
    for _ in range(20):
        udp.sendto(tonpaket(0x4000099, 0.5), ziel)       # fremder Strom
    await asyncio.sleep(0.3)
    pruefe(not t.binaer, "fremder Tonstrom wird nicht gespielt")
    t.binaer.clear()
    for _ in range(20):
        udp.sendto(tonpaket(0x4000008, float("nan")), ziel)
    for _ in range(40):
        udp.sendto(tonpaket(0x4000008, 0.25), ziel)
    pruefe(await warte(lambda: len(t.binaer) >= 8, 3), "Ton laeuft trotz Unzahlen")
    werte = struct.unpack("<240h", t.binaer[-1][64:]) if t.binaer else (0,)
    pruefe(8000 < werte[-1] < 8400, "und hat den richtigen Pegel")
    udp.close()


async def seitenband(flex, t):
    """2026-11-30: LSB mit 100..2800 an der Flex = oberes Seitenband."""
    pruefe(await warte(lambda: "ready;" in t.texte), "verbunden")
    # Die Scheibe steht noch in USB: dort bleibt der Filter, wie er kommt.
    t.sende("rx_filter_band:0,100,2800;")
    pruefe(await warte(lambda: flex.hat("filt 0 100 2800"), 2), "USB: 100..2800 bleibt")
    # Die Flex meldet LSB -- mit dem alten, positiven Filter. Er wird
    # selbst gerichtet.
    flex.melde("slice 0 mode=LSB filter_lo=100 filter_hi=2800")
    pruefe(await warte(lambda: flex.hat("filt 0 -2800 -100"), 2),
           "LSB mit positivem Filter wird gerichtet")
    flex.melde("slice 0 mode=LSB filter_lo=-2800 filter_hi=-100")
    await asyncio.sleep(0.3)
    zahl_vorher = sum(b.startswith("filt") for b in flex.befehle)
    # Die App schickt die 2.4k-Pille in LSB so, wie sie es Longpath schickt.
    t.sende("rx_filter_band:0,100,2500;")
    pruefe(await warte(lambda: flex.hat("filt 0 -2500 -100"), 2),
           "LSB-Pille aus der App kommt gespiegelt an")
    flex.melde("slice 0 mode=LSB filter_lo=-2500 filter_hi=-100")
    await asyncio.sleep(0.4)
    pruefe(sum(b.startswith("filt") for b in flex.befehle) == zahl_vorher + 1,
           "ein richtiger Filter wird nicht nochmals gestellt")


async def schon_lsb(flex, t):
    """Die Flex legt die Scheibe gleich in LSB mit 100..2800 an (am Geraet
    2026-11-30): der erste Status kommt vor der Scheibennummer."""
    pruefe(await warte(lambda: "ready;" in t.texte), "verbunden")
    pruefe(await warte(lambda: flex.hat("filt 0 -2800 -100"), 2),
           "schon beim Anmelden gerichtet")


async def antenne(flex, t):
    """2026-11-30: Empfangsantenne aus der App, Sendeantenne gesperrt."""
    pruefe(await warte(lambda: "ready;" in t.texte), "verbunden")
    flex.melde("slice 0 ant_list=ANT1,ANT2,RX_A rxant=ANT1 txant=ANT1")
    await asyncio.sleep(0.3)
    t.sende("antenna_list:;")
    pruefe(await warte(lambda: "antenna_list:ANT1|ANT2|RX_A,;" in t.texte, 2),
           "Liste der Flex, keine Sendeliste")
    t.sende("antenna_rx:0,rx_a;")
    pruefe(await warte(lambda: flex.hat("slice set 0 rxant=RX_A"), 2), "RX_A an die Flex")
    pruefe(await warte(lambda: "antenna_ok:rx,0,RX_A;" in t.texte, 2), "bestaetigt")
    pruefe(await warte(lambda: "antenna_ist:0,RX_A,ANT1;" in t.texte, 2), "an alle gemeldet")
    t.sende("antenna_rx:0,ANT3;")
    pruefe(await warte(lambda: "antenna_err:0,unbekannte antenne ANT3;" in t.texte, 2),
           "unbekannte Antenne abgelehnt")
    t.sende("antenna_tx:0,ANT2;")
    pruefe(await warte(lambda: "antenna_err:0,senden am server gesperrt;" in t.texte, 2),
           "Sendeantenne abgelehnt (Riegel zu)")
    pruefe(not flex.hat("slice set 0 txant"), "keine Sendeantenne an die Flex")


async def bandspeicher(flex, t):
    """2026-11-30: Bandtaste kommt an die letzte Stelle zurueck."""
    pruefe(await warte(lambda: "ready;" in t.texte), "verbunden")
    # Die Scheibe steht auf 14.074 USB (FalscheFlex beim Anlegen).
    t.sende("band:0,40;")
    pruefe(await warte(lambda: flex.hat("slice tune 0 7.100000"), 2), "erster Besuch: Bandmitte")
    pruefe(await warte(lambda: flex.hat("slice set 0 mode=LSB"), 2), "mit LSB")
    pruefe(await warte(lambda: "band_ok:0,40m;" in t.texte, 2), "bestaetigt")
    t.sende("vfo:0,0,7185000;")
    await asyncio.sleep(0.4)
    flex.melde("slice 0 mode=LSB")
    t.sende("band:0,20;")
    pruefe(await warte(lambda: flex.hat("slice tune 0 14.074000"), 2), "zurueck auf 14.074")
    pruefe(await warte(lambda: flex.hat("slice set 0 mode=USB"), 2), "mit USB")
    t.sende("band:0,40;")
    pruefe(await warte(lambda: flex.hat("slice tune 0 7.185000"), 2), "und wieder auf 7.185")
    t.sende("band:0,99;")
    pruefe(await warte(lambda: "band_err:0,unbekanntes band 99;" in t.texte, 2),
           "unbekanntes Band abgelehnt")


async def speicher_ueberlebt(flex, t):
    """2026-11-30: der Bandspeicher steht nach dem Neustart noch da."""
    import json as _j
    pruefe(os.path.exists(SPEICHER), "Bandspeicher-Datei geschrieben")
    try:
        inhalt = _j.load(open(SPEICHER))
    except Exception:
        inhalt = {}
    pruefe(inhalt.get("40") == [7185000, "LSB"], "40 m: 7.185 LSB in der Datei")
    neu = bruecke.Hub("127.0.0.1", "Pruefstand")
    pruefe(neu.bandspeicher.get("40") == (7185000, "LSB"), "neue Bruecke findet ihn wieder")


async def sql_agc(flex, t):
    """2026-11-30: SQL-Schwelle und AGC-T wie AetherSDR (Flex 0..100)."""
    pruefe(await warte(lambda: "ready;" in t.texte), "verbunden")
    t.sende("sql_level:0,35;")
    pruefe(await warte(lambda: flex.hat("slice set 0 squelch_level=35"), 2), "SQL an die Flex")
    pruefe(await warte(lambda: "sql_level:0,35;" in t.texte, 2), "SQL zurueckgemeldet")
    t.sende("agc_gain:0,140;")
    pruefe(await warte(lambda: flex.hat("slice set 0 agc_threshold=100"), 2),
           "AGC-T an die Flex, auf 100 begrenzt")
    t.sende("sql_level:0,-80;")
    pruefe(await warte(lambda: flex.hat("slice set 0 squelch_level=0"), 2),
           "dB-Wert von Longpath wird auf 0 begrenzt, nicht durchgereicht")



async def apf_balance(flex, t):
    """2026-12-03: APF und L/R wie AetherSDR (apf=0|1, audio_pan 0..100)."""
    pruefe(await warte(lambda: "ready;" in t.texte), "verbunden")
    pruefe("rx_apf_enable:0,false;" in t.texte, "APF im Gruss gemeldet")
    pruefe("rx_balance:0,0,0;" in t.texte, "L/R im Gruss gemeldet (Mitte)")
    t.sende("rx_apf_enable:0,true;")
    pruefe(await warte(lambda: flex.hat("slice set 0 apf=1"), 2), "APF an die Flex")
    pruefe(await warte(lambda: "rx_apf_enable:0,true;" in t.texte, 2), "APF zurueckgemeldet")
    t.sende("rx_balance:0,0,-20;")
    pruefe(await warte(lambda: flex.hat("slice set 0 audio_pan=25"), 2), "L/R -20 = audio_pan 25")
    pruefe(await warte(lambda: "rx_balance:0,0,-20;" in t.texte, 2), "L/R zurueckgemeldet")
    t.sende("rx_balance:0,0,99;")
    pruefe(await warte(lambda: flex.hat("slice set 0 audio_pan=100"), 2), "L/R auf 100 begrenzt")
    t.sende("rx_balance:0,1,-40;")
    flex.melde("slice 0 audio_pan=75")
    pruefe(not flex.hat("slice set 0 audio_pan=0"), "Kanal 1 geht nicht an die Flex")
    pruefe(await warte(lambda: "rx_balance:0,0,20;" in t.texte, 2), "Flex-Stellung 75 = L/R +20")


async def nr_wie_longpath(flex, t):
    """2026-12-04: NR = lms_nr (NRL) wie Longpaths NR1, die spektrale nr aus.
    Martin: „die NR ist sehr sehr leise" -- das war `nr=1`."""
    pruefe(await warte(lambda: "ready;" in t.texte), "verbunden")
    t.sende("rx_nr_enable:0,true;")
    pruefe(await warte(lambda: flex.hat("slice set 0 lms_nr=1"), 2), "NR an = lms_nr=1")
    pruefe(not flex.hat("slice set 0 nr=1"), "nie nr=1")
    pruefe(flex.hat("slice set 0 nr=0"), "spektrale nr dabei aus")
    flex.melde("slice 0 lms_nr=1 nr=0")
    pruefe(await warte(lambda: "rx_nr_enable:0,true,0;" in t.texte, 2), "an gemeldet, Platz NR1")
    t.sende("rx_nr_enable_ex:0,true,2;")
    pruefe(not flex.hat("slice set 0 nr=1"), "auch _ex,2 schaltet nicht nr=1")
    t.sende("rx_nr_enable:0,false;")
    pruefe(await warte(lambda: flex.hat("slice set 0 lms_nr=0"), 2), "NR aus = lms_nr=0")
    flex.melde("slice 0 lms_nr=0 nr=0")
    zuletzt = lambda: [x for x in t.texte if x.startswith("rx_nr_enable:")][-1:]
    pruefe(await warte(lambda: zuletzt() == ["rx_nr_enable:0,false;"], 2), "aus gemeldet")


async def speicher(flex, t):
    """2026-11-30: Speicherplaetze der Flex in der App, Abruf auf UNSERE Scheibe."""
    pruefe(await warte(lambda: "ready;" in t.texte), "verbunden")
    flex.melde("memory 3 owner=OE5SOS group= freq=7.155000 name=OE\x7fRunde mode=LSB")
    flex.melde("memory 7 owner=OE5SOS group= freq=14.074000 name=FT8 mode=DIGU")
    flex.melde("memory 9 owner=x group= freq=21.000000 name=alt mode=USB")
    flex.melde("memory 9 removed")
    await asyncio.sleep(0.3)
    t.sende("memory_list:;")
    pruefe(await warte(lambda: "memory_list_ok:2;" in t.texte, 2), "zwei Plaetze, der geloeschte fehlt")
    pruefe("memory_zeile:3,7155000,lsb,OE Runde;" in t.texte, "Name mit Leerzeichen, Frequenz in Hz")
    pruefe("memory_zeile:7,14074000,digu,FT8;" in t.texte, "Betriebsart in TCI-Schreibweise")
    t.sende("memory_recall:0,3;")
    pruefe(await warte(lambda: flex.hat("slice tune 0 7.155000"), 2), "eigene Scheibe abgestimmt")
    pruefe(await warte(lambda: flex.hat("slice set 0 mode=LSB"), 2), "Betriebsart gesetzt")
    pruefe(not flex.hat("memory apply"), "kein memory apply (das traefe die aktive Scheibe)")
    pruefe(await warte(lambda: "memory_recall_ok:3;" in t.texte, 2), "bestaetigt")
    t.sende("memory_recall:0,9;")
    pruefe(await warte(lambda: "memory_err:kein speicher 9;" in t.texte, 2), "geloeschter Platz abgelehnt")
    pruefe(flex.hat("sub memories all"), "Speicher abonniert")


def opus_pakete(wert, anzahl):
    """1-kHz-Ton, Spitze `wert`, als Opus-Pakete wie die Flex sie schickt
    (24 kHz stereo, 10-ms-Rahmen, AetherSDR OpusCodec.h)."""
    import ctypes, math
    lib = None
    for pfad in bruecke.OpusDekoder._kandidaten():
        try:
            lib = ctypes.CDLL(pfad); break
        except OSError:
            continue
    lib.opus_encoder_create.restype = ctypes.c_void_p
    lib.opus_encoder_create.argtypes = [ctypes.c_int32, ctypes.c_int, ctypes.c_int,
                                        ctypes.POINTER(ctypes.c_int)]
    lib.opus_encode_float.restype = ctypes.c_int32
    lib.opus_encode_float.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_float),
                                      ctypes.c_int, ctypes.c_char_p, ctypes.c_int32]
    f = ctypes.c_int(0)
    enc = lib.opus_encoder_create(24000, 2, 2049, ctypes.byref(f))   # AUDIO
    pakete, t = [], 0
    for _ in range(anzahl):
        rahmen = (ctypes.c_float * 480)()
        for i in range(240):
            v = wert * math.sin(2 * math.pi * 1000 * t / 24000)
            rahmen[2 * i] = rahmen[2 * i + 1] = v
            t += 1
        aus = ctypes.create_string_buffer(4000)
        n = lib.opus_encode_float(enc, rahmen, 240, aus, 4000)
        nutz = aus.raw[:n]
        kopf = struct.pack(">II4sHHII I".replace(" ", ""), 0x18000000, 0x4000008,
                           b"\x00\x00\x1c\x2d", 0x534C, 0x8005, 0, 0, 0)
        pakete.append(kopf + nutz)
    return pakete


async def opus_ton(flex, t):
    """2026-11-30: Flex-Ton als Opus -- ~100 statt ~1600 kbit/s."""
    if not bruecke.OpusDekoder().bereit:
        pruefe(True, "keine libopus hier -- Fall uebersprungen")
        return
    pruefe(await warte(lambda: "ready;" in t.texte and flex.udp_port), "verbunden")
    pruefe(flex.hat("stream create type=remote_audio_rx compression=opus"), "Opus angefordert")
    await asyncio.sleep(0.3)
    t.sende("audio_stream_sample_type:int16;")
    t.sende("audio_start:0;")
    await asyncio.sleep(0.3)
    udp, _ = await asyncio.get_running_loop().create_datagram_endpoint(
        asyncio.DatagramProtocol, local_addr=("127.0.0.1", 0))
    for p in opus_pakete(0.25, 60):
        udp.sendto(p, ("127.0.0.1", flex.udp_port))
        await asyncio.sleep(0.002)
    pruefe(await warte(lambda: len(t.binaer) >= 10, 3), "Ton kommt am Geraet an")
    werte = [w for b in t.binaer[-6:] for w in struct.unpack(f"<{(len(b) - 64) // 2}h", b[64:])]
    spitze = max(abs(w) for w in werte) if werte else 0
    pruefe(5500 < spitze < 10500, f"Pegel stimmt (Spitze {spitze}, erwartet ~8200)")
    udp.close()


def sendeton(wert, n=480, rate=48000, typ=0):
    """Ein TCI-Sendetonrahmen wie die App (64 Byte Kopf, Stromart 2)."""
    import math
    kopf = [0] * 16
    kopf[1], kopf[2], kopf[5], kopf[6], kopf[7] = rate, typ, n, 2, 1
    werte = [wert * math.sin(2 * math.pi * 1000 * i / rate) for i in range(n)]
    if typ == 0:
        roh = struct.pack(f"<{n}h", *(int(v * 32767) for v in werte))
    else:
        roh = struct.pack(f"<{n}f", *werte)
    return struct.pack("<16I", *kopf) + roh


class TonFaenger(asyncio.DatagramProtocol):
    def __init__(self):
        self.pakete = []

    def datagram_received(self, d, adr):
        self.pakete.append(d)


async def mit_sender(flex, t, erlaubt=True, mode=None):
    """Verbinden, Sendeton-Port umleiten, Riegel setzen."""
    bruecke.SENDEN_ERLAUBT = erlaubt
    udp, faenger = await asyncio.get_running_loop().create_datagram_endpoint(
        TonFaenger, local_addr=("127.0.0.1", 0))
    bruecke.FLEX_TON_PORT = udp.get_extra_info("sockname")[1]
    pruefe(await warte(lambda: "ready;" in t.texte and flex.udp_port), "verbunden")
    if mode:
        flex.melde(f"slice 0 mode={mode}")
    flex.melde("transmit mic_selection=MIC rfpower=50 tunepower=40")
    await asyncio.sleep(0.3)
    return udp, faenger


def xmit(flex):
    return [b for b in flex.befehle if b.startswith("xmit")]


async def senden_gesperrt(flex, t):
    udp, _ = await mit_sender(flex, t, erlaubt=False)
    t.sende("trx:0,true;")
    pruefe(await warte(lambda: any("tx_err:senden am server gesperrt" in x for x in t.texte), 2),
           "Riegel am Server meldet tx_err")
    pruefe(not xmit(flex), "kein xmit an der Flex")
    pruefe(not flex.hat("stream create type=remote_audio_tx"), "kein Sendestrom angelegt")
    udp.close()


async def senden_falsche_betriebsart(flex, t):
    udp, _ = await mit_sender(flex, t, mode="AM")
    t.sende("trx:0,true;")
    pruefe(await warte(lambda: any("tx_err:nur in usb" in x for x in t.texte), 2),
           "AM wird abgelehnt")
    pruefe(not xmit(flex), "kein xmit")
    udp.close()


def tunebef(flex):
    return [b for b in flex.befehle if b.startswith("transmit tune") or b.startswith("xmit")]


async def timeout_rueckfall(flex, t):
    udp, _ = await mit_sender(flex, t)
    t.sende("tune:0,true;")
    pruefe(await warte(lambda: "transmit tune 1" in flex.befehle, 2),
           "30000 abgelehnt -> 60000 -> getastet")
    pruefe("interlock set timeout=60000" in flex.befehle, "Rueckfall 60000 geschickt")
    pruefe(await warte(lambda: any(x.startswith("tx_sensors:0,") for x in t.texte), 1),
           "beim TUNE kommen tx_sensors (Leistung/SWR)")
    erste = next(x for x in t.texte if x.startswith("tx_sensors:0,"))
    pruefe(erste.rstrip(";").split(",")[4] == "0.00",
           "ohne Messwert SWR 0 (App zeigt —), keine erfundene 1,0")
    t.sende("tune:0,false;")
    pruefe(await warte(lambda: "transmit tune 0" in flex.befehle, 2), "aus")
    udp.close()


async def timeout_geht_nicht(flex, t):
    udp, _ = await mit_sender(flex, t)
    t.sende("tune:0,true;")
    pruefe(await warte(lambda: any("tx_err:tx-timeout nicht gesetzt" in x for x in t.texte), 2),
           "beide Timeouts abgelehnt -> nicht getastet")
    pruefe("transmit tune 1" not in flex.befehle, "kein transmit tune 1")
    udp.close()


async def leistung_regler(flex, t):
    udp, _ = await mit_sender(flex, t)
    t.sende("drive:0,50;")
    pruefe(await warte(lambda: "transmit set rfpower=10" in flex.befehle, 2),
           "PWR 50 -> hoechstens 10")
    t.sende("drive:0,4;")
    pruefe(await warte(lambda: "transmit set rfpower=4" in flex.befehle, 2), "PWR 4 -> 4")
    pruefe(await warte(lambda: any("drive:0,4;" in x for x in t.texte), 1), "Regler zeigt 4")
    t.sende("modulation:0,digl;")
    await asyncio.sleep(0.3)
    flex.melde("slice 0 mode=DIGL")
    await asyncio.sleep(0.3)
    t.sende("trx:0,true;")
    pruefe(await warte(lambda: any("tx_err:nur in usb" in x for x in t.texte), 2),
           "DIGL wird fuer SENDEN abgelehnt")
    udp.close()


async def leistung_gesperrt(flex, t):
    udp, _ = await mit_sender(flex, t, erlaubt=False)
    t.sende("drive:0,5;")
    await asyncio.sleep(0.5)
    pruefe(not any(b.startswith("transmit set rfpower") for b in flex.befehle),
           "Riegel zu -> PWR aendert nichts")
    udp.close()


async def sendeantenne(flex, t):
    udp, _ = await mit_sender(flex, t)
    flex.melde("slice 0 ant_list=ANT1,ANT2,RX_A tx_ant_list=ANT1,ANT2 rxant=ANT1 txant=ANT1")
    await asyncio.sleep(0.3)
    t.sende("antenna_list:;")
    pruefe(await warte(lambda: "antenna_list:ANT1|ANT2|RX_A,ANT1|ANT2;" in t.texte, 2),
           "Riegel offen: Sendeliste ANT1|ANT2")
    t.sende("antenna_tx:0,ant2;")
    pruefe(await warte(lambda: flex.hat("slice set 0 txant=ANT2"), 2), "TX ANT2 an die Flex")
    pruefe(await warte(lambda: "antenna_ok:tx,0,ANT2;" in t.texte, 2), "bestaetigt")
    t.sende("antenna_tx:0,RX_A;")
    pruefe(await warte(lambda: "antenna_err:0,unbekannte antenne RX_A;" in t.texte, 2),
           "RX_A ist keine Sendeantenne")
    t.sende("tune:0,true;")
    pruefe(await warte(lambda: "transmit tune 1" in flex.befehle, 2), "TUNE an")
    t.sende("antenna_tx:0,ANT1;")
    pruefe(await warte(lambda: "antenna_err:0,senden laeuft;" in t.texte, 2),
           "beim Senden nicht umschalten")
    pruefe(not flex.hat("slice set 0 txant=ANT1"), "kein Umschalten unter Last")
    t.sende("tune:0,false;")
    udp.close()


async def tune_gesperrt(flex, t):
    udp, _ = await mit_sender(flex, t, erlaubt=False)
    t.sende("tune:0,true;")
    pruefe(await warte(lambda: any("tx_err:senden am server gesperrt" in x for x in t.texte), 2),
           "TUNE: Riegel am Server")
    pruefe(not tunebef(flex), "kein transmit tune an der Flex")
    udp.close()


async def tune_ablauf(flex, t):
    udp, _ = await mit_sender(flex, t, mode="AM")
    t.sende("tune:0,true;")
    pruefe(await warte(lambda: "transmit tune 1" in flex.befehle, 2), "transmit tune 1 (auch in AM)")
    i = flex.befehle.index("transmit tune 1")
    pruefe("interlock set timeout=30000" in flex.befehle[:i], "TUNE: Timeout vorher")
    pruefe("transmit set tunepower=1" in flex.befehle[:i], "TUNE: Tune-Leistung immer 1 W")
    pruefe(flex.hat("slice set 0 tx=1"), "eigene Scheibe")
    pruefe(not flex.hat("stream create type=remote_audio_tx"), "kein Sendestrom")
    pruefe(any("tune:0,true" in x for x in t.texte), "tune:0,true an alle")
    for _ in range(6):                 # 1,5 s Herzschlag
        await asyncio.sleep(0.25)
        t.sende("tune:0,true;")
    pruefe(tunebef(flex)[-1:] == ["transmit tune 1"], "mit Herzschlag noch an")
    t.sende("trx:0,true;")
    pruefe(await warte(lambda: any("tx_err:erst loslassen" in x for x in t.texte), 2),
           "SENDEN waehrend TUNE abgelehnt")
    pruefe(tunebef(flex)[-1:] == ["transmit tune 1"], "TUNE laeuft weiter")
    t.sende("tune:0,false;")
    pruefe(await warte(lambda: tunebef(flex)[-2:] == ["transmit tune 0", "xmit 0"], 2),
           "los -> transmit tune 0, xmit 0")
    pruefe(await warte(lambda: any("tune:0,false" in x for x in t.texte), 1), "tune:0,false an alle")
    udp.close()


async def tune_ohne_herz(flex, t):
    udp, _ = await mit_sender(flex, t)
    t.sende("tune:0,true;")
    pruefe(await warte(lambda: "transmit tune 1" in flex.befehle, 2), "transmit tune 1")
    await asyncio.sleep(1.5)
    pruefe(tunebef(flex)[-1:] == ["transmit tune 1"], "nach 1,5 s noch an")
    pruefe(await warte(lambda: "transmit tune 0" in flex.befehle, 2.0), "ohne Herzschlag -> aus")
    pruefe(any("tx_err:telefon meldet sich nicht" in x for x in t.texte), "Grund ans Telefon")
    udp.close()


async def tune_hoechstens(flex, t):
    alt = bruecke.TUNE_HOECHSTENS_S
    bruecke.TUNE_HOECHSTENS_S = 0.6
    try:
        udp, _ = await mit_sender(flex, t)
        t.sende("tune:0,true;")
        pruefe(await warte(lambda: "transmit tune 1" in flex.befehle, 2), "transmit tune 1")
        for _ in range(12):
            await asyncio.sleep(0.2)
            t.sende("tune:0,true;")
        pruefe("transmit tune 0" in flex.befehle, "Deckel -> aus trotz Herzschlag")
        pruefe(any("tx_err:tune hoechstens" in x for x in t.texte), "Grund ans Telefon")
        pruefe(flex.befehle.count("transmit tune 1") == 1, "Herzschlag tastet nicht neu")
        t.sende("tune:0,false;")
        await asyncio.sleep(0.2)
        t.sende("tune:0,true;")
        pruefe(await warte(lambda: flex.befehle.count("transmit tune 1") == 2, 2),
               "nach Loslassen geht ein neuer Druck")
        t.sende("tune:0,false;")
        udp.close()
    finally:
        bruecke.TUNE_HOECHSTENS_S = alt


async def tune_geraet_weg(flex, t):
    udp, _ = await mit_sender(flex, t)
    t.sende("tune:0,true;")
    pruefe(await warte(lambda: "transmit tune 1" in flex.befehle, 2), "transmit tune 1")
    t.w.close()
    pruefe(await warte(lambda: "transmit tune 0" in flex.befehle, 1.5), "Geraet weg -> aus")
    udp.close()


async def senden_ablauf(flex, t):
    if not bruecke.OpusKoder().bereit:
        pruefe(True, "keine libopus hier -- Fall uebersprungen")
        return
    udp, faenger = await mit_sender(flex, t)
    flex.melde("transmit dax=1")      # nach DIGL/FT8 bleibt das stehen
    await asyncio.sleep(0.1)
    t.sende("trx:0,true;")
    pruefe(await warte(lambda: "xmit 1" in flex.befehle, 2), "xmit 1 an der Flex")
    i = flex.befehle.index("xmit 1")
    pruefe("transmit set dax=0" in flex.befehle[:i], "dax=0 VOR dem Tasten (sonst verwirft die Flex den Ton)")
    pruefe("interlock set timeout=30000" in flex.befehle[:i], "TX-Timeout 30 s VOR dem Tasten")
    pruefe("transmit set rfpower=10" in flex.befehle[:i], "Leistung 50 -> 10 gesenkt")
    pruefe(flex.hat("stream create type=remote_audio_tx compression=opus"), "Opus-Sendestrom")
    pruefe(flex.hat("slice set 0 tx=1"), "eigene Scheibe sendet")
    pruefe("mic input PC" in flex.befehle, "Mikrofon auf PC")
    pruefe(any("trx:0,true" in x for x in t.texte), "trx:0,true an alle")
    # 0,6 s Ton in 10-ms-Stuecken, int16 48 kHz wie die App
    for _ in range(60):
        t.sende_binaer(sendeton(0.3))
        await asyncio.sleep(0.01)
    pruefe(await warte(lambda: len(faenger.pakete) >= 40, 2),
           f"Opus-Pakete an der Flex ({len(faenger.pakete)})")
    p = faenger.pakete[0] if faenger.pakete else b"\0" * 28
    w0, strom, oui, kl = struct.unpack_from(">IIII", p)
    pruefe(strom == 0x4000008 and kl == 0x534C8005 and (w0 >> 28) == 3,
           "VITA-Kopf wie AetherSDR")
    pruefe((w0 & 0xFFFF) == (len(p) + 3) // 4, "Laenge im Kopf wie AetherSDR (aufgerundet)")
    t.sende("trx:0,false;")
    pruefe(await warte(lambda: xmit(flex)[-1:] == ["xmit 0"], 2), "Taste los -> xmit 0")
    pruefe(await warte(lambda: "mic input MIC" in flex.befehle, 2), "Mikrofon zurueck auf MIC")
    pruefe(await warte(lambda: "transmit set dax=1" in flex.befehle, 2), "dax zurueck auf 1")
    udp.close()


async def senden_stille(flex, t):
    if not bruecke.OpusKoder().bereit:
        return
    udp, _ = await mit_sender(flex, t)
    t.sende("trx:0,true;")
    pruefe(await warte(lambda: "xmit 1" in flex.befehle, 2), "xmit 1")
    # Anlauf: 3 s Zeit fuer das Mikrofon, dann los
    await asyncio.sleep(2.0)
    pruefe(xmit(flex)[-1:] == ["xmit 1"], "im Anlauf noch getastet")
    pruefe(await warte(lambda: xmit(flex)[-1:] == ["xmit 0"], 2.5), "kein Ton -> xmit 0")
    pruefe(any("tx_err:kein ton vom telefon" in x for x in t.texte), "Grund ans Telefon")
    # nach erstem Ton: 1 s Stille reicht
    t.sende("trx:0,true;")
    pruefe(await warte(lambda: xmit(flex)[-1:] == ["xmit 1"], 2), "wieder getastet")
    t.sende_binaer(sendeton(0.3))
    await asyncio.sleep(0.1)
    vorher = len(xmit(flex))
    pruefe(await warte(lambda: len(xmit(flex)) > vorher, 1.8), "Ton bricht ab -> nach ~1 s los")
    udp.close()


async def senden_hoechstens(flex, t):
    if not bruecke.OpusKoder().bereit:
        return
    alt = bruecke.SENDE_HOECHSTENS_S
    bruecke.SENDE_HOECHSTENS_S = 0.5
    try:
        udp, _ = await mit_sender(flex, t)
        t.sende("trx:0,true;")
        pruefe(await warte(lambda: "xmit 1" in flex.befehle, 2), "xmit 1")
        for _ in range(100):
            t.sende_binaer(sendeton(0.3))
            await asyncio.sleep(0.01)
            if xmit(flex)[-1:] == ["xmit 0"]:
                break
        pruefe(xmit(flex)[-1:] == ["xmit 0"], "Hoechstzeit -> xmit 0 trotz Ton")
        udp.close()
    finally:
        bruecke.SENDE_HOECHSTENS_S = alt


async def senden_geraet_weg(flex, t):
    if not bruecke.OpusKoder().bereit:
        return
    udp, _ = await mit_sender(flex, t)
    t.sende("trx:0,true;")
    pruefe(await warte(lambda: "xmit 1" in flex.befehle, 2), "xmit 1")
    t.sende_binaer(sendeton(0.3))
    t.w.close()                      # Telefon weg, mitten im Senden
    pruefe(await warte(lambda: xmit(flex)[-1:] == ["xmit 0"], 1.5),
           "Geraet weg -> xmit 0 sofort")
    udp.close()


def sendepegel():
    print("Sendepegel")
    a = bruecke.anheben([0.1, -0.1, 0.01, 0.0, 1.0, -1.0])
    pruefe(0.5 < a[0] < 0.6 and a[1] == -a[0], "-20 dBFS -> etwa -5 dBFS, beide Vorzeichen")
    pruefe(abs(a[2] - 0.01 * 10 ** (15 / 20)) < 1e-9, "leise Stellen linear +15 dB")
    pruefe(a[3] == 0.0, "Stille bleibt Stille")
    pruefe(max(abs(x) for x in a) <= bruecke.SENDE_DECKE, "nie ueber die Decke")
    alle = bruecke.anheben([i / 1000 for i in range(-1000, 1001)])
    pruefe(all(alle[i] <= alle[i + 1] for i in range(len(alle) - 1)), "Kennlinie steigt stetig")


async def haupt():
    sendepegel()
    await fall("Der Mac ist schon da", FalscheFlex([MAC]), schon_da)
    await fall("Der Mac kommt dazu", FalscheFlex(), kommt_dazu)
    eigen = ("client 0x11111111 connected client_id=%s program=Longpath station=LongpathServer"
             % str(__import__("uuid").uuid5(__import__("uuid").NAMESPACE_DNS,
                                            "rv.longpath.at/flex")).upper())
    await fall("Harmlose Eintraege",
               FalscheFlex([eigen, "client 0x22222222 connected program=Verstaerker"]),
               harmlose)
    await fall("Tonstrom", FalscheFlex(), ton)
    await fall("Seitenband", FalscheFlex(), seitenband)
    await fall("Gleich in LSB", FalscheFlex(anfang_mode="LSB"), schon_lsb)
    await fall("Antenne", FalscheFlex(), antenne)
    await fall("Bandspeicher", FalscheFlex(), bandspeicher)
    await fall("Bandspeicher nach Neustart", FalscheFlex(), speicher_ueberlebt)
    await fall("SQL und AGC", FalscheFlex(), sql_agc)
    await fall("APF und L/R", FalscheFlex(), apf_balance)
    await fall("NR wie Longpath (lms_nr)", FalscheFlex(), nr_wie_longpath)
    await fall("Speicherkanaele", FalscheFlex(), speicher)
    await fall("Opus-Ton", FalscheFlex(), opus_ton)
    await fall("Senden: Riegel am Server", FalscheFlex(), senden_gesperrt)
    await fall("Senden: falsche Betriebsart", FalscheFlex(), senden_falsche_betriebsart)
    await fall("Sendeantenne", FalscheFlex(), sendeantenne)
    await fall("PWR-Regler", FalscheFlex(), leistung_regler)
    await fall("PWR gesperrt", FalscheFlex(), leistung_gesperrt)
    await fall("TUNE: Riegel", FalscheFlex(), tune_gesperrt)
    await fall("Timeout: Rueckfall 1 min",
               FalscheFlex(ablehnen={"interlock set timeout=30000"}), timeout_rueckfall)
    await fall("Timeout: geht gar nicht",
               FalscheFlex(ablehnen={"interlock set timeout=30000",
                                     "interlock set timeout=60000"}), timeout_geht_nicht)
    await fall("TUNE: Ablauf", FalscheFlex(), tune_ablauf)
    await fall("TUNE: ohne Herzschlag", FalscheFlex(), tune_ohne_herz)
    await fall("TUNE: Hoechstzeit", FalscheFlex(), tune_hoechstens)
    await fall("TUNE: Geraet weg", FalscheFlex(), tune_geraet_weg)
    await fall("Senden: Ablauf", FalscheFlex(), senden_ablauf)
    await fall("Senden: Stille", FalscheFlex(), senden_stille)
    await fall("Senden: Hoechstzeit", FalscheFlex(), senden_hoechstens)
    await fall("Senden: Geraet weg", FalscheFlex(), senden_geraet_weg)
    print("ALLES GUT" if not fehler else f"{len(fehler)} FEHLER")
    return 1 if fehler else 0


sys.exit(asyncio.run(haupt()))
