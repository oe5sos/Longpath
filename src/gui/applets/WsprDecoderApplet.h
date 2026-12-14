// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - WsprDecoderApplet: WSPR-Empfang (nur Dekodieren).
//
// Longpath-eigen. Das Fenster hoert zu, dekodiert alle zwei Minuten
// (core/WsprStream + core/WsprDecoder) und listet, wer gehoert wurde.
// Es SENDET nicht. Ins Netz meldet es nur mit dem Schalter REPORT (ab
// Werk aus): dann gehen die Funde an wsprnet.org, oeffentlich unter dem
// eigenen Rufzeichen.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include "AppletWidget.h"
#include "core/WsprDecoder.h"

#include <QPointer>
#include <QUrl>

#include <memory>

class QLabel;
class QPushButton;
class QTableWidget;
class QTimer;

namespace Longpath {

class AudioTapRing;
}  // namespace Longpath

class QNetworkAccessManager;

namespace Longpath {

class HGauge;
class SliceModel;
class WsprStream;

class WsprDecoderApplet : public AppletWidget {
    Q_OBJECT
public:
    explicit WsprDecoderApplet(RadioModel* model, QWidget* parent = nullptr);
    ~WsprDecoderApplet() override;

    QString appletId()    const override { return QStringLiteral("WsprDecoder"); }
    QString appletTitle() const override { return QStringLiteral("WSPR Decoder"); }
    void    syncFromModel() override;

    /// Bei der Bindung von MainWindow und bei jedem Scheibenwechsel.
    void setSlice(SliceModel* slice);
    // Wie ein Klick auf DEEP bzw. REPORT (TCI wspr_schalter, 2026-12-14).
    void setzeSchalter(const QString& name, bool an);

    /// Stellt die Scheibe auf die WSPR-Stelle ihres Bandes (DIGU). Nur
    /// Empfang -- es wird nichts getastet. false, wenn es dort keine gibt.
    bool aufWsprFrequenz();

    int zeilen() const;

signals:
    // Fuer die App (2026-12-13): jedes dekodierte Fenster (auch leer) und
    // die Statuszeile, wie das Applet sie zeigt. TciServer reicht beides
    // als wspr_fund:/wspr_slot:/wspr_status: weiter.
    void fensterDekodiert(const QDateTime& start, const QVector<WsprSpot>& funde);
    void statusGezeigt(const QString& text);

public:

#ifdef LONGPATH_BUILD_TESTS
    WsprStream*   streamForTest()  const { return m_stream; }
    WsprDecoder*  decoderForTest() const { return m_decoder; }
    QTableWidget* tabelleForTest() const { return m_tabelle; }
    QLabel*       statusForTest()  const { return m_status; }
    QPushButton*  frequenzKnopfForTest() const { return m_freqKnopf; }
    void zeigeFundeForTest(const QDateTime& start, const QVector<WsprSpot>& f)
    { onDecoded(start, f); }
    void pumpeForTest() { pumpe(); }
    QPushButton*  meldeKnopfForTest() const { return m_meldeKnopf; }
    void setzeMeldeZielForTest(const QUrl& u) { m_meldeZiel = u; }
    void setzeDialForTest(double mhz) { m_dialMhzDekodiert = mhz; }
#endif

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;

private:
    void buildUI();
    void pumpe();
    void updateAudioTap();
    void aktualisiereStatus();
    void onSlotReady(const QVector<float>& proben, const QDateTime& start);
    void onDecoded(const QDateTime& start, const QVector<WsprSpot>& funde);
    bool modusPasst() const;
    void melde(const QVector<WsprSpot>& funde);

    QPointer<SliceModel> m_slice;
    WsprStream*  m_stream{nullptr};
    WsprDecoder* m_decoder{nullptr};
    std::unique_ptr<AudioTapRing> m_tapRing;
    QTimer* m_pumpTimer{nullptr};
    QMetaObject::Connection m_freqConn;

    // Auf welcher Dial-Frequenz das LAUFENDE Fenster begann, und ob sie
    // sich seither geaendert hat (dann ist das Fenster nichts wert).
    double m_dialMhzFenster{0.0};
    // Dial des Fensters, das gerade dekodiert wird (fuer die Meldung).
    double m_dialMhzDekodiert{0.0};
    bool   m_frequenzGeaendert{false};
    bool   m_aktiv{false};
    QString m_letzteMeldung;

    QLabel*       m_status{nullptr};
    QLabel*       m_zaehler{nullptr};
    HGauge*       m_fenster{nullptr};
    QTableWidget* m_tabelle{nullptr};
    QPushButton*  m_freqKnopf{nullptr};
    QPushButton*  m_tiefKnopf{nullptr};
    QPushButton*  m_leerKnopf{nullptr};
    QPushButton*  m_meldeKnopf{nullptr};

    QNetworkAccessManager* m_netz{nullptr};
    QUrl m_meldeZiel{QStringLiteral("http://wsprnet.org/post/")};
};

} // namespace Longpath
