// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - SstvDecoderApplet: SSTV-Empfang (nur Dekodieren).
// Longpath-eigen. Liest den Ton der Scheibe (eigener Audio-Abgriff,
// 12 kHz mono), erkennt den VIS-Kopf, baut das Bild Zeile fuer Zeile
// auf und legt jedes fertige Bild als PNG im Datenordner ab
// (<Datenordner>/sstv/). Es SENDET nichts und meldet nichts ins Netz.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include "AppletWidget.h"

#include <QImage>
#include <QPointer>

#include <memory>

class QLabel;
class QPushButton;
class QTimer;

namespace Longpath {

class AudioTapRing;
class Mono12k;
class SliceModel;
class SstvDecoder;

class SstvDecoderApplet : public AppletWidget {
    Q_OBJECT
public:
    explicit SstvDecoderApplet(RadioModel* model, QWidget* parent = nullptr);
    ~SstvDecoderApplet() override;

    QString appletId()    const override { return QStringLiteral("SstvDecoder"); }
    QString appletTitle() const override { return QStringLiteral("SSTV Decoder"); }
    void    syncFromModel() override;

    void setSlice(SliceModel* slice);

    /// Wohin die fertigen Bilder gehen.
    static QString bilderOrdner();

#ifdef LONGPATH_BUILD_TESTS
    SstvDecoder* decoderForTest() const { return m_decoder; }
    QLabel*      bildForTest() const { return m_bildLabel; }
    QString      letzteDateiForTest() const { return m_letzteDatei; }
    void feedForTest(const float* stereo, int frames) { fuettere(stereo, frames); }
#endif

signals:
    // Fuer die App ueber TCI (2026-12-13): jedes fertige Bild und die
    // Statuszeile, wenn sie sich aendert.
    void bildGezeigt(const QImage& bild, const QString& modus, bool komplett);
    void statusGezeigt(const QString& status);

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;

private:
    void buildUI();
    void pumpe();
    void fuettere(const float* stereo, int frames);
    void updateAudioTap();
    void aktualisiereStatus();
    void setzeStatusText();
    QString m_gemeldeterStatus;
    void zeigeBild();
    void speichere(const QImage& bild, const QString& modus, bool komplett);

    QPointer<SliceModel> m_slice;
    SstvDecoder* m_decoder{nullptr};
    std::unique_ptr<Mono12k> m_mono;
    std::unique_ptr<AudioTapRing> m_tapRing;
    QTimer* m_pumpTimer{nullptr};
    bool m_aktiv{false};

    QImage  m_bild;
    QString m_modus;
    QString m_letzteDatei;
    int     m_zeilen{0};

    QLabel*      m_status{nullptr};
    QLabel*      m_bildLabel{nullptr};
    QPushButton* m_leerKnopf{nullptr};
    QPushButton* m_freqKnopf{nullptr};
    bool aufSstvFrequenz();
};

} // namespace Longpath
