// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-eigen, kein Port. Siehe KiwiLostOverlay.h.
//
//   2026-11-25 — Neu angelegt.
//   2026-12-01 — reasonTitle(): kurzer Titel aus der Absage des Servers;
//                Rueckfall ungekuerzt, benoetigteHoehe() fuer den Streifen.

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

QString KiwiLostOverlay::reasonTitle(const QString& reason, const QString& detail)
{
    const qsizetype eq = reason.indexOf(QLatin1Char('='));
    const QString key = eq >= 0 ? reason.left(eq) : reason;
    bool numberOk = false;
    const int number = eq >= 0 ? reason.mid(eq + 1).toInt(&numberOk) : 0;
    const bool hasNumber = numberOk && number > 0;

    if (key == QLatin1String("ip_limit")) {
        return hasNumber ? tr("Daily limit reached on this Kiwi (%1 min per 24 h)").arg(number)
                         : tr("Daily limit reached on this Kiwi");
    }
    if (key == QLatin1String("inactivity_timeout")) {
        return hasNumber ? tr("Session time limit reached (%1 min)").arg(number)
                         : tr("Session time limit reached");
    }
    if (key == QLatin1String("password_timeout")
        || (key == QLatin1String("badp") && number == 1)) {
        return tr("This Kiwi needs a password");
    }
    if (key == QLatin1String("badp")) {
        switch (number) {
        case 2: return tr("This Kiwi is still checking access – try again shortly");
        case 3: return tr("This Kiwi blocks your IP address");
        case 5: return tr("This Kiwi refuses public access");
        case 6: return tr("This Kiwi is under maintenance – try again later");
        default: return tr("This Kiwi refused access");
        }
    }
    if (key == QLatin1String("down")) {
        return number == 1 || number == 2
            ? tr("This Kiwi is under maintenance – try again later")
            : tr("This Kiwi is switched off by its operator");
    }
    if (key == QLatin1String("ext_api")) {
        return tr("This Kiwi does not admit programs like Longpath");
    }
    if (key == QLatin1String("wb_only")) {
        return tr("This Kiwi is set up for wideband use only");
    }
    if (key == QLatin1String("exclusive_use")) {
        return tr("This Kiwi is in exclusive use – try again later");
    }
    if (key == QLatin1String("redirect")) {
        return tr("This Kiwi redirects elsewhere");
    }
    if (key == QLatin1String("status_unreachable")) {
        return tr("This Kiwi's status page does not answer – try again later "
                  "or choose another Kiwi");
    }
    if (key == QLatin1String("status_http")) {
        return number == 401 || number == 403
            ? tr("This Kiwi's status page refuses access (HTTP %1)").arg(number)
            : tr("This Kiwi's status page reports an error (HTTP %1)").arg(number);
    }
    if (key == QLatin1String("kiwi_kick")) {
        return tr("Disconnected by the Kiwi's operator");
    }

    // Rueckfall: der ganze Servertext. Nie gekuerzt (Betreiber: „nie
    // abschneiden“) -- er bricht um, und der Streifen waechst nach unten
    // (benoetigteHoehe).
    return detail.simplified();
}

int KiwiLostOverlay::benoetigteHoehe(int breite) const
{
    if (m_title.isEmpty()) { return 0; }
    const QMargins rand = layout()->contentsMargins();
    const int textBreite = qMax(1, breite - rand.left() - rand.right());
    // Platz fuer den zweizeiligen Knopf (passeKnopfAn) -- sicher ist sicher.
    constexpr int knopfHoehe = 36;
    return rand.top() + m_label->heightForWidth(textBreite) + layout()->spacing()
           + knopfHoehe + rand.bottom() + 4;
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
