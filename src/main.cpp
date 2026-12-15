#include "gui/FensterKnoepfe.h"
#include "gui/LongpathRahmen.h"
#include "core/StartWatch.h"
#include "core/SingleInstanceGuard.h"
#include "gui/MacFloatingWindowBehavior.h"

#include <QTimer>
#include "gui/MainWindow.h"
#include "gui/AuxiliaryWindowLeveler.h"
#include "gui/styles/AppTheme.h"
#include "gui/styles/Theme.h"
#include "core/AppSettings.h"
#include "core/CrashReportDigest.h"
#include "core/SettingsBackup.h"
#include "core/AudioDeviceConfig.h"
#include "core/BuildIdentity.h"
#include "core/CNumericLocale.h"
#include "core/LogDatei.h"
#include "core/MacMicPermission.h"
#include "core/audio/RealtimeAudioPriority.h"
#include "core/RadioConnection.h"
#include "core/mmio/ExternalVariableEngine.h"
#include "core/LogCategories.h"
#include "core/DevAutomationServer.h"
#include "gui/OwnedWindowGuard.h"
#ifdef LONGPATH_HAS_WEBENGINE
#include "gui/widgets/Station3dView.h"
#endif

// Generated into the build tree by cmake/LongpathBuildTag.cmake, once per
// build, so LONGPATH_BUILD_TAG names the commit actually being compiled
// instead of whatever HEAD happened to be at the last cmake configure.
//
// This is the only translation unit that includes it, and that is on
// purpose: it is compiled into the application target alone, so a new commit
// rebuilds this file and relinks this binary, and leaves the test suite (which
// links the LongpathObjs object library) untouched. See CMakeLists.txt
// section "Build tag" and src/core/BuildIdentity.h.
#include "LongpathBuildTag.h"

#include <QApplication>
#include <QTranslator>
#include <QCommandLineOption>
#include <QMetaObject>
#include <csignal>
#include <cstdlib>
#ifndef Q_OS_WIN
#include <execinfo.h>   // backtrace() for the null-widget diagnostic
#endif
#include <QCommandLineParser>
#include <QFileInfo>
#include <QProcess>
#include <QIcon>
#include <QStyleFactory>
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QElapsedTimer>
#include <QTimer>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QStringList>
#include "core/SupportBundle.h"

static QFile* s_logFile = nullptr;

// Die Schreibstelle liegt in core/LogDatei.{h,cpp} — mit Schloss, mit einem
// einzigen Schreibaufruf, und dort pruefbar (main.cpp ist nicht Teil der
// Pruefstaende). Die Begruendung samt der sechs zerschriebenen Zeilen vom
// 2026-10-03 steht im Kopf von LogDatei.h.

// Von einer AetherSDR-Sichtung angestossen (2026-09-05): dort gibt es ein
// umfangreiches SystemInventory, das aber an ihre eigene Whisper/ggml-
// Spracherkennung gekoppelt ist -- die hat Longpath nicht. Hier nur der
// allgemeine Teil, den ein Support-Fall wirklich braucht -- und der steht
// schon in SupportBundle::collectSystemInfo() (fuer den Bundle-Export),
// jetzt erweitert um Kernzahl/RAM und hier zusaetzlich sofort ins Log
// geschrieben, nicht erst beim Erzeugen eines Bundles.
static void logStartupHardwareInventory()
{
    const auto sys = Longpath::SupportBundle::collectSystemInfo();
    qInfo("System: %s, %s, %d Kerne, Qt %s",
          qPrintable(sys.osName), qPrintable(sys.cpuArch),
          sys.cpuCoreCount, qPrintable(sys.qtVersion));
    if (sys.ramGb > 0.0) {
        qInfo("RAM: %.1f GB", sys.ramGb);
    }
}

// Redact PII from log messages before writing to file.
// Patterns: IP addresses, MAC addresses.
//
// The regex objects are allocated on the heap and leaked intentionally
// so they survive __cxa_finalize. Qt emits shutdown warnings from
// QThreadStoragePrivate::finish *after* function-local static
// destructors have run — if we stored them as `static const
// QRegularExpression`, that call chain would re-enter this handler,
// touch a destroyed regex, and crash with EXC_BAD_ACCESS at exit.
// Leaked statics are the simplest fix for the destruction-order
// fiasco. A belt-and-braces `qInstallMessageHandler(nullptr)` near
// the end of main() still runs first, but this handler path has to
// be safe even if Qt logs something between `return rc` and its own
// thread-storage teardown.
static QString redactPii(const QString& msg)
{
    static const QRegularExpression* ipRe = new QRegularExpression(
        R"((\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3}))");
    static const QRegularExpression* macRe = new QRegularExpression(
        R"(([0-9A-Fa-f]{2}[:-]){5}([0-9A-Fa-f]{2}))");

    QString out = msg;
    // IPv4 addresses: 192.168.50.121 -> *.*.*. 121 (keep last octet)
    out.replace(*ipRe, QStringLiteral("*.*.*. \\4"));
    // MAC addresses: 00:1C:2D:05:37:2A -> **:**:**:**:**:2A
    out.replace(*macRe, QStringLiteral("**:**:**:**:**:\\2"));
    return out;
}

static void messageHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
    Q_UNUSED(ctx);
    static const char* labels[] = {"DBG", "WRN", "CRT", "FTL", "INF"};
    const char* label = (type <= QtInfoMsg) ? labels[type] : "???";

    const QString safeMsg = redactPii(msg);
    const QString line = QString("[%1] %2: %3\n")
        .arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"), label, safeMsg);

    Longpath::Log::schreibe(line);

#ifndef Q_OS_WIN
    // Diagnostic aid (2026-08-11): one field warning has resisted every
    // static hunt — "QLayout: Cannot add a null widget", seen when a
    // window opens mid-session. Qt raises it from inside qlayout.cpp,
    // so the context carries no caller. When it fires, append a native
    // backtrace so the call site identifies itself in the log; costs
    // nothing on every other message. Remove once the caller is found.
    // 2026-10-14: dieselbe Not mit einer zweiten Warnung. Im Protokoll
    // des Betreibers stand 82-mal "QFormLayout::takeAt: Invalid index 0",
    // in Schueben zu viert, etwa einmal je Minute -- irgendwo wird ein
    // Formular geleert, das schon leer ist. Aus einem kalten Start auf
    // main ist sie in 100 s nicht gekommen; sie haengt an einem Zustand
    // oder einer Bedienung. Also muss sie sich selbst verraten, wenn sie
    // das naechste Mal auftritt.
    //
    // LONGPATH_TRACE_WARNING setzt denselben Haken auf einen beliebigen
    // Text, ohne dass man dafuer neu bauen muss.
    static const QString traceNeedle = qEnvironmentVariable("LONGPATH_TRACE_WARNING");
    const bool wanted = msg.contains(QLatin1String("Cannot add a null widget"))
                        || msg.contains(QLatin1String("QFormLayout::takeAt"))
                        || (!traceNeedle.isEmpty() && msg.contains(traceNeedle));
    if (type == QtWarningMsg && wanted) {
        void* frames[32];
        const int n = backtrace(frames, 32);
        if (char** syms = backtrace_symbols(frames, n)) {
            for (int i = 0; i < n; ++i) {
                const QString bt = QStringLiteral("  [bt] %1\n")
                                       .arg(QString::fromLocal8Bit(syms[i]));
                Longpath::Log::schreibe(bt);
            }
            free(syms);
        }
    }
#endif
}

// Parse --profile <name> out of argv *before* constructing QApplication so
// AppSettings can pin the right path on first access. QCommandLineParser
// wants a QCoreApplication instance, so we do a cheap manual scan here and
// re-parse properly inside main() once the app is built (for --help / error
// diagnostics).
//
// Issue #100 — multiple Longpath instances against different radios.
static QString extractProfileFromArgv(int argc, char* argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        if (a == QLatin1String("--profile") || a == QLatin1String("-p")) {
            if (i + 1 < argc) {
                return QString::fromLocal8Bit(argv[i + 1]);
            }
        } else if (a.startsWith(QLatin1String("--profile="))) {
            return a.mid(QLatin1String("--profile=").size());
        }
    }
    return {};
}

namespace {
// Den neueren Bau starten, sobald DIESER Prozess ganz weg ist (2026-11-08)
// -- erst dann sind TCI-, rigctld-Port und die Cluster-Sitzung frei. Nach
// app.exec() laeuft bei Cmd+Q nichts mehr (siehe closeEvent), darum ein
// kleiner Waechter, der auf das Ende dieser Prozessnummer wartet.
void starteNachDemEnde(const QString& program)
{
    const QStringList args = QCoreApplication::arguments().mid(1);
#ifdef Q_OS_UNIX
    QStringList sh = {QStringLiteral("-c"),
        QStringLiteral("while kill -0 \"$1\" 2>/dev/null; do sleep 0.2; done; shift; exec \"$@\""),
        QStringLiteral("longpath-neustart"),
        QString::number(QCoreApplication::applicationPid()), program};
    sh += args;
    if (QProcess::startDetached(QStringLiteral("/bin/sh"), sh)) { return; }
#endif
    QProcess::startDetached(program, args);
}
} // namespace

int main(int argc, char* argv[])
{
    // Hand the build stamp to the core accessor before anything can build a
    // window title from it. Empty on release artifacts, in which case the
    // title stays exactly as it was.
    Longpath::BuildIdentity::setBuildTag(
        QString::fromUtf8(LONGPATH_BUILD_TAG));

    // Resolve profile name first — downstream path lookups (AppSettings,
    // log dir, pre-QApplication UI scale read) all consult it.
    const QString earlyProfile = extractProfileFromArgv(argc, argv);
    if (!earlyProfile.isEmpty()) {
        if (Longpath::AppSettings::isValidProfileName(earlyProfile)) {
            Longpath::AppSettings::setProfileOverride(earlyProfile);
        } else {
            fprintf(stderr,
                    "Longpath: ignoring invalid --profile '%s' "
                    "(allowed: [A-Za-z0-9_-]+)\n",
                    earlyProfile.toLocal8Bit().constData());
        }
    }
    const QString activeProfile = Longpath::AppSettings::profileOverride();

    // Apply saved UI scale factor BEFORE QApplication is created.
    {
        const QString settingsPath =
            Longpath::AppSettings::resolveSettingsPath(activeProfile);
        QFile f(settingsPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QByteArray data = f.readAll();
            QByteArray tag = "<UiScalePercent>";
            int idx = data.indexOf(tag);
            if (idx >= 0) {
                idx += tag.size();
                int end = data.indexOf('<', idx);
                if (end > idx) {
                    int pct = data.mid(idx, end - idx).trimmed().toInt();
                    if (pct > 0 && pct != 100) {
                        qputenv("QT_SCALE_FACTOR", QByteArray::number(pct / 100.0, 'f', 2));
                    }
                }
            }
        }
    }

    QApplication app(argc, argv);
    // Windows: ein Fenster stirbt nicht mit seinem alten Besitzerfenster
    // (Herleitung in gui/OwnedWindowGuard.h). Anderswo ohne Wirkung.
    Longpath::installOwnedWindowGuard(&app);
    // Gleich danach, bevor irgendetwas Zahlen aus Text liest: Qt hat eben
    // setlocale(LC_ALL, "") aufgerufen, und mit deutscher Systemsprache
    // lasen sscanf/fscanf in SGP4 und WDSP ein Komma als Dezimalzeichen
    // (alle Satelliten verworfen). Siehe core/CNumericLocale.h.
    Longpath::useCNumericLocale();
    app.setApplicationName("Longpath");
    // LONGPATH_PRETEND_VERSION: nur fuer Pruefstaende des Updaters (Help >
    // Check for Updates...) -- laesst einen Bau aelter aussehen, als er
    // ist, damit sich der Weg Herunterladen/Pruefen/Einspielen ohne eine
    // echte neue Veroeffentlichung durchspielen laesst.
    app.setApplicationVersion(qEnvironmentVariable("LONGPATH_PRETEND_VERSION", QStringLiteral(LONGPATH_VERSION)));
    app.setOrganizationName("Longpath");
    app.setWindowIcon(QIcon(":/icons/Longpath.png"));

    // 2026-05-22 bench-finding: pkill / kill / system shutdown sends SIGTERM
    // by default; the OS terminates the process without giving Qt a chance
    // to run aboutToQuit handlers.  Without translation, this skips
    // RadioConnection::disconnect, the radio gateware never sees run=0, and
    // some community P2 firmwares require power-cycle to recover.  Install
    // POSIX signal handlers that convert SIGTERM / SIGINT into
    // QApplication::quit, which fires aboutToQuit and runs the graceful
    // disconnect path.  SIGKILL (kill -9, Activity Monitor "Force Quit") is
    // uncatchable — power-cycle is still the only recovery there.
    std::signal(SIGTERM, [](int) {
        // Async-signal-safe: only QCoreApplication::quit() is approximately
        // safe to call.  Internally it just sets an atomic flag the event
        // loop polls.
        if (QCoreApplication::instance()) {
            QMetaObject::invokeMethod(QCoreApplication::instance(),
                                      "quit", Qt::QueuedConnection);
        }
    });
    std::signal(SIGINT, [](int) {
        if (QCoreApplication::instance()) {
            QMetaObject::invokeMethod(QCoreApplication::instance(),
                                      "quit", Qt::QueuedConnection);
        }
    });

    // Re-parse properly so --help / --version / unknown options surface
    // via Qt's standard machinery. The earlyProfile pass above already
    // pinned AppSettings; this second pass is purely for user-facing UX.
    {
        QCommandLineParser parser;
        parser.setApplicationDescription(
            QStringLiteral("Longpath — cross-platform OpenHPSDR client."));
        parser.addHelpOption();
        parser.addVersionOption();
        QCommandLineOption profileOpt(
            QStringList() << QStringLiteral("p") << QStringLiteral("profile"),
            QStringLiteral(
                "Run in an isolated profile (separate settings + logs). "
                "Lets two instances drive two radios without clobbering "
                "each other. Name must match [A-Za-z0-9_-]+."),
            QStringLiteral("name"));
        parser.addOption(profileOpt);
        parser.process(app);
    }

    // Set up file logging in the config dir (or the profile's isolated
    // config dir when --profile is set).
    const QString logDir = Longpath::AppSettings::resolveConfigDir(activeProfile);
    QDir().mkpath(logDir);

    const QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    const QString logPath = logDir + "/longpath-" + timestamp + ".log";

    // Prune old log files (keep newest 4 + the one we're about to create = 5).
    // "nereussdr-*" are the files this program wrote before 2026-09-17;
    // they age out the same way instead of lingering forever.
    {
        QDir dir(logDir);
        // By age, oldest first — by name, every "longpath-*" would sort
        // before every "nereussdr-*" and the newest files would go first.
        QStringList logs = dir.entryList({"longpath-*.log", "nereussdr-*.log"},
                                         QDir::Files, QDir::Time | QDir::Reversed);
        while (logs.size() >= 5) {
            dir.remove(logs.takeFirst());
        }
        QFile::remove(logDir + "/nereussdr.log");   // der alte Verweis
    }

    s_logFile = new QFile(logPath);
    if (s_logFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        s_logFile->setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        // Erst die Datei bekanntgeben, dann den Umleiter setzen: andersherum
        // gaebe es ein Fenster, in dem Meldungen schon durch den Umleiter
        // laufen, aber noch nirgends landen.
        Longpath::Log::setzeDatei(s_logFile);
        qInstallMessageHandler(messageHandler);

        const QString symlink = logDir + "/longpath.log";
        QFile::remove(symlink);
        QFile::link(logPath, symlink);
    } else {
        fprintf(stderr, "Warning: could not open log file %s\n", logPath.toLocal8Bit().constData());
        delete s_logFile;
        s_logFile = nullptr;
    }

    logStartupHardwareInventory();

    // Steht hier und nicht direkt hinter dem QApplication-Bau, weil die
    // Meldung dieses Aufrufs ins Log gehoert: bis zum 2026-10-03 lief er
    // rund 70 Zeilen VOR dem qInstallMessageHandler, und damit fehlte in
    // allen fuenf vorliegenden Betriebslogs sowohl das "GUI main thread
    // elevated to USER_INTERACTIVE QoS" als auch -- schlimmer -- die
    // Warnung "Failed to elevate GUI main thread", die ein Misslingen
    // meldet. Ein Ruckeln der Oberflaeche waere damit nicht
    // nachvollziehbar gewesen.
    //
    // Spaeter ist gefahrlos: es existiert noch kein Fenster und keine
    // Ereignisschleife, die QoS gilt dem Faden, nicht dem Zeitpunkt.
    // 2026-05-25 KG4VCF bench fix: elevate the main GUI thread to
    // USER_INTERACTIVE QoS so heavy user-initiated background work
    // (parallel compiles, mdworker indexing, Time Machine snapshots,
    // etc.) does not preempt the Qt event loop and produce visibly
    // choppy spectrum / waterfall rendering.  The audio DSP thread
    // already gets a stronger elevation (see RxDspWorker::onThreadStarted)
    // but the GUI thread runs the spectrum paint cycle and was still
    // being preempted at DEFAULT QoS.  Bench symptom: "whole program
    // stutters when a build happens".
    //
    // Cross-platform via src/core/audio/RealtimeAudioPriority.cpp:
    //   macOS:   pthread_set_qos_class_self_np(USER_INTERACTIVE)
    //   Linux:   nice(-5)  (soft-fail without privilege)
    //   Windows: SetThreadPriority(ABOVE_NORMAL) -- was HIGHEST; dropped
    //            2026-09-03 after a measured ~85ms periodic Windows-only
    //            audio glitch traced to this thread contending at the
    //            same tier as audio-critical work (see
    //            RealtimeAudioPriority.cpp's elevateGuiMainThreadPriority).
    Longpath::elevateGuiMainThreadPriority();

    // Trigger the macOS microphone permission dialog deterministically
    // (issue #203). The OS only prompts when something actually engages
    // TCC; relying on PortAudio's CoreAudio backend to do so is unreliable
    // on machines without a built-in mic, so call AVCaptureDevice directly.
    //
    // Steht hier und nicht weiter oben, weil die Antwort ins Log gehoert.
    // Der Aufruf lag bis zum 2026-10-03 rund 45 Zeilen VOR dem Oeffnen der
    // Log-Datei: er lief, aber seine einzige Ausgabe — "Microphone TCC
    // status on launch: NotDetermined|Authorized|Denied" — ging ins Leere,
    // weil der Meldungs-Umleiter erst danach gesetzt wird. Genau diese
    // Zeile hat am 2026-10-03 gefehlt, als ein unbeantworteter
    // Berechtigungsdialog den ganzen Verbindungsaufbau einfror; der
    // Zustand war aus dem Log nicht zu erkennen.
    //
    // Spaeter ist hier gefahrlos: der Mikrofon-Eingang wird erst beim
    // Verbinden geoeffnet (AudioEngine::start), und bis dahin liegen
    // Fenster und Ereignisschleife laengst.
    // Siehe docs/architecture/2026-10-03-verbindungshaenger-mikrofon.md.
    Longpath::requestMicrophonePermission();

    // Fusion style as a clean cross-platform base, then layer the
    // Longpath dark palette + minimal baseline QSS on top so every
    // widget (including ones without their own stylesheet) renders
    // with the dark theme. Without this, Linux/Ubuntu Yaru leaks
    // light-grey backgrounds and orange Highlight through into popups,
    // group-box titles, tooltips, and any unstyled control.
    app.setStyle(QStyleFactory::create("Fusion"));
    Longpath::applyDarkPalette(app);
    Longpath::applyAppBaselineQss(app);

    // ── Technik aus dem Quelltext, Design vom Betreiber ─────────────────────────
    //
    // Die persönliche Palette liegt als JSON neben den Einstellungen,
    // nicht im Quellbaum — sie überlebt damit jeden Download. Keine
    // Datei ist der Normalfall und kein Fehler; dann gilt die
    // Palette aus StyleConstants.h.
    //
    // Der Filter ist der eine Einhängepunkt statt vierhundert
    // eingewickelter setStyleSheet-Aufrufe: Qt schickt QEvent::Polish
    // an jedes Widget, kurz bevor es zum ersten Mal gezeichnet wird —
    // auch an eines, das erst mit einem späteren Download in den Baum
    // kommt und von diesem Theme nie gehört hat.
    //
    app.installEventFilter(new Longpath::Style::ThemeFilter(&app));

    // Nebenfenster (Channel Strip, Logbuch, Setup, Meldungen ...) auf die
    // Ebene der schwebenden Paletten heben, sonst gehen sie auf macOS
    // hinter ihnen auf -- siehe AuxiliaryWindowLeveler.h.
    app.installEventFilter(new Longpath::AuxiliaryWindowLeveler(&app));

    // Die drei Punkte links oben auch an den Werkzeugfenstern: ein
    // QDialog bekommt von Qt auf macOS nur den Schliessknopf, und
    // ein Fenster, das man nicht ins Dock legen kann, muss man
    // schliessen. Begruendung und Ausnahmen in gui/FensterKnoepfe.h.
    app.installEventFilter(new Longpath::FensterKnoepfe(&app));

    // Jeder Longpath-Dialog im Longpath-Rahmen (2026-12-13, Betreiber:
    // „alle fenster sollten das gleiche design haben"). NACH FensterKnoepfe
    // eingehaengt, damit er ZUERST laeuft: ein Fenster, das er rahmenlos
    // macht, laesst FensterKnoepfe dann in Ruhe. Siehe gui/LongpathRahmen.h.
    app.installEventFilter(new Longpath::LongpathRahmen(&app));

    // Register custom metatypes for cross-thread signal/slot connections.
    qRegisterMetaType<Longpath::RadioConnectionError>();
    qRegisterMetaType<Longpath::AudioDeviceConfig>();

    // Load XML settings
    Longpath::AppSettings::instance().load();

    // ── Was seit dem letzten Lauf abgestuerzt ist (2026-10-14) ───────
    //
    // Ein Programm, das abstuerzt, schreibt seinen letzten Satz nicht
    // mehr selbst. macOS legt ihn aber ab, und beim naechsten Start
    // laesst er sich nachholen. Am 2026-10-14 lagen sieben Berichte zu
    // Longpath herum -- drei SIGSEGV vom Vorabend mit immer demselben
    // Weg -- und gefunden wurden sie erst, weil jemand danach fragte.
    //
    // Kein Dialog, kein Versenden, keine Nachfrage: eine Zeile je
    // Bericht im eigenen Protokoll, dort wo bei der Fehlersuche
    // ohnehin zuerst gelesen wird. Im Pruefstands-Sandkasten still
    // (isTestModeEnabled), damit kein Lauf fremde Berichte liest.
    if (!QStandardPaths::isTestModeEnabled()) {
        auto& s = Longpath::AppSettings::instance();
        const QDateTime seit = QDateTime::fromString(
            s.value(Longpath::CrashReportDigest::lastScanKey(), QString()).toString(),
            Qt::ISODate);
        const QStringList zeilen = Longpath::CrashReportDigest::summarise(
            Longpath::CrashReportDigest::reportDir(), seit);
        if (!zeilen.isEmpty()) {
            qWarning().noquote()
                << QStringLiteral("Seit dem letzten Lauf abgestuerzt: %1 Bericht(e)")
                       .arg(zeilen.size());
            for (const QString& z : zeilen) {
                qWarning().noquote() << QStringLiteral("  Absturz: ") + z;
            }
        }
        s.setValue(Longpath::CrashReportDigest::lastScanKey(),
                   QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    }

    // ── Sprache (2026-10-14) ──────────────────────────────────────────
    //
    // Betreiber: "englisch durchgehend, aber deutsch als option".
    // Englisch ist die Quellsprache und steht im Quelltext; eine andere
    // Sprache kommt aus der eingebauten .qm (:/i18n/, siehe
    // CMakeLists.txt). Hier, direkt nach load() und lange vor dem ersten
    // Fenster: ein spaeter eingesetzter Uebersetzer erreicht Texte
    // nicht mehr, die schon gebaut sind.
    //
    // Absichtlich NICHT nach der Systemsprache gegriffen: wer Longpath
    // auf einem deutschen macOS startet, hat deshalb noch lange keine
    // deutsche Oberflaeche bestellt. Vorgabe ist Englisch, alles andere
    // ist eine Wahl (Setup -> General -> Language).
    static QTranslator s_uiTranslator;
    const QString uiLang = Longpath::AppSettings::instance()
                               .value(QStringLiteral("UiLanguage"), QStringLiteral("en"))
                               .toString();
    if (uiLang != QStringLiteral("en")) {
        if (s_uiTranslator.load(QStringLiteral(":/i18n/longpath_") + uiLang)) {
            app.installTranslator(&s_uiTranslator);
            qInfo() << "UI language:" << uiLang;
        } else {
            // Kein stilles Zurueckfallen: wer Deutsch gewaehlt hat und
            // Englisch sieht, soll im Protokoll finden, warum.
            qWarning() << "UI language" << uiLang
                       << "was chosen but :/i18n/longpath_" + uiLang
                       << "did not load -- staying with English";
        }
    }

    // Automatic start-up copy of the settings file (File > Settings
    // Backups, "Backup on start-up"; off unless switched on). After
    // load() so the switch is known, before the migrations below so the
    // copy is the file as the previous session left it -- see
    // SettingsBackup::takeAutomaticBackupIfWanted.
    Longpath::SettingsBackup::takeAutomaticBackupIfWanted(
        Longpath::AppSettings::instance(), QStringLiteral("Startup"));

    // Phase 3O schema migration — must run before any AppSettings reads.
    Longpath::AppSettings::migrateVaxSchemaV1ToV2();

    // hermes-filter-debug Bug 2: legacy global "hl2IoBoard/n2adrFilter" key
    // → per-MAC scope under hardware/<mac>/hl2IoBoard/n2adrFilter for every
    // saved HL2.  Idempotent.
    Longpath::AppSettings::migrateLegacyN2adrFilter(
        Longpath::AppSettings::instance());

    // Issue #174: drop the orphan "hardware/oc/n2adrFilter" key written by
    // the now-removed OcOutputsHfTab checkbox.  Idempotent.
    Longpath::AppSettings::removeOrphanOcN2adrFilter(
        Longpath::AppSettings::instance());

    // v0.3.0 / v0.3.x settings schema migrations — must run after load(),
    // after other one-shot migrations above. v3 retires legacy display
    // keys; v4 retires DisplayAverageAlpha after the averaging-math fix
    // moved to per-side millisecond time constants; v5 splits the shared
    // DspOptionsBufferSize<Mode> / DspOptionsFilterSize<Mode> keys into
    // <Mode>Rx + <Mode>Tx variants so the UI can expose Thetis-faithful
    // per-channel combos; v6 (Phase 3F) is additive only — new per-slice
    // per-band keys populate lazily on first write; v7 zieht das
    // Wasserfallschema einmalig auf „Gedämpft", sofern noch der alte
    // Vorgabewert steht.
    // See AppSettings::ensureSettingsAtVersion for the upstream Thetis cites.
    // v8 zieht die FFT-Größe von 4096 auf 16384, sofern noch der alte
    // Vorgabewert steht — 47 Hz je Bin waren weniger Messwerte als das
    // Fenster Pixel hat.
    Longpath::AppSettings::instance().ensureSettingsAtVersion(9);

    // ── Die gemerkte Palette, NACH dem Laden der Einstellungen ───────
    //
    // Bis 2026-09-21 stand dieser Block vor AppSettings::load(). value()
    // liest aber nur die schon geladene Tabelle — die war leer, also war
    // „ActiveTheme" beim Start immer leer, und jede im Setup gewaehlte
    // Palette galt genau bis zum naechsten Start. Aufgefallen beim
    // Einbau von „Moos": das Programm kam in der Nachtpalette hoch,
    // obwohl die Datei den Merker trug.
    //
    // Der ThemeFilter oben ist davon unabhaengig: er fragt das Theme
    // erst beim Polieren jedes Widgets, und das erste Widget entsteht
    // unten mit dem Hauptfenster.
    //
    // Vor dem Hauptfenster, damit das erste Zeichnen schon stimmt.
    // Siehe gui/styles/Theme.h und docs/design/ROADMAP.md.
    {
        Longpath::Style::Theme& theme = Longpath::Style::Theme::instance();
        // printf-Form statt Stream: qInfo() << … braucht QDebug, und ein
        // Header, der nur über QApplication mitkommt, ist ein Bruch, der
        // erst bei jemand anderem auffällt.
        // applyStoredChoice statt loadUserTheme: seit 2026-08-20 gibt es
        // eine Auswahl (Setup -> Appearance -> Colors & Theme). Ohne
        // gemerkte Wahl faellt sie auf loadUserTheme() zurueck, damit
        // bestehende Installationen ihre Datei behalten.
        if (theme.applyStoredChoice()) {
            qInfo("Theme: %s aus %s",
                  qPrintable(theme.name()), qPrintable(theme.loadedFrom()));
        } else {
            // Kein Fund ist der Normalfall, aber die Suchpfade gehören
            // ins Log: „warum greift meine Datei nicht" ist sonst eine
            // Fehlersuche ohne Anhaltspunkt.
            qInfo("Kein Theme gefunden. Gesucht in: %s",
                  qPrintable(Longpath::Style::Theme::searchPaths().join(
                      QStringLiteral(", "))));
        }
        // Die QPalette und das Grund-Stylesheet wurden oben mit der
        // eingebauten Palette gesetzt — jetzt noch einmal, damit
        // Menueleiste, Fensterhintergrund und Tooltips die Datei tragen.
        Longpath::applyDarkPalette(app);
        Longpath::applyAppBaselineQss(app);
    }

    // Restore logging category toggles from settings
    Longpath::LogManager::instance().loadSettings();

    qDebug() << "Starting Longpath" << app.applicationVersion();
    if (!activeProfile.isEmpty()) {
        qDebug() << "Profile:" << activeProfile
                 << "config dir:" << logDir;
    }

    // Phase 3G-6 block 5: bring up the MMIO subsystem so persisted
    // endpoints (under AppSettings MmioEndpoints/<guid>/*) start
    // their transport workers before the main window is shown.
    Longpath::ExternalVariableEngine::instance().init();

    // ── Warum das Fenster in einem eigenen Block steht ───────────────
    //
    // Aus den Absturzberichten vom 2026-08-20 und -21: fuenfzehn
    // Abstuerze, alle dieselbe Familie. Einmal die Fensterleiste, einmal
    // ein QSplitter, immer derselbe Stapel:
    //
    //   exit -> __cxa_finalize -> QThreadDataDestroyer
    //   -> sendPostedEvents -> irgendein ~QWidget
    //   -> QWindow::~QWindow -> QSurface::~QSurface
    //   -> QOpenGLContext::currentContext() -> SIGSEGV
    //
    // Ein „spaeter loeschen" wird nur zugestellt, solange eine Runde
    // laeuft. Nach app.exec() laeuft keine mehr — was das Fenster beim
    // Abraeumen noch anmeldet, bleibt liegen und wird erst beim Abbau
    // der Faden-Daten ausgefuehrt. Da ist der Speicher, den ein
    // Fenster-Destruktor ueber den OpenGL-Kontext anfasst, schon weg.
    //
    // Der Block sorgt dafuer, dass das Fenster stirbt, WAEHREND es die
    // App noch gibt; die zweite Zustellung danach nimmt mit, was beim
    // Sterben noch angemeldet wurde. Das closeEvent raeumt zusaetzlich
    // die schwebenden Fenster selbst ab — beides zusammen, weil ein
    // Absturz beim Beenden sonst nur die Stelle wechselt.
    // Startwaechter (2026-10-09): die Marke VOR dem Fenster setzen, also
    // bevor irgendetwas Gespeichertes geladen wird. Bleibt Longpath
    // beim Hochfahren stecken, findet der naechste Start sie vor.
    // Siehe core/StartWatch.h.
    // Ein Longpath je Einstellungsordner (2026-11-08): ein zweiter Start
    // holt den laufenden nach vorne -- oder laesst ihn, wenn er ein anderer
    // Bau ist, in diesen neu starten -- und endet. VOR dem Startwaechter:
    // ein abgewiesener Start soll keine Startmarke hinterlassen.
    Longpath::SingleInstanceGuard instanzSperre(
        QFileInfo(Longpath::AppSettings::instance().filePath()).absolutePath());
    if (!instanzSperre.tryAcquire()) {
        qInfo().noquote() << QStringLiteral(
            "Longpath laeuft schon -- die laufende Instanz kommt nach vorne "
            "(oder startet in diesen Bau neu); dieser Start endet hier.");
        return 0;
    }

    const int steckengebliebeneStarts = Longpath::StartWatch::beginStart();
    if (steckengebliebeneStarts > 0) {
        qInfo().noquote() << QStringLiteral(
            "Startwaechter: %1 Start(s) in Folge kamen nicht durch")
            .arg(steckengebliebeneStarts);
    }

    int rc = 0;
    {
        // ── Messpunkte (2026-10-16): wo die Startzeit wirklich liegt ──
        //
        // Martins Protokoll vom 15.10. zeigt zwischen „TciServer
        // listening" (21:47:03.900) und dem ersten Lebenszeichen des
        // Verbinden-Fensters (21:47:10.065) eine Luecke von 6,2 s ohne
        // eine einzige Zeile — der groesste einzelne Posten seines
        // 17-Sekunden-Starts und der einzige voellig unvermessene.
        //
        // Derselbe Weg mit demselben Profil, aber offscreen, braucht
        // bis dorthin 2,1 s. Die Zeit haengt also an der echten
        // Darstellung und nicht am Profil — und genau die kann eine
        // Sonde nicht nachstellen. Diese drei Zahlen koennen es: der
        // Konstruktor, das show(), und die erste Runde der
        // Ereignisschleife danach.
        //
        // Statisch, damit die Uhr das Lambda ueberlebt, das sie liest.
        static QElapsedTimer startUhr;
        startUhr.start();

#ifdef LONGPATH_HAS_WEBENGINE
        // Der 3D-Flug im Logbuch (2026-11-10): mit Qt WebEngine gebaut,
        // also darf die Karte die Google-3D-Flaeche bauen. Erzeugt wird
        // sie erst beim ersten Flug, nicht hier.
        Longpath::Station3dView::registerFactory();
#endif
        Longpath::MainWindow window;
        const qint64 nachKonstruktor = startUhr.elapsed();

        // Zweiter Start desselben Baus: nach vorne. Ein anderer Bau (gebaut
        // und gestartet, waehrend dieser lief): ordentlich beenden und den
        // gestarteten Bau starten, sobald dieser Prozess weg ist.
        QObject::connect(&instanzSperre, &Longpath::SingleInstanceGuard::activateRequested,
                         &window, [&window]() {
            window.setWindowState((window.windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
            window.show();
            window.raise();
            Longpath::activateThisApplication();
            window.activateWindow();
        });
        QObject::connect(&instanzSperre, &Longpath::SingleInstanceGuard::newerBuildStarted,
                         &window, [&window](const QString& program) {
            const QString ziel = program.isEmpty() ? QCoreApplication::applicationFilePath()
                                                   : program;
            qInfo().noquote() << QStringLiteral("Ein anderer Bau wurde gestartet -- Neustart in")
                              << ziel;
            starteNachDemEnde(ziel);
            window.close();
        });

        window.show();
        const qint64 nachShow = startUhr.elapsed();

        // Erst nach der ersten Runde ist das Fenster wirklich da.
        QTimer::singleShot(0, &window, [nachKonstruktor, nachShow]() {
            qWarning().nospace()
                << "[Startzeit] MainWindow-Konstruktor " << nachKonstruktor
                << " ms, show() " << (nachShow - nachKonstruktor)
                << " ms, erste Runde der Schleife bei " << startUhr.elapsed()
                << " ms";
        });

        // Steht die Oberflaeche lange genug, gilt der Start als
        // gelungen und die Marke faellt. Laufzeit als Maßstab, nicht
        // sauberes Beenden: wer das Programm hart abschiesst, hat
        // keinen Startfehler -- mit dem Beenden als Maßstab zaehlte
        // jedes `kill` als Absturz.
        QTimer::singleShot(Longpath::StartWatch::kSettleSeconds * 1000,
                           &window, []() {
            Longpath::StartWatch::markRunning();
        });

        // Dev automation bridge (Phase 0: dumpTree + grab + get, read-only) --
        // off unless explicitly requested, so a normal launch is unaffected.
        // setRadioModel() is wired unconditionally (cheap, a QPointer store)
        // so `get` always sees the one true RadioModel -- never a scan of
        // QApplication::topLevelWidgets() that could pick up a stray one.
        Longpath::DevAutomationServer automationServer;
        automationServer.setRadioModel(window.radioModelForTest());
        if (qEnvironmentVariableIsSet("LONGPATH_AUTOMATION")) {
            automationServer.start();
        }

        rc = app.exec();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // Graceful shutdown so worker threads drain before the engine
    // singleton is destroyed.
    Longpath::ExternalVariableEngine::instance().shutdown();

    // Restore the default message handler before statics start
    // tearing down. Qt's QThreadStoragePrivate::finish() emits
    // warnings from __cxa_finalize, and if we leave our custom
    // handler installed those warnings land in messageHandler ->
    // redactPii() after its function-local statics (or anything
    // else in this TU) could already be destroyed. Belt-and-braces
    // for the leaked-regex fix in redactPii().
    qInstallMessageHandler(nullptr);
    // Umgekehrte Reihenfolge wie beim Oeffnen: erst den Umleiter abhaengen,
    // dann die Datei abmelden. Ein Faden, der jetzt noch schreibt, findet
    // keine Datei mehr vor — statt in eine geschlossene zu schreiben.
    Longpath::Log::setzeDatei(nullptr);
    if (s_logFile) {
        s_logFile->close();
        // Intentionally leaked — Qt may still try to log between
        // here and __cxa_finalize; the default handler routes to
        // stderr which is safe.
    }
    return rc;
}
