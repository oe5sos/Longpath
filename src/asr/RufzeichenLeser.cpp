// SPDX-License-Identifier: GPL-3.0-or-later
//
// =================================================================
// src/asr/RufzeichenLeser.cpp  (Longpath)
// =================================================================
//
// Ported from SparkGap (https://github.com/hotairfred/SparkGap), GPL-3.0:
//   voice/voice_spot.py at 561e1373e (2026-11-14).
// Herkunft, Umfang und Abweichungen: siehe RufzeichenLeser.h und
// docs/attribution/SPARKGAP-PROVENANCE.md.
//
// Die Kommentare an den Tabellen und Regeln sind die des Originals
// (englisch), damit sich die Stelle dort wiederfinden laesst.
//
// Modification history (Longpath):
//   2026-12-02 — Portiert von Martin Fischer, KI-gestuetzt ueber
//                Anthropic Claude.
// =================================================================

#include "asr/RufzeichenLeser.h"

#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <optional>

namespace Longpath {
namespace RufzeichenLeser {

namespace {

// From SparkGap voice/voice_spot.py:15-34 [@561e1373e]
const QHash<QString, QString>& nato()
{
    static const QHash<QString, QString> t{
        {"alpha", "A"}, {"alfa", "A"}, {"bravo", "B"}, {"charlie", "C"}, {"delta", "D"},
        {"echo", "E"}, {"foxtrot", "F"}, {"golf", "G"}, {"hotel", "H"}, {"india", "I"},
        {"juliet", "J"}, {"juliett", "J"}, {"kilo", "K"}, {"lima", "L"}, {"mike", "M"},
        {"november", "N"}, {"oscar", "O"}, {"papa", "P"}, {"quebec", "Q"}, {"romeo", "R"},
        {"sierra", "S"}, {"tango", "T"}, {"uniform", "U"}, {"victor", "V"},
        {"whiskey", "W"}, {"whisky", "W"}, {"xray", "X"}, {"yankee", "Y"}, {"zulu", "Z"},
    };
    return t;
}

// Alternates hams use on the air; only trusted inside a run that already looks like a call.
const QHash<QString, QString>& alt()
{
    static const QHash<QString, QString> t{
        {"america", "A"}, {"amsterdam", "A"}, {"boston", "B"}, {"baltimore", "B"},
        {"brazil", "B"}, {"canada", "C"}, {"chile", "C"}, {"denmark", "D"},
        {"england", "E"}, {"florida", "F"}, {"france", "F"}, {"germany", "G"},
        {"guatemala", "G"}, {"honolulu", "H"}, {"honduras", "H"}, {"italy", "I"},
        {"japan", "J"}, {"kilowatt", "K"}, {"kentucky", "K"}, {"london", "L"},
        {"lima", "L"}, {"mexico", "M"}, {"norway", "N"}, {"nicaragua", "N"},
        {"ontario", "O"}, {"portugal", "P"}, {"peru", "P"}, {"queen", "Q"},
        {"quebec", "Q"}, {"radio", "R"}, {"santiago", "S"}, {"sugar", "S"},
        {"spain", "S"}, {"texas", "T"}, {"tokyo", "T"}, {"united", "U"},
        {"uruguay", "U"}, {"victoria", "V"}, {"venezuela", "V"}, {"washington", "W"},
        {"yokohama", "Y"}, {"zanzibar", "Z"},
    };
    return t;
}

const QHash<QString, QString>& digits()
{
    static const QHash<QString, QString> t{
        {"zero", "0"}, {"oh", "0"}, {"one", "1"}, {"two", "2"}, {"three", "3"},
        {"four", "4"}, {"five", "5"}, {"six", "6"}, {"seven", "7"}, {"eight", "8"},
        {"nine", "9"}, {"niner", "9"},
    };
    return t;
}

const QRegularExpression& callRe()
{
    static const QRegularExpression re(QStringLiteral(
        "^(?:[A-Z]{1,2}|[0-9][A-Z]|[A-Z][0-9])[0-9]{1,2}[A-Z]{1,4}$"));
    return re;
}

bool in(const QSet<QString>& menge, const QString& w) { return menge.contains(w); }

const QSet<QString> kCqWords{"cq", "cqcq"};
const QSet<QString> kRunnerAfter{"qrz", "cq", "contest"};   // plus the pairs "calling cq", "standing by" below
const QSet<QString> kCallerBefore{"copy", "copied", "thank", "thanks", "you", "your",
                                  "you're", "youre", "roger", "worked", "got"};
const QSet<QString> kCallerAfter{"you're", "youre", "your", "you", "five", "fifty",
                                 "59", "57", "58", "report", "thanks"};
const QSet<QString> kSuffixWords{"portable", "stroke", "slash"};
// Words that may sit between a CQ and the call: "CQ POTA", "CQ DX", "CQ contest", "CQ Parks on the air",
// "CQ 20 meters", "CQ Bigfoot", "calling CQ". Phonetics are never qualifiers.
const QSet<QString> kCqQualifiers{
    "pota", "sota", "wwff", "dx", "contest", "test", "parks", "park", "on", "the", "air",
    "calling", "cq", "from", "meters", "meter", "twenty", "forty", "fifteen", "ten", "eighty",
    "20", "40", "15", "10", "80", "17", "12", "bigfoot", "qso", "party", "field", "day", "and",
    "north", "south", "america", "europe", "asia", "japan", "only", "stateside", "any", "station"};
const QSet<QString> kBandZahlen{"20", "40", "15", "10", "80", "17", "12"};

// "Kilo Foxtrot for India": Whisper spells "four" as "for" between phonetics (Fred 10-21: OK)
const QSet<QString> kForFour{"for"};
// "Whiskey Fox 8 Zulu": many say Fox for Foxtrot (Fred 10-22: try it). F only right after a phonetic
// or a digit inside a call, never on its own.
const QHash<QString, QString> kShortPhonetics{{"fox", "F"}};
// Short words that may follow a call; any other 2-3 letter stub right after one ("KF4I, CE" for
// "K F 4 I zee E") means the call went on and was misheard: the copy is dropped, not repaired.
const QSet<QString> kStubOk{
    "is", "in", "on", "at", "to", "of", "it", "me", "my", "we", "he", "so", "go", "do", "no",
    "ok", "or", "an", "as", "be", "by", "up", "us", "oh", "hi", "am", "and", "the", "for", "you",
    "are", "cq", "de", "qrz", "qsl", "qrp", "dx", "pa", "qso", "ssb", "net", "now", "out", "yes",
    "see", "all", "one", "two", "six", "ten", "can", "get", "got", "has", "had", "his", "her",
    "its", "not", "but", "how", "who", "why", "did", "way", "new", "old", "big", "our", "off",
    "any", "too", "say", "hey", "yep", "nah", "mhz", "khz", "kw", "qth", "sri", "tnx", "tu",
    "ur", "gm", "ge", "ga", "om", "yl", "xyl", "pota", "sota", "iota", "ah", "uh", "um", "hm",
    "mm", "eh", "over", "from", "here", "this", "that", "with", "also", "just"};
// "Papa 40 Whiskey", "Papa Forty Whiskey" (P40W, 10-24): Whisper writes a call's digit pair as one number.
// Read as two digits only between call letters, so reports and serials ("599", "number 40") stay out.
const QHash<QString, QString> kTens{
    {"twenty", "20"}, {"thirty", "30"}, {"forty", "40"}, {"fourty", "40"}, {"fifty", "50"},
    {"sixty", "60"}, {"seventy", "70"}, {"eighty", "80"}, {"ninety", "90"}};

enum class Art { Nato, Alt, Digit, Raw };

struct Einheit {
    QString zeichen;
    Art     art{Art::Raw};
};
using Opt = std::optional<Einheit>;

bool nurBuchstaben(const QString& w)
{
    if (w.isEmpty()) { return false; }
    return std::all_of(w.cbegin(), w.cend(),
                       [](QChar c) { return c >= QLatin1Char('a') && c <= QLatin1Char('z'); });
}

// A token's contribution to a call: (chars, kind) or None. kind: nato/alt/digit/raw.
// From SparkGap voice/voice_spot.py:85-99 [@561e1373e]
Opt unit(const QString& tok)
{
    static const QRegularExpression eineZiffer(QStringLiteral("^[0-9]$"));
    static const QRegularExpression einBuchstabe(QStringLiteral("^[a-z]$"));
    static const QRegularExpression roh(QStringLiteral("^[a-z0-9]{3,7}$"));
    static const QRegularExpression hatZiffer(QStringLiteral("[0-9]"));

    if (auto it = nato().constFind(tok); it != nato().constEnd()) {
        return Einheit{it.value(), Art::Nato};
    }
    if (auto it = digits().constFind(tok); it != digits().constEnd()) {
        return Einheit{it.value(), Art::Digit};
    }
    if (auto it = alt().constFind(tok); it != alt().constEnd()) {
        return Einheit{it.value(), Art::Alt};
    }
    if (eineZiffer.match(tok).hasMatch()) {
        return Einheit{tok, Art::Digit};
    }
    if (einBuchstabe.match(tok).hasMatch()) {
        return Einheit{tok.toUpper(), Art::Raw};
    }
    if (roh.match(tok).hasMatch() && hatZiffer.match(tok).hasMatch()) {
        return Einheit{tok.toUpper(), Art::Raw};
    }
    return std::nullopt;
}

// True when a CQ comes before token a with only qualifier words between (at most 6).
// From SparkGap voice/voice_spot.py:52-62 [@561e1373e]
bool afterCq(const QStringList& toks, int a)
{
    int k = a - 1;
    while (k >= 0 && a - k <= 7) {
        if (in(kCqWords, toks[k])) {
            return true;
        }
        const Opt u = unit(toks[k]);
        if (!in(kCqQualifiers, toks[k])
            || (u && u->art != Art::Alt && !in(kBandZahlen, toks[k]))) {
            return false;
        }
        --k;
    }
    return false;
}

// From SparkGap voice/voice_spot.py:49,65-66 [@561e1373e]
bool selfId(const QStringList& toks, int a)
{
    static const QVector<QStringList> kSelfId{
        {"this", "is"}, {"here", "is"}, {"i'm"}, {"i", "am"}, {"de"}, {"from"}};
    for (const QStringList& p : kSelfId) {
        const int von = std::max(0, a - static_cast<int>(p.size()));
        if (toks.mid(von, a - von) == p) {
            return true;
        }
    }
    return false;
}

// 'fox' for Foxtrot: the start of a phonetic but not the word, so the call may go on.
bool natoFragment(const QString& w)
{
    if (w.size() < 3 || nato().contains(w)) { return false; }
    for (auto it = nato().constBegin(); it != nato().constEnd(); ++it) {
        if (it.key().startsWith(w)) { return true; }
    }
    return false;
}

bool stub(const QString& w)
{
    return nurBuchstaben(w) && w.size() >= 2 && w.size() <= 3 && !in(kStubOk, w);
}

bool istBuchstabe(const Opt& v)
{
    return v && (v->art == Art::Nato || v->art == Art::Alt || v->art == Art::Raw)
           && std::all_of(v->zeichen.cbegin(), v->zeichen.cend(),
                          [](QChar c) { return c.isLetter(); });
}

// unit() of each token; "for" is 4 between two phonetic words; a digit pair (40, forty) between
// call letters is two digits.
// From SparkGap voice/voice_spot.py:125-146 [@561e1373e]
QVector<Opt> units(const QStringList& toks)
{
    static const QRegularExpression zweiZiffern(QStringLiteral("^[0-9]{2}$"));
    const int n = static_cast<int>(toks.size());
    QVector<Opt> u;
    u.reserve(n);
    for (const QString& t : toks) { u.append(unit(t)); }

    for (int k = 1; k < n - 1; ++k) {
        const QString paar = zweiZiffern.match(toks[k]).hasMatch() ? toks[k]
                                                                   : kTens.value(toks[k]);
        if (!paar.isEmpty() && !u[k] && istBuchstabe(u[k - 1]) && istBuchstabe(u[k + 1])) {
            u[k] = Einheit{paar, Art::Digit};
        }
    }
    for (int k = 1; k < n; ++k) {
        if (kShortPhonetics.contains(toks[k]) && !u[k] && u[k - 1]
            && (u[k - 1]->art == Art::Nato || u[k - 1]->art == Art::Digit)) {
            u[k] = Einheit{kShortPhonetics.value(toks[k]), Art::Nato};
        }
    }
    for (int k = 1; k < n - 1; ++k) {
        if (in(kForFour, toks[k]) && u[k - 1] && u[k + 1]
            && u[k - 1]->art == Art::Nato && u[k + 1]->art == Art::Nato) {
            u[k] = Einheit{QStringLiteral("4"), Art::Digit};
        }
    }
    for (int k = 1; k < n - 1; ++k) {
        // "CQ Japan, Kilo One ...", "CQ North America, ...": a qualifier, not the call's first letter. Only right
        // after CQ (or North/South) and before a letter: "CQ contest, Japan 62 Kilo" is J62K, "Papa Japan" is PJ.
        const bool nachCq = in(kCqWords, toks[k - 1]) || toks[k - 1] == QLatin1String("north")
                            || toks[k - 1] == QLatin1String("south");
        if (u[k] && u[k]->art == Art::Alt && in(kCqQualifiers, toks[k]) && nachCq
            && u[k + 1] && (u[k + 1]->art == Art::Nato || u[k + 1]->art == Art::Alt)) {
            u[k] = std::nullopt;
        }
    }
    return u;
}

// From SparkGap voice/voice_spot.py:317-319 [@561e1373e]
const QRegularExpression& usCall()
{
    // a US prefix: must then be an issued call
    static const QRegularExpression re(QStringLiteral("^(?:[KNW][A-Z]?|A[A-L])[0-9]"));
    return re;
}
const QRegularExpression& longCall()
{
    // longer than a 2x3 (Fred 10-21: rare, special events)
    static const QRegularExpression re(QStringLiteral("[0-9][A-Z]{4,}$"));
    return re;
}

}  // namespace

// From SparkGap voice/voice_spot.py:74-82 [@561e1373e]
QStringList tokens(const QString& text)
{
    static const QRegularExpression cq(QStringLiteral("\\bc\\s*q\\b"));
    static const QRegularExpression qrz(QStringLiteral("\\bq\\s*r\\s*z\\b"));
    // "CQ20, CQ20, November 2 ..." (11-12, RX888 20 m): Whisper writes CQ and the band as one word, and the
    // call borrowed its 0 (0N2AIC for N2AIC). Split it so the band is a qualifier, as "CQ 20" already is.
    static const QRegularExpression cqBand(QStringLiteral("\\bcq(dx|\\d{1,3})\\b"));
    static const QRegularExpression fremd(QStringLiteral("[^a-z0-9/' ]+"));

    QString t = text.toLower();
    t.replace(QLatin1String("x-ray"), QLatin1String("xray"));
    t.replace(QLatin1String("x ray"), QLatin1String("xray"));
    t.replace(QLatin1String("seek you"), QLatin1String("cq"));
    t.replace(cq, QStringLiteral("cq"));
    t.replace(qrz, QStringLiteral("qrz"));
    t.replace(cqBand, QStringLiteral("cq \\1"));
    t.replace(fremd, QStringLiteral(" "));
    return t.split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

// [(call, first token index, last index)] for each call-shaped run of phonetic/digit tokens.
// From SparkGap voice/voice_spot.py:153-222 [@561e1373e]
QVector<Fund> callsIn(const QStringList& toks)
{
    QVector<Fund> out;
    const int n = static_cast<int>(toks.size());
    const QVector<Opt> u = units(toks);
    int i = 0;
    while (i < n) {
        if (!u[i]) {
            ++i;
            continue;
        }
        int j = i;
        while (j < n && u[j]) { ++j; }
        const int end = j;                                // where the next run search starts
        if (j - i > 1 && j < n && stub(toks[j]) && u[j - 1]->art == Art::Raw) {
            --j;                                          // "..., KF4I, CE": leave the cut-off letters out
        }
        QString chars;
        QVector<int> owner;                               // char -> token index
        for (int k = i; k < j; ++k) {
            chars += u[k]->zeichen;
            for (int z = 0; z < u[k]->zeichen.size(); ++z) { owner.append(k); }
        }
        const bool anchored =
            (i >= 2 && toks[i - 2] == QLatin1String("this") && toks[i - 1] == QLatin1String("is"))
            || (i >= 1 && (in(kCqWords, toks[i - 1]) || toks[i - 1] == QLatin1String("de")));

        const int len = static_cast<int>(chars.size());
        auto ok = [&](int x, int y) {
            if (!callRe().match(chars.mid(x, y - x)).hasMatch()) { return false; }
            if (anchored) { return true; }
            for (int z = x; z < y; ++z) {
                const Art a = u[owner[z]]->art;
                if (a == Art::Nato || a == Art::Raw) { return true; }
            }
            return false;
        };

        // (score, [(start, end)]) for chars[x:]: cover the most with calls, repeats score extra.
        struct Bestes {
            int score{0};
            QVector<QPair<int, int>> stuecke;
        };
        QVector<Bestes> memo(len + 1);
        for (int x = len - 1; x >= 0; --x) {
            Bestes res = memo[x + 1];                     // skip a character
            for (int y = x + 3; y <= std::min(len, x + 7); ++y) {
                if (!ok(x, y)) { continue; }
                const Bestes& tail = memo[y];
                int score = (y - x) - 1 + tail.score;
                if (!tail.stuecke.isEmpty()) {            // "AA3B AA3B", or "AA3B AA3K" misheard
                    const int nx = tail.stuecke.first().first;
                    const int ny = tail.stuecke.first().second;
                    if (ny - nx == y - x
                        && chars.mid(nx, ny - nx - 1) == chars.mid(x, y - x - 1)) {
                        score += 2;
                    }
                }
                if (score > res.score) {
                    res.score = score;
                    res.stuecke = QVector<QPair<int, int>>{{x, y}} + tail.stuecke;
                }
            }
            memo[x] = res;
        }

        QStringList nxt = toks.mid(j, 2);
        if (!nxt.isEmpty() && in(kSuffixWords, nxt.first())) {   // "portable zero", "stroke 6": a suffix, not more call
            nxt = toks.mid(j + 2, 2);
        }
        bool interrupted = false;                         // "...Bravo Ocean X-ray", "...Hotel Fox Drive"
        for (const QString& w : nxt) {
            const Opt e = unit(w);
            if ((e && (e->art == Art::Nato || e->art == Art::Digit)) || natoFragment(w)) {
                interrupted = true;
            }
        }
        const bool stubCut = !nxt.isEmpty() && stub(nxt.first());   // "KF4I, CE": "zee" misheard, the call went on

        QString prev;
        if (!interrupted) {
            for (const auto& st : memo[0].stuecke) {
                const int x = st.first;
                const int y = st.second;
                QString call = chars.mid(x, y - x);
                const int last = owner[y - 1];
                if (stubCut && last == j - 1) {
                    continue;                             // only the call the stub follows
                }
                if (!prev.isEmpty() && prev.size() == call.size()
                    && prev.left(prev.size() - 1) == call.left(call.size() - 1)) {
                    call = prev;                          // a misheard repeat counts as the first copy
                }
                prev = call;
                if (last + 2 < n && in(kSuffixWords, toks[last + 1])
                    && digits().contains(toks[last + 2])) {
                    call += QLatin1Char('/') + digits().value(toks[last + 2]);
                }
                out.append(Fund{call, owner[x], last});
            }
        }
        i = end;
    }
    return out;
}

// in contest traffic mostly the runner asking a caller, 586 "again"s and 115 "your call"s in two hours):
// the next transmission is a caller saying his own call, so it is neither a runner copy nor an owner mention
// From SparkGap voice/voice_spot.py:383-387 [@561e1373e]
bool asksForCall(const QString& text)
{
    static const QRegularExpression re(
        QStringLiteral("\\b(your call|what'?s your call|call ?sign\\b.*\\?|say again|call again)\\b"
                       "|\\bagain\\W*$"),
        QRegularExpression::CaseInsensitiveOption);
    return re.match(text.trimmed()).hasMatch();
}

// From SparkGap voice/voice_spot.py:444-463 [@561e1373e]
QSet<QString> ladeScp(const QString& pfad)
{
    QSet<QString> calls;
    QFile f(pfad);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return calls;
    }
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QString zeile = in.readLine().trimmed();
        if (zeile.isEmpty() || zeile.startsWith(QLatin1Char('#'))
            || zeile.startsWith(QLatin1Char('!'))) {
            continue;
        }
        calls.insert(zeile.toUpper());
    }
    return calls;
}

void Mitschrift::reset()
{
    m_fenster.clear();
    m_gruppen.clear();
    m_gefragt = false;
}

// Clean runner copies a call needs: 3 for a call longer than a 2x3 (rare; a stutter like KC5SCKK makes them)
// and for a call in neither MASTER.SCP nor the FCC list (UNKNOWN_COPIES); 2 otherwise.
// From SparkGap voice/voice_spot.py:327-335 [@561e1373e] — ohne FCC-Liste (fcc is None): die Regel
// fuer 1x1-Rufzeichen entfaellt dort ebenso, und ein US-Rufzeichen ausserhalb der MASTER.SCP
// bleibt bei zwei Lesungen.
int Mitschrift::lesungenNoetig(const QString& base) const
{
    if (longCall().match(base).hasMatch()) {
        return 3;
    }
    if (kUnbekanntN > 2 && !m_bekannt.contains(base) && !usCall().match(base).hasMatch()) {
        return kUnbekanntN;   // not in MASTER.SCP or the FCC list: wait for the real call to show
    }
    return 2;
}

// From SparkGap voice/voice_spot.py:267-314 (runner_hits, STRICT) und :577-587 (das
// Zusammenzaehlen) [@561e1373e]. Longpath-eigen ist die Liste `gehoert`: das Original gibt
// nur die Rufer-Lesungen zurueck.
Mitschrift::Ergebnis Mitschrift::feed(double tSek, const QString& text, float zuversicht,
                                      double khz)
{
    Ergebnis erg;
    const QStringList toks = tokens(text);
    const bool nachFrage = m_gefragt;
    m_gefragt = asksForCall(text);

    // lp < MIN_LOGPROB: skip segments Whisper itself doubts. Longpaths Zuversicht ist
    // exp(avg_logprob) (RemoteAsrBackend.cpp), also zurueckgerechnet.
    const double lp = zuversicht > 0.0f ? std::log(static_cast<double>(zuversicht)) : -1e9;
    if (lp < kMinLogprob) {
        erg.verworfen = true;
        return erg;
    }

    const QVector<Fund> funde = callsIn(toks);

    if (nachFrage) {
        // The answer to a question is a caller. Das Original ueberspringt den Durchgang ganz;
        // hier steht das Rufzeichen als Anrufer in der Liste, gezaehlt wird es nicht.
        for (const Fund& f : funde) {
            const QString base = f.call.section(QLatin1Char('/'), 0, 0);
            erg.gehoert.append(Gehoert{f.call, false, true, m_bekannt.contains(base), 0});
        }
        return erg;
    }

    // window = the last ~30 s
    m_fenster.erase(std::remove_if(m_fenster.begin(), m_fenster.end(),
                                   [&](const QPair<double, QStringList>& e) {
                                       return tSek - e.first > kFensterS;
                                   }),
                    m_fenster.end());
    m_fenster.append({tSek, toks});
    bool recentCq = false;
    for (const auto& e : m_fenster) {
        for (const QString& w : e.second) {
            if (in(kCqWords, w) || w == QLatin1String("qrz")) { recentCq = true; }
        }
    }

    auto zaehle = [&](const QString& call) -> int {
        const QString base = call.section(QLatin1Char('/'), 0, 0);
        for (Gruppe& g : m_gruppen) {
            if (g.base == base && std::abs(g.khz - khz) <= kPoolKhz
                && tSek - g.zuletzt <= kPoolS) {
                ++g.n;
                g.zuletzt = tSek;
                if (!g.gemeldet && g.n >= 2 && g.n >= lesungenNoetig(base)) {
                    g.gemeldet = true;
                    erg.spots.append(g.call);
                }
                return g.n;
            }
        }
        m_gruppen.append(Gruppe{base, call, khz, tSek, 1, false});
        return 1;
    };

    QString prevCall;                                     // (call, last token) of the previous runner copy
    int prevLast = -2;
    for (const Fund& f : funde) {
        const QString base = f.call.section(QLatin1Char('/'), 0, 0);
        const bool bekannt = m_bekannt.contains(base);
        const int a = f.first;
        const int b = f.last;

        if (!prevCall.isEmpty() && prevCall == f.call && prevLast + 1 == a) {
            // "AA3B AA3B": the repeat counts, as in CW
            const int nn = zaehle(f.call);
            erg.gehoert.append(Gehoert{f.call, true, false, bekannt, nn});
            prevLast = b;
            continue;
        }
        const QStringList before = toks.mid(std::max(0, a - 3), a - std::max(0, a - 3));
        const QStringList after = toks.mid(b + 1, 3);
        bool givenReport = false;                         // "<call>, you're 59": being worked
        for (const QString& w : after.mid(0, 2)) {
            if (in(kCallerAfter, w)) { givenReport = true; }
        }
        bool caller = givenReport;
        for (const QString& w : before) {
            if (in(kCallerBefore, w)) { caller = true; }
        }
        if (a >= 1 && !givenReport
            && (in(kCqWords, toks[a - 1]) || toks[a - 1] == QLatin1String("contest")
                || toks[a - 1] == QLatin1String("qrz") || toks[a - 1] == QLatin1String("de"))) {
            caller = false;                               // "..., thanks. Contest, WF8Z": the runner signing
        }
        if (b + 1 < toks.size() && !givenReport
            && (toks[b + 1] == QLatin1String("contest") || toks[b + 1] == QLatin1String("qrz"))) {
            caller = false;                               // "Thanks, WF8Z, contest": signing, the thanks is to the caller
        }
        const bool thisIs = selfId(toks, a);
        bool paar = false;
        for (int k = 0; k + 1 < after.size(); ++k) {
            const QString p = after[k] + QLatin1Char(' ') + after[k + 1];
            if (p == QLatin1String("calling cq") || p == QLatin1String("standing by")) {
                paar = true;
            }
        }
        const bool contestNext =
            (a >= 1 && toks[a - 1] == QLatin1String("contest"))
            || (b + 1 < toks.size() && toks[b + 1] == QLatin1String("contest"));
        bool runnerAfter = false;
        for (const QString& w : after) {
            if (in(kRunnerAfter, w)) { runnerAfter = true; }
        }
        const bool nachCq = afterCq(toks, a);
        bool runner = (thisIs && recentCq) || runnerAfter || contestNext || nachCq || paar
                      || (a >= 1 && in(kCqWords, toks[a - 1]));
        // STRICT: a CQ in the last 30 s, or "contest WF8Z contest"
        runner = runner && (recentCq || contestNext || nachCq);

        if (givenReport) {
            erg.gehoert.append(Gehoert{f.call, false, true, bekannt, 0});
            continue;
        }
        if (runner && !(caller && !thisIs)) {
            const int nn = zaehle(f.call);
            erg.gehoert.append(Gehoert{f.call, true, false, bekannt, nn});
            prevCall = f.call;
            prevLast = b;
        } else {
            erg.gehoert.append(Gehoert{f.call, false, caller, bekannt, 0});
        }
    }
    return erg;
}

}  // namespace RufzeichenLeser
}  // namespace Longpath
