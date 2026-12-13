#pragma once
// no-port-check: Longpath-original.
// =================================================================
// src/gui/AudioChainFenster.h  (Longpath)
// =================================================================
// Tools > Audio Chain: Spitzenpegel nach jeder Sendestufe (AudioChain.h).
// Fuenfmal je Sekunde gelesen, nur waehrend das Fenster offen ist.
//
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QDialog>
#include <QList>
#include <QPointer>
#include <QTimer>

class QLabel;
class QPushButton;

namespace Longpath {

class RadioModel;

class AudioChainFenster : public QDialog {
    Q_OBJECT
public:
    explicit AudioChainFenster(RadioModel* model, QWidget* parent = nullptr);
    // Pruefstand: die Zeilen, wie sie gerade stehen.
    QStringList zeilenForTest() const;
    QPushButton* checkKnopfForTest() const { return m_check; }
    void auffrischen();

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;

private:
    QPointer<RadioModel> m_model;
    QList<QLabel*> m_werte;
    QLabel* m_kopf{nullptr};
    QPushButton* m_check{nullptr};
    QLabel* m_checkGrund{nullptr};
    void checkKnopf();
    QTimer m_takt;
};

} // namespace Longpath
