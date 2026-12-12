// SPDX-License-Identifier: GPL-3.0-or-later
// no-port-check: Longpath-eigen.
//
// =================================================================
// src/gui/BakenFenster.h  (Longpath)
// =================================================================
//
// Tools > Beacon Monitor: die 18 NCDXF/IARU-Baken, gemessen mit der
// eigenen Antenne.  Entwurf A (Betreiber 2026-12-08): Karte mit Liste,
// eigenes Fenster; breit nebeneinander, schmal untereinander.
//
// Nur Empfang.  An der FLEX hoert ein zweiter Empfaenger mit, sonst die
// aktive Scheibe (die danach wieder so steht wie vorher) -- das
// entscheidet das Geraet, nicht ein Schalter (siehe BakenZugang.h).
//
// Fenster schliessen beendet die Messung.  Bloss verstecken (Verbinden-
// Maske, Ablage ins Dock) laesst sie laufen.
// =================================================================
// Modification history (Longpath):
//   2026-12-08 -- Neu. Martin Fischer (OE5SOS), AI-assisted via
//                 Anthropic Claude (Claude Code).
// =================================================================

#pragma once

#include "core/Bakenmonitor.h"

#include <QDialog>
#include <QPointer>
#include <QVector>

#include <functional>
#include <memory>

class QBoxLayout;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QTimer;

namespace Longpath {

class BakenKarte;
class BakenListe;
class BakenStatus;
class RadioModel;

class BakenFenster : public QDialog {
    Q_OBJECT

public:
    /// Ab dieser Fensterbreite stehen Karte und Liste nebeneinander.
    static constexpr int kBreitAb = 760;

    using Fabrik = std::function<std::unique_ptr<BakenEmpfang>()>;

    explicit BakenFenster(RadioModel* model, QWidget* parent = nullptr);
    ~BakenFenster() override;

    /// Messung beenden und alles zurueckstellen -- auch beim Beenden des
    /// Programms, bevor das Geraet getrennt wird.
    void beendeMessung();

    /// Fuer Pruefstaende: anderer Empfang, andere Uhr.
    void setEmpfangFabrik(Fabrik fabrik) { m_fabrik = std::move(fabrik); }
    void setUhr(std::function<qint64()> utcMs);

    Bakenmonitor& monitor() { return m_monitor; }
    BakenKarte* karte() const { return m_karte; }
    BakenListe* liste() const { return m_liste; }
    QPushButton* startKnopf() const { return m_start; }
    /// 0 = Auto, 1..5 = 20 .. 10 m.
    QPushButton* bandKnopf(int i) const { return m_baender.value(i); }
    QString meldung() const;
    QString standText() const;
    QString empfaengerText() const;
    bool breit() const { return m_breit; }

    /// Alles neu zeigen (sonst macht das der Takt und der Monitor).
    void aktualisiere();

    /// Von aussen bedient (App ueber TCI, 2026-12-12): derselbe Weg wie
    /// der Start-Knopf und die Bandknoepfe.
    void schalteUm() { umschalten(); }
    void waehleBandVonAussen(int band) { waehleBand(band); }
    int gezeigtesBand() const { return anzeigeBand(); }

public slots:
    void reject() override;

protected:
    void closeEvent(QCloseEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void baue();
    void ordne(bool breit);
    void umschalten();
    void waehleBand(int band);
    void zeigeMeldung(const QString& text);
    int anzeigeBand() const;
    QString empfaengerName() const;
    qint64 jetzt() const;
    void merkeLage();

    QPointer<RadioModel> m_model;
    Fabrik m_fabrik;
    std::function<qint64()> m_uhr;
    // Reihenfolge zaehlt: der Monitor wird VOR seinem Empfang abgebaut.
    std::unique_ptr<BakenEmpfang> m_empfang;
    Bakenmonitor m_monitor;
    BakenStatus* m_status{nullptr};
    QTimer* m_takt{nullptr};

    QPushButton* m_start{nullptr};
    QWidget* m_bandReihe{nullptr};
    QVector<QPushButton*> m_baender;
    QVector<int> m_bandStil;
    QLabel* m_stand{nullptr};
    QLabel* m_empfaenger{nullptr};
    QLabel* m_meldung{nullptr};
    QHBoxLayout* m_zeile1{nullptr};
    QHBoxLayout* m_zeile2{nullptr};
    QBoxLayout* m_koerper{nullptr};
    BakenKarte* m_karte{nullptr};
    BakenListe* m_liste{nullptr};

    QString m_heim;
    QString m_nameImBetrieb;
    int m_letztesBand{0};
    bool m_breit{true};
    bool m_angeordnet{false};
};

} // namespace Longpath
