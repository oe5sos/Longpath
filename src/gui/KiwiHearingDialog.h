// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-eigen, kein Port. "Wo werde ich gehoert" (Entwurf B + C,
// 2026-11-25): bis zu fuenf Kiwis, die beim Senden mithoeren -- als
// Kacheln mit kleinem Wasserfall, auf der Karte und in einer Tabelle.
//
// Der Dialog zeigt nur, was ihm gegeben wird, und meldet Wuensche
// (Hinzufuegen, Entfernen, Aufnehmen). Er hat weder Netz noch Zugriff auf
// Scheiben oder Funkgeraet -- das macht MainWindow_KiwiGroup.cpp.

#pragma once

#include "core/KiwiHeardLog.h"
#include "core/KiwiOwnSignal.h"
#include "gui/widgets/KiwiWorldMap.h"

#include <QDialog>
#include <QHash>
#include <QImage>
#include <QString>
#include <QVector>
#include <QWidget>

class QFrame;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QTableWidget;

namespace Longpath {

struct KiwiHearingRow {
    QString id;
    QString name;
    double km{-1.0};
    double lat{0.0};
    double lon{0.0};
    bool hasPosition{false};
    QString stateText;                 // "Connected", "Connecting…" ...
    bool connected{false};
    KiwiHearMeMeter::Result result;
    bool primary{false};               // der Kiwi von "Mein Signal"
    bool recording{false};
    bool playable{false};              // es gibt eine fertige Aufnahme zum Abspielen
    bool playing{false};               // wird gerade abgespielt
    qint64 playPosMs{0};               // Stand der Wiedergabe (nur wenn playing)
    qint64 playDurMs{0};
};

// Ein kleiner Wasserfall: neueste Zeile oben, Marke auf der Sendefrequenz.
// Betreiber 2026-12-06: "geschwindigkeit der 4 kiwis viel zu schnell" und
// "sollte auch ein bisschen deutlich (gezoomt) sein". Darum zeigt die Kachel
// hoechstens eine Zeile je kRowIntervalMs (dazwischen der Spitzenwert je
// Punkt, ein kurzer Ruf geht nicht verloren) und nur +/- kZoomHalfHz um die
// Marke. Die Messung (KiwiGroup::feedRow) bekommt weiter jede Zeile.
class KiwiMiniWaterfall : public QWidget {
    Q_OBJECT
public:
    explicit KiwiMiniWaterfall(QWidget* parent = nullptr);
    static constexpr int kRows = 60;
    static constexpr int kRowIntervalMs = 250;
    static constexpr double kZoomHalfHz = 6000.0;
    // nowMs < 0: die Uhr des Rechners.
    void pushRow(const QVector<float>& binsDbm, double lowHz, double highHz,
                 qint64 nowMs = -1);
    void setRowIntervalMs(int ms) { m_intervalMs = ms; }
    void clearRows();
    void setMarkHz(double hz);
    int rowCount() const { return m_rows.size(); }
    QImage image(int width = 800) const;
    QSize sizeHint() const override { return QSize(180, 84); }
    QSize minimumSizeHint() const override { return QSize(120, 60); }
protected:
    void paintEvent(QPaintEvent*) override;
private:
    struct Row { QVector<float> bins; double lowHz{0}; double highHz{0}; };
    void render(QImage& img) const;
    void flushPending();
    QVector<Row> m_rows;
    Row m_pending;
    qint64 m_pendingSinceMs{0};
    int m_intervalMs{kRowIntervalMs};
    double m_markHz{0.0};
};

class KiwiHearingDialog : public QDialog {
    Q_OBJECT
public:
    explicit KiwiHearingDialog(QWidget* parent = nullptr);

    // Wie oft der Aufrufer die Zeilen neu meldet, solange das Fenster offen ist.
    static constexpr int kRefreshIntervalMs = 2000;

    void setRows(const QVector<KiwiHearingRow>& rows);
    void pushWaterfallRow(const QString& id, const QVector<float>& binsDbm,
                          double lowHz, double highHz, qint64 nowMs = -1);
    // Fuer die Pruefung: 0 = jede Zeile sofort.
    void setWaterfallRowIntervalMs(int ms);
    // Fuer die Pruefung: Kachelbreite nach geaenderter Beschriftung.
    void refitTilesForTest();
    void clearWaterfall(const QString& id);
    void setMarkHz(double hz);
    void setHome(double lat, double lon, bool valid, const QString& label);
    void setTransmitting(bool on);
    // Aufnahme-Bild der Kachel (fuer die PNG neben der WAV).
    QImage waterfallImage(const QString& id) const;
    // Freier Platz fuer weitere Kiwis (fuer den "+"-Knopf).
    void setSlotsFree(int free);
    // "Restore group" nur sichtbar, wenn gespeicherte Kiwis da sind.
    void setRestoreCount(int n);
    // Kiwis, die mich frueher schon gehoert haben (Betreiber 2026-12-06:
    // "die kiwis auch vermerken, wo man empfangen worden ist"). Auf der
    // Karte als Punkte ohne Linie, im Knopf "Heard me (N)" als Liste;
    // ein Klick holt den Kiwi wieder dazu.
    void setHeardLog(const QVector<KiwiHeardEntry>& entries);
    static QString heardEntryText(const KiwiHeardEntry& e);

    // Fuer die Pruefung.
    int tileCount() const { return m_tiles.size(); }
    QString tileVerdictText(const QString& id) const;
    QString summaryText() const;
    KiwiWorldMap* mapForTest() const { return m_map; }
    QTableWidget* tableForTest() const { return m_table; }
    QPushButton* addButtonForTest() const { return m_add; }
    QPushButton* pickButtonForTest() const { return m_pick; }
    QPushButton* restoreButtonForTest() const { return m_restore; }
    QPushButton* heardButtonForTest() const { return m_heard; }
    QPushButton* recordButtonForTest(const QString& id) const;
    QPushButton* removeButtonForTest(const QString& id) const;
    QPushButton* playButtonForTest(const QString& id) const;
    int miniRowsForTest(const QString& id) const;
    // Untertitel der Kachel (Pruefung des Hinweises "wartet auf Bild").
    QString subTextForTest(const QString& id) const;

    static QString verdictText(const KiwiHearMeMeter::Result& r);

signals:
    void addRequested();
    void removeRequested(const QString& id);
    void recordToggled(const QString& id, bool on);
    void pickRequested();
    void restoreRequested();
    void heardKiwiRequested(const QString& endpoint);
    void playToggled(const QString& id, bool on);

private:
    struct Tile {
        QFrame* frame{nullptr};
        QLabel* name{nullptr};
        QLabel* sub{nullptr};
        KiwiMiniWaterfall* wf{nullptr};
        QLabel* verdict{nullptr};
        QPushButton* record{nullptr};
        QPushButton* play{nullptr};
        QPushButton* remove{nullptr};
    };
    static void fitTileWidth(Tile& t);
    void rebuildMapAndTable(const QVector<KiwiHearingRow>& rows);
    void updateSummary(const QVector<KiwiHearingRow>& rows);

    QLabel* m_summary{nullptr};
    QPushButton* m_add{nullptr};
    QPushButton* m_pick{nullptr};
    QPushButton* m_restore{nullptr};
    QPushButton* m_heard{nullptr};
    QVector<KiwiHeardEntry> m_heardLog;
    QString m_heardSignature;
    QVector<KiwiHearingRow> m_lastRows;
    QPushButton* m_zoom{nullptr};
    KiwiWorldMap* m_map{nullptr};
    QHBoxLayout* m_tileLayout{nullptr};
    QTableWidget* m_table{nullptr};
    QHash<QString, Tile> m_tiles;
    QVector<QString> m_order;
    // Was zuletzt gezeichnet wurde; setRows() zeichnet nichts neu, solange
    // sich daran nichts aendert (sonst springt die Tabelle jeden Takt).
    QString m_lastRowsSignature;
    double m_markHz{0.0};
    int m_rowIntervalMs{KiwiMiniWaterfall::kRowIntervalMs};
    bool m_transmitting{false};
    int m_slotsFree{0};
};

} // namespace Longpath
