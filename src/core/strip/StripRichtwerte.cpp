// =================================================================
// src/core/strip/StripRichtwerte.cpp  (Longpath)
// =================================================================
//
// Longpath-original. Begruendung in StripRichtwerte.h.
// =================================================================

#include "core/strip/StripRichtwerte.h"

#include <cmath>

namespace Longpath::StripRichtwerte {

namespace {

QString zahl(float v, const char* einheit, int stellen = 0)
{
    return QStringLiteral("%1 %2").arg(double(v), 0, 'f', stellen)
        .arg(QString::fromUtf8(einheit));
}
QString bereich(float von, float bis, const char* einheit)
{
    return QStringLiteral("%1 … %2 %3").arg(double(von), 0, 'f', 0)
        .arg(double(bis), 0, 'f', 0).arg(QString::fromUtf8(einheit));
}

// Eine Zeile aus Wert und Bereich. `wenig`/`viel` sagen, was zu tun
// ist, wenn der Wert darunter bzw. darueber liegt.
void dazu(QVector<Zeile>& out, const char* name, float wert, float von,
          float bis, const char* einheit, const char* wenig,
          const char* viel, int stellen = 0)
{
    Zeile z;
    z.name = QString::fromUtf8(name);
    z.ist  = zahl(wert, einheit, stellen);
    z.soll = bereich(von, bis, einheit);
    // Eine halbe Einheit Luft, damit -12,2 nicht „zu wenig" heisst.
    if (wert < von - 0.5f) {
        z.urteil = Urteil::ZuWenig;
        z.tat = QString::fromUtf8(wenig);
    } else if (wert > bis + 0.5f) {
        z.urteil = Urteil::ZuViel;
        z.tat = QString::fromUtf8(viel);
    }
    out.push_back(z);
}

} // namespace

QVector<Zeile> eingang(const Messung& m)
{
    QVector<Zeile> out;
    if (m.stimmeDbFs <= -119.0f) { return out; }
    dazu(out, "Voice peaks at the chain input", m.stimmeDbFs, -16.0f, -8.0f,
         "dBFS",
         "Set the input to automatic on the Strip tab, or raise the gain.",
         "Lower the input gain, or set it to automatic.");
    return out;
}

QVector<Zeile> pruefe(const StripChain& c, StripChain::Stage s,
                      const Messung& m)
{
    using Stage = StripChain::Stage;
    QVector<Zeile> out;
    if (!c.stageEnabled(s)) { return out; }
    const bool gemessen = m.wegDb >= 0.0f;

    switch (s) {
    case Stage::Denoise:
        dazu(out, "Amount", c.nr().amount() * 100.0f, 20.0f, 60.0f, "%",
             "Turn Amount up if room noise is audible.",
             "Turn Amount down — the voice sounds hollow.");
        break;
    case Stage::Gate: {
        const float stimme =
            m.stimmeDbFs > -119.0f ? m.stimmeDbFs : -12.0f;
        dazu(out, "Threshold", c.gate().thresholdDb(), stimme - 40.0f,
             stimme - 28.0f, "dB",
             "Turn Threshold right, or the room stays audible.",
             "Turn Threshold left — the gate cuts into your words.");
        dazu(out, "Depth", -c.gate().floorDb(), 6.0f, 15.0f, "dB",
             "Deeper, if you still hear the room in pauses.",
             "Less deep — the pauses sound switched off.");
        if (gemessen) {
            dazu(out, "Cut while you speak", m.wegDb, 0.0f, 2.0f, "dB", "",
                 "Turn Threshold left until this stays near 0.");
        }
        break;
    }
    case Stage::Eq: {
        const int n = c.eq().activeBandCount();
        for (int i = 0; i < n; ++i) {
            const ClientEq::BandParams p = c.eq().band(i);
            if (!p.enabled) { continue; }
            if (p.type == ClientEq::FilterType::HighPass
                || p.type == ClientEq::FilterType::LowPass) { continue; }
            if (std::abs(p.gainDb) <= 6.0f) { continue; }
            Zeile z;
            z.name = QStringLiteral("Band %1 Hz")
                         .arg(double(p.freqHz), 0, 'f', 0);
            z.ist  = zahl(p.gainDb, "dB", 1);
            z.soll = bereich(-6.0f, 6.0f, "dB");
            z.urteil = p.gainDb > 0.0f ? Urteil::ZuViel : Urteil::ZuWenig;
            z.tat = QStringLiteral(
                "Drag this band nearer the middle line.");
            out.push_back(z);
        }
        if (out.isEmpty()) {
            Zeile z;
            z.name = QStringLiteral("All bands");
            z.ist  = QStringLiteral("±6 dB");
            z.soll = QStringLiteral("±6 dB");
            out.push_back(z);
        }
        break;
    }
    case Stage::DeEss:
        dazu(out, "Frequency", c.deEss().frequencyHz(), 4500.0f, 8000.0f, "Hz",
             "Higher — this is still the voice, not the S.",
             "Lower — the S sits below this.");
        dazu(out, "Amount", -c.deEss().amountDb(), 4.0f, 9.0f, "dB",
             "A little more, if S sounds stay sharp.",
             "Less — otherwise you lisp.");
        if (gemessen) {
            dazu(out, "Cut on your S", m.wegDb, 2.0f, 8.0f, "dB",
                 "Turn Threshold left so it catches the S.",
                 "Turn Threshold right — it works all the time.");
        }
        break;
    case Stage::Comp:
        dazu(out, "Ratio", c.comp().ratio(), 2.0f, 5.0f, ":1",
             "Higher ratio for more even loudness.",
             "Lower ratio — the voice sounds squashed.", 1);
        dazu(out, "Make-up", c.comp().makeupDb(), 0.0f, 9.0f, "dB", "",
             "Less make-up — it drives the stages behind.", 1);
        if (gemessen) {
            dazu(out, "Cut while you speak", m.wegDb, 3.0f, 9.0f, "dB",
                 "Turn Threshold left (lower).",
                 "Turn Threshold right (higher).");
        }
        break;
    case Stage::Tube:
        dazu(out, "Drive", c.tube().driveDb(), 0.0f, 6.0f, "dB", "",
             "Less Drive — this distorts.", 1);
        break;
    case Stage::Pudu:
        dazu(out, "Bass mix (Poo)", c.pudu().pooMix() * 100.0f, 0.0f, 40.0f,
             "%", "", "Less — bass eats transmit power.");
        dazu(out, "Treble mix (Doo)", c.pudu().dooMix() * 100.0f, 0.0f, 35.0f,
             "%", "", "Less — it gets sharp.");
        break;
    case Stage::Reverb: {
        Zeile z;
        z.name = QStringLiteral("Reverb");
        z.ist  = QStringLiteral("on");
        z.soll = QStringLiteral("off");
        z.urteil = Urteil::ZuViel;
        z.tat = QStringLiteral(
            "Switch it off for SSB — it costs intelligibility.");
        out.push_back(z);
        break;
    }
    case Stage::Clip:
        dazu(out, "Drive", c.clipper().driveDb(), 0.0f, 5.0f, "dB", "",
             "Less Drive — this distorts and splatters.", 1);
        break;
    case Stage::Limiter:
        dazu(out, "Ceiling", c.limiter().ceilingDb(), -3.0f, -1.0f, "dB",
             "Higher — you are giving away power.",
             "Lower — leave the transmitter a little room.", 1);
        dazu(out, "Output trim", c.limiter().outputTrimDb(), -1.0f, 0.0f, "dB",
             "Back to 0 dB — every dB here is lost on the air.",
             "Back to 0 dB.", 1);
        if (gemessen) {
            dazu(out, "Cut while you speak", m.wegDb, 0.0f, 4.0f, "dB", "",
                 "Less make-up or input gain — the limiter does too much.");
        }
        break;
    case Stage::Count:
        break;
    }
    return out;
}

} // namespace Longpath::StripRichtwerte
