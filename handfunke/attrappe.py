#!/usr/bin/env python3
"""attrappe.py — ein TCI-Server aus Pappe, nur zum Pruefen der Handfunke.

Er ersetzt KEIN Longpath. Er tut genau so viel, wie noetig ist, damit die
Handfunke ohne Funkgeraet zeigen kann, was sie kann: Init-Burst, ein
Spektrum mit erkennbaren Traegern, Empfangston.

Ohne fremde Bibliotheken — der WebSocket-Handschlag und die Rahmen sind
hier zu Fuss gebaut (RFC 6455), weil python3 hier kein 'websockets' hat.

Der Binaerrahmen ist derselbe wie in TciBinaryFrame.h:
  64-Byte-Kopf, 16 x uint32 little-endian
  Offset 0 receiver · 4 sampleRate · 8 sampleType · 20 length · 24 streamType
  sampleType 3 = Float32 · streamType 0 = IQ, 1 = RX-Ton
"""

import base64, hashlib, math, os, random, socket, struct, threading, time, sys

# --port N: fuer den Fall, dass schon eine Attrappe laeuft. Am 2026-10-03
# hing eine seit elf Stunden auf 50099 -- sie abzuschiessen waere die
# bequeme und die falsche Antwort gewesen (sie koennte zu einer anderen
# Sitzung gehoeren).
PORT = 50099
if '--port' in sys.argv:
    _i = sys.argv.index('--port')
    if _i + 1 < len(sys.argv):
        PORT = int(sys.argv[_i + 1])
# Ein Band ohne Stationen — siehe die Begruendung bei `traeger`.
STILL = '--still' in sys.argv
BELEGT = '--belegt' in sys.argv
# --ft8 DATEI: statt des Zweiklangs ein FT8-Fenster abspielen (rohe float32,
# 12 kHz, 15 s), im UTC-Takt: Probe 0 faellt auf jede volle Viertelminute.
# Fuer den Pruefstand des FT8-Dekoders der App (ft8-lokal.js, 2026-12-07).
FT8_TON = None
if '--ft8' in sys.argv:
    _i = sys.argv.index('--ft8')
    with open(sys.argv[_i + 1], 'rb') as _f:
        _roh = _f.read()
    FT8_TON = struct.unpack(f'<{len(_roh) // 4}f', _roh)
# --sendet N: alle N Sekunden den Sendezustand umschalten (trx:0,true/false).
#
# Warum als Schalter der Attrappe und nicht am echten Geraet geprueft: den
# Sendezustand am echten Geraet herzustellen heisst SENDEN, und das ist ohne
# Antenne verboten. Die Seite muss aber zeigen koennen, dass die Station
# sendet -- sonst ist der leere Wasserfall waehrend einer Durchsage nicht von
# einem Fehler zu unterscheiden. Also hier.
def _zahl_nach(flagge, standard):
    if flagge in sys.argv:
        i = sys.argv.index(flagge)
        if i + 1 < len(sys.argv):
            try:
                return float(sys.argv[i + 1])
            except ValueError:
                pass
        return standard
    return 0.0

SENDET_ALLE = _zahl_nach('--sendet', 6.0)
# Ab Werk gesperrt, wie TciAllowRemoteTx. --sendenfrei gibt frei.
SENDEN_FREI = '--sendenfrei' in sys.argv
IQ_RATE = 48000          # bewusst klein: die Attrappe soll die Naht pruefen,
AUDIO_RATE = 48000       # nicht die Bandbreite
IQ_BLOCK = 4096          # Werte je Rahmen (I und Q zusammen) -> 2048 Paare
AUDIO_BLOCK = 2048       # Werte je Rahmen (L und R zusammen) -> 1024 Paare

MAGIC = b'258EAFA5-E914-47DA-95CA-C5AB0DC85B11'


def _jetzt_utc():
    """("20261004", "213000") — so wie Longpath es in log_qso_zeile schickt."""
    t = time.gmtime()
    return (time.strftime('%Y%m%d', t), time.strftime('%H%M%S', t))


# Ein kleiner Vorrat, damit die Liste nicht leer anfaengt, und damit sich
# ALLE vier Faelle des Dupe-Satzes am Telefon ansehen lassen:
#   OE1AAA  20m CW  -> echtes Dupe (Attrappe steht auf 20m CW)
#   OE2BBB  20m SSB -> gleiches Band, andere Betriebsart
#   OE3CCC  40m SSB -> bekannt, dieses Band noch nicht
#   alles andere    -> NEU
VORRAT = [
    (('20261001', '081500'), 'OE3CCC', '40m', 'SSB', '59', '59'),
    (('20261002', '143000'), 'OE2BBB', '20m', 'SSB', '59', '57'),
    (('20261002', '191200'), 'OE1AAA', '20m', 'CW',  '599', '599'),
]
EINGETRAGEN = []


# ── Rotor aus Pappe (2026-10-05) ─────────────────────────────────────────
# --rotorfrei schaltet das Drehen frei; ohne das wird abgelehnt, genau wie
# TciAllowRemoteRotor ab Werk.
ROTOR_FREI = '--rotorfrei' in sys.argv
# --alte-peilung: rotor_peilung ohne <quelle>, wie Longpath vor 2026-11-27.
ALTE_PEILUNG = '--alte-peilung' in sys.argv
ALTE_SPOTS = '--alte-spots' in sys.argv   # spot_zeile ohne Farbe, log_qso_zeile ohne Freq (vor 2026-12-04/05)
# Zustand als NAME, wie `rotor_ist:` ihn seit dem 2026-10-07 sendet.
ROTOR = {'ist': 143.0, 'ziel': 143.0, 'zustand': 'bereit', 'frisch': True}
# --rotorstand N: Anfangsstellung des Rotors (fuer Entwurfsblaetter; 143 liegt
# an der Station hinter dem Berg, genutzt wird 180..360).
if '--rotorstand' in sys.argv:
    _i = sys.argv.index('--rotorstand')
    if _i + 1 < len(sys.argv):
        ROTOR['ist'] = ROTOR['ziel'] = float(sys.argv[_i + 1]) % 360


# ── Die Antenne (2026-11-29) ───────────────────────────────────────────
# Wie `antenna:` in TciServer.cpp. Die Listen sind die einer Flex 8400
# (ant_list / tx_ant_list); --antennen-hpsdr nimmt stattdessen die eines
# OpenHPSDR-Geraets mit Alex (ANT1-3 + Empfangsbuchsen).
# --ohne-antenne: ein aelteres Longpath, das den Befehl nicht kennt und
# schweigt -- so laesst sich der leise Hinweis der App pruefen.
OHNE_ANTENNE = '--ohne-antenne' in sys.argv
if '--antennen-hpsdr' in sys.argv:
    ANT_RX = ['ANT1', 'ANT2', 'ANT3', 'EXT1', 'EXT2', 'XVTR']
    ANT_TX = ['ANT1', 'ANT2', 'ANT3']
else:
    ANT_RX = ['ANT1', 'ANT2', 'RX_A', 'RX_B', 'XVTA', 'XVTB']
    ANT_TX = ['ANT1', 'ANT2', 'XVTA', 'XVTB']
ANTENNE = {'rx': 'ANT1', 'tx': 'ANT1'}
# Alle offenen Verbindungen: eine Aenderung hoeren alle, wie am Server.
VERBINDUNGEN = []


def _antenne_ist():
    return f'antenna_ist:0,{ANTENNE["rx"]},{ANTENNE["tx"]};'


def _rotor_nachziehen():
    """Zieht die gemeldete Stellung dem Ziel nach, 6 Grad je Sekunde --
    etwa so schnell wie ein echter Rotor."""
    while True:
        time.sleep(0.25)
        d = ROTOR['ziel'] - ROTOR['ist']
        if d > 180:
            d -= 360
        elif d < -180:
            d += 360
        if abs(d) < 0.3:
            ROTOR['ist'] = ROTOR['ziel']
            if ROTOR['zustand'] == 'dreht':
                ROTOR['zustand'] = 'bereit'
        else:
            schritt = 1.5 if d > 0 else -1.5
            ROTOR['ist'] = (ROTOR['ist'] + schritt) % 360


# ── Spots (2026-10-05) ───────────────────────────────────────────────────
#
# Je Eintrag: (Versatz zur Mitte in Hz, Rufzeichen, Mode, Quelle, Alter s).
# Die Versaetze sind so gewaehlt, dass sich ALLE Faelle am Telefon ansehen
# lassen: zwei dicht beieinander (die Beschriftungen muessen ausweichen),
# einer am Rand, einer frisch und einer so alt, dass er sichtbar blasser
# steht -- und einer weit draussen, der gar nicht kommen darf.
# dB und Nachricht der eigenen Funde (spot_zeile Felder 8/9, 2026-12-05).
FT8_NACHRICHT = {
    'EA7KLM': ('-8',  'FT8  CQ EA7KLM IM76'),
    'DL3XYZ': ('-15', 'FT8  OE5SOS DL3XYZ JO62'),
    'JA1QRS': ('-21', 'FT8  CQ JA1QRS PM95'),
    'OK1ABC': ('-3',  'FT8  S57CCC OK1ABC R-07'),
}
# Feld 12 (2026-12-05): DT der eigenen Funde, eine Nachkommastelle.
FT8_DT = {'EA7KLM': '0.2', 'DL3XYZ': '-0.4', 'JA1QRS': '1.3', 'OK1ABC': '0.0'}
# Felder 13/14 (2026-12-08): neues Grid (Longpath gegen logbook.adi) und der
# eigene Sendeton (Ft8/SendeTonHz). 1600 Hz: OK1ABC (+1590) liegt in den
# 50 Hz von „My freq", sonst keiner -- DL3XYZ kommt als „an mich" durch.
FT8_NEUES_GRID = {'JA1QRS', 'W1AW'}
FT8_SENDETON = 1600
AGC_T = [-20]
FT8_PASSES = [2]   # rx_fuss_ist Feld 7, wie SliceModel ab Werk
# Feld 15: Land des Absenders (cty.dat), nur bei eigenen Funden mit Nachricht.
FT8_LAND = {'EA7KLM': 'Spain', 'DL3XYZ': 'Fed. Rep. of Germany', 'JA1QRS': 'Japan', 'OK1ABC': 'Czech Republic'}
SPOT_VORRAT = [
    (-18000, 'OE3AAA', 'CW',   'CLUSTER',   30),
    ( -2300, 'DL1BBB', 'SSB',  'CLUSTER',  240),
    ( -2000, 'S57CCC', 'CW',   'RBN',      900),
    ( -1700, 'OK2DDD', 'CW',   'RBN',     1700),
    (  6400, 'OE5SOS', 'SSB',  'POTA',      60),
    ( 21000, 'IK4EEE', 'FT8',  'CLUSTER',  600),
    (120000, 'WEITWEG','CW',   'CLUSTER',   10),   # ausserhalb jeder Spanne
    # Funde von Longpaths eigenem FT8-Dekoder (Quelle „Longpath", Modus aus
    # dem Kommentar), so wie RadioModel::onNativeFt8Decode sie ablegt: im
    # Audio-Durchlass ueber der Dial-Frequenz, hoechstens 120 s alt.
    (   412, 'EA7KLM', 'FT8',  'LONGPATH',   4),
    (   870, 'DL3XYZ', 'FT8',  'LONGPATH',   4),
    (  1235, 'JA1QRS', 'FT8',  'LONGPATH',  19),
    (  1590, 'OK1ABC', 'FT8',  'LONGPATH',  19),
    (  1960, 'W1AW',   'FT8',  'LONGPATH',  34),
    (  2330, 'SP9TUV', 'FT8',  'LONGPATH',  49),
    (  2710, 'G4LMN',  'FT8',  'LONGPATH',  79),
    (   640, 'HB9DEF', 'FT8',  'LONGPATH', 109),
]

# Fuer rotor_peilung: eigener Standort (Oberoesterreich) und ein paar
# Laendermitten, wie sie in cty.dat stehen (Breite, Laenge Ost, Name).
EIGENE_LAGE = (47.9, 13.8)
FLAGGEN = {'Japan': '\U0001F1EF\U0001F1F5', 'Fed. Rep. of Germany': '\U0001F1E9\U0001F1EA',
           'Spain': '\U0001F1EA\U0001F1F8', 'Czech Republic': '\U0001F1E8\U0001F1FF'}
PREFIX_LAGE = [
    ('EA', (40.4, -3.7, 'Spain')),
    ('DL', (51.0, 10.0, 'Fed. Rep. of Germany')),
    ('JA', (36.4, 138.4, 'Japan')),
    ('OK', (50.0, 15.0, 'Czech Republic')),
    ('W',  (37.5, -91.7, 'United States')),
    ('SP', (52.3, 19.2, 'Poland')),
    ('G',  (52.8, -1.5, 'England')),
    ('HB9', (46.9, 8.0, 'Switzerland')),
]


def _locator_lage(text):
    """Mitte eines 4/6-stelligen Locators (Breite, Laenge Ost) oder None."""
    import re
    t = text.upper()
    if not re.fullmatch(r'[A-R]{2}[0-9]{2}([A-X]{2})?', t):
        return None
    lo = (ord(t[0]) - 65) * 20 - 180 + int(t[2]) * 2
    la = (ord(t[1]) - 65) * 10 - 90 + int(t[3])
    if len(t) == 6:
        lo += (ord(t[4]) - 65) * (2 / 24) + 1 / 24
        la += (ord(t[5]) - 65) * (1 / 24) + 1 / 48
    else:
        lo += 1
        la += 0.5
    return (la, lo)


def _grosskreis(von, nach):
    la1, lo1 = map(math.radians, von)
    la2, lo2 = map(math.radians, nach)
    d = lo2 - lo1
    y = math.sin(d) * math.cos(la2)
    x = math.cos(la1) * math.sin(la2) - math.sin(la1) * math.cos(la2) * math.cos(d)
    grad = (math.degrees(math.atan2(y, x)) + 360) % 360
    c = math.acos(max(-1, min(1, math.sin(la1) * math.sin(la2)
                              + math.cos(la1) * math.cos(la2) * math.cos(d))))
    return grad, 6371 * c


# Fuer `band:` (2026-11-30): was die Attrappe gerade eingestellt hat, und
# je Band die letzte Stelle. Die Mitten wie BAENDER in app.js.
STAND = {'hz': 14074000, 'mode': 'usb'}
PAPP_BAENDER = {
    '160': (1840000, 'lsb'), '80': (3700000, 'lsb'), '60': (5357000, 'usb'),
    '40': (7100000, 'lsb'), '30': (10120000, 'cw'), '20': (14200000, 'usb'),
    '17': (18120000, 'usb'), '15': (21250000, 'usb'), '12': (24940000, 'usb'),
    '10': (28400000, 'usb'), '6': (50150000, 'usb'),
}
PAPP_GRENZEN = {
    '160': (1810000, 2000000), '80': (3500000, 3800000), '60': (5330000, 5410000),
    '40': (7000000, 7200000), '30': (10100000, 10150000), '20': (14000000, 14350000),
    '17': (18068000, 18168000), '15': (21000000, 21450000), '12': (24890000, 24990000),
    '10': (28000000, 29700000), '6': (50000000, 52000000),
}
PAPP_STAPEL = {}


def papp_band(hz):
    for n, (von, bis) in PAPP_GRENZEN.items():
        if von <= hz <= bis:
            return n
    return None


STATION_STUMM = [False]
PAPP_SPEICHER = [(3, 7155000, 'lsb', 'OE Runde'), (7, 14074000, 'digu', 'FT8'),
                 (12, 3650000, 'lsb', 'Abendrunde 80')]


INIT_BURST = [
    'protocol:Longpath-Attrappe,2.0;',
    'device:Attrappe;',
    'receive_only:false;',
    'trx_count:2;',
    'channels_count:2;',
    'vfo_limits:1800000,54000000;',
    'if_limits:-48000,48000;',
    'modulations_list:am,sam,dsb,lsb,usb,cw,nfm,digl,digu,drm;',
    f'iq_samplerate:{IQ_RATE};',
    f'audio_samplerate:{AUDIO_RATE};',
    'vfo:0,0,14074000;',
    'vfo:0,1,14074000;',
    'vfo:1,0,7100000;',
    'vfo:1,1,7100000;',
    # Die Mitte des Bildes (die DDC-Frequenz), NICHT die abgestimmte.
    #
    # Fehlte bis zum 2026-10-03, und die Luecke war kein Schoenheitsfehler:
    # die Handfunke rechnet Abstimmstrich UND Durchlassband aus dem Abstand
    # zwischen abgestimmter Frequenz und Bildmitte. Ohne `dds:` kennt sie die
    # Mitte nicht, zeichnet darum gar kein Band (richtig so -- lieber nichts
    # als etwas an der falschen Stelle) und setzt den Strich stur auf 50 %.
    # An der Werkbank sah damit beides kaputt aus, was am echten Geraet
    # einwandfrei laeuft.
    'dds:0,14074000;',
    'dds:1,7100000;',
    'modulation:0,usb;',
    'modulation:1,lsb;',
    'rx_filter_band:0,100,2500;',
    'rx_filter_band:1,-2500,-100;',
    'drive:0,55;',
    'drive:1,55;',
    'tune_drive:0,10;',
    'tune_drive:1,10;',
    'trx:0,false;',
    'trx:1,false;',
    'tune:0,false;',
    'tune:1,false;',
    'volume:-12.0;',
    'mute:false;',
    # VFO-Sperre wie im echten Init-Burst (buildLockLine); --gesperrt setzt
    # sie fuer die Entwurfsblaetter.
    f'lock:0,{"true" if "--gesperrt" in sys.argv else "false"};',
    'lock:1,false;',
    # RIT/XIT wie im echten Init-Burst (TciProtocol buildRitEnableLine & Co.).
    'rit_enable:0,true;',
    'rit_enable:1,false;',
    'xit_enable:0,false;',
    'xit_enable:1,false;',
    'rit_offset:0,120;',
    'rit_offset:1,0;',
    'xit_offset:0,0;',
    'xit_offset:1,0;',
    # Aufbereitung und AGC wie im echten Init-Burst.
    'rx_nb_enable:0,false;',
    'rx_nb_enable:1,false;',
    'rx_nr_enable:0,true;',
    'rx_nr_enable_ex:0,true,1;',
    'rx_nr_enable:1,false;',
    'rx_anf_enable:0,false;',
    'rx_anf_enable:1,false;',
    'rx_apf_enable:0,false;',
    'rx_apf_enable:1,false;',
    'rx_bin_enable:0,false;',
    'rx_bin_enable:1,false;',
    'rx_balance:0,0,0.00;',
    'rx_balance:0,1,0.00;',
    'sql_enable:0,false;',
    'sql_enable:1,false;',
    'sql_level:0,-30;',
    'sql_level:1,-30;',
    'agc_mode:0,normal;',
    'agc_mode:1,normal;',
    'agc_gain:0,80;',
    'agc_gain:1,80;',
    'start;',
    'ready;',
]


def frame(payload, opcode):
    """Ein Rahmen vom Server: nie maskiert (RFC 6455 §5.1)."""
    n = len(payload)
    head = bytes([0x80 | opcode])
    if n < 126:
        head += bytes([n])
    elif n < (1 << 16):
        head += bytes([126]) + struct.pack('>H', n)
    else:
        head += bytes([127]) + struct.pack('>Q', n)
    return head + payload


def spectrum_frame(receiver, fps, dbm_werte):
    """Der Longpath-eigene Spektrumrahmen: ein Byte je Wert, dBm + 200."""
    hdr = [0] * 16
    hdr[0] = receiver
    hdr[1] = fps                # hier steht die Bildrate, nicht die Abtastrate
    hdr[2] = 100                # UInt8Dbm
    hdr[5] = len(dbm_werte)
    hdr[6] = 100                # SpectrumStream
    hdr[7] = 1
    bytes_ = bytes(max(0, min(255, int(round(d + 200)))) for d in dbm_werte)
    return b''.join(struct.pack('<I', v) for v in hdr) + bytes_


def stream_frame(receiver, sample_rate, stream_type, values,
                 sample_type=3, channels=2):
    """64-Byte-Kopf + Nutzlast, genau wie TciBinaryFrame.

    sample_type 3 = Float32 (vier Byte), 0 = Int16 (zwei Byte).
    """
    hdr = [0] * 16
    hdr[0] = receiver
    hdr[1] = sample_rate
    hdr[2] = sample_type
    hdr[5] = len(values)       # ALLE Werte, nicht je Kanal
    hdr[6] = stream_type
    hdr[7] = channels
    kopf = b''.join(struct.pack('<I', v) for v in hdr)
    if sample_type == 0:
        nutz = struct.pack(f'<{len(values)}h',
                           *(max(-32768, min(32767, int(round(v * 32767))))
                             for v in values))
    else:
        nutz = struct.pack(f'<{len(values)}f', *values)
    return kopf + nutz


class Verbindung(threading.Thread):
    def __init__(self, sock, addr):
        super().__init__(daemon=True)
        self.sock, self.addr = sock, addr
        self.lauft = True
        self.iq_an = False
        self.audio_an = False
        self.spec_an = False
        self.spec_punkte = 256
        self.spec_fps = 10
        # Messwerte kommen erst auf Anforderung — so wie beim echten Server
        # (TciClientSession::rxSensorsEnabled steht ab Werk auf false).
        self.rx_sensors_an = False
        self.rx_sensors_ms = 200
        self.spec_spanne = 0          # 0 = volle Breite
        # Die Mitte zieht beim Abstimmen mit (siehe `dds:` weiter unten).
        # Die Spots haengen daran: sie sind relativ zur Mitte angelegt, damit
        # sie beim Bandwechsel nicht ploetzlich alle ausserhalb liegen.
        self.mitte_hz = 14074000
        self.spec_zeit = 0.0
        # Vom Client ausgehandelt (audio_samplerate / _channels / _sample_type).
        self.audio_rate = AUDIO_RATE
        self.audio_kanaele = 2
        self.audio_typ = 3        # Float32
        self.phase = 0.0
        self.tonphase = 0.0
        self.ton_beginn = time.time()
        # Letzter gemeldeter Sendezustand (nur fuer --sendet).
        self.sendet = False

    # ── Handschlag ────────────────────────────────────────────────────────
    def handschlag(self):
        daten = b''
        while b'\r\n\r\n' not in daten:
            teil = self.sock.recv(4096)
            if not teil:
                return False
            daten += teil
        kopf = {}
        for zeile in daten.split(b'\r\n')[1:]:
            if b':' in zeile:
                k, _, v = zeile.partition(b':')
                kopf[k.strip().lower()] = v.strip()
        key = kopf.get(b'sec-websocket-key')
        if not key:
            return False
        akzept = base64.b64encode(hashlib.sha1(key + MAGIC).digest())
        self.sock.sendall(
            b'HTTP/1.1 101 Switching Protocols\r\n'
            b'Upgrade: websocket\r\n'
            b'Connection: Upgrade\r\n'
            b'Sec-WebSocket-Accept: ' + akzept + b'\r\n\r\n')
        return True

    def sende_text(self, s):
        try:
            self.sock.sendall(frame(s.encode('utf-8'), 0x1))
        except OSError:
            self.lauft = False

    def sende_binaer(self, b):
        try:
            self.sock.sendall(frame(b, 0x2))
        except OSError:
            self.lauft = False

    # ── Eingehende Befehle ────────────────────────────────────────────────
    def lesen(self):
        while self.lauft:
            try:
                kopf = self._genau(2)
                if not kopf:
                    break
                opcode = kopf[0] & 0x0F
                maskiert = kopf[1] & 0x80
                n = kopf[1] & 0x7F
                if n == 126:
                    n = struct.unpack('>H', self._genau(2))[0]
                elif n == 127:
                    n = struct.unpack('>Q', self._genau(8))[0]
                maske = self._genau(4) if maskiert else b'\0\0\0\0'
                nutz = bytearray(self._genau(n) or b'')
                for i in range(len(nutz)):
                    nutz[i] ^= maske[i % 4]
                if opcode == 0x8:
                    break
                if opcode == 0x1:
                    for teil in bytes(nutz).decode('utf-8', 'replace').split(';'):
                        if teil.strip():
                            self.befehl(teil.strip())
            except OSError:
                break
        self.lauft = False

    def _genau(self, n):
        buf = b''
        while len(buf) < n:
            teil = self.sock.recv(n - len(buf))
            if not teil:
                return None
            buf += teil
        return buf

    def befehl(self, zeile):
        name, _, rest = zeile.partition(':')
        name = name.lower()
        args = [a.strip() for a in rest.split(',')] if rest else []
        if name == 'auth':
            # Die Attrappe prueft nichts — sie protokolliert nur, DASS und WANN
            # die Anmeldung kommt. Der echte Server prueft sie (siehe
            # tst_tci_remote_auth).
            print(f'  {self.addr[1]}: auth empfangen ({len(args[0]) if args else 0} Zeichen)')
            self.sende_text('auth:ok;')
        elif name == 'log_qso':
            # Longpath-eigener Befehl (PR #184). Die Attrappe schreibt nichts,
            # sie antwortet nur — damit sich das Blatt auf der Seite pruefen
            # laesst, ohne Martins Logbuch anzufassen.
            #
            # Sie ist dabei absichtlich NICHT gutmuetiger als der echte
            # Server: leeres oder zu langes Rufzeichen wird genauso
            # abgelehnt. Eine Attrappe, die mehr durchlaesst als das
            # Original, verschiebt Fehler nach hinten (siehe rx_sensors).
            ruf = (args[0].upper() if args else '')
            if not ruf or len(ruf) > 20:
                print(f'  {self.addr[1]}: log_qso ABGELEHNT ({ruf!r})')
                self.sende_text('log_qso_err:rufzeichen fehlt;')
            else:
                rs = args[1] if len(args) > 1 and args[1] else '59'
                re_ = args[2] if len(args) > 2 and args[2] else '59'
                # Ab 2026-12-05 darf ein Kommentar folgen; Kommas darin
                # gehoeren zum Text, wie am Server.
                km = ','.join(args[3:]).strip()
                print(f'  {self.addr[1]}: log_qso {ruf} {rs}/{re_}' + (f' «{km}»' if km else ''))
                self.sende_text(f'log_qso_ok:{ruf};')
                # Eingetragenes merken, damit `log_last` und `log_dup`
                # etwas zu sagen haben. Nur im Speicher dieser Attrappe —
                # Martins Logbuch wird hier nicht angefasst.
                EINGETRAGEN.append((_jetzt_utc(), ruf, '20m', 'CW', rs, re_))
        elif name == 'log_last':
            # Longpath-eigener Befehl (2026-10-04). Je Kontakt eine Zeile,
            # dann der Abschluss mit der Anzahl.
            #
            # Die Attrappe deckelt wie der echte Server auf 50 — eine
            # Attrappe, die mehr durchlaesst, verschiebt Fehler nach hinten.
            try:
                n = int(args[0]) if args and args[0].strip() else 10
            except ValueError:
                n = 10
            if n <= 0:
                n = 10
            n = min(n, 50)
            liste = (VORRAT + EINGETRAGEN)[::-1][:n]
            # Frequenz und Submode seit 2026-12-05 (Felder 9 und 10); die
            # Vorratskontakte haben eine Frequenz, ein frisch eingetragener
            # nimmt die der Attrappe. --alte-spots schickt die alte Form.
            frei = {'OE3CCC': 7.155, 'OE2BBB': 14.250, 'OE1AAA': 14.025}
            for i, (zeit, ruf, band, mode, rs, re_) in enumerate(liste):
                mhz = frei.get(ruf, self.mitte_hz / 1e6 if self.mitte_hz else 0)
                rest = '' if ALTE_SPOTS else f',{mhz:.6f},'
                self.sende_text(
                    f'log_qso_zeile:{i},{zeit[0]},{zeit[1]},{ruf},'
                    f'{band},{mode},{rs},{re_}{rest};')
            print(f'  {self.addr[1]}: log_last {n} -> {len(liste)} Zeilen')
            self.sende_text(f'log_last_ok:{len(liste)};')
        elif name.startswith('antenna') and OHNE_ANTENNE:
            # Ein aelteres Longpath kennt den Befehl nicht und schweigt.
            print(f'  {self.addr[1]}: {name} (--ohne-antenne: keine Antwort)')
        elif name == 'antenna_list':
            self.sende_text(f'antenna_list:{"|".join(ANT_RX)},{"|".join(ANT_TX)};')
        elif name == 'antenna':
            trx = args[0] if args and args[0] else '0'
            if trx != '0':
                self.sende_text(f'antenna_err:{trx},kein empfaenger;')
            else:
                self.sende_text(_antenne_ist())
        elif name in ('antenna_rx', 'antenna_tx'):
            # NICHT gutmuetiger als der echte Server: nur Namen aus der
            # Liste, und die Sendeantenne nicht waehrend des Sendens.
            senden = name == 'antenna_tx'
            trx = args[0] if args and args[0] else '0'
            wunsch = args[1] if len(args) > 1 else ''
            liste = ANT_TX if senden else ANT_RX
            treffer = [n for n in liste if n.lower() == wunsch.lower()]
            if trx != '0':
                self.sende_text(f'antenna_err:{trx},kein empfaenger;')
            elif not treffer:
                print(f'  {self.addr[1]}: {name} ABGELEHNT ({wunsch!r})')
                self.sende_text(f'antenna_err:{trx},unbekannte antenne {wunsch};')
            elif senden and self.sendet:
                print(f'  {self.addr[1]}: {name} ABGELEHNT (es wird gesendet)')
                self.sende_text(f'antenna_err:{trx},senden laeuft;')
            else:
                ANTENNE['tx' if senden else 'rx'] = treffer[0]
                print(f'  {self.addr[1]}: {name} -> {treffer[0]}')
                self.sende_text(f'antenna_ok:{"tx" if senden else "rx"},{trx},{treffer[0]};')
                for v in list(VERBINDUNGEN):
                    v.sende_text(_antenne_ist())
        elif name in ('rx_fuss', 'agc_t'):
            # RX-Reiter (Longpath 2026-12-08): SNB an, RXL aus, APF +120 Hz, ATT 0dB, AUTO aus.
            if name == 'agc_t' and args:
                AGC_T[0] = max(-160, min(0, int(args[-1])))
            self.sende_text(f'rx_fuss_ist:1,1,120,ATT,0dB,0,{AGC_T[0]},0,2,6,1;')
        elif name in ('ft8_status', 'ft8_durchgaenge'):
            if name == 'ft8_durchgaenge' and args:
                FT8_PASSES[0] = max(1, min(3, int(args[0])))
            self.sende_text(f'ft8_status_ist:h\u00f6rt,1,{FT8_PASSES[0]};')
        elif name == 'ft8_fund':
            # FT8-Funde wie Longpath seit 2026-12-08: der Vorrat, je
            # Dekodierung eine Zeile -- drei Runden, JA1QRS mit Verlauf.
            if args and args[0].strip() != '0':
                jetzt = int(time.time()) // 15 * 15
                verlauf = [
                    (-45, 'FT8', -12, '0.1', 1960, 0, 'United States', 'FN31', 0, 1, 'W1AW', 'CQ W1AW FN31'),
                    (-30, 'FT8', -21, '1.3', 1235, 1, 'Japan', 'PM95', 0, 1, 'JA1QRS', 'CQ JA1QRS PM95'),
                    (-30, 'FT8', -8, '0.2', 412, 0, 'Spain', 'IM76', 0, 0, 'EA7KLM', 'CQ EA7KLM IM76'),
                    (-15, 'FT8', -15, '-0.4', 870, 0, 'Fed. Rep. of Germany', 'JO62', 1, 0, 'DL3XYZ', 'OE5SOS DL3XYZ JO62'),
                    (-15, 'FT8', -19, '1.2', 1235, 1, 'Japan', '', 0, 0, 'JA1QRS', 'DL1BBB JA1QRS -12'),
                    (0, 'FT8', -3, '0.0', 1590, 0, 'Czech Republic', '', 0, 0, 'OK1ABC', 'S57CCC OK1ABC R-07'),
                    (0, 'FT8', -20, '1.3', 1235, 1, 'Japan', '', 0, 0, 'JA1QRS', 'DL1BBB JA1QRS RR73'),
                ]
                for (dt_s, mo, snr, dt, ton, neu, land, loc, an, grid, ruf, msg) in verlauf:
                    self.sende_text(f'ft8_fund:{jetzt + dt_s},{mo},{snr},{dt},{ton},{14.074 + ton / 1e6:.6f},{neu},{land},{loc},{an},{grid},{ruf},{msg};')
        elif name == 'tx_fuss':
            # Fusszeile des TX-Reiters (Longpath 2026-12-08), wie TxApplet.
            # Felder 4-11: VOX MON LEV EQ CFC 2-Tone APD Mic-dB (LEV an wie ab Werk, APD an, Mic 6 dB).
            self.sende_text('tx_fuss_ist:PC mic,SSB Contest,100-2900 Hz · 2.8k BW,1,0,1,0,0,0,1,6,1,0;')
        elif name in ('rotor', 'rotor_to', 'rotor_stop'):
            # Ein Rotor aus Pappe. Er dreht nicht wirklich, aber er zieht
            # seine gemeldete Stellung langsam nach -- sonst liesse sich am
            # Telefon nicht ansehen, ob die Nadel ueberhaupt folgt.
            #
            # Die Attrappe ist dabei NICHT gutmuetiger als der echte Server:
            # ohne --rotorfrei wird jedes Drehen abgelehnt, genau wie
            # TciAllowRemoteRotor ab Werk.
            if name == 'rotor':
                self.sende_text(
                    f'rotor_ist:{ROTOR["ist"]:.1f},{ROTOR["zustand"]},'
                    f'{1 if ROTOR["frisch"] else 0},rotctld 127.0.0.1:4533;')
            elif not ROTOR_FREI:
                print(f'  {self.addr[1]}: {name} ABGELEHNT (nicht freigegeben)')
                self.sende_text('rotor_err:nicht freigegeben;')
            elif name == 'rotor_stop':
                ROTOR['ziel'] = ROTOR['ist']
                ROTOR['zustand'] = 'bereit'
                print(f'  {self.addr[1]}: Rotor angehalten')
                self.sende_text('rotor_ok:stop;')
            else:
                roh = (args[0].strip() if args else '')
                try:
                    g = float(roh)
                except ValueError:
                    g = None
                if g is None or g != g or g < 0 or g > 360:
                    print(f'  {self.addr[1]}: rotor_to ABGELEHNT ({roh!r})')
                    self.sende_text('rotor_err:peilung unbrauchbar;')
                elif 0 < g < 180:
                    # Wie Longpath mit Drehbereich 180 -> 360 (Berg im Osten).
                    print(f'  {self.addr[1]}: rotor_to ABGELEHNT ({g:.0f} ausserhalb)')
                    self.sende_text('rotor_err:ausserhalb des drehbereichs;')
                else:
                    if g == 360:
                        g = 0.0
                    ROTOR['ziel'] = g
                    ROTOR['zustand'] = 'dreht'
                    print(f'  {self.addr[1]}: Rotor auf {g:.1f} Grad')
                    self.sende_text(f'rotor_ok:{g:.1f};')
        elif name == 'rotor_peilung':
            # Wie Longpath (TciServer, 2026-11-26): Mitte des Landes aus dem
            # Prefix, Peilung und Entfernung vom eigenen Standort. Die Attrappe
            # kennt nur eine Handvoll Prefixe -- genug fuer die FT8-Funde oben.
            ruf = (args[0].strip().upper() if args else '')
            # Seit 2026-11-27 auch ein Locator: dann genau dieser Ort.
            # --alte-peilung: wie Longpath vor 2026-11-27 (kein 8. Feld).
            loc = _locator_lage(ruf)
            ziel = (loc + ('',)) if loc else next((v for k, v in PREFIX_LAGE if ruf.startswith(k)), None)
            if not ruf or ziel is None:
                self.sende_text(f'rotor_peilung_err:{ruf},unbekanntes prefix;')
            else:
                grad, km = _grosskreis(EIGENE_LAGE, ziel[:2])
                lang = (grad + 180) % 360
                # Drehbereich wie bei Martin: nur die Westhaelfte 180..360.
                frei = lambda g: 1 if g >= 180 else 0
                self.sende_text(f'rotor_peilung:{ruf},{grad:.1f},{km:.0f},{ziel[2]},'
                                f'{lang:.1f},{frei(grad)},{frei(lang)}'
                                + ('' if ALTE_PEILUNG else f',{"locator" if loc else "land"}')
                                + ';')
            print(f'  {self.addr[1]}: {zeile}')
        elif name == 'ping':
            # wie die Flex-Bruecke: sofort zurueck (Laufzeit in der Kopfzeile)
            self.sende_text(f"pong:{args[0] if args else ''};")
        elif name == 'spots':
            # Longpath filtert auf den sichtbaren Ausschnitt. Die Attrappe
            # ist dabei absichtlich NICHT gutmuetiger: was ausserhalb der
            # Spanne laege, kommt auch hier nicht mit. Eine Attrappe, die
            # mehr durchlaesst als das Original, verschiebt Fehler nach
            # hinten.
            spanne = self.spec_spanne or 48000
            halb = spanne // 2
            mitte = self.mitte_hz
            drin = [e for e in SPOT_VORRAT if abs(e[0]) <= halb]
            if FT8_TON is not None:
                # Wie die Flex-Bruecke: keine eigenen FT8-Funde von Longpath.
                drin = [e for e in drin if e[3] != 'LONGPATH']
            drin.sort(key=lambda e: e[0])
            for i, (versatz, ruf, mode, quelle, alter) in enumerate(drin):
                # Siebtes Feld seit 2026-12-04: die Farbe im Panadapter
                # (TciServer, wie drawSpotMarkers). POTA in seiner
                # Vorgabefarbe, S57CCC als „neues Land" (kBusyAmber), der
                # Rest Cyan -- Cluster/RBN haben keine eigene Farbe.
                farbe = ('#c2924f' if quelle == 'POTA'
                         else '#d4a23c' if ruf in ('S57CCC', 'JA1QRS') else '#00b4d8')
                # Felder 8/9 seit 2026-12-05: dB und Kommentar. Eigene Funde
                # wie Ft8Applet sie ablegt ("FT8  <Nachricht>", dB gemessen),
                # Cluster ohne Messung -> leeres dB-Feld.
                db, kom = FT8_NACHRICHT.get(ruf, ('', ''))
                self.sende_text(
                    f'spot_zeile:{i},{mitte + versatz},{ruf},{mode},'
                    f'{quelle},{alter}'
                    + ('' if ALTE_SPOTS else
                       f',{farbe},{db},{kom},'
                       f'{"Longpath" if quelle == "LONGPATH" else "OE1XYZ"},'
                       f'{1 if "OE5SOS" in kom.split() else 0},'
                       f'{FT8_DT.get(ruf, "")},'
                       f'{1 if ruf in FT8_NEUES_GRID else 0},{FT8_SENDETON},'
                       f'{FT8_LAND.get(ruf, "") if kom else ""}') + ';')
            print(f'  {self.addr[1]}: spots -> {len(drin)} von '
                  f'{len(SPOT_VORRAT)} (Spanne {spanne} Hz)')
            self.sende_text(f'spots_ok:{len(drin)};')
        elif name == 'log_worked':
            # Wie Longpath (2026-12-08): die worked-Zeile des Rotor/Log-
            # Panels in Einzelfeldern. Land aus PREFIX_LAGE, Band/Mode wie
            # log_dup fest 20m CW.
            ruf = (args[0].strip().upper() if args else '')
            land = next((v[2] for k, v in PREFIX_LAGE if ruf.startswith(k)), None)
            alle = VORRAT + EINGETRAGEN
            selbst = [e for e in alle if e[1] == ruf]
            vomLand = [e for e in alle if land and next((v[2] for k, v in PREFIX_LAGE if e[1].startswith(k)), None) == land]
            zuletzt = ''
            if selbst:
                d = selbst[-1][0][0]
                zuletzt = f'{d[:4]}-{d[4:6]}-{d[6:8]}'
            b = lambda x: '1' if x else '0'
            self.sende_text(f'log_worked_ist:{ruf},{b(land)},{b(not vomLand)},'
                            f'{b(not any(e[2] == "20m" for e in vomLand))},'
                            f'{b(not any(e[3] == "CW" for e in vomLand))},'
                            f'{len(selbst)},{zuletzt},{land or ""},'
                            f'{FLAGGEN.get(land, "")};')
        elif name == 'rotor_ziele':
            # Wie Longpath (Runde 151): zwei gelernte Ziele und Park.
            self.sende_text('rotor_ziele_ist:JA kurz,40,,,Pfeil,270,,,180;')
        elif name == 'log_dup':
            ruf = (args[0].strip().upper() if args else '')
            if not ruf or len(ruf) > 20:
                print(f'  {self.addr[1]}: log_dup ABGELEHNT ({ruf!r})')
                self.sende_text('log_dup_err:rufzeichen fehlt;')
            else:
                # Band und Betriebsart kommen beim echten Server aus der
                # aktiven Scheibe. Die Attrappe steht auf 20m CW.
                treffer = [e for e in (VORRAT + EINGETRAGEN) if e[1] == ruf]
                anzahl = len(treffer)
                letzter = treffer[-1] if treffer else None
                gleiches_band = any(e[2] == '20m' for e in treffer)
                dupe = any(e[2] == '20m' and e[3] == 'CW' for e in treffer)
                dat = letzter[0][0] if letzter else ''
                zei = letzter[0][1] if letzter else ''
                band = letzter[2] if letzter else ''
                mode = letzter[3] if letzter else ''
                print(f'  {self.addr[1]}: log_dup {ruf} -> {anzahl}× '
                      f'(Band {int(gleiches_band)}, Dupe {int(dupe)})')
                self.sende_text(
                    f'log_dup_ok:{ruf},{anzahl},{dat},{zei},{band},{mode},'
                    f'{int(gleiches_band)},{int(dupe)};')
        elif name in ('trx', 'tune'):
            # Sendesperre, wie der echte Server sie fuehrt (PR #189-Reihe).
            # Die Attrappe ist dabei absichtlich NICHT gutmuetiger: ohne
            # ausdrueckliche Freigabe wird abgelehnt, und zwar MIT Grund.
            #
            # Bis zum 2026-10-04 verwarf der Server solche Befehle stumm. Auf
            # einer Fernbedienung ist ein stummes Nein nicht von einem Defekt
            # zu unterscheiden -- der Bediener drueckt, nichts passiert,
            # nichts erklaert es. Genau dieser Fall muss sich hier pruefen
            # lassen, ohne dass irgendwo ein Watt entsteht.
            #
            # --sendenfrei schaltet die Freigabe ein; ohne das bleibt es
            # gesperrt, wie TciAllowRemoteTx ab Werk.
            will = len(args) >= 2 and args[1].strip().lower() == 'true'
            if will and not SENDEN_FREI:
                print(f'  {self.addr[1]}: {name} ABGELEHNT (nicht freigegeben)')
                self.sende_text('tx_err:nicht freigegeben;')
            else:
                nr = args[0].strip() if args else '0'
                print(f'  {self.addr[1]}: {name}:{nr},{"true" if will else "false"}')
                self.sende_text(f'{name}:{nr},{"true" if will else "false"};')
        elif name in ('rx_nr_enable', 'rx_nr_enable_ex'):
            # Wie Longpath: beide Formen zurueck, die Art als Platznummer
            # (0 NR1, 1 NR2 ...). Der einfache Befehl schaltet dort NR2 ein
            # (setRxNr mit Index 1) -- die Attrappe macht es genauso.
            if len(args) >= 2:
                an = args[1].strip().lower() == 'true'
                idx = args[2] if name == 'rx_nr_enable_ex' and len(args) >= 3 else '1'
                self.sende_text(f'rx_nr_enable:{args[0]},{"true" if an else "false"};')
                self.sende_text(f'rx_nr_enable_ex:{args[0]},{"true" if an else "false"},{idx if an else 0};')
            print(f'  {self.addr[1]}: {zeile}')
        elif name == 'agc_mode':
            if len(args) >= 2:
                m = args[1].strip().lower()
                m = {'med': 'normal', 'medium': 'normal', 'fixd': 'off', 'fixed': 'off'}.get(m, m)
                if m not in ('off', 'long', 'slow', 'fast', 'custom', 'normal'):
                    m = 'normal'
                self.sende_text(f'agc_mode:{args[0]},{m};')
            print(f'  {self.addr[1]}: {zeile}')
        elif name == 'tx_alc_enable':
            # Longpath-eigen (2026-11-26): ALC-Zeile zuschalten.
            self.alc_an = bool(args) and args[0].strip().lower() == 'true'
        elif name == 'iq_start':
            self.iq_an = True
            print(f'  {self.addr[1]}: IQ an')
        elif name == 'iq_stop':
            self.iq_an = False
        elif name == 'rx_sensors_enable':
            # Thetis-getreu: args[0] = true/false, args[1] optional das
            # Intervall in Millisekunden.
            self.rx_sensors_an = (args[0].strip().lower() == 'true') if args else False
            if len(args) >= 2:
                try: self.rx_sensors_ms = max(30, min(1000, int(args[1])))
                except ValueError: pass
        elif name == 'audio_start':
            self.audio_an = True
            # Bezug fuer --ft8: UTC-Sekunde, zu der tonphase 0 gehoert.
            self.ton_beginn = time.time() - self.tonphase
            print(f'  {self.addr[1]}: Ton an')
        elif name == 'audio_stop':
            self.audio_an = False
        elif name == 'spectrum_start':
            self.spec_an = True
            if len(args) >= 2 and args[1].isdigit():
                self.spec_punkte = max(64, min(1024, int(args[1])))
            if len(args) >= 3 and args[2].isdigit():
                self.spec_fps = max(1, min(30, int(args[2])))
            if len(args) >= 4 and args[3].isdigit():
                # Vierter Wert: gezeigte Bandbreite in Hertz, 0 = alles.
                # Longpath schneidet dafuer mittig aus den FFT-Bins; hier
                # wird das Bild einfach schmaler gerechnet. Fuer die
                # Bedienprobe ist das gleichwertig — und ohne das laesst
                # sich das Kneifen nicht ohne Funkgeraet ausprobieren.
                hz = int(args[3])
                self.spec_spanne = 0 if hz <= 0 else max(2000, min(IQ_RATE, hz))
            self.sende_text(
                f'spectrum_start:{args[0]},{self.spec_punkte},{self.spec_fps};')
            print(f'  {self.addr[1]}: Spektrum an, {self.spec_punkte} Punkte,'
                  f' {self.spec_fps} B/s')
        elif name == 'audio_samplerate':
            if args and args[0].isdigit():
                self.audio_rate = int(args[0])
                self.sende_text(f'audio_samplerate:{self.audio_rate};')
                print(f'  {self.addr[1]}: Tonrate {self.audio_rate}')
        elif name == 'audio_stream_channels':
            if args and args[0].isdigit():
                self.audio_kanaele = max(1, min(2, int(args[0])))
                self.sende_text(f'audio_stream_channels:{self.audio_kanaele};')
                print(f'  {self.addr[1]}: Tonkanaele {self.audio_kanaele}')
        elif name == 'audio_stream_sample_type':
            typen = {'int16': 0, 'int24': 1, 'int32': 2, 'float32': 3}
            if args and args[0].lower() in typen:
                self.audio_typ = typen[args[0].lower()]
                self.sende_text(f'audio_stream_sample_type:{args[0].lower()};')
                print(f'  {self.addr[1]}: Tontyp {args[0].lower()}')
        elif name == 'spectrum_stop':
            self.spec_an = False
            self.sende_text(f'spectrum_stop:{args[0]};')
        elif name == 'band':
            # Ein Bandstapel aus Pappe (2026-11-30): je Band die letzte
            # Stelle samt Betriebsart, wie Longpath ihn fuehrt. Ohne ihn
            # liesse sich am Telefon nicht sehen, ob die App zurueckkommt.
            trx = args[0] if args else '0'
            ziel = (args[1] if len(args) > 1 else '').lower().rstrip('m')
            if ziel not in PAPP_BAENDER:
                self.sende_text(f'band_err:{trx},unbekanntes band {ziel};')
                return
            hier = papp_band(STAND['hz'])
            if hier:
                PAPP_STAPEL[hier] = (STAND['hz'], STAND['mode'])
            hz, mode = PAPP_STAPEL.get(ziel, PAPP_BAENDER[ziel])
            STAND['hz'], STAND['mode'] = hz, mode
            self.mitte_hz = hz
            self.sende_text(f'band_ok:{trx},{ziel}m;')
            self.sende_text(f'vfo:{trx},0,{hz};')
            self.sende_text(f'modulation:{trx},{mode};')
            self.sende_text(f'dds:{trx},{hz};')
            self.sende_text(f'band_stapel:{trx},{ziel}m: {hz/1e6:.3f} {mode.upper()} · 1 of 1;')
            print(f'  {self.addr[1]}: band {ziel} -> {hz} {mode}')
        elif name in ('memory_list', 'memory_recall'):
            # Drei Speicherplaetze aus Pappe (2026-11-30), wie die Bruecke sie
            # von der Flex weiterreicht.
            if name == 'memory_list':
                for nr, hz, mode, nm in PAPP_SPEICHER:
                    self.sende_text(f'memory_zeile:{nr},{hz},{mode},{nm};')
                self.sende_text(f'memory_list_ok:{len(PAPP_SPEICHER)};')
            else:
                nr = args[1] if len(args) > 1 else ''
                treffer = [x for x in PAPP_SPEICHER if str(x[0]) == nr]
                if not treffer:
                    self.sende_text(f'memory_err:kein speicher {nr};')
                else:
                    _, hz, mode, _ = treffer[0]
                    STAND['hz'], STAND['mode'] = hz, mode
                    self.mitte_hz = hz
                    self.sende_text(f'vfo:0,0,{hz};')
                    self.sende_text(f'modulation:0,{mode};')
                    self.sende_text(f'dds:0,{hz};')
                    self.sende_text(f'memory_recall_ok:{nr};')
        elif name == 'mute':
            # Der Lautsprecher der Station (2026-11-30): Longpath legt
            # `mute:` auf den Hauptausgang am Mac. Gesetzt und abgefragt.
            if args and args[0].lower() in ('true', 'false'):
                STATION_STUMM[0] = args[0].lower() == 'true'
            self.sende_text(f'mute:{"true" if STATION_STUMM[0] else "false"};')
            print(f'  {self.addr[1]}: Station stumm = {STATION_STUMM[0]}')
        elif name in ('drive', 'tune_drive', 'vfo', 'modulation',
                      'rx_filter_band', 'trx', 'tune',
                      'rit_enable', 'xit_enable', 'rit_offset', 'xit_offset',
                      'rx_nb_enable', 'rx_anf_enable', 'sql_enable', 'sql_level',
                      'rx_apf_enable', 'rx_bin_enable', 'rx_balance', 'agc_gain', 'lock'):
            # Wie der echte Server: setzen und die Gegenmeldung schicken,
            # damit der Client seinen Zustand NUR vom Server bekommt.
            if len(args) >= 2:
                self.sende_text(f'{name}:{",".join(args)};')
            if name == 'modulation' and len(args) >= 2:
                STAND['mode'] = args[1].lower()
            # Beim Abstimmen wandert die Bildmitte mit, solange die neue
            # Frequenz nicht mehr ins alte Fenster passt. Die Attrappe macht
            # es sich einfach und zieht die Mitte immer nach: so pruefen
            # Abstimmstrich und Durchlassband wenigstens den Normalfall
            # (Mitte = abgestimmt). Das feinere Verhalten -- Mitte steht,
            # Strich wandert, bis der Rand kommt -- kann nur das echte
            # Geraet zeigen.
            if name == 'vfo' and len(args) >= 3:
                try:
                    trx = int(args[0]); kanal = int(args[1]); hz = int(args[2])
                    if kanal == 0:
                        STAND['hz'] = hz
                        self.mitte_hz = hz
                        self.sende_text(f'dds:{trx},{hz};')
                except ValueError:
                    pass
            print(f'  {self.addr[1]}: {zeile}')

    # ── Stroeme ───────────────────────────────────────────────────────────
    def run(self):
        if not self.handschlag():
            self.sock.close()
            return
        print(f'Client {self.addr[0]}:{self.addr[1]} verbunden')
        # --belegt: so weist die Flex-Bruecke ab, wenn Longpath am Mac die
        # Flex hat (flex_tci.py, `Belegt`): Grund als tx_err, kein Init-Burst,
        # nach 2 s zu. Die App verbindet danach immer wieder neu.
        if BELEGT:
            self.sende_text('tx_err:Flex ist am Mac in Benutzung;')
            time.sleep(2)
            self.sock.close()
            return
        for zeile in INIT_BURST:
            self.sende_text(zeile)
        if FT8_TON is not None:
            # Wie die Flex-Bruecke (2026-12-07): sie meldet das eigene
            # Rufzeichen, damit die App „an mich" selbst entscheiden kann.
            self.sende_text('mein_ruf:OE5SOS;')
        threading.Thread(target=self.lesen, daemon=True).start()

        # Traeger, die die Handfunke zeigen soll: Versatz in Hz von der Mitte,
        # Staerke, und ob sie dauernd da sind oder blinken.
        # Die Traeger stehen auf FESTEN Frequenzen, nicht relativ zur Mitte.
        # Nur so bewirkt das Abstimmen etwas Sichtbares: faehrt man auf einen
        # zu, wandert er ins Bild. Lagen sie relativ zur Mitte, stuende das
        # Bild still — und genau das war am echten Geraet die Beschwerde.
        traeger = [(-14000, 0.22, 0.0), (-6200, 0.09, 0.0), (-1500, 0.45, 0.0),
                   (3100, 0.13, 0.7), (8800, 0.30, 0.0), (15500, 0.06, 1.3)]
        # --still: ein Band ohne jede Station.
        #
        # Klingt nach einem nutzlosen Modus und ist doch der wichtigste. Am
        # 2026-10-03 hat der Betreiber aus einem laufenden, bunten Wasserfall
        # geschlossen, es komme HF an — gemessen waren 7 dB zwischen
        # Rauschboden und staerkstem Punkt, am Geraet hing keine Antenne. Seit
        # der Wasserfall auf dem GEMESSENEN Rauschboden sitzt, malt er auch
        # reines Rauschen bunt; der Hinweis "nur rauschen — antenne?" in der
        # Fusszeile faengt das ab. Ohne diesen Modus liesse er sich an der
        # Werkbank nicht pruefen, denn die Attrappe hat immer Traeger.
        if STILL:
            traeger = []
        t0 = time.time()
        smeter_zeit = 0.0

        while self.lauft:
            jetzt = time.time() - t0

            if self.iq_an:
                werte = []
                for i in range(IQ_BLOCK // 2):
                    t = self.phase + i / IQ_RATE
                    re = random.gauss(0, 0.012)
                    im = random.gauss(0, 0.012)
                    for hz, amp, blink in traeger:
                        a = amp
                        if blink:
                            # langsam kommen und gehen, damit der Wasserfall
                            # etwas zu erzaehlen hat
                            a *= max(0.0, math.sin(jetzt / blink) ** 2)
                        w = 2 * math.pi * hz * t
                        re += a * math.cos(w)
                        im += a * math.sin(w)
                    werte.append(re)
                    werte.append(im)
                self.phase += (IQ_BLOCK // 2) / IQ_RATE
                self.sende_binaer(stream_frame(0, IQ_RATE, 0, werte))

            if self.audio_an:
                # Gleiche Spieldauer wie vorher, aber in der ausgehandelten
                # Rate: bei 12 kHz sind das ein Viertel der Abtastungen.
                rahmen = max(1, int((AUDIO_BLOCK // 2) * self.audio_rate / AUDIO_RATE))
                werte = []
                for i in range(rahmen):
                    t = self.tonphase + i / self.audio_rate
                    # Ein ruhiger Zweiklang, damit man hoert, dass es laeuft,
                    # ohne dass es nach Alarm klingt.
                    if FT8_TON is not None and self.audio_rate == 12000:
                        k = int(((self.ton_beginn + t) % 15.0) * 12000)
                        v = FT8_TON[k] if k < len(FT8_TON) else 0.0
                    else:
                        v = 0.09 * math.sin(2 * math.pi * 620 * t) \
                          + 0.05 * math.sin(2 * math.pi * 930 * t) \
                          + random.gauss(0, 0.004)
                    for _ in range(self.audio_kanaele):
                        werte.append(v)
                self.tonphase += rahmen / self.audio_rate
                self.sende_binaer(stream_frame(0, self.audio_rate, 1, werte,
                                               self.audio_typ, self.audio_kanaele))

            if self.spec_an and (jetzt - self.spec_zeit) >= 1.0 / self.spec_fps:
                self.spec_zeit = jetzt
                p = self.spec_punkte
                spanne = self.spec_spanne or IQ_RATE
                werte = []
                for i in range(p):
                    hz = -spanne / 2 + spanne * i / (p - 1)
                    v = -128.0 + random.gauss(0, 1.5)   # Grundrauschen in dBm
                    for thz, amp, blink in traeger:
                        a = amp
                        if blink:
                            a *= max(0.0, math.sin(jetzt / blink) ** 2)
                        if a <= 0:
                            continue
                        d = hz - thz
                        # Traegerbreite rund 300 Hz, in dB ueber dem Rauschen
                        v += (20 * math.log10(a / 0.01 + 1)
                              * math.exp(-(d * d) / (2 * 300.0 ** 2)))
                    werte.append(v)
                self.sende_binaer(spectrum_frame(0, self.spec_fps, werte))

            # S-Meter — NUR nach ausdruecklicher Anmeldung, wie der echte
            # Server. Bis 2026-09-30 schickte die Attrappe sie ungefragt, und
            # genau daran bin ich haengengeblieben: der Signalbalken lief
            # gegen die Attrappe, blieb am echten Geraet aber leer, und ich
            # habe den Fehler eine Weile im Server gesucht statt im Client
            # (der `rx_sensors_enable:true` nie schickte).
            #
            # Eine Attrappe, die gutmuetiger ist als das Original, ist keine
            # Hilfe — sie verschiebt Fehler nach hinten, dorthin wo sie teurer
            # sind.
            # Sendezustand umschalten, wenn --sendet gesetzt ist. Der echte
            # Server meldet `trx:<rx>,<bool>` genauso, aus demselben Anlass
            # (eigenes MOX, Mikrofontaste am Geraet, CAT).
            if SENDET_ALLE > 0:
                soll = int(jetzt / SENDET_ALLE) % 2 == 1
                if soll != self.sendet:
                    self.sendet = soll
                    self.sende_text(f'trx:0,{"true" if soll else "false"};')
                    print(f'  trx:0,{"true" if soll else "false"} (--sendet)')
            # Wie der echte Server: tx_sensors nur WAEHREND des Sendens
            # (tx_sensors:<rx>,<micDbm>,<rmsW>,<peakW>,<swr>).
            if self.sendet and jetzt - getattr(self, 'tx_sens_zeit', 0) > 0.2:
                self.tx_sens_zeit = jetzt
                self.sende_text('tx_sensors:0,-30.0,12.5,12.5,%.1f;' % (1.3 + 0.2 * math.sin(jetzt)))
                if getattr(self, 'alc_an', False):
                    self.sende_text('tx_alc:0,%.1f;' % (-2.0 + 1.5 * math.sin(jetzt * 1.7)))

            # PA-Werte wie die Flex-Bruecke (pa_sensors:<volt>,<grad>;), einmal je Sekunde.
            if jetzt - getattr(self, 'pa_zeit', 0) > 1.0:
                self.pa_zeit = jetzt
                self.sende_text('pa_sensors:%.1f,%.1f;' % (13.8 + 0.1 * math.sin(jetzt / 7), 31.0 + math.sin(jetzt / 11)))
            if self.rx_sensors_an and jetzt - smeter_zeit > self.rx_sensors_ms / 1000.0:
                smeter_zeit = jetzt
                dbm = -83 + 9 * math.sin(jetzt / 2.2) + random.gauss(0, 1.2)
                self.sende_text(f'rx_sensors:0,{dbm:.1f};')

            time.sleep((IQ_BLOCK // 2) / IQ_RATE)

        print(f'Client {self.addr[1]} weg')
        if self in VERBINDUNGEN:
            VERBINDUNGEN.remove(self)
        self.sock.close()


def main():
    threading.Thread(target=_rotor_nachziehen, daemon=True).start()
    # Ab Werk nur auf dem eigenen Rechner. Mit `--alle` (oder HOST=0.0.0.0)
    # auch aus dem LAN erreichbar — das braucht man, sobald man die Handfunke
    # von einem echten Telefon aus prueft.
    #
    # Und zwar aus einem Grund, der nicht auf der Hand liegt: eine Seite, die
    # von einer LAN-Adresse geladen wurde, darf KEINE Verbindung nach
    # 127.0.0.1 aufbauen. Der Browser wertet das als Zugriff von einem
    # oeffentlicheren auf ein privateres Netz und blockt ihn (Private Network
    # Access). Am 2026-09-30 genau so gemessen: Seite auf
    # http://172.30.30.121:8767, WebSocket nach ws://127.0.0.1:50099 —
    # "WebSocket connection failed", ohne dass die Attrappe je etwas sah.
    # Das gilt fuer die Attrappe wie fuer Longpath selbst: beide muessen unter
    # der LAN-Adresse erreichbar sein, nicht unter localhost.
    host = os.environ.get('HOST') or (
        '0.0.0.0' if '--alle' in sys.argv else '127.0.0.1')

    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((host, PORT))
    srv.listen(4)
    print(f'TCI-Attrappe lauscht auf {host}:{PORT}'
          + ('  [--still: Band ohne Stationen]' if STILL else ''))
    try:
        while True:
            sock, addr = srv.accept()
            v = Verbindung(sock, addr)
            VERBINDUNGEN.append(v)
            v.start()
    except KeyboardInterrupt:
        pass
    finally:
        srv.close()


if __name__ == '__main__':
    main()
