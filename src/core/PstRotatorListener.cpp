// no-port-check: NereusSDR-original, in Longpath uebernommen.
// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// src/core/PstRotatorListener.cpp  (Longpath)
// =================================================================
// Siehe PstRotatorListener.h.
//
// Modification history (NereusSDR):
//   2026-12-05  J.J. Boyd / KG4VCF  Created, with review fixes 2026-12-05/06.
//                                    AI-assisted via Anthropic Claude Code.
// Modification history (Longpath):
//   2026-12-13  Uebernommen aus NereusSDR @3dcb05b7d (PR #846) von Martin
//               Fischer (OE5SOS), KI-gestuetzt ueber Anthropic Claude:
//               parse(), Binden, Windows-UDP-Tabelle und Statuszeile wie
//               dort; Ausfuehren ueber RotorController (nur Azimut).
// =================================================================

#include "core/PstRotatorListener.h"

#include "core/AppSettings.h"
#include "core/RotorController.h"

#include <QHostAddress>
#include <QLocale>
#include <QLoggingCategory>
#include <QNetworkDatagram>
#include <QRegularExpression>
#include <QTime>
#include <QTimer>
#include <QUdpSocket>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <memory>

#ifdef Q_OS_WIN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include <vector>
#endif

Q_LOGGING_CATEGORY(lcPstRotator, "longpath.rotor.pst")

namespace Longpath {

namespace {

// A PstRotator command is a few dozen bytes; anything bigger is not one.
constexpr qint64 kMaxDatagramBytes = 1024;

// A reason that starts a sentence, lower-cased to follow a colon.
QString afterColon(const QString& reason)
{
    if (reason.size() >= 2 && reason.at(0).isUpper() && reason.at(1).isLower()) {
        return reason.at(0).toLower() + reason.mid(1);
    }
    return reason;
}

QString plainBindFailure(QAbstractSocket::SocketError error, const QString& qtText)
{
    switch (error) {
    case QAbstractSocket::SocketAccessError:
        return PstRotatorListener::tr("this computer did not allow it");
    case QAbstractSocket::SocketAddressNotAvailableError:
        return PstRotatorListener::tr("127.0.0.1 is not available on this computer");
    case QAbstractSocket::SocketResourceError:
        return PstRotatorListener::tr("this computer is out of network resources");
    default:
        break;
    }
    QString text = afterColon(qtText.trimmed());
    while (text.endsWith(QLatin1Char('.'))) {
        text.chop(1);
    }
    return text.isEmpty() ? PstRotatorListener::tr("the computer did not say why") : text;
}

#ifdef Q_OS_WIN
// Windows lets 127.0.0.1 bind over a program that holds the port on
// 0.0.0.0 (PstRotator does), and each would hear only some commands. The
// system's UDP table shows the holder first.
bool anotherProgramHoldsPort(quint16 port, quint32* ownerPid)
{
    ULONG size = 0;
    DWORD rc = ERROR_INSUFFICIENT_BUFFER;
    std::vector<unsigned char> buffer;
    for (int attempt = 0; attempt < 4 && rc == ERROR_INSUFFICIENT_BUFFER; ++attempt) {
        buffer.resize(size);
        rc = GetExtendedUdpTable(buffer.empty() ? nullptr : buffer.data(), &size, FALSE,
                                 AF_INET, UDP_TABLE_OWNER_PID, 0);
    }
    if (rc != NO_ERROR || buffer.empty()) {
        qCWarning(lcPstRotator) << "cannot read this computer's UDP table, error" << rc;
        return false;
    }
    const auto* table = reinterpret_cast<const MIB_UDPTABLE_OWNER_PID*>(buffer.data());
    const DWORD self = GetCurrentProcessId();
    constexpr quint32 kAnyAddress = 0x00000000u;       // 0.0.0.0
    constexpr quint32 kLoopbackAddress = 0x7F000001u;  // 127.0.0.1
    for (DWORD i = 0; i < table->dwNumEntries; ++i) {
        const MIB_UDPROW_OWNER_PID& row = table->table[i];
        const quint16 rowPort =
            qFromBigEndian<quint16>(static_cast<quint16>(row.dwLocalPort & 0xFFFFu));
        const quint32 rowAddress = qFromBigEndian<quint32>(static_cast<quint32>(row.dwLocalAddr));
        if (rowPort != port || row.dwOwningPid == self) {
            continue;
        }
        if (rowAddress == kAnyAddress || rowAddress == kLoopbackAddress) {
            if (ownerPid != nullptr) {
                *ownerPid = static_cast<quint32>(row.dwOwningPid);
            }
            return true;
        }
    }
    return false;
}
#endif

double wrapAzimuth(double deg)
{
    double az = std::fmod(deg, 360.0);
    if (az < 0.0) {
        az += 360.0;
    }
    if (az >= 360.0) {
        az = 0.0;
    }
    return az;
}

QString degreesText(double az)
{
    return QString::number(std::lround(az) % 360) + QChar(0x00B0);
}

} // namespace

PstRotatorListener::PstRotatorListener(std::function<RotorController*()> rotor,
                                       QObject* parent)
    : QObject(parent)
    , m_rotorFn(std::move(rotor))
{
    m_retryTimer = new QTimer(this);
    m_retryTimer->setInterval(kRetryIntervalMs);
    connect(m_retryTimer, &QTimer::timeout, this, &PstRotatorListener::retryBind);
}

PstRotatorListener::~PstRotatorListener()
{
    closeSocket();
}

void PstRotatorListener::loadSettings()
{
    AppSettings& s = AppSettings::instance();
    m_enabled = s.value(QLatin1String(kEnabledKey), QStringLiteral("False")).toString()
                == QLatin1String("True");
    const int p = s.value(QLatin1String(kPortKey), int(kDefaultPort)).toInt();
    m_port = quint16(std::clamp(p, kMinPort, kMaxPort));
    if (m_enabled) {
        bindSocket();
    } else {
        closeSocket();
        m_state = State::Off;
    }
    emit stateChanged();
}

void PstRotatorListener::setEnabled(bool on)
{
    AppSettings::instance().setValue(QLatin1String(kEnabledKey),
                                     on ? QStringLiteral("True") : QStringLiteral("False"));
    m_enabled = on;
    if (on) {
        bindSocket();
    } else {
        closeSocket();
        m_state = State::Off;
    }
    emit stateChanged();
}

void PstRotatorListener::setPort(quint16 port)
{
    const quint16 p = quint16(std::clamp(int(port), kMinPort, kMaxPort));
    AppSettings::instance().setValue(QLatin1String(kPortKey), int(p));
    if (p == m_port && (m_state == State::Listening || !m_enabled)) {
        return;
    }
    m_port = p;
    if (m_enabled) {
        bindSocket();
    }
    emit stateChanged();
}

void PstRotatorListener::setRetryIntervalForTesting(int ms)
{
    m_retryTimer->setInterval(ms);
}

void PstRotatorListener::closeSocket()
{
    m_retryTimer->stop();
    m_bindFailure.clear();
    if (m_socket != nullptr) {
        m_socket->close();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
}

void PstRotatorListener::bindSocket(bool quiet)
{
    closeSocket();
#ifdef Q_OS_WIN
    quint32 holder = 0;
    if (anotherProgramHoldsPort(m_port, &holder)) {
        if (!quiet) {
            qCWarning(lcPstRotator) << "cannot listen on 127.0.0.1 port" << m_port
                                    << ": process" << holder << "already holds it";
        }
        m_state = State::PortInUse;
        m_retryTimer->start();
        return;
    }
#endif
    auto socket = std::make_unique<QUdpSocket>();
    // DontShareAddress and no ReuseAddressHint: a port another program
    // (PstRotator itself, say) already holds must show as in use, not be
    // shared so that each program hears only some of the commands.
    if (!socket->bind(QHostAddress(QHostAddress::LocalHost), m_port,
                      QAbstractSocket::DontShareAddress)) {
        if (!quiet) {
            qCWarning(lcPstRotator) << "cannot listen on 127.0.0.1 port" << m_port << ":"
                                    << socket->errorString();
        }
        if (socket->error() != QAbstractSocket::AddressInUseError) {
            m_bindFailure = plainBindFailure(socket->error(), socket->errorString());
        }
        m_state = State::PortInUse;
        m_retryTimer->start();
        return;
    }
    socket->setParent(this);
    m_socket = socket.release();
    connect(m_socket, &QUdpSocket::readyRead, this, &PstRotatorListener::readPending);
    m_state = State::Listening;
    qCInfo(lcPstRotator) << "listening on 127.0.0.1 port" << m_port;
}

void PstRotatorListener::retryBind()
{
    if (!m_enabled || m_state == State::Listening) {
        m_retryTimer->stop();
        return;
    }
    bindSocket(true);
    if (m_state == State::Listening) {
        emit stateChanged();
    }
}

void PstRotatorListener::readPending()
{
    while (m_socket != nullptr && m_socket->hasPendingDatagrams()) {
        if (m_socket->pendingDatagramSize() > kMaxDatagramBytes) {
            m_socket->receiveDatagram(0);  // drop it
            continue;
        }
        const QNetworkDatagram datagram = m_socket->receiveDatagram();
        // Only programs on this computer are heard.
        if (!datagram.senderAddress().isLoopback()) {
            continue;
        }
        handleDatagram(datagram.data());
    }
}

bool PstRotatorListener::parse(const QByteArray& datagram, Command* out)
{
    QString text = QString::fromUtf8(datagram);
    // Some senders end a datagram with a NUL; it is not part of the command.
    while (text.endsWith(QChar(0))) {
        text.chop(1);
    }
    text = text.trimmed();
    static const QLatin1String kOpen("<PST>");
    static const QLatin1String kClose("</PST>");
    if (!text.startsWith(kOpen) || !text.endsWith(kClose)
        || text.size() < kOpen.size() + kClose.size()) {
        return false;
    }
    QString body = text.mid(kOpen.size(), text.size() - kOpen.size() - kClose.size());

    // One or more of the three tags, case-sensitive as sent, with nothing
    // else between them but white space.
    static const QRegularExpression kTag(
        QStringLiteral("^\\s*<(AZIMUTH|ELEVATION|STOP)>([^<]*)</\\1>\\s*"));
    Command cmd;
    bool any = false;
    while (!body.trimmed().isEmpty()) {
        const QRegularExpressionMatch m = kTag.match(body);
        if (!m.hasMatch()) {
            return false;
        }
        const QString tag = m.captured(1);
        const QString value = m.captured(2).trimmed();
        if (tag == QLatin1String("STOP")) {
            if (value != QLatin1String("1")) {
                return false;
            }
            cmd.stop = true;
        } else {
            bool ok = false;
            const double v = value.toDouble(&ok);
            if (!ok || !std::isfinite(v)) {
                return false;
            }
            if (tag == QLatin1String("AZIMUTH")) {
                cmd.azimuthDeg = wrapAzimuth(v);
            } else {
                if (v < 0.0) {
                    return false;
                }
                cmd.elevationDeg = v;
            }
        }
        any = true;
        body = body.mid(m.capturedLength(0));
    }
    if (!any) {
        return false;
    }
    if (out != nullptr) {
        *out = cmd;
    }
    return true;
}

void PstRotatorListener::handleDatagram(const QByteArray& datagram)
{
    Command cmd;
    if (!parse(datagram, &cmd)) {
        qCDebug(lcPstRotator) << "ignored a datagram that is not a PstRotator command,"
                              << datagram.size() << "bytes";
        return;
    }
    RotorController* rotor = m_rotorFn ? m_rotorFn() : nullptr;
    const bool dran = rotor != nullptr && rotor->isConnected();
    if (cmd.stop) {
        if (!dran) {
            record(Event::StopRefused, -1.0, tr("No rotor is connected."));
            return;
        }
        rotor->stop();
        record(Event::Stopped, -1.0, QString());
        return;
    }
    if (cmd.azimuthDeg < 0.0) {
        // Elevation alone: Longpath turns in azimuth only.
        qCDebug(lcPstRotator) << "elevation ignored: the rotor turns in azimuth only";
        return;
    }
    if (!dran) {
        record(Event::AimRefused, cmd.azimuthDeg, tr("No rotor is connected."));
        return;
    }
    if (!rotor->zielErlaubt(cmd.azimuthDeg)) {
        record(Event::AimRefused, cmd.azimuthDeg,
               tr("It is outside the allowed range."));
        return;
    }
    rotor->moveTo(cmd.azimuthDeg);
    record(Event::Aimed, cmd.azimuthDeg, QString());
}

void PstRotatorListener::record(Event event, double azimuthDeg, const QString& reason)
{
    m_lastEvent = event;
    m_lastAzimuthDeg = azimuthDeg;
    m_lastReason = reason;
    m_lastTime = QLocale().toString(QTime::currentTime(), QLocale::ShortFormat);
    qCInfo(lcPstRotator) << "other program:" << int(event) << azimuthDeg << reason;
    emit stateChanged();
}

bool PstRotatorListener::lastCommandRefused() const
{
    return m_lastEvent == Event::AimRefused || m_lastEvent == Event::StopRefused;
}

QString PstRotatorListener::statusText() const
{
    switch (m_state) {
    case State::Off:
        return tr("Off.");
    case State::PortInUse:
        if (!m_bindFailure.isEmpty()) {
            return tr("Could not listen on port %1: %2. Trying again every few seconds.")
                .arg(m_port)
                .arg(m_bindFailure);
        }
        return tr("Port %1 is already in use by another program, perhaps PstRotator. "
                  "Close that program or choose another port. Listening starts by itself "
                  "once the port is free.")
            .arg(m_port);
    case State::Listening:
        break;
    }
    QString text = tr("Listening on port %1.").arg(m_port);
    const QString heading = degreesText(m_lastAzimuthDeg);
    const QString why = m_lastReason.isEmpty() ? tr("the rotor did not say why.")
                                               : afterColon(m_lastReason);
    switch (m_lastEvent) {
    case Event::None:
        break;
    case Event::Aimed:
        text += QLatin1Char(' ')
            + tr("Last aim: %1 from another program at %2.").arg(heading, m_lastTime);
        break;
    case Event::Stopped:
        text += QLatin1Char(' ') + tr("Stopped by another program at %1.").arg(m_lastTime);
        break;
    case Event::AimRefused:
        text += QLatin1Char(' ')
            + tr("Last aim (%1 from another program) was not carried out: %2")
                  .arg(heading, why);
        break;
    case Event::StopRefused:
        text += QLatin1Char(' ')
            + tr("Last stop from another program was not carried out: %1").arg(why);
        break;
    }
    return text;
}

} // namespace Longpath
