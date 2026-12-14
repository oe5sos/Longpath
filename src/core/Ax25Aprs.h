// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - Ax25Aprs: AX.25-UI-Rahmen und APRS-Nachrichten lesen
// (und, nur fuer den Pruefstand, bauen).
//
// Longpath-eigen nach den oeffentlichen Beschreibungen (AX.25 v2.2,
// APRS Protocol Reference 1.0.1). Kein fremder Quelltext.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace Longpath {

struct Ax25Frame {
    QString source;          ///< „OE5SOS-9"
    QString dest;
    QStringList digis;       ///< mit „*" an der zuletzt benutzten
    quint8  control{0};
    quint8  pid{0};
    QByteArray info;
    bool valid{false};
};

struct AprsInfo {
    enum class Type { Unknown, Position, MicE, Message, Status, Object, Weather };
    Type type{Type::Unknown};
    bool hasPosition{false};
    double lat{0.0};         ///< Grad, Nord positiv
    double lon{0.0};         ///< Grad, Ost positiv
    int    speedKnots{-1};
    int    course{-1};
    QChar  symbolTable;
    QChar  symbolCode;
    QString text;            ///< Kommentar / Nachrichtentext / Status
    QString addressee;       ///< bei Nachrichten
    QString messageNo;
};

class Ax25Aprs {
public:
    /// Ein Rahmen ohne FCS, wie er aus dem HDLC-Teil kommt.
    static Ax25Frame parseFrame(const QByteArray& raw);
    static AprsInfo  parseAprs(const Ax25Frame& f);
    static QString   pathText(const Ax25Frame& f);

    /// CRC-16/X.25 (Polynom 0x8408 gespiegelt, Anfang 0xFFFF, am Ende invertiert).
    static quint16 crc16(const QByteArray& daten);

    /// Nur fuer den Pruefstand: ein UI-Rahmen samt FCS.
    static QByteArray buildFrame(const QString& source, const QString& dest,
                                 const QStringList& digis, const QByteArray& info);
};

} // namespace Longpath
