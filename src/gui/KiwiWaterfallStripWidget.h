// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-eigen, kein Port. Siehe docs/architecture/
// 2026-08-27-kiwisdr-self-report-concept.md, Variante C.
//
//   2026-08-27 — Neu angelegt.

#pragma once

#include <QImage>
#include <QString>
#include <QVector>
#include <QWidget>

class QHBoxLayout;
class QLabel;
class QToolButton;

namespace Longpath {

class KiwiLostOverlay;

// Ein einzelner, schmaler Wasserfallstreifen fuer EIN KiwiSDR-Profil im
// KIWI-WASSERFAELLE-Panel. Bewusst kein SpectrumWidget: kein Zoom, kein
// Cursor, keine Bandplan-Ueberlagerung — nur "reicht mein Signal
// ueberhaupt hin", auf einen Blick.
class KiwiWaterfallStripWidget : public QWidget {
    Q_OBJECT

public:
    explicit KiwiWaterfallStripWidget(const QString& profileId,
                                       const QString& displayName,
                                       QWidget* parent = nullptr);

    QString profileId() const { return m_profileId; }
    void setDisplayName(const QString& name);
    void pushRow(const QVector<float>& binsDbm, double lowHz = 0.0, double highHz = 0.0);
    // Frequenzachse der letzten Zeile (0/0: unbekannt, keine Achse).
    double lowHz() const { return m_lowHz; }
    double highHz() const { return m_highHz; }
    QString frequencyText() const;

    // Geschwindigkeit: kleinster Abstand zwischen zwei Zeilen in ms. Ein Kiwi
    // liefert 10-14 Zeilen/s -- ungebremst laeuft das Bild zu schnell (Betreiber
    // 2026-11-25: "laeuft viel zu schnell"). 0 = jede Zeile.
    static constexpr int kDefaultRowIntervalMs = 250;   // 4 Zeilen/s
    void setRowIntervalMs(int ms);
    int rowIntervalMs() const { return m_rowIntervalMs; }
    int acceptedRowsForTest() const { return m_acceptedRows; }
    void reset();
    // Hinweis statt Bild (z. B. Kiwi ohne freien Wasserfall-Kanal); leer = kein Hinweis.
    void setNotice(const QString& text);
    // Kiwi weg: Bild abgedunkelt, Grund und Knopf darueber; title leer = weg.
    void setLost(const QString& title, const QString& detail = QString());
    KiwiLostOverlay* lostOverlayForTest() const { return m_lost; }

    QSize sizeHint() const override;
    // Nicht die Summe der Kopfzeile: die ordnet sich nach der Breite.
    QSize minimumSizeHint() const override { return QSize(180, 92); }

    // Pegelbereich der Anzeige. Auto: folgt Rauschen und Spitze der Zeile.
    void setRange(float minDbm, float maxDbm);
    void setAutoRange(bool on);
    bool autoRange() const { return m_auto; }
    float minDbm() const { return m_minDbm; }
    float maxDbm() const { return m_maxDbm; }
    QToolButton* closeButtonForTest() const { return m_closeButton; }
    QToolButton* expandButtonForTest() const { return m_expandButton; }
    QToolButton* optionsButtonForTest() const { return m_optionsButton; }
    void setExpandedState(bool on);
    // Ton dieses Kiwi in den Lautsprechern (nur Anzeige; die Arbeit macht MainWindow).
    void setSoundActive(bool on);
    bool soundActive() const;
    // Ein/Aus-Knopf nachziehen (nur Anzeige; ob der Kiwi laeuft, sagt der Manager).
    void setPowered(bool on);
    QToolButton* soundButtonForTest() const { return m_soundButton; }
    QToolButton* soloButtonForTest() const { return m_soloButton; }
    QToolButton* zoomInButtonForTest() const { return m_zoomIn; }
    QToolButton* zoomOutButtonForTest() const { return m_zoomOut; }
    // Breite des gezeigten Bereichs in Hz (aus der letzten Zeile), 0 = unbekannt.
    double spanHz() const { return m_highHz > m_lowHz ? m_highHz - m_lowHz : 0.0; }

    // Allgemeine Einstellung (Geschwindigkeit, Pegelbereich) fuer ALLE Kiwi-
    // Wasserfaelle, gespeichert unter KiwiWaterfall/* (Betreiber 2026-11-25:
    // "man sollte dies als Option generell aendern koennen").
    void loadOptions();
    void saveOptions() const;
    // Farbe der untersten Wasserfallstufe, wie zuletzt gemalt.
    QColor floorColorForTest() const;

signals:
    // Eine allgemeine Einstellung wurde hier geaendert: die anderen Streifen
    // laden sie neu.
    void optionsChanged();
    // Der Streifen entscheidet nichts selbst: er meldet den Wunsch.
    void closeRequested(const QString& profileId);
    void expandToggled(const QString& profileId, bool expanded);   ///< gross / wieder alle
    void renameRequested(const QString& profileId);
    void soundToggled(const QString& profileId, bool on);
    // Solo: nur dieser Kiwi ist zu hoeren, alle anderen werden stumm geschaltet.
    void soloRequested(const QString& profileId);
    // Ein/Aus dieses Kiwi (trennen bzw. verbinden); der Streifen bleibt.
    void powerToggled(const QString& profileId, bool on);
    // +1 = naeher heran (kleinerer Bereich), -1 = weiter weg.
    void zoomRequested(const QString& profileId, int direction);
    void chooseOtherRequested(const QString& profileId);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    QString m_notice;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    // Zeilen, die der Streifen vorhaelt. Mit ~4 Zeilen/s (Voreinstellung) sind
    // das etwa eine Minute Verlauf; ein hoher Streifen zeigt sie gedehnt.
    static constexpr int kHistoryRows = 240;
    // Feste Anzeigespanne: dieser Streifen hat keine eigene
    // Auto-Scale-Regelung (die haengt am Profil, nicht an der
    // Vorschau). Grosszuegig genug fuer Rauschen bis zu einem starken
    // lokalen Signal — bei Bedarf von Hand nachjustieren, sobald ein
    // echter Kiwi das zeigt.
    static constexpr float kDefaultMinDbm = -130.0f;
    static constexpr float kDefaultMaxDbm = -40.0f;
    float m_minDbm{kDefaultMinDbm};
    float m_maxDbm{kDefaultMaxDbm};
    bool m_auto{false};
    double m_lowHz{0.0};
    double m_highHz{0.0};
    QLabel* m_freqLabel{nullptr};
    int m_rowIntervalMs{kDefaultRowIntervalMs};
    qint64 m_lastRowMs{-1000000};
    int m_acceptedRows{0};
    QToolButton* m_closeButton{nullptr};
    QToolButton* m_expandButton{nullptr};
    QToolButton* m_optionsButton{nullptr};
    // Tempo, Pegelbereich usw. -- Zahnrad und Rechtsklick.
    void showOptionsMenu(const QPoint& globalPos);
    QToolButton* m_soundButton{nullptr};
    QToolButton* m_soloButton{nullptr};
    QToolButton* m_powerButton{nullptr};
    QToolButton* m_zoomIn{nullptr};
    QToolButton* m_zoomOut{nullptr};
    QLabel* m_spanLabel{nullptr};

    QString m_profileId;
    QLabel* m_nameLabel{nullptr};
    QLabel* m_peakLabel{nullptr};
    // Je Bildpunkt die Stufe 0..255; die Farben stehen in der Farbtafel, so
    // wechselt der Grund auch fuer die schon gemalten Zeilen.
    QImage m_history;
    QColor m_floor;
    void newHistory(int width);
    // Kopf nach der Breite: eine Zeile, sonst Name/Frequenz oben und die
    // Bedienung darunter.
    void ordneKopf();
    int bildOben() const { return m_zweiZeilen ? 53 : 30; }
    QString m_displayName;
    QHBoxLayout* m_kopf{nullptr};
    QHBoxLayout* m_kopf2{nullptr};
    bool m_zweiZeilen{false};
    void applyFloor();
    KiwiLostOverlay* m_lost{nullptr};
};

} // namespace Longpath
