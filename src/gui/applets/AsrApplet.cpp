// =================================================================
// src/gui/applets/AsrApplet.cpp  (Longpath)
// =================================================================
//
// Longpath-original. Begruendung steht in der Kopfdatei.
//
// =================================================================
// Modification history (Longpath):
//   2026-08-23 — Angelegt fuer Longpath von Martin Fischer,
//                KI-gestuetzt ueber Anthropic Claude (Cowork).
//   2026-11-11 — Sprache hinter dem ⚙, Sprache in der Zustandszeile.
//                Martin Fischer, KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "gui/applets/AsrApplet.h"
#include "asr/WhisperServerLauncher.h"

#include "asr/AsrService.h"
#include "core/AppSettings.h"
#include "gui/StyleConstants.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <QDir>

#include <QActionGroup>
#include <QPointer>
#include <QPushButton>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTime>
#include <QVBoxLayout>

#include <cmath>

namespace Longpath {

AsrApplet::AsrApplet(RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 4, 6, 6);
    root->setSpacing(4);

    auto* head = new QHBoxLayout;
    head->setContentsMargins(0, 0, 0, 0);
    head->setSpacing(8);

    // Ein Schalter, kein Haekchen (Glas & Tiefe, 2026-09-17): dieselbe
    // leise einrastende Bauform wie die Zustandsschalter im TX-Feld.
    m_enable = styledButton(tr("Transcribe"), 110, 26);
    m_enable->setStyleSheet(m_enable->styleSheet() + Style::quietCheckedStyle());
    connect(m_enable, &QPushButton::toggled, this, &AsrApplet::enableRequested);
    connect(m_enable, &QPushButton::toggled, this, &AsrApplet::schalterGezeigt);
    head->addWidget(m_enable);

    m_status = new QLabel(this);
    m_status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    head->addWidget(m_status, 1);
    root->addLayout(head);

    // Die gelesenen Rufzeichen, zum Anklicken. Ein Label mit Umbruch
    // statt einer Knopfreihe: es passt sich jeder Breite an und ragt
    // nie hinaus (Grundregel vom 2026-12-01).
    m_calls = new QLabel(this);
    m_calls->setObjectName(QStringLiteral("asrCalls"));
    m_calls->setTextFormat(Qt::RichText);
    m_calls->setWordWrap(true);
    m_calls->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    m_calls->setFont([this] { QFont f = font(); f.setPixelSize(Style::kFontSmall); return f; }());
    m_calls->setStyleSheet(QStringLiteral("QLabel { background: transparent; color: %1; }")
                               .arg(Style::role("text-scale", Style::kTextScale)));
    connect(m_calls, &QLabel::linkActivated, this, [this](const QString& link) {
        emit callsignPicked(link);
    });
    root->addWidget(m_calls);
    m_uhr.start();
    setBekannteRufzeichen(RufzeichenLeser::ladeScp(scpPfad()));

    m_text = new QPlainTextEdit(this);
    m_text->setReadOnly(true);
    // Kein Zeilenumbruch am Wort, sondern am Rand: eine Mitschrift ist
    // Fliesstext, kein Protokoll mit fester Spaltenbreite.
    m_text->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    // Ein Deckel, sonst waechst das Feld ueber Stunden ins Unendliche.
    // Zweihundert Zeilen sind mehr, als jemand zurueckliest, und
    // kosten nichts.
    m_text->setMaximumBlockCount(200);
    // Versenkt wie ein Zahlenfeld: Glasfeld-Stil (dunkle Kante oben,
    // Licht unten, Radius 7, nie 3), Schrift per setFont.
    m_text->setStyleSheet(Style::glassFieldStyle()
                          + QStringLiteral("QPlainTextEdit { background: %1; border: 1px solid %2;"
                                           " border-top-color: %3; border-bottom-color: %4;"
                                           " border-radius: %5px; color: %6; padding: 4px; }")
                                .arg(Style::role("inset-bg", Style::kInsetBg),
                                     Style::role("border", Style::kBorder),
                                     QLatin1String(Style::kGlassShade),
                                     QLatin1String(Style::kGlassLight))
                                .arg(Style::kGlassChipRadius)
                                .arg(Style::role("text", Style::kTextPrimary)));
    m_text->setFont([this] { QFont f = font(); f.setPixelSize(Style::kFontSmall); return f; }());
    m_text->setMinimumHeight(90);
    root->addWidget(m_text, 1);

    setStatus(tr("off"), Style::role("text-scale", Style::kTextScale));

    // Der Dienst, den Longpath selbst startet: sein Zustand steht hier
    // mit, weil der Bediener sonst nur "Fehler" saehe und nicht, dass
    // das Modell fehlt oder das Programm nicht da ist.
    auto& launcher = WhisperServerLauncher::instance();
    connect(&launcher, &WhisperServerLauncher::stateChanged, this,
            [this](WhisperServerLauncher::State st, const QString& reason) {
        using S = WhisperServerLauncher::State;
        switch (st) {
        case S::Starting:
            setStatus(tr("service starting …"), Style::role("text-scale", Style::kTextScale));
            break;
        case S::Running:
            setStatus(tr("service running"), QString::fromLatin1(Style::kGreenText));
            break;
        case S::External:
            setStatus(tr("service running (external)"), QString::fromLatin1(Style::kGreenText));
            break;
        case S::Failed:
            setStatus(tr("service: error"), QString::fromLatin1(Style::kTxRed));
            if (m_text) { m_text->appendPlainText(tr("— service: %1").arg(reason)); }
            break;
        case S::Stopped:
            break;
        }
    });
}

void AsrApplet::setService(AsrService* svc)
{
    if (m_service) { disconnect(m_service, nullptr, this, nullptr); }
    m_service = svc;
    if (!svc) { return; }

    connect(svc, &AsrService::transcript, this, &AsrApplet::appendLine);
    connect(svc, &AsrService::listeningChanged, this, [this](bool on) {
        if (!m_service || !m_service->isRunning()) { return; }
        // Gruen, solange gesprochen wird. Das ist die einzige
        // Rueckmeldung, die zeigt, dass der Abgriff wirklich Ton sieht
        // — ohne sie wuesste der Betreiber bei offbleibendem Text
        // nicht, ob niemand spricht oder nichts ankommt.
        // Die Sprache steht dabei (2026-11-11): mit der falschen hoert
        // Whisper ein Rufzeichen halb so oft richtig, und das sieht man
        // dem Text nicht an.
        setStatus((on ? tr("listening") : tr("wartet")) + sprachZusatz(),
                  on ? Style::role("live", Style::kLiveGreen)
                     : Style::role("text-scale", Style::kTextScale));
    });
    connect(svc, &AsrService::failed, this, [this](const QString& reason) {
        setStatus(tr("Error"), QString::fromLatin1(Style::kTxRed));
        // Der Grund gehoert in den Text, nicht nur in eine Farbe. Wer
        // "Fehler" liest und nicht weiss, welchen, ist nicht besser
        // dran als vorher.
        m_text->appendPlainText(tr("— %1").arg(reason));
    });
}

QString AsrApplet::text() const
{
    return m_text ? m_text->toPlainText() : QString();
}

QString AsrApplet::sprachZusatz() const
{
    const QString code = AppSettings::instance()
                             .value(QStringLiteral("AsrLanguage"), QStringLiteral("de"))
                             .toString().trimmed();
    return code.isEmpty() ? QString() : QStringLiteral(" · %1").arg(code.toUpper());
}

QMenu* AsrApplet::baueOptionsMenue(QWidget* parent)
{
    auto* menu = new QMenu(parent);
    menu->addSection(tr("Language"));

    // Dieselben Codes wie das Feld unter Setup > Transcription — beide
    // schreiben AsrLanguage, es gibt nur eine Sprache.
    const QString current = AppSettings::instance()
                                .value(QStringLiteral("AsrLanguage"), QStringLiteral("de"))
                                .toString().trimmed();
    auto* group = new QActionGroup(menu);
    group->setExclusive(true);
    const struct {
        const char* code;
        QString label;
    } choices[] = {
        {"de", tr("German")},
        {"en", tr("English (contests)")},
        {"auto", tr("Detect automatically")},
    };
    for (const auto& c : choices) {
        const QString code = QString::fromLatin1(c.code);
        QAction* a = menu->addAction(c.label);
        a->setCheckable(true);
        a->setChecked(current.compare(code, Qt::CaseInsensitive) == 0);
        a->setData(code);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, code] {
            auto& s = AppSettings::instance();
            if (s.value(QStringLiteral("AsrLanguage"), QStringLiteral("de")).toString() == code) {
                return;
            }
            s.setValue(QStringLiteral("AsrLanguage"), code);
            emit languageChanged(code);
        });
    }

    // ── Rufzeichen (2026-12-02) ─────────────────────────────────────
    menu->addSection(tr("Callsigns"));
    const struct {
        const char* schluessel;
        QString label;
    } schalterZeilen[] = {
        {"AsrCallsigns", tr("Show callsigns read from the transcript")},
        {"AsrSpotRunner", tr("Spot the station calling CQ")},
    };
    for (const auto& z : schalterZeilen) {
        const QString key = QString::fromLatin1(z.schluessel);
        QAction* a = menu->addAction(z.label);
        a->setCheckable(true);
        a->setChecked(schalter(z.schluessel));
        a->setData(key);
        connect(a, &QAction::toggled, this, [this, key](bool on) {
            AppSettings::instance().setValue(key, on ? QStringLiteral("True")
                                                     : QStringLiteral("False"));
            zeichneRufzeichenZeile();
        });
    }
    return menu;
}

bool AsrApplet::schalter(const char* schluessel)
{
    return AppSettings::instance()
               .value(QString::fromLatin1(schluessel), QStringLiteral("True"))
               .toString().compare(QStringLiteral("True"), Qt::CaseInsensitive) == 0;
}

QString AsrApplet::scpPfad()
{
    const QString eigen = AppSettings::instance()
                              .value(QStringLiteral("AsrScpPath"), QString())
                              .toString().trimmed();
    if (!eigen.isEmpty()) { return eigen; }
    return QDir(AppSettings::dataDir()).filePath(QStringLiteral("MASTER.SCP"));
}

void AsrApplet::setBekannteRufzeichen(const QSet<QString>& calls)
{
    m_regel.setBekannte(calls);
    m_bekannteAnzahl = static_cast<int>(calls.size());
    zeichneRufzeichenZeile();
}

double AsrApplet::hoerFrequenzKhz() const
{
    // Die aktive Scheibe: MainWindow greift den Ton an ihr ab
    // (setAsrEnabled). Ohne Geraet bleibt es bei 0 — die Regeln zaehlen
    // dann trotzdem, nur eine Meldung gibt es ohne Frequenz nicht.
    if (!m_model) { return 0.0; }
    const SliceModel* slice = m_model->activeSlice();
    return slice ? slice->frequency() / 1000.0 : 0.0;
}

namespace {
QString zeilenText(const RufzeichenLeser::Mitschrift::Gehoert& g)
{
    QString t = g.cqRufer ? QStringLiteral("CQ %1").arg(g.call) : g.call;
    if (g.bekannt) { t += QStringLiteral(" ✓"); }
    if (g.cqRufer && g.lesungen > 1) { t += QStringLiteral(" ×%1").arg(g.lesungen); }
    return t;
}
}  // namespace

QString AsrApplet::rufzeichenZeile() const
{
    QStringList teile;
    for (const auto& g : m_zuletzt) { teile << zeilenText(g); }
    return teile.join(QStringLiteral(" · "));
}

void AsrApplet::zeichneRufzeichenZeile()
{
    if (!m_calls) { return; }
    const bool an = schalter("AsrCallsigns");
    m_calls->setVisible(an);
    if (!an) { return; }

    m_calls->setToolTip(
        m_bekannteAnzahl > 0
            ? tr("Callsigns read from the transcript, newest first. CQ = heard calling CQ, "
                 "✓ = in MASTER.SCP (%1 calls). Click one to take it into the logbook.")
                  .arg(m_bekannteAnzahl)
            : tr("Callsigns read from the transcript, newest first. CQ = heard calling CQ. "
                 "Click one to take it into the logbook. No MASTER.SCP found at %1, so no "
                 "callsign can be confirmed.").arg(scpPfad()));

    if (m_zuletzt.isEmpty()) {
        m_calls->setText(QStringLiteral("—"));
        return;
    }
    // Bekannte in der Textfarbe, unbekannte gedaempft: ein Rufzeichen
    // ausserhalb der Liste ist oefter verlesen als echt (2026-11-11).
    const QString hell = Style::role("text", Style::kTextPrimary);
    const QString matt = Style::role("text-scale", Style::kTextScale);
    QStringList teile;
    for (const auto& g : m_zuletzt) {
        teile << QStringLiteral("<a href=\"%1\" style=\"color:%2; text-decoration:none;\">%3</a>")
                     .arg(g.call.toHtmlEscaped(), g.bekannt ? hell : matt,
                          zeilenText(g).toHtmlEscaped());
    }
    m_calls->setText(teile.join(QStringLiteral(" · ")));
}

void AsrApplet::verarbeite(const QString& text, float confidence, double khz, double tSek)
{
    if (!schalter("AsrCallsigns")) { return; }

    // Eine andere Frequenz ist eine andere Station: von vorn.
    if (std::abs(khz - m_letzteKhz) > RufzeichenLeser::Mitschrift::kPoolKhz) {
        m_regel.reset();
        m_zuletzt.clear();
    }
    m_letzteKhz = khz;

    const auto erg = m_regel.feed(tSek, text, confidence, khz);
    // Das eigene Rufzeichen ist kein Fund: die Gegenstation nennt es
    // bei jedem Durchgang.
    const QString eigenes = AppSettings::instance()
                                .value(QStringLiteral("User/Callsign"), QString())
                                .toString().trimmed().toUpper()
                                .section(QLatin1Char('/'), 0, 0);
    auto istEigenes = [&](const QString& call) {
        return !eigenes.isEmpty() && call.section(QLatin1Char('/'), 0, 0) == eigenes;
    };
    for (const auto& g : erg.gehoert) {
        if (istEigenes(g.call)) { continue; }
        // Jedes Rufzeichen steht einmal in der Zeile, mit seinem
        // juengsten Stand vorn.
        for (int i = static_cast<int>(m_zuletzt.size()) - 1; i >= 0; --i) {
            if (m_zuletzt[i].call == g.call) { m_zuletzt.removeAt(i); }
        }
        m_zuletzt.prepend(g);
    }
    constexpr int kHoechstens = 8;
    while (m_zuletzt.size() > kHoechstens) { m_zuletzt.removeLast(); }
    zeichneRufzeichenZeile();

    if (schalter("AsrSpotRunner") && khz > 0.0) {
        for (const QString& call : erg.spots) {
            if (!istEigenes(call)) { emit runnerSpotted(call, khz); }
        }
    }
}

void AsrApplet::openExtendedSettings()
{
    // Dieselbe Hand wie FrequencyApplet: am Fenster haengen und
    // ueberleben, falls das Fenster waehrend exec() stirbt.
    QMenu* menu = baueOptionsMenue(window());
    QPointer<QMenu> lebtNoch(menu);
    menu->exec(mapToGlobal(rect().center()));
    if (lebtNoch) { lebtNoch->deleteLater(); }
}

void AsrApplet::appendLine(const QString& text, float confidence)
{
    if (!m_text || text.trimmed().isEmpty()) { return; }
    // Uhrzeit davor: eine Mitschrift ohne Zeitbezug laesst sich nicht
    // mit dem Logbuch zusammenbringen.
    const QString stamp = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
    const QString zeile = QStringLiteral("%1  %2   (%3)")
                              .arg(stamp, text.trimmed())
                              .arg(confidence, 0, 'f', 2);
    m_text->appendPlainText(zeile);
    emit textGezeigt(zeile + QLatin1Char('\n'));
    m_text->verticalScrollBar()->setValue(
        m_text->verticalScrollBar()->maximum());

    verarbeite(text, confidence, hoerFrequenzKhz(), m_uhr.elapsed() / 1000.0);
}

void AsrApplet::setSchalterVonAussen(bool an)
{
    if (m_enable && m_enable->isChecked() != an) { m_enable->setChecked(an); }
}

bool AsrApplet::schalterAn() const
{
    return m_enable && m_enable->isChecked();
}

QString AsrApplet::statusText() const
{
    return m_status ? m_status->text() : QString();
}

void AsrApplet::setStatus(const QString& s, const QString& colour)
{
    if (!m_status) { return; }
    m_status->setText(s);
    emit statusGezeigt(s);
    m_status->setStyleSheet(
        // background: transparent — gedockt bekam das Label sonst einen
        // Grund in der alten Fensterfarbe (Sandbox-Bild 2026-09-18).
        QStringLiteral("QLabel { color: %1; font-size: 11px; background: transparent; }").arg(colour));
}

} // namespace Longpath
