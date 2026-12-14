// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - AprsDecoderApplet: Packet-Radio / APRS-Empfang (nur
// Dekodieren). Longpath-eigen. Liest den Ton der Scheibe (eigener
// Audio-Abgriff, 12 kHz mono), dekodiert AFSK 1200 Bd / AX.25 und
// listet die Rahmen. Es SENDET nichts und meldet nichts ins Netz --
// weder zu APRS-IS noch sonstwohin.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include "AppletWidget.h"
#include "core/Ax25Aprs.h"

#include <QPointer>

#include <memory>

class QLabel;
class QPushButton;
class QTableWidget;
class QTimer;

namespace Longpath {

class AprsDecoder;
class AudioTapRing;
class Mono12k;
class SliceModel;

class AprsDecoderApplet : public AppletWidget {
    Q_OBJECT
public:
    explicit AprsDecoderApplet(RadioModel* model, QWidget* parent = nullptr);
    ~AprsDecoderApplet() override;

    QString appletId()    const override { return QStringLiteral("AprsDecoder"); }
    QString appletTitle() const override { return QStringLiteral("APRS Decoder"); }
    void    syncFromModel() override;

    void setSlice(SliceModel* slice);

#ifdef LONGPATH_BUILD_TESTS
    AprsDecoder*  decoderForTest() const { return m_decoder; }
    QTableWidget* tabelleForTest() const { return m_tabelle; }
    void feedForTest(const float* stereo, int frames) { fuettere(stereo, frames); }
#endif

signals:
    // Fuer die App ueber TCI (2026-12-13): je Rahmen eine Zeile wie in der
    // Tabelle (Zeit, Quelle, Ziel, Pfad, Inhalt) und die Statuszeile.
    void rahmenGezeigt(const QString& zeit, const QString& quelle, const QString& ziel,
                       const QString& pfad, const QString& inhalt);
    void statusGezeigt(const QString& status);

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;

private:
    void buildUI();
    void pumpe();
    void fuettere(const float* stereo, int frames);
    void updateAudioTap();
    void aktualisiereStatus();
    void setzeStatusText();
    QString m_gemeldeterStatus;
    void zeigeRahmen(const Ax25Frame& f);

    QPointer<SliceModel> m_slice;
    AprsDecoder* m_decoder{nullptr};
    std::unique_ptr<Mono12k> m_mono;
    std::unique_ptr<AudioTapRing> m_tapRing;
    QTimer* m_pumpTimer{nullptr};
    bool m_aktiv{false};

    QLabel*       m_status{nullptr};
    QTableWidget* m_tabelle{nullptr};
    QPushButton*  m_leerKnopf{nullptr};
};

} // namespace Longpath
