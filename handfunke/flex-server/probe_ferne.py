#!/usr/bin/env python3
"""Der ganze Weg ohne Telefon: Geraet -> Vermittler -> Server-Station -> Flex.

Nur Empfang. Aufruf (mit der rendezvous-venv):
    probe_ferne.py <schluesseldatei> <stations-id>            Verbinden und messen
    probe_ferne.py <schluesseldatei> <stations-id> --schluessel
"""
import asyncio
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "fernzugriff"))
from geraet import Geraeteseite  # noqa: E402

DIENST = "wss://rv.longpath.at/"


async def haupt():
    g = Geraeteseite(DIENST, Path(sys.argv[1]), sys.argv[2], kann=["opus"])
    if "--schluessel" in sys.argv:
        print(g.schluessel_text, g.ident)
        return
    da = []
    g.beim_empfang = da.append
    try:
        await g.verbinde(frist=30)
        print("drin")
        await asyncio.sleep(6)
        # Dieselbe Folge wie die Handyseite (app.js).
        for c in ("rx_sensors_enable:true,200;", "audio_samplerate:12000;",
                  "audio_stream_channels:1;", "audio_stream_sample_type:mulaw8;",
                  "audio_start:0;", "spectrum_start:0,373,12,48000;"):
            g.sende(c)
        await asyncio.sleep(4)
        for titel, befehl in (("20 m", None), ("40 m", "vfo:0,0,7100000;")):
            if befehl:
                g.sende(befehl)
                await asyncio.sleep(2)
            da.clear()
            await asyncio.sleep(10)
            texte = [m for m in da if isinstance(m, str)]
            bin_ = [bytes(m) for m in da if not isinstance(m, str)]
            opus = [b for b in bin_ if b[:4] == b"LPO1"]
            rest = [b for b in bin_ if b[:4] != b"LPO1" and len(b) >= 64]
            bild = [b for b in rest if struct.unpack_from("<I", b, 24)[0] == 100]
            ton = [b for b in rest if struct.unpack_from("<I", b, 24)[0] == 1]
            typen = sorted({struct.unpack_from("<I", b, 8)[0] for b in ton})
            sek = sum(struct.unpack_from("<I", b, 20)[0] for b in ton) / 12000 + len(opus) * 0.02
            print(f"{titel}: Bild {len(bild) / 10:.1f}/s, Ton {sek:.1f} s von 10 "
                  f"(Opus-Bloecke {len(opus)}, Rahmen {len(ton)} Typ {typen}), "
                  f"{sum(map(len, bin_)) / 10240:.1f} kB/s")
            for k in ("rx_sensors", "vfo:0,0", "device"):
                z = [t for t in texte if t.startswith(k)]
                if z:
                    print("   ", z[-1])
        g.sende("vfo:0,0,14074000;")
        await asyncio.sleep(1)
    finally:
        await g.schliesse()


asyncio.run(haupt())
