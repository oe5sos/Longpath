// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - Ax25Aprs. Siehe Ax25Aprs.h.

#include "core/Ax25Aprs.h"

#include <cmath>

namespace Longpath {
namespace {

QString adresse(const QByteArray& a, int off, bool* letzte, bool* benutzt)
{
    QString call;
    for (int i = 0; i < 6; ++i) {
        const char c = char(quint8(a[off + i]) >> 1);
        if (c != ' ') { call += QLatin1Char(c); }
    }
    const quint8 ssid = quint8(a[off + 6]);
    const int n = (ssid >> 1) & 0x0F;
    if (n != 0) { call += QStringLiteral("-%1").arg(n); }
    if (letzte) { *letzte = (ssid & 1) != 0; }
    if (benutzt) { *benutzt = (ssid & 0x80) != 0; }
    return call;
}

QByteArray adresseBauen(const QString& call, bool letzte)
{
    QString name = call;
    int ssid = 0;
    const int dash = call.indexOf(QLatin1Char('-'));
    if (dash >= 0) { name = call.left(dash); ssid = call.mid(dash + 1).toInt(); }
    QByteArray a;
    for (int i = 0; i < 6; ++i) {
        const char c = i < name.size() ? char(name[i].toLatin1()) : ' ';
        a.append(char(c << 1));
    }
    a.append(char(0x60 | ((ssid & 0x0F) << 1) | (letzte ? 1 : 0)));
    return a;
}

// Ziffern aus einem festen Feld; -1, wenn etwas anderes drinsteht.
bool zahl(const QByteArray& s, int pos, int n, int* aus)
{
    if (pos < 0 || pos + n > s.size()) { return false; }
    int v = 0;
    for (int i = 0; i < n; ++i) {
        const char c = s[pos + i];
        if (c < '0' || c > '9') { return false; }
        v = v * 10 + (c - '0');
    }
    *aus = v;
    return true;
}

// DDMM.mmN  (8 Zeichen)
bool breite(const QByteArray& s, int pos, double* grad)
{
    int dd, mm, hh;
    if (!zahl(s, pos, 2, &dd) || !zahl(s, pos + 2, 2, &mm)
        || s.mid(pos + 4, 1) != "." || !zahl(s, pos + 5, 2, &hh)) { return false; }
    const char h = pos + 7 < s.size() ? s[pos + 7] : 0;
    if (h != 'N' && h != 'S') { return false; }
    double g = dd + (mm + hh / 100.0) / 60.0;
    if (h == 'S') { g = -g; }
    *grad = g;
    return true;
}

// DDDMM.mmE  (9 Zeichen)
bool laenge(const QByteArray& s, int pos, double* grad)
{
    int ddd, mm, hh;
    if (!zahl(s, pos, 3, &ddd) || !zahl(s, pos + 3, 2, &mm)
        || s.mid(pos + 5, 1) != "." || !zahl(s, pos + 6, 2, &hh)) { return false; }
    const char h = pos + 8 < s.size() ? s[pos + 8] : 0;
    if (h != 'E' && h != 'W') { return false; }
    double g = ddd + (mm + hh / 100.0) / 60.0;
    if (h == 'W') { g = -g; }
    *grad = g;
    return true;
}

int base91(const QByteArray& s, int pos, int n)
{
    int v = 0;
    for (int i = 0; i < n; ++i) { v = v * 91 + (quint8(s[pos + i]) - 33); }
    return v;
}

// Mic-E: Breite aus dem Zielfeld, alles andere aus dem Informationsfeld.
bool micE(const Ax25Frame& f, AprsInfo* out)
{
    const QString& d = f.dest;
    if (d.size() < 6 || f.info.size() < 9) { return false; }
    int ziff[6];
    bool flag[6];
    for (int i = 0; i < 6; ++i) {
        const QChar c = d[i];
        if (c >= QLatin1Char('0') && c <= QLatin1Char('9')) {
            ziff[i] = c.unicode() - '0'; flag[i] = false;
        } else if (c >= QLatin1Char('A') && c <= QLatin1Char('J')) {
            ziff[i] = c.unicode() - 'A'; flag[i] = false;     // Nachrichtenbits
        } else if (c >= QLatin1Char('P') && c <= QLatin1Char('Y')) {
            ziff[i] = c.unicode() - 'P'; flag[i] = true;
        } else if (c == QLatin1Char('K') || c == QLatin1Char('L')) {
            ziff[i] = 0; flag[i] = (c == QLatin1Char('L') ? false : false);
        } else if (c == QLatin1Char('Z')) {
            ziff[i] = 0; flag[i] = true;
        } else { return false; }
    }
    double lat = (ziff[0] * 10 + ziff[1]) + (ziff[2] * 10 + ziff[3] + (ziff[4] * 10 + ziff[5]) / 100.0) / 60.0;
    if (!flag[3]) { lat = -lat; }                      // Zeichen 4: Nord
    const bool offset100 = flag[4];                    // Zeichen 5: +100 Grad
    const bool west = flag[5];                         // Zeichen 6: West

    const QByteArray& i = f.info;
    int deg = quint8(i[1]) - 28;
    if (offset100) { deg += 100; }
    if (deg >= 190) { deg -= 190; } else if (deg >= 180) { deg -= 80; }
    int min = quint8(i[2]) - 28;
    if (min >= 60) { min -= 60; }
    const int hund = quint8(i[3]) - 28;
    double lon = deg + (min + hund / 100.0) / 60.0;
    if (west) { lon = -lon; }

    int sp = (quint8(i[4]) - 28) * 10 + (quint8(i[5]) - 28) / 10;
    int cse = ((quint8(i[5]) - 28) % 10) * 100 + (quint8(i[6]) - 28);
    if (sp >= 800) { sp -= 800; }
    if (cse >= 400) { cse -= 400; }

    out->type = AprsInfo::Type::MicE;
    out->hasPosition = true;
    out->lat = lat;
    out->lon = lon;
    out->speedKnots = sp;
    out->course = cse;
    out->symbolCode = QChar(i[7]);
    out->symbolTable = QChar(i[8]);
    out->text = QString::fromLatin1(i.mid(9)).trimmed();
    return true;
}

} // namespace

quint16 Ax25Aprs::crc16(const QByteArray& daten)
{
    quint16 crc = 0xFFFF;
    for (char b : daten) {
        crc ^= quint8(b);
        for (int k = 0; k < 8; ++k) {
            crc = (crc & 1) ? quint16((crc >> 1) ^ 0x8408) : quint16(crc >> 1);
        }
    }
    return quint16(~crc);
}

QByteArray Ax25Aprs::buildFrame(const QString& source, const QString& dest,
                                const QStringList& digis, const QByteArray& info)
{
    QByteArray f = adresseBauen(dest, false);
    f += adresseBauen(source, digis.isEmpty());
    for (int i = 0; i < digis.size(); ++i) {
        f += adresseBauen(digis[i], i == digis.size() - 1);
    }
    f.append(char(0x03));
    f.append(char(0xF0));
    f += info;
    const quint16 c = crc16(f);
    f.append(char(c & 0xFF));
    f.append(char(c >> 8));
    return f;
}

Ax25Frame Ax25Aprs::parseFrame(const QByteArray& raw)
{
    Ax25Frame f;
    // Mindestens Ziel + Absender + Steuerbyte + Kennung.
    if (raw.size() < 16) { return f; }
    int off = 0;
    bool letzte = false, benutzt = false;
    f.dest = adresse(raw, 0, &letzte, &benutzt);
    off = 7;
    if (letzte) { return f; }
    f.source = adresse(raw, off, &letzte, &benutzt);
    off += 7;
    int n = 0;
    while (!letzte) {
        if (off + 7 > raw.size() || ++n > 8) { return Ax25Frame(); }
        QString d = adresse(raw, off, &letzte, &benutzt);
        if (benutzt) { d += QLatin1Char('*'); }
        f.digis << d;
        off += 7;
    }
    if (off + 2 > raw.size()) { return Ax25Frame(); }
    f.control = quint8(raw[off]);
    f.pid = quint8(raw[off + 1]);
    f.info = raw.mid(off + 2);
    f.valid = (f.control & 0xEF) == 0x03;       // UI-Rahmen
    return f;
}

QString Ax25Aprs::pathText(const Ax25Frame& f)
{
    return f.digis.join(QLatin1Char(','));
}

AprsInfo Ax25Aprs::parseAprs(const Ax25Frame& f)
{
    AprsInfo r;
    const QByteArray& s = f.info;
    if (s.isEmpty()) { return r; }
    const char dti = s[0];

    if (dti == '`' || dti == '\'') {
        if (micE(f, &r)) { return r; }
        return r;
    }

    if (dti == '!' || dti == '=' || dti == '/' || dti == '@') {
        int p = 1;
        if (dti == '/' || dti == '@') { p += 7; }          // Zeitstempel
        r.type = AprsInfo::Type::Position;
        if (p < s.size() && s[p] >= '0' && s[p] <= '9') {  // unkomprimiert
            double la, lo;
            if (breite(s, p, &la) && p + 18 <= s.size()
                && laenge(s, p + 9, &lo)) {
                r.hasPosition = true; r.lat = la; r.lon = lo;
                r.symbolTable = QChar(s[p + 8]);
                r.symbolCode = QChar(s[p + 18]);
                r.text = QString::fromLatin1(s.mid(p + 19)).trimmed();
            }
        } else if (p + 13 <= s.size()) {                    // komprimiert
            r.symbolTable = QChar(s[p]);
            r.symbolCode = QChar(s[p + 9]);
            r.lat = 90.0 - base91(s, p + 1, 4) / 380926.0;
            r.lon = -180.0 + base91(s, p + 5, 4) / 190463.0;
            r.hasPosition = true;
            r.text = QString::fromLatin1(s.mid(p + 13)).trimmed();
        }
        return r;
    }

    if (dti == ':') {
        r.type = AprsInfo::Type::Message;
        if (s.size() >= 11 && s[10] == ':') {
            r.addressee = QString::fromLatin1(s.mid(1, 9)).trimmed();
            QString t = QString::fromLatin1(s.mid(11));
            const int br = t.lastIndexOf(QLatin1Char('{'));
            if (br >= 0) { r.messageNo = t.mid(br + 1); t = t.left(br); }
            r.text = t;
        } else {
            r.text = QString::fromLatin1(s.mid(1));
        }
        return r;
    }

    if (dti == '>') {
        r.type = AprsInfo::Type::Status;
        r.text = QString::fromLatin1(s.mid(1));
        return r;
    }

    if (dti == ';') {
        r.type = AprsInfo::Type::Object;
        r.text = QString::fromLatin1(s.mid(1, 9)).trimmed();
        return r;
    }

    if (dti == '_') {
        r.type = AprsInfo::Type::Weather;
        r.text = QString::fromLatin1(s.mid(1));
        return r;
    }
    return r;
}

} // namespace Longpath
