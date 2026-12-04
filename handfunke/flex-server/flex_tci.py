#!/usr/bin/env python3
# =================================================================
# handfunke/flex-server/flex_tci.py  (Longpath)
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
"""flex_tci.py -- eine FlexRadio fuer die Longpath-Handyseite, ohne Rechner.

Laeuft kopflos auf dem Server. Nach aussen spricht es den Teil von TCI, den
die Handyseite braucht (nur auf 127.0.0.1, davor sitzt die Fernzugriff-
Station); nach innen die Flex-Befehlsschnittstelle und die VITA-49-Stroeme.

NUR EMPFANG. Es gibt keinen Weg zum Senden: `trx` und `tune` werden
abgelehnt, und `Flex.befehl` verweigert jeden Sendebefehl.

Die Flex wird erst angefasst, wenn ein Geraet verbunden ist, und kurz nach
dem letzten wieder losgelassen (sonst bliebe ihr Lautsprecher stumm).

Ein anderer Bediener (Longpath am Mac, SmartSDR) hat VORRANG: ist er da, wird
nichts angelegt; kommt er dazu, wird sofort alles Eigene entfernt. Longpath
uebernimmt naemlich jede vorhandene Scheibe, auch eine fremde (29.11.2026).

Nur Standardbibliothek. Paketformate wie in Longpath (core/FlexVitaReader).
"""
import argparse
import asyncio
import json
import os
import base64
import ctypes
import ctypes.util
import glob
import hashlib
import logging
import math
import re
import struct
import time
import uuid

log = logging.getLogger("flex-tci")

KOPF_VITA = 28
KLASSE_TON = 0x03E3
KLASSE_OPUS = 0x8005      # Opus-Ton (AetherSDR PanadapterStream PCC_OPUS)
KLASSE_FFT = 0x8003
KLASSE_METER = 0x8002
MIN_DBM, MAX_DBM, Y_PIXEL = -135.0, -40.0, 700
# Opus fuer den Flex-Ton (2026-11-30); LONGPATH_OPUS=0 schaltet zurueck.
OPUS_ERLAUBT = os.environ.get("LONGPATH_OPUS", "1") != "0"
# Senden aus der App (2026-12-01). Riegel am Server: ohne LONGPATH_SENDEN=1
# lehnt die Bruecke jedes Tasten ab -- Ausliefern allein schaltet nichts frei.
SENDEN_ERLAUBT = os.environ.get("LONGPATH_SENDEN", "0") == "1"
FLEX_TON_PORT = 4991                # VITA-49 zur Flex (AetherSDR)
# Nur Betriebsarten, in denen ohne Ton keine Leistung kommt: reisst die
# Standortleitung mitten im Senden ab (30.11.: 49 Ausfaelle in vier Stunden),
# erreicht kein `xmit 0` die Flex -- in SSB/DIGI sendet sie dann Stille.
# AM, FM, CW und TUNE haben einen Traeger und bleiben am Mac.
# DIGU/DIGL raus (02.12.2026): dort nimmt die Flex den Sendeton von DAX, nicht
# vom PC-Mikrofon -- vier Durchgaenge in DIGL ohne ein Watt.
SENDE_MODI = {"USB", "LSB"}
SENDE_HOECHSTENS_S = 180.0
SENDE_STILLE_S = 1.0          # so lange ohne Ton vom Telefon -> loesen
SENDE_ANLAUF_S = 3.0          # bis der erste Ton da ist (Mikrofon startet)
# TUNE (Martin 02.12.2026, auf sein Ja nach dem Hinweis): ein Traeger, der
# bei abgerissener Standortleitung bis zum TX-Timeout der Flex weiterlaeuft.
# Darum kurz gedeckelt und nur, solange das Telefon jede Sekunde meldet,
# dass der Finger noch drauf ist.
TUNE_HOECHSTENS_S = 20.0
# Vor jedem Tasten (Martin 02.12.2026: "bitte mache du das"): TX-Timeout der
# Flex auf 30 s -- die einzige Sicherung, wenn die Standortleitung reisst --
# und Leistung/Tune-Leistung hoechstens 10 %. Befehle wie AetherSDR
# (RadioSetupDialog: `interlock set timeout=<ms>`, TransmitModel:
# `transmit set rfpower=`/`tunepower=`). Bleibt an der Flex so stehen.
FLEX_TX_TIMEOUT_MS = 30000
# 30000 lehnte die FLEX-8400 am 02.12. mit 0x5000002D ab; SmartSDR zeigt den
# Timeout in Minuten -- darum als Rueckfall 60000 (1 min), nie mehr.
FLEX_TX_TIMEOUT_RUECKFALL_MS = 60000
SENDE_LEISTUNG_MAX = 10
# Martin 02.12.2026: "tune leistung bitte immer bei app 1 watt!" -- vor JEDEM
# TUNE tunepower=1 (Prozent; FLEX-8400 = 100 W, also 1 W).
TUNE_LEISTUNG = 1
# SWR nur bei anliegendem Traeger uebernehmen: beim Auf- und Abtasten liefert
# die Flex Ausreisser (02.12.: App 4,7, Longpath 1,x).
SWR_AB_WATT = 0.3
# Sendeton vom Telefon anheben (02.12.2026, Martin: „Ja, anheben"). Am
# Telefon kam Sprache mit ~-20 dBFS Spitze an; bei mic_level 40 zeigte die
# Flex dann hoechstens 0,02 W statt der eingestellten 10 W. +15 dB bringen
# die Spitzen nahe Vollaussteuerung; der Begrenzer darueber haelt laute
# Stellen weich unter SENDE_DECKE, statt hart abzuschneiden. Bewusst hier
# und nicht `mic_level` an der Flex: den benutzt Longpath am Mac mit.
SENDE_ANHEBUNG_DB = 15.0
SENDE_DECKE = 0.9
TUNE_HERZ_S = 2.5            # so lange ohne erneutes tune:..,true -> loesen
NACHLAUF_S = 20.0
STILLE_S = 8.0          # so lange ohne ein Paket gilt die Flex als weg
VERBOTEN = re.compile(r"^\s*(xmit|transmit|atu|cw|cwx|interlock)\b", re.I)

ZU_TCI = {"USB": "usb", "LSB": "lsb", "CW": "cw", "AM": "am", "SAM": "sam",
          "FM": "nfm", "NFM": "nfm", "DFM": "nfm", "DIGU": "digu",
          "DIGL": "digl", "RTTY": "digl"}
ZU_FLEX = {"usb": "USB", "lsb": "LSB", "cw": "CW", "am": "AM", "sam": "SAM",
           "nfm": "FM", "fm": "FM", "dsb": "AM", "digu": "DIGU",
           "digl": "DIGL", "drm": "USB"}
AGC_ZU_FLEX = {"off": "off", "long": "slow", "slow": "slow", "normal": "med",
               "med": "med", "fast": "fast", "custom": "med"}
AGC_ZU_TCI = {"off": "off", "slow": "slow", "med": "normal", "fast": "fast"}


def mulaw(x):
    """Ein Int16-Wert nach G.711 mu-law."""
    vz = 0x80 if x < 0 else 0
    x = min(-x if x < 0 else x, 32635) + 0x84
    exp = x.bit_length() - 8
    return ~(vz | (exp << 4) | ((x >> (exp + 3)) & 0x0F)) & 0xFF


MULAW = bytes(mulaw(i if i < 32768 else i - 65536) for i in range(65536))


# Betriebsarten, deren Durchlass UNTER der Traegerfrequenz liegt. Die Flex
# will ihn dort negativ (LSB: filter_lo=-2800 filter_hi=-100). Die App
# schickt Sprachfilter aber wie an Longpath positiv ("100,2800" -- Longpath
# spiegelt selbst). Ungespiegelt durchgereicht stand die Flex am 2026-11-30
# auf LSB mit 100..2800: man hoerte das obere Seitenband in LSB, alles da,
# nichts verstaendlich ("als wäre die betriebsart falsch").
UNTEN = {"LSB", "DIGL"}


def flex_durchlass(mode, lo, hi):
    """Durchlass so, wie die Flex ihn fuer `mode` erwartet."""
    if (mode or "").upper() in UNTEN and lo >= 0 and hi > 0:
        return -hi, -lo
    return lo, hi


# Bandspeicher (2026-11-30): je Band die Mitte und Betriebsart fuer den
# ersten Besuch, danach die letzte Stelle. Grenzen IARU Region 1 wie
# app.js BAENDER.
BAND_ERST = {
    "160": (1840000, "LSB"), "80": (3700000, "LSB"), "60": (5357000, "USB"),
    "40": (7100000, "LSB"), "30": (10120000, "CW"), "20": (14200000, "USB"),
    "17": (18120000, "USB"), "15": (21250000, "USB"), "12": (24940000, "USB"),
    "10": (28400000, "USB"), "6": (50150000, "USB"),
}
BAND_GRENZEN = {
    "160": (1810000, 2000000), "80": (3500000, 3800000), "60": (5330000, 5410000),
    "40": (7000000, 7200000), "30": (10100000, 10150000), "20": (14000000, 14350000),
    "17": (18068000, 18168000), "15": (21000000, 21450000), "12": (24890000, 24990000),
    "10": (28000000, 29700000), "6": (50000000, 52000000),
}


BANDSPEICHER_DATEI = os.environ.get(
    "LONGPATH_BANDSPEICHER", "/var/lib/longpath-flex/bandspeicher.json")


def bandspeicher_laden(pfad=None):
    pfad = pfad or BANDSPEICHER_DATEI
    try:
        with open(pfad, encoding="utf-8") as d:
            roh = json.load(d)
        return {k: (int(v[0]), str(v[1])) for k, v in roh.items()
                if k in BAND_ERST and isinstance(v, list) and len(v) == 2}
    except (OSError, ValueError, TypeError):
        return {}


def bandspeicher_sichern(speicher, pfad=None):
    """Erst in eine Nebendatei, dann umbenennen: ein Abbruch mitten im
    Schreiben laesst die alte Fassung stehen statt einer halben."""
    pfad = pfad or BANDSPEICHER_DATEI
    try:
        neu = pfad + ".neu"
        with open(neu, "w", encoding="utf-8") as d:
            json.dump({k: list(v) for k, v in speicher.items()}, d)
        os.replace(neu, pfad)
    except OSError as e:
        log.warning("Bandspeicher nicht gesichert: %s", e)


def band_von(hz):
    for n, (von, bis) in BAND_GRENZEN.items():
        if von <= hz <= bis:
            return n
    return None


class OpusDekoder:
    """libopus ueber ctypes (2026-11-30): der Flex-Ton als Opus statt
    unkomprimiert -- rund 100 statt 1600 kbit/s ueber die Standortleitung.

    Flex-Format nach AetherSDR OpusCodec.h @d58e2b8a9: 24 kHz, stereo,
    10-ms-Rahmen; ein VITA-Paket der Klasse 0x8005 traegt hinter dem Kopf
    genau ein Opus-Paket (PanadapterStream::decodeOpusAudio).

    Gefunden wird libopus ueber LONGPATH_LIBOPUS, die PyAV-Bibliotheken
    der Station am Server, das System oder Homebrew. Gibt es keine, ist
    `bereit` falsch und die Bruecke bleibt beim unkomprimierten Ton.
    """
    RATE, KANAELE, MAX_RAHMEN = 24000, 2, 5760

    def __init__(self):
        self.bereit = False
        self._lib = self._dec = None
        for pfad in self._kandidaten():
            try:
                lib = ctypes.CDLL(pfad)
                lib.opus_decoder_create.restype = ctypes.c_void_p
                lib.opus_decoder_create.argtypes = [
                    ctypes.c_int32, ctypes.c_int, ctypes.POINTER(ctypes.c_int)]
                lib.opus_decode_float.restype = ctypes.c_int
                lib.opus_decode_float.argtypes = [
                    ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int32,
                    ctypes.POINTER(ctypes.c_float), ctypes.c_int, ctypes.c_int]
                fehler = ctypes.c_int(0)
                dec = lib.opus_decoder_create(self.RATE, self.KANAELE, ctypes.byref(fehler))
                if dec and fehler.value == 0:
                    self._lib, self._dec, self.bereit = lib, dec, True
                    self._puffer = (ctypes.c_float * (self.MAX_RAHMEN * self.KANAELE))()
                    log.info("Opus: %s", pfad)
                    return
            except OSError:
                continue

    @staticmethod
    def _kandidaten():
        k = []
        if os.environ.get("LONGPATH_LIBOPUS"):
            k.append(os.environ["LONGPATH_LIBOPUS"])
        k += sorted(glob.glob("/opt/longpath-flex/venv/lib/python3*/site-packages/av.libs/libopus*.so*"))
        f = ctypes.util.find_library("opus")
        if f:
            k.append(f)
        k += ["/opt/homebrew/lib/libopus.0.dylib", "libopus.so.0"]
        return k

    def mono(self, paket):
        """Ein Opus-Paket -> Mono-Werte (24 kHz, float). Leer bei Fehler."""
        if not self.bereit or not paket:
            return []
        n = self._lib.opus_decode_float(self._dec, paket, len(paket),
                                        self._puffer, self.MAX_RAHMEN, 0)
        if n <= 0:
            return []
        b = self._puffer
        return [(b[2 * i] + b[2 * i + 1]) * 0.5 for i in range(n)]


class OpusKoder:
    """Der Sendeton fuer die Flex: 24 kHz stereo, 10-ms-Rahmen (240 Werte je
    Kanal), wie AetherSDR AudioEngine.cpp (Opus TX path) und OpusCodec.h
    @d58e2b8a9. Die Flex erzwingt Opus auf remote_audio_tx."""
    RAHMEN = 240

    def __init__(self):
        self.bereit = False
        for pfad in OpusDekoder._kandidaten():
            try:
                lib = ctypes.CDLL(pfad)
                lib.opus_encoder_create.restype = ctypes.c_void_p
                lib.opus_encoder_create.argtypes = [
                    ctypes.c_int32, ctypes.c_int, ctypes.c_int,
                    ctypes.POINTER(ctypes.c_int)]
                lib.opus_encode_float.restype = ctypes.c_int32
                lib.opus_encode_float.argtypes = [
                    ctypes.c_void_p, ctypes.POINTER(ctypes.c_float), ctypes.c_int,
                    ctypes.c_char_p, ctypes.c_int32]
                fehler = ctypes.c_int(0)
                enc = lib.opus_encoder_create(24000, 2, 2049, ctypes.byref(fehler))
                if enc and fehler.value == 0:
                    self._lib, self._enc, self.bereit = lib, enc, True
                    self._ein = (ctypes.c_float * (2 * self.RAHMEN))()
                    self._aus = ctypes.create_string_buffer(4000)
                    return
            except OSError:
                continue

    def rahmen(self, mono240):
        """240 Mono-Werte -> ein Opus-Paket (stereo, beide Kanaele gleich)."""
        for i, v in enumerate(mono240):
            self._ein[2 * i] = self._ein[2 * i + 1] = v
        n = self._lib.opus_encode_float(self._enc, self._ein, self.RAHMEN,
                                        self._aus, 4000)
        return self._aus.raw[:n] if n > 0 else b""


def vita_opus(strom, nutz):
    """VITA-49-Paket fuer den Sendeton, wie AetherSDR AudioEngine.cpp:
    Typ 3, C=1, TSI=3, TSF=1; Klasse 0x534C/0x8005; ohne Auffuellung."""
    worte = (28 + len(nutz) + 3) // 4
    kopf = struct.pack(">IIIIIII",
                       (3 << 28) | (1 << 27) | (3 << 22) | (1 << 20) | worte,
                       strom, 0x00001C2D, 0x534C8005, 0, 0, 0)
    return kopf + nutz


MULAW_ZURUECK = [0.0] * 256
for _b in range(256):
    _u = ~_b & 0xFF
    _t = (((_u & 0x0F) << 3) + 0x84) << ((_u & 0x70) >> 4)
    MULAW_ZURUECK[_b] = ((0x84 - _t) if _u & 0x80 else (_t - 0x84)) / 32768.0


def anheben(werte, db=None):
    """Sendeton um SENDE_ANHEBUNG_DB lauter, weich begrenzt auf SENDE_DECKE.
    Unterhalb der halben Decke linear; darueber tanh-Knie, nie ueber die
    Decke (kein hartes Abschneiden, keine Oberwellen-Kanten)."""
    g = 10 ** ((SENDE_ANHEBUNG_DB if db is None else db) / 20.0)
    knie = SENDE_DECKE * 0.5
    rest = SENDE_DECKE - knie
    aus = []
    for v in werte:
        x = v * g
        b = abs(x)
        if b > knie:
            b = knie + rest * math.tanh((b - knie) / rest)
            x = b if x > 0 else -b
        aus.append(x)
    return aus


def leistung_erlaubt(text):
    """`transmit set rfpower=N` / `tunepower=N` nur bis SENDE_LEISTUNG_MAX."""
    m = re.fullmatch(r"transmit set (rfpower|tunepower)=(\d+)", text)
    return bool(m) and int(m[2]) <= SENDE_LEISTUNG_MAX


def zahl(text, sonst=0.0):
    try:
        return float(text)
    except (TypeError, ValueError):
        return sonst


class Belegt(ConnectionError):
    """Ein anderer Bediener haengt an der Flex."""


class Flex(asyncio.DatagramProtocol):
    """Eine Bedienersitzung an der Flex."""

    def __init__(self, adresse, station):
        self.adresse = adresse
        self.station = station
        self.handle = None
        self.scheiben, self.pans, self.meter = {}, {}, {}
        self.speicher = {}             # Speicherplatz -> Felder (memory <nr> ...)
        self.sendestatus = {}          # transmit ... (mic_selection usw.)
        self.sperrstatus = {}          # interlock ... (timeout in ms usw.)
        self.tx_watt = 0.0             # FWDPWR beim Senden
        # SWR beim Senden; 0.0 = noch nicht gemessen. Die App zeigt dann
        # „—" statt einer erfundenen 1,0 (02.12.2026: vor dem ersten Wert
        # ueber SWR_AB_WATT stand dort „1.0 ~").
        self.tx_swr = 0.0
        self.tx_swr_proben = []        # fuers Protokoll je Durchgang
        self._swr_fenster = []         # (Zeit, SWR) der letzten Sekunde
        self.tx_strom = None           # remote_audio_tx, erst beim ersten Tasten
        self.sendet = False
        self.tunt = False
        self.mic_vorher = None
        self.dax_vorher = None
        self.slice_nr = None
        self.pan_id = None
        self.ton_strom = None
        self.smeter_dbm = None
        # PA-Versorgung und -Temperatur (RAD:+13.8A Volts /256, RAD:PATEMP
        # degC /64 -- AetherSDR MeterModel::convertRaw, FlexLib Meter.cs).
        self.pa_volt = None
        self.pa_temp = None
        self.offen = False
        self._richtet = False          # ein filt zum Richten ist unterwegs
        self._nr = 0
        self._warten = {}
        self._aufgaben = []
        self._udp = None
        self._schreiber = None
        self._fft_nr = None
        self._fft = []
        self._fft_da = 0
        self._ton_rest = [0.0] * 6
        self.pakete = {}
        self.hub = None
        self.zuletzt = time.monotonic()
        self.fremde = {}
        self.kennung = str(uuid.uuid5(uuid.NAMESPACE_DNS,
                                      "rv.longpath.at/flex")).upper()

    # -- Befehlskanal ------------------------------------------------------

    async def oeffne(self):
        leser, self._schreiber = await asyncio.wait_for(
            asyncio.open_connection(self.adresse, 4992), 8)
        self.offen = True
        self._aufgaben.append(asyncio.ensure_future(self._lies(leser)))
        for _ in range(50):
            if self.handle is not None:
                break
            await asyncio.sleep(0.1)
        # Erst nachsehen, DANN anmelden: ein Bediener, der schon da ist,
        # soll von uns gar nichts zu sehen bekommen.
        await self.befehl("sub client all")
        await asyncio.sleep(0.8)
        self._pruefe_frei()
        await self.befehl("client program Longpath")
        code, text = await self.befehl(f"client gui {self.kennung}")
        if code != 0:
            raise ConnectionError(f"Flex lehnt die Anmeldung ab: {text}")
        await self.befehl(f"client station {self.station}")
        for was in ("slice", "pan", "meter", "memories", "tx"):
            await self.befehl(f"sub {was} all")
        await asyncio.sleep(1.5)
        self._pruefe_frei()
        await self._sorge_fuer_scheibe()

        schleife = asyncio.get_running_loop()
        self._udp, _ = await schleife.create_datagram_endpoint(
            lambda: self, local_addr=("0.0.0.0", 0))
        port = self._udp.get_extra_info("sockname")[1]
        self._udp.sendto(b"\x00", (self.adresse, 4992))
        await self.befehl(f"client udpport {port}")
        await self.befehl(f"display pan set {self.pan_id} "
                          f"ypixels={Y_PIXEL} xpixels=373")
        await self.befehl(f"display pan set {self.pan_id} "
                          f"min_dbm={MIN_DBM:.0f} max_dbm={MAX_DBM:.0f}")
        await self.befehl(f"display pan set {self.pan_id} fps=12")
        # Opus, wenn die Bruecke ihn dekodieren kann (2026-11-30): ~100 statt
        # ~1600 kbit/s ueber die wacklige Standortleitung.
        self._opus = OpusDekoder() if OPUS_ERLAUBT else None
        art = "opus" if self._opus and self._opus.bereit else "none"
        code, text = await self.befehl(
            f"stream create type=remote_audio_rx compression={art}")
        log.info("Tonstrom: %s", art)
        if code == 0:
            self.ton_strom = text.strip().replace("0x", "")
        else:
            log.warning("Tonstrom abgelehnt: %s %s", code, text)
        self.zuletzt = time.monotonic()
        self._aufgaben.append(asyncio.ensure_future(self._lebenszeichen()))
        self._pruefe_frei()
        log.info("Flex bereit: Scheibe %s, Bild %s, UDP %s",
                 self.slice_nr, self.pan_id, port)
        # Der erste Statusbericht der Scheibe kommt, BEVOR slice_nr bekannt
        # ist -- _status richtet dann nichts. Darum hier einmal nachsehen
        # (2026-11-30, am Geraet: LSB mit 100..2800 blieb stehen).
        if self.scheibe:
            self._durchlass_richten(self.scheibe)

    def _pruefe_frei(self):
        if self.fremde:
            raise Belegt(", ".join(sorted(self.fremde.values())))

    async def raeume(self):
        """Alles Eigene entfernen und gehen -- ein anderer will die Flex."""
        if self.offen and self.slice_nr is not None:
            await self.befehl(f"slice remove {self.slice_nr}")
        if self.offen and self.pan_id:
            await self.befehl(f"display panafall remove {self.pan_id}")
        await self.schliesse()

    async def _sorge_fuer_scheibe(self):
        def meine():
            for nr, s in sorted(self.scheiben.items()):
                if (s.get("in_use", "1") == "1" and "pan" in s
                        and int(s.get("client_handle", "0"), 16) == self.handle):
                    return nr, s["pan"]
            return None

        gefunden = meine()
        if gefunden is None:
            code, text = await self.befehl(
                f"display panafall create x=373 y={Y_PIXEL}")
            if code != 0:
                raise ConnectionError(f"kein Panadapter: {text}")
            pan = text.split(",")[0].strip()
            code, text = await self.befehl(
                f"slice create pan={pan} freq=14.074000 mode=USB")
            if code != 0:
                raise ConnectionError(f"keine Scheibe: {text}")
            self.slice_nr, self.pan_id = int(text.strip()), pan
            await asyncio.sleep(0.8)
        else:
            self.slice_nr, self.pan_id = gefunden

    async def befehl(self, text, darf_senden=False):
        # Nur tasten() und loesen() duerfen `xmit` schicken -- alles andere,
        # was senden koennte, bleibt verboten (VERBOTEN).
        if VERBOTEN.match(text) and not (darf_senden and (
                text.startswith("xmit ") or text in ("transmit tune 1", "transmit tune 0")
                or text == f"interlock set timeout={FLEX_TX_TIMEOUT_MS}"
                or text == f"interlock set timeout={FLEX_TX_TIMEOUT_RUECKFALL_MS}"
                or text in ("transmit set dax=0", "transmit set dax=1")
                or leistung_erlaubt(text))):
            raise PermissionError(f"Sendebefehl verweigert: {text}")
        if not self.offen:
            return None, "zu"
        self._nr += 1
        nr = self._nr
        antwort = asyncio.get_running_loop().create_future()
        self._warten[nr] = antwort
        self._schreiber.write(f"C{nr}|{text}\n".encode())
        try:
            code, rumpf = await asyncio.wait_for(antwort, 5)
        except asyncio.TimeoutError:
            code, rumpf = None, "keine Antwort"
        finally:
            self._warten.pop(nr, None)
        if code != 0:
            log.info("Flex: %r -> %s %s", text, code, rumpf)
        else:
            self._uebernimm(text)
        return code, rumpf

    def _uebernimm(self, text):
        """Was die Flex angenommen hat, selbst nachfuehren.

        Gemessen (Longpath 2026-10-23, hier 2026-11-29): Frequenz, Bildmitte
        und -breite meldet sie dem Absender NICHT zurueck.
        """
        t = text.split()
        if t[:2] == ["slice", "tune"]:
            self.scheiben.setdefault(int(t[2]), {})["RF_frequency"] = t[3]
        elif t[:2] == ["slice", "set"]:
            ziel, werte = self.scheiben.setdefault(int(t[2]), {}), t[3:]
            ziel.update(w.split("=", 1) for w in werte if "=" in w)
        elif t[:3] == ["display", "pan", "set"]:
            ziel = self.pans.setdefault(t[3], {})
            ziel.update(w.split("=", 1) for w in t[4:] if "=" in w)
        elif t[0] == "filt":
            self.scheiben.setdefault(int(t[1]), {}).update(
                filter_lo=t[2], filter_hi=t[3])

    async def _lies(self, leser):
        try:
            while True:
                zeile = await leser.readline()
                if not zeile:
                    break
                z = zeile.decode("utf-8", "replace").rstrip("\r\n")
                if z.startswith("H"):
                    self.handle = int(z[1:], 16)
                elif z.startswith("R"):
                    t = z[1:].split("|", 2)
                    w = self._warten.get(int(t[0]))
                    if w and not w.done():
                        w.set_result((int(t[1] or "0", 16),
                                      t[2] if len(t) > 2 else ""))
                elif z.startswith("S"):
                    self._status(z.split("|", 1)[1] if "|" in z else "")
        except (OSError, asyncio.CancelledError):
            pass
        finally:
            self.offen = False

    def _status(self, s):
        if s.startswith("meter "):
            for stueck in s[6:].split("#"):
                m = re.match(r"(\d+)\.(\w+)=(.*)", stueck)
                if m:
                    self.meter.setdefault(int(m[1]), {})[m[2]] = m[3]
            return
        teile = s.split()
        if len(teile) >= 3 and teile[0] == "client":
            self._bediener(teile)
            return
        if len(teile) >= 2 and teile[0] == "slice" and teile[1].isdigit():
            ziel = self.scheiben.setdefault(int(teile[1]), {})
            rest = teile[2:]
        elif len(teile) >= 3 and teile[:2] == ["display", "pan"]:
            ziel = self.pans.setdefault(teile[2], {})
            rest = teile[3:]
        elif teile and teile[0] == "transmit":
            ziel = self.sendestatus
            rest = teile[1:]
        elif teile and teile[0] == "interlock":
            ziel = self.sperrstatus
            rest = teile[1:]
        elif len(teile) >= 2 and teile[0] == "memory" and teile[1].isdigit():
            # Speicherplaetze der Flex (2026-11-30), Format nach AetherSDR
            # MemoryWireCodec: `memory <nr> freq=.. mode=.. name=..`,
            # `memory <nr> removed` beim Loeschen; Leerzeichen als 0x7f.
            nr = int(teile[1])
            if "removed" in teile[2:]:
                self.speicher.pop(nr, None)
                return
            ziel = self.speicher.setdefault(nr, {})
            rest = teile[2:]
        else:
            return
        for t in rest:
            if "=" in t:
                k, v = t.split("=", 1)
                # Pruefhilfe 02.12.2026: TX-Antenne springt zurueck -- wer?
                if (k == "txant" and ziel.get(k) not in (None, v)
                        and ziel is self.scheiben.get(self.slice_nr)):
                    log.info("Flex meldet Sendeantenne %s -> %s (%s)",
                             ziel.get(k), v, s[:120])
                ziel[k] = v
        if ziel is self.scheiben.get(self.slice_nr):
            self._durchlass_richten(ziel)

    def _durchlass_richten(self, sch):
        """Ein Durchlass auf der falschen Seite wird selbst gerichtet.

        Steht die eigene Scheibe in LSB/DIGL mit positivem Filter -- aus der
        Zeit vor flex_durchlass(), oder weil die Flex ihn beim Wechsel der
        Betriebsart so mitnimmt --, dann einmal gespiegelt setzen.
        """
        lo = int(zahl(sch.get("filter_lo"), -1))
        hi = int(zahl(sch.get("filter_hi"), -1))
        neu = flex_durchlass(sch.get("mode"), lo, hi)
        if neu == (lo, hi) or self._richtet or not self.offen:
            return
        self._richtet = True

        async def richten():
            try:
                await self.befehl(f"filt {self.slice_nr} {neu[0]} {neu[1]}")
            finally:
                self._richtet = False
        asyncio.get_event_loop().create_task(richten())

    def _bediener(self, teile):
        """`client 0x.. connected client_id=.. program=.. station=..`

        Nur wer eine `client_id` hat, ist ein Bediener; Zubehoer und blosse
        Befehlsverbindungen haben keine.
        """
        try:
            wer = int(teile[1], 16)
        except ValueError:
            return
        if teile[2] == "disconnected":
            self.fremde.pop(wer, None)
            return
        w = dict(x.split("=", 1) for x in teile[3:] if "=" in x)
        kennung = w.get("client_id", "").upper()
        if (teile[2] != "connected" or not kennung or wer == self.handle
                or kennung == self.kennung):
            return
        neu = wer not in self.fremde
        self.fremde[wer] = "%s %s" % (w.get("program", "?"),
                                      w.get("station", ""))
        # Sofort, nicht erst im naechsten Takt: der andere fragt gleich nach
        # den vorhandenen Scheiben.
        if neu and self.slice_nr is not None and self.hub is not None:
            asyncio.ensure_future(self.hub.weiche(self))

    async def _lebenszeichen(self):
        while self.offen:
            await asyncio.sleep(5)
            if self._udp:
                self._udp.sendto(b"\x00", (self.adresse, 4992))

    async def tasten(self):
        """Die eigene Scheibe senden lassen (AetherSDR: remote_audio_tx mit
        Opus, slice set tx=1, mic input PC, xmit 1). Gibt einen Grund zurueck,
        wenn es nicht ging."""
        grund = await self.absichern()
        if grund:
            return grund
        if self.tx_strom is None:
            code, text = await self.befehl(
                "stream create type=remote_audio_tx compression=opus")
            if code != 0:
                return f"sendestrom abgelehnt {code}"
            self.tx_strom = int(text.strip(), 16)
        await self.befehl(f"slice set {self.slice_nr} tx=1")
        self.mic_vorher = self.sendestatus.get("mic_selection")
        if (self.mic_vorher or "").upper() != "PC":
            await self.befehl("mic input PC")
        # dax=1 laesst die Flex den Ton vom DAX-Strom nehmen und jedes
        # remote_audio_tx-Paket verwerfen (AetherSDR TciServer.cpp,
        # requestTciPttOn: "dax=0 keeps the radio on the physical mic ...").
        # Nach DIGL/FT8-Betrieb bleibt dax=1 an der Flex stehen; dann kam
        # bei SENDEN keine Leistung heraus (02.12.2026, 0,01 W trotz Ton).
        self.dax_vorher = self.sendestatus.get("dax")
        if self.dax_vorher != "0":
            code, _ = await self.befehl("transmit set dax=0", darf_senden=True)
            if code == 0:
                self.sendestatus["dax"] = "0"
        log.info("Sendeweg: mic_selection=%s mic_level=%s dax=%s (vorher %s)",
                 self.sendestatus.get("mic_selection"), self.sendestatus.get("mic_level"),
                 self.sendestatus.get("dax"), self.dax_vorher)
        code, text = await self.befehl("xmit 1", darf_senden=True)
        if code != 0:
            await self.loesen()
            return f"flex lehnt ab {code}"
        self.sendet = True
        return None

    async def absichern(self):
        """TX-Timeout 30 s, Leistung hoechstens 10. Gibt einen Grund zurueck,
        wenn die Flex es nicht annimmt -- dann wird NICHT getastet."""
        try:
            bisher = int(self.sperrstatus.get("timeout", "-1"))
        except ValueError:
            bisher = -1
        if not 0 < bisher <= FLEX_TX_TIMEOUT_RUECKFALL_MS:
            code = None
            for ms in (FLEX_TX_TIMEOUT_MS, FLEX_TX_TIMEOUT_RUECKFALL_MS):
                code, _ = await self.befehl(f"interlock set timeout={ms}", darf_senden=True)
                if code == 0:
                    self.sperrstatus["timeout"] = str(ms)
                    log.warning("TX-Timeout der Flex auf %d ms gesetzt (vorher %s)",
                                ms, bisher if bisher >= 0 else "unbekannt")
                    break
            if code != 0:
                return f"tx-timeout nicht gesetzt {code}"
        for feld in ("rfpower", "tunepower"):
            try:
                jetzt = int(float(self.sendestatus.get(feld, "999")))
            except ValueError:
                jetzt = 999
            if jetzt > SENDE_LEISTUNG_MAX:
                code, _ = await self.befehl(f"transmit set {feld}={SENDE_LEISTUNG_MAX}",
                                            darf_senden=True)
                if code != 0:
                    return f"{feld} nicht gesenkt {code}"
                self.sendestatus[feld] = str(SENDE_LEISTUNG_MAX)
        return None

    def _swr_quellen_melden(self):
        """Einmal ins Protokoll: welche TX-Meter die Flex fuer Leistung/SWR
        anbietet (Pruefhilfe, 02.12.2026)."""
        if getattr(self, "_quellen_gemeldet", False):
            return
        self._quellen_gemeldet = True
        for nr, m in sorted(self.meter.items()):
            if m.get("nam") in ("SWR", "FWDPWR", "REFPWR"):
                log.info("Meter %d: src=%s num=%s nam=%s unit=%s",
                         nr, m.get("src"), m.get("num"), m.get("nam"), m.get("unit"))

    def _pa_quellen_melden(self):
        """Einmal ins Protokoll (2026-12-03): welche RAD-Meter die Flex fuer
        die PA-Zeile der App anbietet und ob schon Werte kamen."""
        if getattr(self, "_pa_gemeldet", False):
            return
        self._pa_gemeldet = True
        gefunden = [(nr, m) for nr, m in sorted(self.meter.items())
                    if m.get("nam") in ("PATEMP", "+13.8A")]
        for nr, m in gefunden:
            log.info("Meter %d: src=%s num=%s nam=%s unit=%s",
                     nr, m.get("src"), m.get("num"), m.get("nam"), m.get("unit"))
        log.info("PA-Werte: %s V, %s Grad (%d Meter gefunden)",
                 self.pa_volt, self.pa_temp, len(gefunden))

    async def tunen(self):
        """TUNE wie AetherSDR (TransmitModel::startTune): `transmit tune 1`
        auf der eigenen Scheibe. Kein Sendestrom, kein Mikrofon."""
        grund = await self.absichern()
        if grund:
            return grund
        code, _ = await self.befehl(f"transmit set tunepower={TUNE_LEISTUNG}", darf_senden=True)
        if code != 0:
            return f"tune-leistung nicht gesetzt {code}"
        self.sendestatus["tunepower"] = str(TUNE_LEISTUNG)
        self._swr_quellen_melden()
        await self.befehl(f"slice set {self.slice_nr} tx=1")
        code, text = await self.befehl("transmit tune 1", darf_senden=True)
        if code != 0:
            await self.loesen()
            return f"flex lehnt tune ab {code}"
        self.sendet = self.tunt = True
        return None

    async def loesen(self):
        """Immer `xmit 0`, auch wenn wir glauben, nicht zu senden; nach TUNE
        vorher `transmit tune 0` (AetherSDR stopTune)."""
        if self.offen and self.tunt:
            await self.befehl("transmit tune 0", darf_senden=True)
        self.tunt = False
        if self.offen:
            await self.befehl("xmit 0", darf_senden=True)
        self.sendet = False
        if self.offen and self.mic_vorher and self.mic_vorher.upper() != "PC":
            await self.befehl(f"mic input {self.mic_vorher}")
        self.mic_vorher = None
        if self.offen and getattr(self, "dax_vorher", None) not in (None, "0"):
            await self.befehl(f"transmit set dax={self.dax_vorher}", darf_senden=True)
        self.dax_vorher = None

    def sendeton(self, nutz):
        if self.tx_strom is not None and self._udp:
            self._udp.sendto(vita_opus(self.tx_strom, nutz), (self.adresse, FLEX_TON_PORT))

    async def schliesse(self):
        if self.sendet:
            await self.loesen()
        if self.offen and self.tx_strom is not None:
            await self.befehl(f"stream remove 0x{self.tx_strom:08X}")
        if self.offen and self.ton_strom:
            await self.befehl(f"stream remove 0x{self.ton_strom}")
        self.offen = False
        for a in self._aufgaben:
            a.cancel()
        if self._udp:
            self._udp.close()
        if self._schreiber:
            self._schreiber.close()
        log.info("Flex losgelassen")

    # -- Zustand -------------------------------------------------------------

    def antennen(self):
        """Die Empfangsantennen, wie die Flex sie fuer die Scheibe nennt."""
        roh = self.scheibe.get("ant_list", "")
        return [n for n in roh.split(",") if n]

    def sendeantennen(self):
        """Die Sendeantennen der Scheibe (tx_ant_list der Flex)."""
        roh = self.scheibe.get("tx_ant_list", "")
        return [n for n in roh.split(",") if n]

    @property
    def scheibe(self):
        return self.scheiben.get(self.slice_nr, {})

    @property
    def pan(self):
        return self.pans.get(self.pan_id, {})

    def vfo_hz(self):
        return int(round(zahl(self.scheibe.get("RF_frequency"), 14.074) * 1e6))

    def mitte_hz(self):
        return int(round(zahl(self.pan.get("center"),
                              self.vfo_hz() / 1e6) * 1e6))

    def spanne_hz(self):
        return int(round(zahl(self.pan.get("bandwidth"), 0.192) * 1e6))

    # -- Stroeme ---------------------------------------------------------

    def datagram_received(self, d, absender):
        if len(d) <= KOPF_VITA or absender[0] != self.adresse:
            return
        wort0, strom = struct.unpack_from(">II", d, 0)
        if d[8:12] != b"\x00\x00\x1c\x2d":
            return
        self.zuletzt = time.monotonic()
        klasse = struct.unpack_from(">H", d, 14)[0]
        self.pakete[klasse] = self.pakete.get(klasse, 0) + 1
        ende = len(d) - (4 if wort0 & (1 << 26) else 0)
        if klasse == KLASSE_TON:
            # Nur der eigene Tonstrom.
            if self.ton_strom and strom == int(self.ton_strom, 16):
                self._ton(d, ende)
        elif klasse == KLASSE_OPUS:
            if (self.ton_strom and strom == int(self.ton_strom, 16)
                    and getattr(self, "_opus", None)):
                self._ton_weiter(self._opus.mono(bytes(d[KOPF_VITA:ende])))
        elif klasse == KLASSE_FFT:
            self._bild(d, strom, ende)
        elif klasse == KLASSE_METER:
            for i in range(KOPF_VITA, ende - 3, 4):
                nr, roh = struct.unpack_from(">Hh", d, i)
                m = self.meter.get(nr)
                if not m:
                    continue
                if (m.get("nam") == "LEVEL"
                        and m.get("num") == str(self.slice_nr)):
                    self.smeter_dbm = roh / 128.0
                elif m.get("src", "").startswith("RAD") and m.get("nam") == "+13.8A":
                    self.pa_volt = roh / 256.0
                # Die FLEX-8400 meldet PATEMP unter src=TX- (Protokoll 03.12.,
                # Meter 11), nicht unter RAD wie AetherSDR annimmt -- darum
                # nur nach dem Namen.
                elif m.get("nam") == "PATEMP":
                    self.pa_temp = (roh / 64.0 if m.get("unit") == "degC"
                                    else (roh / 64.0 - 32.0) * 5.0 / 9.0)
                # Leistung und SWR wie AetherSDR (MeterModel::convertRaw,
                # FlexLib Meter.cs): dBm und SWR roh/128, FWDPWR in dBm -> W.
                elif m.get("src", "").startswith("TX") and m.get("nam") == "FWDPWR":
                    w = roh / 128.0 if m.get("unit") == "dBm" else float(roh)
                    self.tx_watt = (10 ** (w / 10) / 1000
                                    if m.get("unit") == "dBm" else w)
                elif m.get("src", "").startswith("TX") and m.get("nam") == "SWR":
                    if self.tx_watt >= SWR_AB_WATT:
                        jetzt = time.monotonic()
                        wert = roh / 128.0
                        self.tx_swr_proben.append(round(wert, 2))
                        # Median der letzten Sekunde: bei kleiner Leistung
                        # springt der Wert der Flex (02.12.: 1,00..4,68).
                        self._swr_fenster.append((jetzt, wert))
                        while self._swr_fenster and jetzt - self._swr_fenster[0][0] > 1.0:
                            self._swr_fenster.pop(0)
                        w = sorted(x for _, x in self._swr_fenster)
                        self.tx_swr = w[len(w) // 2]

    def _ton(self, d, ende):
        n = (ende - KOPF_VITA) // 8
        if n <= 0:
            return
        w = struct.unpack_from(f">{n * 2}f", d, KOPF_VITA)
        mono = [(w[i] + w[i + 1]) * 0.5 for i in range(0, n * 2, 2)]
        self._ton_weiter(mono)

    def _ton_weiter(self, mono):
        if not mono:
            return
        # Die Flex hat schon Unzahlen geliefert (29.11.2026). NaN faellt durch
        # jeden Vergleich und wird so zu Stille.
        mono = [v if -8.0 < v < 8.0 else 0.0 for v in mono]
        # 24 kHz -> 12 kHz mit einem kurzen Halbband-Tiefpass.
        x = self._ton_rest + mono
        halb = [-0.03125 * (x[i - 6] + x[i]) + 0.28125 * (x[i - 4] + x[i - 2])
                + 0.5 * x[i - 3] for i in range(6, len(x), 2)]
        self._ton_rest = x[-6:]
        self.hub.ton(mono, halb)

    def _bild(self, d, strom, ende):
        if ende < KOPF_VITA + 12 or strom != int(self.pan_id, 16):
            return
        start, anzahl, groesse, gesamt, nr = struct.unpack_from(
            ">HHHHI", d, KOPF_VITA)
        if (groesse != 2 or not anzahl or not gesamt or gesamt > 8192
                or start + anzahl > gesamt
                or KOPF_VITA + 12 + anzahl * 2 > ende):
            return
        if nr != self._fft_nr or len(self._fft) != gesamt:
            self._fft_nr, self._fft, self._fft_da = nr, [0] * gesamt, 0
        self._fft[start:start + anzahl] = struct.unpack_from(
            f">{anzahl}H", d, KOPF_VITA + 12)
        self._fft_da += anzahl
        if self._fft_da >= gesamt:
            self._fft_da = 0
            je = (MAX_DBM - MIN_DBM) / (Y_PIXEL - 1)
            self.hub.bild([MAX_DBM - min(v, Y_PIXEL - 1) * je
                           for v in self._fft])


class Geraet:
    """Eine TCI-Verbindung (die Fernzugriff-Station oder eine Probe)."""

    def __init__(self, hub, leser, schreiber):
        self.hub, self.leser, self.schreiber = hub, leser, schreiber
        self.bereit = False
        self.ton_an = False
        self.bild_an = False
        self.meter_an = False
        self.rate = 12000
        self.typ = 3
        self.puffer = []
        self.punkte, self.fps = 373, 12
        self.bild_zeit = 0.0
        self.gemeldet = {}

    def _rahmen(self, nutz, art):
        n = len(nutz)
        if n < 126:
            kopf = bytes([0x80 | art, n])
        elif n < 65536:
            kopf = bytes([0x80 | art, 126]) + struct.pack(">H", n)
        else:
            kopf = bytes([0x80 | art, 127]) + struct.pack(">Q", n)
        self.schreiber.write(kopf + nutz)

    def text(self, zeile):
        if not self.schreiber.is_closing():
            self._rahmen(zeile.encode(), 0x1)

    def binaer(self, nutz):
        # Haengt das Netz, lieber Bild und Ton verwerfen als aufstauen.
        if (not self.schreiber.is_closing()
                and self.schreiber.transport.get_write_buffer_size() < 262144):
            self._rahmen(nutz, 0x2)

    async def handschlag(self):
        kopf = await asyncio.wait_for(self.leser.readuntil(b"\r\n\r\n"), 5)
        m = re.search(rb"(?i)sec-websocket-key:\s*(\S+)", kopf)
        # Eine Webseite im Browser darf nicht direkt an diese Stelle.
        if not m or re.search(rb"(?im)^origin:", kopf):
            raise ConnectionError("kein zulaessiger WebSocket")
        akzept = base64.b64encode(hashlib.sha1(
            m[1] + b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11").digest())
        self.schreiber.write(
            b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
            b"Connection: Upgrade\r\nSec-WebSocket-Accept: " + akzept
            + b"\r\n\r\n")

    async def lies(self):
        rest = b""
        while True:
            a, b = await self.leser.readexactly(2)
            art, n = a & 0x0F, b & 0x7F
            if n == 126:
                n = struct.unpack(">H", await self.leser.readexactly(2))[0]
            elif n == 127:
                n = struct.unpack(">Q", await self.leser.readexactly(8))[0]
            if n > 1 << 20:
                return
            maske = await self.leser.readexactly(4) if b & 0x80 else bytes(4)
            roh = await self.leser.readexactly(n)
            nutz = bytes(c ^ maske[i % 4] for i, c in enumerate(roh))
            if art == 0x8:
                return
            if art == 0x9:
                self._rahmen(nutz, 0xA)
            elif art == 0x2:
                # Sendeton vom Telefon (TCI, Stromart 2). Nur vom Geraet, das
                # gerade sendet -- alles andere faellt hier weg.
                if self.hub.sender is self:
                    self.hub.ton_von(nutz)
            elif art in (0x0, 0x1):
                rest += nutz
                if a & 0x80:
                    for t in rest.decode("utf-8", "replace").split(";"):
                        if t.strip():
                            await self.befehl(t.strip())
                    rest = b""

    async def befehl(self, zeile):
        name, _, rest = zeile.partition(":")
        name = name.lower()
        a = [x.strip() for x in rest.split(",")] if rest else []
        f = self.hub.flex
        if f is None or not f.offen:
            return
        nr = f.slice_nr
        zwei = a[1] if len(a) > 1 else ""
        an = zwei.lower() == "true"
        nur_erste = bool(a) and a[0] == "0"

        if name == "audio_samplerate" and a:
            self.rate = 24000 if a[0] == "24000" else 12000
            self.puffer = []
            self.text(f"audio_samplerate:{self.rate};")
        elif name == "audio_stream_channels":
            self.text("audio_stream_channels:1;")
        elif name == "audio_stream_sample_type" and a:
            typen = {"int16": 0, "float32": 3, "mulaw8": 101}
            if a[0].lower() in typen:
                self.typ = typen[a[0].lower()]
                self.puffer = []
                self.text(f"audio_stream_sample_type:{a[0].lower()};")
        elif name == "audio_start":
            self.ton_an = True
        elif name == "audio_stop":
            self.ton_an = False
        elif name == "rx_sensors_enable":
            self.meter_an = bool(a) and a[0].lower() == "true"
        elif name == "spectrum_start":
            self.punkte = max(64, min(1024, int(zahl(zwei, 373))))
            self.fps = max(1, min(25, int(zahl(a[2] if len(a) > 2 else 12, 12))))
            spanne = int(zahl(a[3] if len(a) > 3 else 0))
            spanne = 192000 if spanne <= 0 else max(6000, min(192000, spanne))
            self.bild_an = True
            self.text(f"spectrum_start:0,{self.punkte},{self.fps};")
            await f.befehl(f"display pan set {f.pan_id} xpixels={self.punkte}")
            await f.befehl(f"display pan set {f.pan_id} fps={self.fps}")
            await f.befehl(f"display pan set {f.pan_id} "
                           f"center={f.vfo_hz() / 1e6:.6f} "
                           f"bandwidth={spanne / 1e6:.6f}")
            self.gemeldet.pop("spectrum_span", None)
        elif name == "spectrum_stop":
            self.bild_an = False
            self.text("spectrum_stop:0;")
        elif name == "vfo" and len(a) >= 3 and nur_erste and a[1] == "0":
            hz = int(zahl(a[2]))
            if not self.hub.gesperrt and 30000 <= hz <= 54000000:
                await f.befehl(f"slice tune {nr} {hz / 1e6:.6f} autopan=0")
                if abs(hz - f.mitte_hz()) > 0.4 * f.spanne_hz():
                    await f.befehl(f"display pan set {f.pan_id} "
                                   f"center={hz / 1e6:.6f}")
        elif name == "modulation" and nur_erste and zwei.lower() in ZU_FLEX:
            await f.befehl(f"slice set {nr} mode={ZU_FLEX[zwei.lower()]}")
        elif name == "rx_filter_band" and nur_erste and len(a) >= 3:
            lo, hi = int(zahl(a[1])), int(zahl(a[2]))
            lo, hi = flex_durchlass(f.scheibe.get("mode"), lo, hi)
            if -12000 <= lo < hi <= 12000:
                await f.befehl(f"filt {nr} {lo} {hi}")
        elif name == "lock" and nur_erste and zwei:
            self.hub.gesperrt = an
            self.hub.allen(f"lock:0,{str(an).lower()};")
        elif name == "rit_enable" and nur_erste and zwei:
            await f.befehl(f"slice set {nr} rit_on={int(an)}")
        elif name == "rit_offset" and nur_erste and zwei:
            await f.befehl(f"slice set {nr} rit_freq={int(zahl(zwei))}")
        elif name == "rx_nb_enable" and nur_erste and zwei:
            await f.befehl(f"slice set {nr} nb={int(an)}")
        elif name in ("rx_nr_enable", "rx_nr_enable_ex") and nur_erste and zwei:
            # NR wie Longpaths NR1 an der Flex: lms_nr (NRL), nicht die
            # spektrale `nr` (RadioModel::flexNrSchluessel). Martin 04.12.:
            # „die NR ist sehr sehr leise" -- mit `nr`. NRL hat er am 30.11.
            # an Longpath als laut genug und klanglich besser beurteilt.
            # Immer nur eines an: erst die andere aus.
            await f.befehl(f"slice set {nr} nr=0")
            await f.befehl(f"slice set {nr} lms_nr={int(an)}")
        elif name == "rx_anf_enable" and nur_erste and zwei:
            await f.befehl(f"slice set {nr} anf={int(an)}")
        elif name == "sql_enable" and nur_erste and zwei:
            await f.befehl(f"slice set {nr} squelch={int(an)}")
        # APF und L/R (2026-12-03), wie AetherSDR SliceModel::setApf /
        # setAudioPan @d58e2b8a9: apf=0|1, audio_pan 0..100 (50 = Mitte).
        # TCI rx_balance ist -40..40 dB je Kanal wie bei Longpath; die Flex
        # kennt nur eine Mischstellung, darum linear auf 0..100.
        elif name == "rx_apf_enable" and nur_erste and zwei:
            await f.befehl(f"slice set {nr} apf={int(an)}")
        elif name == "rx_balance" and nur_erste and len(a) >= 3 and a[1] == "0":
            bal = max(-40.0, min(40.0, zahl(a[2])))
            await f.befehl(f"slice set {nr} audio_pan={int(round(50 + bal * 50 / 40))}")
        # SQL-Schwelle und AGC-T (2026-11-30). Wie AetherSDR (TciProtocol.cpp
        # cmdSqlLevel/cmdAgcGain @d58e2b8a9): der TCI-Wert ist der Wert der
        # Flex, squelch_level und agc_threshold, je 0..100 -- keine dB.
        elif name == "sql_level" and nur_erste and zwei:
            wert = max(0, min(100, int(round(zahl(zwei)))))
            await f.befehl(f"slice set {nr} squelch_level={wert}")
        elif name == "agc_gain" and nur_erste and zwei:
            wert = max(0, min(100, int(round(zahl(zwei)))))
            await f.befehl(f"slice set {nr} agc_threshold={wert}")
        # PWR-Regler der App (02.12.2026): TCI drive in Prozent = rfpower der
        # Flex, hier hoechstens SENDE_LEISTUNG_MAX. Nur mit Riegel offen.
        elif name == "drive" and nur_erste and zwei:
            if SENDEN_ERLAUBT and f.offen:
                wert = max(0, min(SENDE_LEISTUNG_MAX, int(round(zahl(zwei)))))
                code, _ = await f.befehl(f"transmit set rfpower={wert}", darf_senden=True)
                if code == 0:
                    f.sendestatus["rfpower"] = str(wert)
            self.gemeldet.pop("drive", None)
        elif name == "agc_mode" and nur_erste and zwei.lower() in AGC_ZU_FLEX:
            await f.befehl(f"slice set {nr} "
                           f"agc_mode={AGC_ZU_FLEX[zwei.lower()]}")
        elif name == "tune" and nur_erste:
            # TUNE ist ein Traeger -- der sendet auch ohne Ton weiter, wenn die
            # Leitung reisst. Darum Herzschlag + 20-s-Deckel (TUNE_*), und der
            # TX-Timeout der Flex ist die letzte Sicherung.
            if an:
                await self.hub.tasten(self, "tune")
            elif not an and getattr(self, "tune_sperre", False):
                self.tune_sperre = False
                self.text("tune:0,false;")
            elif self.hub.sender is self and self.hub.tx_art == "tune":
                await self.hub.loesen("taste los")
            else:
                self.text("tune:0,false;")
        elif name == "trx" and nur_erste:
            if an:
                await self.hub.tasten(self)
            elif self.hub.sender is self and self.hub.tx_art == "trx":
                await self.hub.loesen("taste los")
            else:
                self.text("trx:0,false;")
        elif name == "ping":
            # Laufzeitmessung der App (Verbindungsanzeige "NN ms" wie am Mac):
            # sofort zurueck, ohne die Flex zu fragen.
            self.text(f"pong:{a[0] if a else ''};")
        elif name == "spots":
            self.text("spots_ok:0;")
        elif name == "log_last":
            self.text("log_last_ok:0;")
        elif name == "log_qso":
            self.text("log_qso_err:am server gibt es kein logbuch;")
        # -- Antenne (2026-11-30) -------------------------------------------
        # Dieselben Befehle wie Longpath (TciServer, antenna_*). Die Bruecke
        # sendet nicht: nur die EMPFANGSantenne ist umschaltbar, und nur auf
        # Namen, die die Flex selbst nennt (ant_list).
        elif name == "antenna_list":
            # Sendeantennen nur, solange Senden am Server erlaubt ist
            # (02.12.2026, Martin: "baue antenne 1 und antenne 2").
            tx = "|".join(f.sendeantennen()) if SENDEN_ERLAUBT else ""
            self.text(f"antenna_list:{'|'.join(f.antennen())},{tx};")
        elif name == "antenna":
            self.text(self._antenne_ist(f))
        elif name == "antenna_rx" and nur_erste and zwei:
            wahl = next((n for n in f.antennen() if n.lower() == zwei.lower()), None)
            if not wahl:
                self.text(f"antenna_err:0,unbekannte antenne {zwei};")
            else:
                code, _ = await f.befehl(f"slice set {nr} rxant={wahl}")
                self.text(f"antenna_ok:rx,0,{wahl};" if code == 0
                          else "antenna_err:0,flex lehnt ab;")
        elif name == "antenna_tx":
            log.info("antenna_tx angekommen: %s", ",".join(a))
            if not (nur_erste and zwei):
                self.text("antenna_err:0,unvollstaendig;")
                return
            wahl = next((n for n in f.sendeantennen() if n.lower() == zwei.lower()), None)
            if not SENDEN_ERLAUBT:
                self.text("antenna_err:0,senden am server gesperrt;")
            elif self.hub.sender is not None:
                self.text("antenna_err:0,senden laeuft;")
            elif not wahl:
                self.text(f"antenna_err:0,unbekannte antenne {zwei};")
            else:
                code, _ = await f.befehl(f"slice set {nr} txant={wahl}")
                log.info("Sendeantenne %s gewuenscht -> Flex %s", wahl, code)
                self.text(f"antenna_ok:tx,0,{wahl};" if code == 0
                          else "antenna_err:0,flex lehnt ab;")
            self.text(self._antenne_ist(f))
        # -- Speicherkanaele (2026-11-30) ------------------------------------
        #     memory_list:;          -> memory_zeile:<nr>,<hz>,<mode>,<name>; ...
        #                               memory_list_ok:<anzahl>;
        #     memory_recall:0,<nr>;  -> memory_recall_ok:<nr>; / memory_err:<grund>;
        # Der Abruf stimmt die EIGENE Scheibe nach Frequenz und Betriebsart
        # des Speichers ab: `memory apply` der Flex wirkt auf die aktive
        # Scheibe (AetherSDR RadioModel.cpp), und die muss nicht unsere sein.
        elif name == "memory_list":
            plaetze = sorted(f.speicher.items())
            n = 0
            for nr, w in plaetze:
                hz = int(round(zahl(w.get("freq")) * 1e6))
                if hz <= 0:
                    continue
                name_ = w.get("name", "").replace("\x7f", " ")
                name_ = name_.replace(",", " ").replace(";", " ").strip()[:32]
                mode = ZU_TCI.get(w.get("mode", ""), w.get("mode", "").lower())
                self.text(f"memory_zeile:{nr},{hz},{mode},{name_};")
                n += 1
            self.text(f"memory_list_ok:{n};")
        elif name == "memory_recall" and nur_erste and zwei.isdigit():
            w = f.speicher.get(int(zwei))
            hz = int(round(zahl(w.get("freq")) * 1e6)) if w else 0
            if not w or hz <= 0:
                self.text(f"memory_err:kein speicher {zwei};")
            elif self.hub.gesperrt:
                self.text("memory_err:gesperrt;")
            else:
                await f.befehl(f"slice tune {nr} {hz / 1e6:.6f} autopan=0")
                if abs(hz - f.mitte_hz()) > 0.4 * f.spanne_hz():
                    await f.befehl(f"display pan set {f.pan_id} center={hz / 1e6:.6f}")
                mode = w.get("mode", "")
                if mode and mode != f.scheibe.get("mode"):
                    await f.befehl(f"slice set {nr} mode={mode}")
                self.text(f"memory_recall_ok:{zwei};")
        # -- Bandtaste (2026-11-30) -----------------------------------------
        elif name == "band" and nur_erste:
            await self._band(f, nr, zwei)
        elif name in ("rotor_to", "rotor_stop"):
            self.text("rotor_err:kein rotor;")

    @staticmethod
    def _antenne_ist(f):
        s = f.scheibe
        return f"antenna_ist:0,{s.get('rxant', '')},{s.get('txant', '')};"

    async def _band(self, f, nr, name):
        """Bandtaste mit Bandspeicher, wie `band:` an Longpath.

        Auf einem anderen Band zur letzten Stelle dort (Frequenz und
        Betriebsart), beim ersten Besuch zur Bandmitte. Die Flex hat keinen
        Bandstapel, den die Bruecke ansprechen koennte; der Speicher liegt
        hier und gilt fuer alle Geraete.
        """
        ziel = name.lower().rstrip("m")
        if ziel not in BAND_ERST:
            self.text(f"band_err:0,unbekanntes band {ziel};")
            return
        if self.hub.gesperrt:
            self.text("band_err:0,gesperrt;")
            return
        hz_jetzt = f.vfo_hz()
        mode_jetzt = f.scheibe.get("mode", "USB")
        hier = band_von(hz_jetzt)
        if hier:
            self.hub.bandspeicher[hier] = (hz_jetzt, mode_jetzt)
            bandspeicher_sichern(self.hub.bandspeicher)
        hz, mode = self.hub.bandspeicher.get(ziel, BAND_ERST[ziel])
        if hier != ziel:
            await f.befehl(f"slice tune {nr} {hz / 1e6:.6f} autopan=0")
            await f.befehl(f"display pan set {f.pan_id} center={hz / 1e6:.6f}")
            if mode != mode_jetzt:
                await f.befehl(f"slice set {nr} mode={mode}")
        self.text(f"band_ok:0,{ziel}m;")
        self.hub.allen(f"band_stapel:0,{ziel}m: {hz / 1e6:.3f} {mode} · 1 of 1;")

    def zustand(self):
        """Was sich an der Flex geaendert hat, als TCI-Zeilen."""
        f = self.hub.flex
        s = f.scheibe
        hz = f.vfo_hz()
        wahr = lambda k: "true" if s.get(k) == "1" else "false"
        zeilen = {
            "vfo": f"vfo:0,0,{hz};",
            "vfo_b": f"vfo:0,1,{hz};",
            "dds": f"dds:0,{f.mitte_hz()};",
            "modulation": f"modulation:0,{ZU_TCI.get(s.get('mode'), 'usb')};",
            "filter": "rx_filter_band:0,%d,%d;" % (
                zahl(s.get("filter_lo"), 100), zahl(s.get("filter_hi"), 2800)),
            "rit_enable": f"rit_enable:0,{wahr('rit_on')};",
            "rit_offset": "rit_offset:0,%d;" % zahl(s.get("rit_freq")),
            "nb": f"rx_nb_enable:0,{wahr('nb')};",
            # an, wenn eine der beiden laeuft; Platz 0 = NR1 wie Longpath
            "nr": ("rx_nr_enable:0,true,0;" if "1" in (s.get("lms_nr"), s.get("nr"))
                   else "rx_nr_enable:0,false;"),
            "anf": f"rx_anf_enable:0,{wahr('anf')};",
            "sql": f"sql_enable:0,{wahr('squelch')};",
            "apf": f"rx_apf_enable:0,{wahr('apf')};",
            "balance": "rx_balance:0,0,%d;" % round(
                (zahl(s.get("audio_pan"), 50) - 50) * 40 / 50),
            "sql_level": "sql_level:0,%d;" % zahl(s.get("squelch_level"), 20),
            "agc_gain": "agc_gain:0,%d;" % zahl(s.get("agc_threshold"), 65),
            "agc": f"agc_mode:0,{AGC_ZU_TCI.get(s.get('agc_mode'), 'normal')};",
            "antenne": self._antenne_ist(f),
            "drive": "drive:0,%d;" % zahl(f.sendestatus.get("rfpower"), 0),
            "tune_drive": "tune_drive:0,%d;" % zahl(f.sendestatus.get("tunepower"), 0),
        }
        if self.bild_an:
            zeilen["spectrum_span"] = f"spectrum_span:0,{f.spanne_hz()};"
        for k, z in zeilen.items():
            if self.gemeldet.get(k) != z:
                self.gemeldet[k] = z
                self.text(z)

    def begruesse(self):
        for z in ("protocol:Longpath-Flex,2.0;", "device:FLEX-8400;",
                  "receive_only:true;", "trx_count:1;", "channels_count:1;",
                  "vfo_limits:30000,54000000;", "if_limits:-96000,96000;",
                  "modulations_list:am,sam,lsb,usb,cw,nfm,digl,digu;",
                  "audio_samplerate:12000;"):
            self.text(z)
        self.zustand()
        for z in ("trx:0,false;", "tune:0,false;",
                  f"lock:0,{str(self.hub.gesperrt).lower()};",
                  "xit_enable:0,false;", "xit_offset:0,0;",
                  "volume:-12.0;", "mute:false;", "start;", "ready;"):
            self.text(z)
        self.bereit = True


class Hub:
    def __init__(self, adresse, station):
        self.adresse, self.station = adresse, station
        self.flex = None
        self.geraete = set()
        self.gesperrt = False
        # Band -> (Hz, Betriebsart der Flex). Liegt in einer Datei, damit ein
        # Neustart des Dienstes ihn nicht loescht (2026-11-30).
        self.bandspeicher = bandspeicher_laden()
        self._schloss = asyncio.Lock()
        self._abschied = None
        # Senden (2026-12-01): hoechstens EIN Geraet zur Zeit.
        self.sender = None
        self.tx_art = "trx"           # "trx" oder "tune"
        self.tx_start = self.tx_ton = 0.0
        self.tx_puffer = []            # fertige Opus-Pakete, je 10 ms
        self.tx_rest = []              # 24-kHz-Werte, die noch keinen Rahmen fuellen
        self.tx_wandel = [0.0, None]   # Leseposition, letzter Wert, Quellrate
        self.tx_takt = None
        self._koder = None
        self.tx_hatte_ton = False
        self.tx_zaehler = {"rahmen": 0, "pakete": 0, "spitze": 0.0, "watt": 0.0}

    def allen(self, zeile):
        for g in self.geraete:
            g.text(zeile)

    def ton(self, mono24, mono12):
        for g in self.geraete:
            if not (g.bereit and g.ton_an):
                continue
            g.puffer.extend(mono24 if g.rate == 24000 else mono12)
            block = g.rate // 50                      # 20 ms
            while len(g.puffer) >= block:
                werte, g.puffer = g.puffer[:block], g.puffer[block:]
                if g.typ == 3:
                    nutz = struct.pack(f"<{block}f", *werte)
                else:
                    ganz = [32767 if v >= 1 else -32767 if v <= -1
                            else int(v * 32767) for v in werte]
                    nutz = (struct.pack(f"<{block}h", *ganz) if g.typ == 0
                            else bytes(MULAW[v & 0xFFFF] for v in ganz))
                kopf = struct.pack("<16I", 0, g.rate, g.typ, 0, 0, block, 1, 1,
                                   *([0] * 8))
                g.binaer(kopf + nutz)

    def bild(self, dbm):
        jetzt = time.monotonic()
        for g in self.geraete:
            if not (g.bereit and g.bild_an) or jetzt - g.bild_zeit < 0.8 / g.fps:
                continue
            g.bild_zeit = jetzt
            p, n, werte = g.punkte, len(dbm), dbm
            if n != p:
                werte = [max(dbm[i * n // p:max(i * n // p + 1,
                                                 (i + 1) * n // p)])
                         for i in range(p)]
            kopf = struct.pack("<16I", 0, g.fps, 100, 0, 0, p, 100, 1,
                               *([0] * 8))
            g.binaer(kopf + bytes(max(0, min(255, round(v + 200)))
                                  for v in werte))

    async def weiche(self, f):
        """Einem anderen Bediener Platz machen."""
        if self.flex is not f:
            return
        if self.sender is not None:
            await self.loesen("mac uebernimmt")
        self.flex = None
        log.warning("anderer Bediener an der Flex (%s) -- ich gebe sie frei",
                    ", ".join(sorted(f.fremde.values())))
        self.allen("tx_err:Flex ist am Mac in Benutzung;")
        await f.raeume()
        for g in list(self.geraete):
            g.schreiber.close()

    async def tasten(self, g, art="trx"):
        f = self.flex
        grund = None
        if self.sender is g and art == "tune" and self.tx_art == "tune":
            self.tx_ton = time.monotonic()      # Herzschlag vom Telefon
            return
        if art == "tune" and getattr(g, "tune_sperre", False):
            # Nach einem erzwungenen Ende tastet der naechste Herzschlag der
            # noch gehaltenen Taste NICHT neu: erst loslassen.
            g.text("tune:0,false;")
            return
        if not SENDEN_ERLAUBT:
            grund = "senden am server gesperrt"
        elif f is None or not f.offen:
            grund = "keine flex"
        elif self.sender is not None and self.sender is not g:
            grund = "anderes geraet sendet"
        elif self.sender is g and self.tx_art != art:
            grund = "erst loslassen"
        elif art == "tune":
            pass
        elif (f.scheibe.get("mode") or "").upper() not in SENDE_MODI:
            grund = "nur in usb oder lsb"
        else:
            if self._koder is None:
                self._koder = OpusKoder()
            if not self._koder.bereit:
                grund = "kein opus am server"
        if grund is None and self.sender is g:
            return
        if grund is None:
            grund = await (f.tunen() if art == "tune" else f.tasten())
        if grund:
            log.info("Tasten abgelehnt (%s): %s", art, grund)
            g.text(f"tx_err:{grund};")
            g.text(f"{art}:0,false;")
            return
        f.tx_watt, f.tx_swr, f.tx_swr_proben, f._swr_fenster = 0.0, 0.0, [], []
        self.tx_zaehler = {"rahmen": 0, "pakete": 0, "spitze": 0.0, "watt": 0.0}
        jetzt = time.monotonic()
        self.tx_art = art
        self.sender, self.tx_start, self.tx_ton = g, jetzt, jetzt
        self.tx_hatte_ton = False
        self.tx_puffer, self.tx_rest, self.tx_wandel = [], [], [0.0, None]
        if art == "tune":
            log.warning("TUNE an")
            self.allen("tune:0,true;")
            return
        self.tx_takt = asyncio.ensure_future(self._sendetakt())
        log.warning("SENDEN an (%s)", f.scheibe.get("mode"))
        self.allen("trx:0,true;")

    async def loesen(self, grund):
        g, self.sender = self.sender, None
        if self.tx_takt:
            self.tx_takt.cancel()
            self.tx_takt = None
        self.tx_puffer = []
        f = self.flex
        if f is not None:
            try:
                await f.loesen()
            except (OSError, ConnectionError, PermissionError) as e:
                log.warning("xmit 0 nicht angekommen: %s", e)
        log.warning("%s aus (%s)", "TUNE" if self.tx_art == "tune" else "SENDEN", grund)
        z = self.tx_zaehler
        aus_sp = z.get("spitze_aus", 0.0)
        log.info("Durchgang: %d Tonrahmen vom Telefon (Spitze %.0f dBFS, angehoben %.0f dBFS), "
                 "%d Opus-Pakete an die Flex, hoechste Leistung %.2f W",
                 z["rahmen"], 20 * math.log10(z["spitze"]) if z["spitze"] > 0 else -120,
                 20 * math.log10(aus_sp) if aus_sp > 0 else -120,
                 z["pakete"], z["watt"])
        if f is not None and f.tx_swr_proben:
            p = f.tx_swr_proben
            log.info("SWR in diesem Durchgang: %d Werte, min %.2f, max %.2f, "
                     "Median %.2f, zuletzt gezeigt %.2f, Leistung %.2f W",
                     len(p), min(p), max(p), sorted(p)[len(p) // 2], f.tx_swr, f.tx_watt)
        self.allen(f"{self.tx_art}:0,false;")
        if g is not None and grund != "taste los":
            g.text(f"tx_err:{grund};")
            if self.tx_art == "tune":
                g.tune_sperre = True

    def ton_von(self, nutz):
        """Ein TCI-Sendetonrahmen (64 Byte Kopf, Stromart 2) -> Opus-Pakete."""
        if len(nutz) < 64 or self._koder is None:
            return
        h = struct.unpack_from("<16I", nutz, 0)
        rate, typ, n, art = h[1], h[2], h[5], h[6]
        if art != 2 or not rate or not n:
            return
        roh = nutz[64:]
        if typ == 101:
            werte = [MULAW_ZURUECK[b] for b in roh[:n]]
        elif typ == 0:
            werte = [v / 32768.0 for v in struct.unpack_from(f"<{min(n, len(roh) // 2)}h", roh)]
        elif typ == 3:
            werte = list(struct.unpack_from(f"<{min(n, len(roh) // 4)}f", roh))
        else:
            return
        self.tx_ton = time.monotonic()
        self.tx_hatte_ton = True
        self.tx_zaehler["rahmen"] += 1
        if werte:
            self.tx_zaehler["spitze"] = max(self.tx_zaehler["spitze"],
                                            max(abs(v) for v in werte))
            werte = anheben(werte)
            self.tx_zaehler["spitze_aus"] = max(self.tx_zaehler.get("spitze_aus", 0.0),
                                                max(abs(v) for v in werte))
        # Linear auf 24 kHz; die gebrochene Position traegt in den naechsten
        # Rahmen (wie tx-ton.js wandleRate).
        schritt = rate / 24000.0
        pos, letzte = self.tx_wandel
        if letzte is None:
            letzte = werte[0] if werte else 0.0
        aus = []
        while pos < len(werte) - 1:
            i0 = int(pos)
            a = letzte if i0 < 0 else werte[i0]
            b = werte[i0 + 1]
            k = pos - i0
            aus.append(a * (1 - k) + b * k)
            pos += schritt
        self.tx_wandel = [pos - len(werte), werte[-1] if werte else letzte]
        self.tx_rest += aus
        while len(self.tx_rest) >= OpusKoder.RAHMEN:
            stueck, self.tx_rest = (self.tx_rest[:OpusKoder.RAHMEN],
                                    self.tx_rest[OpusKoder.RAHMEN:])
            paket = self._koder.rahmen([max(-1.0, min(1.0, v)) for v in stueck])
            if paket:
                self.tx_puffer.append(paket)
        # Hoechstens 200 ms Vorrat: lieber alte Rahmen weg als Verzug.
        if len(self.tx_puffer) > 20:
            del self.tx_puffer[:len(self.tx_puffer) - 20]

    async def _sendetakt(self):
        """Gleichmaessig alle 10 ms ein Paket (wie AetherSDR, Opus TX pacer);
        erst ab 40 ms Vorrat, damit das Netz zum Telefon nicht stottert."""
        naechste = None
        while True:
            if naechste is None:
                if len(self.tx_puffer) < 4:
                    await asyncio.sleep(0.005)
                    continue
                naechste = time.monotonic()
            f = self.flex
            if self.tx_puffer and f is not None:
                f.sendeton(self.tx_puffer.pop(0))
                self.tx_zaehler["pakete"] += 1
            naechste += 0.010
            await asyncio.sleep(max(0.0, naechste - time.monotonic()))

    async def takt(self):
        while True:
            await asyncio.sleep(0.2)
            f = self.flex
            if f is None:
                continue
            # Reisst die Leitung, merkt es der Befehlskanal oft nicht: er
            # haengt offen, waehrend nichts mehr kommt (29.11.2026).
            still = time.monotonic() - f.zuletzt > STILLE_S
            if not f.offen or still:
                log.warning("Verbindung zur Flex verloren%s",
                            " (keine Pakete mehr)" if still else "")
                f.offen = False
                if self.sender is not None:
                    await self.loesen("verbindung zur flex verloren")
                await f.schliesse()
                self.flex = None
                for g in list(self.geraete):
                    g.schreiber.close()
                continue
            if self.sender is not None:
                jetzt = time.monotonic()
                frist = SENDE_STILLE_S if self.tx_hatte_ton else SENDE_ANLAUF_S
                self.tx_zaehler["watt"] = max(self.tx_zaehler["watt"], f.tx_watt)
                if self.tx_art == "tune":
                    if jetzt - self.tx_ton > TUNE_HERZ_S:
                        await self.loesen("telefon meldet sich nicht")
                    elif jetzt - self.tx_start > TUNE_HOECHSTENS_S:
                        await self.loesen("tune hoechstens 20 s")
                elif jetzt - self.tx_ton > frist:
                    await self.loesen("kein ton vom telefon")
                elif jetzt - self.tx_start > SENDE_HOECHSTENS_S:
                    await self.loesen("hoechstens 180 s")
            for g in list(self.geraete):
                if not g.bereit:
                    continue
                g.zustand()
                if self.sender is not None:
                    # Beim Senden und TUNE: Leistung und SWR (TCI tx_sensors,
                    # wie Longpath TciSensorManager::formatTxSensors).
                    w = f.tx_watt if f.tx_watt > 0.0011 else 0.0
                    g.text(f"tx_sensors:0,-100.0,{w:.1f},{w:.1f},{f.tx_swr:.2f};")
                if g.meter_an and f.smeter_dbm is not None:
                    g.text(f"rx_sensors:0,{f.smeter_dbm:.1f};")
                if f.offen and time.monotonic() - getattr(f, "pa_seit", 0.0) > 10.0:
                    if not hasattr(f, "pa_seit"):
                        f.pa_seit = time.monotonic()
                    else:
                        f._pa_quellen_melden()
                # PA-Zeile der App (kein TCI-Befehl, eigener): einmal je Sekunde.
                if ((f.pa_volt is not None or f.pa_temp is not None)
                        and time.monotonic() - getattr(g, "pa_zeit", 0.0) > 1.0):
                    g.pa_zeit = time.monotonic()
                    v = "" if f.pa_volt is None else f"{f.pa_volt:.2f}"
                    c = "" if f.pa_temp is None else f"{f.pa_temp:.1f}"
                    g.text(f"pa_sensors:{v},{c};")

    async def bediene(self, leser, schreiber):
        g = Geraet(self, leser, schreiber)
        try:
            await g.handschlag()
            if self._abschied:
                self._abschied.cancel()
                self._abschied = None
            self.geraete.add(g)
            log.info("Geraet verbunden (%d)", len(self.geraete))
            lesen = None
            async with self._schloss:
                if self.flex is None:
                    f = Flex(self.adresse, self.station)
                    f.hub = self
                    try:
                        await f.oeffne()
                    except Belegt:
                        await f.raeume()
                        raise
                    except Exception:
                        await f.schliesse()
                        raise
                    self.flex = f
            g.begruesse()
            lesen = g.lies()
            await lesen
        except Belegt as e:
            log.info("Flex belegt von %s -- Geraet abgewiesen", e)
            g.text("tx_err:Flex ist am Mac in Benutzung;")
            await asyncio.sleep(2)
        except (OSError, asyncio.IncompleteReadError, asyncio.TimeoutError,
                ConnectionError) as e:
            log.info("Verbindung beendet: %s %s", type(e).__name__, e)
        finally:
            if self.sender is g:
                await self.loesen("geraet weg")
            self.geraete.discard(g)
            schreiber.close()
            log.info("Geraet weg (%d)", len(self.geraete))
            if not self.geraete and self.flex and not self._abschied:
                self._abschied = asyncio.ensure_future(self._lass_los())

    async def _lass_los(self):
        await asyncio.sleep(NACHLAUF_S)
        async with self._schloss:
            if not self.geraete and self.flex:
                f, self.flex = self.flex, None
                await f.schliesse()
        self._abschied = None


async def haupt():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--flex", default="172.30.30.12")
    p.add_argument("--port", type=int, default=50001)
    p.add_argument("--station", default="LongpathServer")
    a = p.parse_args()
    logging.basicConfig(level=logging.INFO,
                        format="%(asctime)s %(levelname)s %(message)s")
    hub = Hub(a.flex, a.station)
    dienst = await asyncio.start_server(hub.bediene, "127.0.0.1", a.port)
    log.info("TCI auf 127.0.0.1:%d, Flex %s", a.port, a.flex)
    takt = asyncio.ensure_future(hub.takt())
    try:
        async with dienst:
            await dienst.serve_forever()
    finally:
        takt.cancel()


if __name__ == "__main__":
    asyncio.run(haupt())
