#pragma once
// no-port-check: NereusSDR-original, in Longpath uebernommen. Other programs
// on this computer turn the rotor by sending PstRotator commands.

// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// src/core/PstRotatorListener.h  (Longpath)
// =================================================================
// NereusSDR-original; no upstream port. Rotor other-programs plan, Task 1.
// GridTracker, N1MM Logger+, Log4OM and other programs aim a beam by
// sending PstRotator's UDP commands, one datagram each:
//   <PST><AZIMUTH>273</AZIMUTH></PST>
//   <PST><ELEVATION>30</ELEVATION></PST>
//   <PST><STOP>1</STOP></PST>
// These are the command strings Thetis's rotator meter item sends to
// PstRotator (From Thetis MeterManager.cs:16429-16431 [v2.10.3.15]).
// No GridTracker code is used.
// With "Let other programs on this computer turn the rotor" on
// (Rotor/OtherProgramsEnabled, off by default), Longpath listens on
// 127.0.0.1 only, on Rotor/OtherProgramsPort (12000 by default,
// PstRotator's). A port another program already holds is shown, never
// shared (no ShareAddress, no ReuseAddressHint).
// Main thread only.
// =================================================================
// Modification history (NereusSDR):
//   2026-12-05  J.J. Boyd / KG4VCF  Created (rotor other-programs plan,
//                                    Task 1), with the review fixes of
//                                    2026-12-05/06 (Windows UDP table,
//                                    loopback only, retry every 5 s).
//                                    AI-assisted via Anthropic Claude Code.
// Modification history (Longpath):
//   2026-12-13  Uebernommen aus NereusSDR @3dcb05b7d (PR #846) von Martin
//               Fischer (OE5SOS), KI-gestuetzt ueber Anthropic Claude.
//               Longpath hat kein RotorCommandSink/RotorModel und keinen
//               entfernten Core: der Befehl geht an RadioModel::rotor()
//               (den RotorController des Rotor/Log-Panels), der seinen
//               erlaubten Bereich selbst prueft. Nur Azimut -- die
//               Hoehe allein wird gelesen und nicht ausgefuehrt.
// =================================================================

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QtGlobal>

#include <functional>

class QTimer;
class QUdpSocket;

namespace Longpath {

class RotorController;

class PstRotatorListener : public QObject {
    Q_OBJECT

public:
    enum class State { Off, Listening, PortInUse };
    static constexpr quint16 kDefaultPort = 12000;
    static constexpr const char* kEnabledKey = "Rotor/OtherProgramsEnabled";
    static constexpr const char* kPortKey    = "Rotor/OtherProgramsPort";
    static constexpr int kMinPort = 1024;
    static constexpr int kMaxPort = 65535;
    static constexpr int kRetryIntervalMs = 5000;

    // `rotor` liefert den Rotor, der gerade dran ist (oder nullptr).
    explicit PstRotatorListener(std::function<RotorController*()> rotor,
                                QObject* parent = nullptr);
    ~PstRotatorListener() override;

    void loadSettings();
    void setEnabled(bool on);
    void setPort(quint16 port);
    bool enabled() const { return m_enabled; }
    quint16 port() const { return m_port; }
    State state() const { return m_state; }
    QString statusText() const;
    bool lastCommandRefused() const;

    struct Command {
        bool stop{false};
        double azimuthDeg{-1};
        double elevationDeg{-1};
    };
    static bool parse(const QByteArray& datagram, Command* out);
    void handleDatagram(const QByteArray& datagram);

    void setRetryIntervalForTesting(int ms);

signals:
    void stateChanged();

private:
    enum class Event { None, Aimed, Stopped, AimRefused, StopRefused };

    void bindSocket(bool quiet = false);
    void closeSocket();
    void retryBind();
    void readPending();
    void record(Event event, double azimuthDeg, const QString& reason);

    std::function<RotorController*()> m_rotorFn;
    QUdpSocket* m_socket{nullptr};
    QTimer* m_retryTimer{nullptr};

    bool m_enabled{false};
    quint16 m_port{kDefaultPort};
    State m_state{State::Off};
    QString m_bindFailure;

    Event m_lastEvent{Event::None};
    double m_lastAzimuthDeg{-1.0};
    QString m_lastReason;
    QString m_lastTime;
};

} // namespace Longpath
