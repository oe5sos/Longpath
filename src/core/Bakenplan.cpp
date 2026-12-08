// =================================================================
// src/core/Bakenplan.cpp  (Longpath)
// =================================================================
//
// Longpath-original. Quellen und Begruendung: Bakenplan.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/Bakenplan.h"

#include <QList>

namespace Longpath::Bakenplan {

namespace {

// Morsezeichen nach ITU-R M.1677: nur was in Rufzeichen vorkommt.
const char* morse(QChar c)
{
    switch (c.toUpper().unicode()) {
    case 'A': return ".-";
    case 'B': return "-...";
    case 'C': return "-.-.";
    case 'D': return "-..";
    case 'E': return ".";
    case 'F': return "..-.";
    case 'G': return "--.";
    case 'H': return "....";
    case 'I': return "..";
    case 'J': return ".---";
    case 'K': return "-.-";
    case 'L': return ".-..";
    case 'M': return "--";
    case 'N': return "-.";
    case 'O': return "---";
    case 'P': return ".--.";
    case 'Q': return "--.-";
    case 'R': return ".-.";
    case 'S': return "...";
    case 'T': return "-";
    case 'U': return "..-";
    case 'V': return "...-";
    case 'W': return ".--";
    case 'X': return "-..-";
    case 'Y': return "-.--";
    case 'Z': return "--..";
    case '0': return "-----";
    case '1': return ".----";
    case '2': return "..---";
    case '3': return "...--";
    case '4': return "....-";
    case '5': return ".....";
    case '6': return "-....";
    case '7': return "--...";
    case '8': return "---..";
    case '9': return "----.";
    default:  return "";
    }
}

// Ende des Rufzeichens in Millisekunden ab Slotbeginn.
int rufzeichenEndeMs(const QString& call)
{
    const QVector<Taste> elemente = rufzeichenElemente(call);
    return elemente.isEmpty() ? 0 : elemente.last().bisMs;
}

} // namespace

QString bandName(int band)
{
    static const std::array<const char*, kBaender> namen{
        "20m", "17m", "15m", "12m", "10m"};
    if (band < 0 || band >= kBaender) { return QString(); }
    return QString::fromLatin1(namen[static_cast<size_t>(band)]);
}

double strichWatt(int strich)
{
    static constexpr std::array<double, kStriche> watt{100.0, 10.0, 1.0, 0.1};
    if (strich < 0 || strich >= kStriche) { return 0.0; }
    return watt[static_cast<size_t>(strich)];
}

const std::array<Bake, kBaken>& baken()
{
    // Reihenfolge = Spalte „slot" auf beaconlocations.html.
    static const std::array<Bake, kBaken> liste{{
        {"4U1UN",  "United Nations", "New York City",  "FN30as"},
        {"VE8AT",  "Canada",         "Inuvik, NT",     "CP38gh"},
        {"W6WX",   "United States",  "Mt. Umunhum",    "CM97bd"},
        {"KH6RS",  "Hawaii",         "Maui",           "BL10ts"},
        {"ZL6B",   "New Zealand",    "Masterton",      "RE78tw"},
        {"VK6RBP", "Australia",      "Rolystone",      "OF87av"},
        {"JA2IGY", "Japan",          "Mt. Asama",      "PM84jk"},
        {"RR9O",   "Russia",         "Novosibirsk",    "NO14kx"},
        {"VR2B",   "Hong Kong",      "Hong Kong",      "OL72bg"},
        {"4S7B",   "Sri Lanka",      "Colombo",        "MJ96wv"},
        {"ZS6DN",  "South Africa",   "Pretoria",       "KG33xi"},
        {"5Z4B",   "Kenya",          "Kimathi",        "KI88kv"},
        {"4X6TU",  "Israel",         "Tel Aviv",       "KM72jb"},
        {"OH2B",   "Finland",        "Lohja",          "KP20eh"},
        {"CS3B",   "Madeira",        "São Jorge", "IM12jt"},
        {"LU4AA",  "Argentina",      "Buenos Aires",   "GF05tj"},
        {"OA4B",   "Peru",           "Lima",           "FH17mw"},
        {"YV5B",   "Venezuela",      "Caracas",        "FK60nd"},
    }};
    return liste;
}

int indexVon(const QString& call)
{
    const auto& liste = baken();
    for (int i = 0; i < kBaken; ++i) {
        if (call.compare(QLatin1String(liste[static_cast<size_t>(i)].call),
                         Qt::CaseInsensitive) == 0) {
            return i;
        }
    }
    return -1;
}

int slotImZyklus(qint64 utcMs)
{
    qint64 imZyklus = utcMs % kZyklusMs;
    if (imZyklus < 0) { imZyklus += kZyklusMs; }
    return static_cast<int>(imZyklus / kSlotMs);
}

qint64 slotBeginnMs(qint64 utcMs)
{
    qint64 rest = utcMs % kSlotMs;
    if (rest < 0) { rest += kSlotMs; }
    return utcMs - rest;
}

qint64 zyklusBeginnMs(qint64 utcMs)
{
    qint64 rest = utcMs % kZyklusMs;
    if (rest < 0) { rest += kZyklusMs; }
    return utcMs - rest;
}

int bakeImSlot(int slot, int band)
{
    // Eine Bake steigt je 10 s ein Band hoeher; auf Band b hoert man in
    // Platz s also die Bake, die b Plaetze frueher auf 14,100 war.
    return ((slot - band) % kBaken + kBaken) % kBaken;
}

int slotDerBake(int bake, int band)
{
    return ((bake + band) % kBaken + kBaken) % kBaken;
}

QVector<Taste> rufzeichenElemente(const QString& call)
{
    QVector<Taste> aus;
    int t = 0;
    bool erstesZeichen = true;
    for (const QChar c : call) {
        const char* zeichen = morse(c);
        if (*zeichen == '\0') { continue; }
        if (!erstesZeichen) { t += 3 * kPunktMs; }   // Buchstabenabstand
        erstesZeichen = false;
        for (const char* p = zeichen; *p != '\0'; ++p) {
            if (p != zeichen) { t += kPunktMs; }     // im Zeichen
            const int dauer = (*p == '-' ? 3 : 1) * kPunktMs;
            aus.append(Taste{t, t + dauer});
            t += dauer;
        }
    }
    return aus;
}

std::array<Taste, kStriche> striche(const QString& call)
{
    std::array<Taste, kStriche> aus{};
    int t = rufzeichenEndeMs(call) + 7 * kPunktMs;   // Wortabstand
    for (int k = 0; k < kStriche; ++k) {
        aus[static_cast<size_t>(k)] = Taste{t, t + kStrichMs};
        t += kStrichMs + 3 * kPunktMs;               // Buchstabenabstand
    }
    return aus;
}

QHash<QString, Betrieb> parseStatus(const QByteArray& csv)
{
    QHash<QString, Betrieb> aus;
    const QList<QByteArray> zeilen = csv.split('\n');
    for (const QByteArray& roh : zeilen) {
        const QList<QByteArray> teile = roh.trimmed().split(',');
        if (teile.size() < 2) { continue; }
        const QString call = QString::fromLatin1(teile.at(0)).trimmed().toUpper();
        if (indexVon(call) < 0) { continue; }
        Betrieb b;
        b.aus = teile.at(1).trimmed().toUpper() == "OFF";
        if (teile.size() > 2) { b.fussnote = teile.at(2).trimmed().toInt(); }
        aus.insert(call, b);
    }
    return aus;
}

} // namespace Longpath::Bakenplan
