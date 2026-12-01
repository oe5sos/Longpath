// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-eigen, kein Port. Siehe KiwiLostOverlay.h.
//
//   2026-11-25 — Neu angelegt.

#include "gui/widgets/KiwiLostOverlay.h"

#include "gui/StyleConstants.h"

#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace Longpath {

KiwiLostOverlay::KiwiLostOverlay(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("kiwiLostOverlay"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 2);
    layout->setSpacing(4);
    layout->addStretch(1);

    m_label = new QLabel(this);
    m_label->setObjectName(QStringLiteral("kiwiLostTitle"));
    m_label->setTextFormat(Qt::PlainText);
    m_label->setAlignment(Qt::AlignCenter);
    // Schmale Streifen: der Text bricht um, statt abgeschnitten zu werden
    // oder den Streifen breiter zu zwingen (Betreiber 2026-12-01: „alles
    // müssen sich immer an die breite grundsätzlich anpassen").
    m_label->setWordWrap(true);
    QSizePolicy umbruch(QSizePolicy::Ignored, QSizePolicy::Minimum);
    umbruch.setHeightForWidth(true);
    m_label->setSizePolicy(umbruch);
    m_label->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; background: transparent; font-size: 13px; font-weight: 600; }")
            .arg(QString::fromLatin1(Style::kTextPrimary)));
    layout->addWidget(m_label);

    m_choose = new QPushButton(tr("Choose another Kiwi"), this);
    m_choose->setObjectName(QStringLiteral("kiwiLostChoose"));
    m_choose->setCursor(Qt::PointingHandCursor);
    m_choose->setFixedHeight(22);
    // Blau ist anfassbar (HAUSSTIL).
    m_choose->setStyleSheet(QStringLiteral(
        "QPushButton { color: %1; background: %2; border: 1px solid %3; "
        "border-radius: 6px; padding: 0 12px; font-size: 11px; }"
        "QPushButton:hover { border-color: %4; }")
            .arg(QString::fromLatin1(Style::kTextPrimary),
                 QString::fromLatin1(Style::kInsetBg),
                 QString::fromLatin1(Style::kBlueBorder),
                 QString::fromLatin1(Style::kAccent)));
    connect(m_choose, &QPushButton::clicked, this, &KiwiLostOverlay::chooseRequested);
    layout->addWidget(m_choose, 0, Qt::AlignHCenter);
    layout->addStretch(1);

    hide();
}

void KiwiLostOverlay::setLost(const QString& title, const QString& detail)
{
    m_title = title;
    m_label->setText(title);
    // Als Rich Text: nur den bricht Qt im Tooltip um, blosser Text laeuft
    // als eine Zeile ueber den Schirm.
    setToolTip(detail.isEmpty()
                   ? QString()
                   : QStringLiteral("<qt>%1</qt>").arg(detail.toHtmlEscaped()));
    setVisible(!title.isEmpty());
    if (!title.isEmpty()) { raise(); }
    passeKnopfAn();
}

void KiwiLostOverlay::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    passeKnopfAn();
}

// Passt die Beschriftung nicht in eine Zeile, bekommt der Knopf zwei.
void KiwiLostOverlay::passeKnopfAn()
{
    QString text = m_choose->text();
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    m_choose->setText(text);
    m_choose->setFixedHeight(22);
    if (m_choose->sizeHint().width() <= width() - 8) { return; }
    // Am Leerzeichen, das der Mitte am naechsten liegt.
    qsizetype bruch = -1;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char(' ')
            && (bruch < 0 || qAbs(i - text.size() / 2) < qAbs(bruch - text.size() / 2))) {
            bruch = i;
        }
    }
    if (bruch < 0) { return; }
    text[bruch] = QLatin1Char('\n');
    m_choose->setText(text);
    m_choose->setFixedHeight(36);
}

void KiwiLostOverlay::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    QColor dim(Style::hexRole(Style::kAppBg));
    dim.setAlpha(200);
    painter.fillRect(rect(), dim);
}

} // namespace Longpath
