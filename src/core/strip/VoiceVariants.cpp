// =================================================================
// src/core/strip/VoiceVariants.cpp  (Longpath)
// =================================================================
//
// Longpath-original. Begruendung in VoiceVariants.h.
// =================================================================

#include "core/strip/VoiceVariants.h"

#include "core/strip/StripChain.h"

#include <algorithm>
#include <vector>

namespace Longpath::VoiceVariants {

namespace {

bool bassSchwer(const VoiceAnalysis& a)
{
    // Dieselbe Schwelle wie der Befund „Bass-heavy" in VoiceAnalyzer.
    return a.bandDb[2] > -4.0 || a.bandDb[3] > -2.0;
}
bool zischt(const VoiceAnalysis& a) { return a.sibilanceDb > -6.0; }
bool rauscht(const VoiceAnalysis& a)
{
    return a.speechDbFs - a.noiseFloorDbFs < 30.0;
}

// Ein Band ANHAENGEN. War der Entzerrer aus, zaehlen seine alten
// Baender nicht -- sonst schaltet die Variante nebenbei eine Kurve
// ein, die der Betreiber gerade nicht hoert.
void bandDazu(ClientEq& eq, ClientEq::FilterType art, float hz, float db,
              float q)
{
    if (!eq.isEnabled()) {
        eq.setActiveBandCount(0);
        eq.setMasterGain(1.0f);
        eq.setEnabled(true);
    }
    const int n = eq.activeBandCount();
    if (n >= ClientEq::kMaxBands) { return; }
    ClientEq::BandParams p;
    p.type    = art;
    p.freqHz  = hz;
    p.gainDb  = db;
    p.q       = q;
    p.enabled = true;
    eq.setBand(n, p);
    eq.setActiveBandCount(n + 1);
}

QStringList aenderungen(Kind kind, const VoiceAnalysis& a,
                        const StripChain& c)
{
    QStringList out;
    switch (kind) {
    case Kind::Louder:
        if (!c.inputAuto()) {
            out << QStringLiteral("Input level: automatic");
        }
        if (!c.limiter().isEnabled()) {
            out << QStringLiteral("Limiter on");
        } else if (c.limiter().outputTrimDb() < -0.5f) {
            out << QStringLiteral("Limiter trim back to 0 dB");
        }
        break;
    case Kind::Clearer:
        if (c.reverb().isEnabled()) {
            out << QStringLiteral("Reverb off");
        }
        if (bassSchwer(a)) {
            out << QStringLiteral("Less bass below 250 Hz");
            out << QStringLiteral("More presence around 2.4 kHz");
        }
        break;
    case Kind::Calmer:
        if (rauscht(a) && !c.nr().isEnabled() && c.nr().isUsable()) {
            out << QStringLiteral("Noise reduction on");
        }
        if (zischt(a)) {
            out << (c.deEss().isEnabled()
                        ? QStringLiteral("De-esser a little stronger")
                        : QStringLiteral("De-esser on"));
        }
        break;
    }
    return out;
}

} // namespace

QVector<Variant> propose(const VoiceAnalysis& a, const StripChain& own)
{
    QVector<Variant> out;
    // Ein paar uebersteuerte Proben sperren hier nichts: es wird nichts
    // aus dem Spektrum hergeleitet, nur zwischen „ja" und „nein"
    // entschieden.
    if (!a.valid) { return out; }

    const struct { Kind kind; const char* name; } alle[] = {
        { Kind::Louder,  "Louder" },
        { Kind::Clearer, "Clearer" },
        { Kind::Calmer,  "Calmer" },
    };
    for (const auto& e : alle) {
        const QStringList was = aenderungen(e.kind, a, own);
        if (was.isEmpty()) { continue; }
        out.push_back({ e.kind, QString::fromLatin1(e.name), was });
    }
    return out;
}

void apply(Kind kind, const VoiceAnalysis& a, StripChain& c)
{
    switch (kind) {
    case Kind::Louder:
        c.setInputAuto(true);
        if (!c.limiter().isEnabled()) {
            c.limiter().setCeilingDb(-1.0f);
            c.limiter().setOutputTrimDb(0.0f);
            c.limiter().setEnabled(true);
        } else if (c.limiter().outputTrimDb() < -0.5f) {
            c.limiter().setOutputTrimDb(0.0f);
        }
        break;
    case Kind::Clearer:
        c.reverb().setEnabled(false);
        if (bassSchwer(a)) {
            bandDazu(c.eq(), ClientEq::FilterType::LowShelf, 250.0f, -4.0f,
                     0.707f);
            bandDazu(c.eq(), ClientEq::FilterType::Peak, 2400.0f, 3.0f, 0.9f);
        }
        break;
    case Kind::Calmer:
        if (rauscht(a) && !c.nr().isEnabled() && c.nr().isUsable()) {
            c.nr().setAmount(0.5f);
            c.nr().setEnabled(true);
        }
        if (zischt(a)) {
            ClientDeEss& d = c.deEss();
            if (d.isEnabled()) {
                d.setAmountDb(std::max(-24.0f, d.amountDb() - 3.0f));
            } else {
                d.setFrequencyHz(float(a.sibilanceHz));
                d.setThresholdDb(-30.0f);
                d.setAmountDb(-6.0f);
                d.setEnabled(true);
            }
        }
        break;
    }
}

void render(StripChain& chain, float* samples, int frames)
{
    if (samples == nullptr || frames <= 0) { return; }
    constexpr int kBlock = 480;
    const auto durch = [&chain, frames, kBlock](float* p) {
        for (int i = 0; i < frames; i += kBlock) {
            chain.processMono(p + i, std::min(kBlock, frames - i));
        }
    };
    std::vector<float> vorlauf(samples, samples + frames);
    durch(vorlauf.data());
    durch(samples);
}

} // namespace Longpath::VoiceVariants
