// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// src/gui/applets/QrzApplet.cpp  (Longpath)
// =================================================================
//
// --- From NereusSDR src/gui/applets/QrzApplet.cpp [@5948bb241] ---
//
//   Copyright (C) 2026  Brian Sutton (W4KZO)
//   Copyright (C) 2026  J.J. Boyd (KG4VCF)
//       — NereusSDR, https://github.com/boydsoftprez/NereusSDR
//         (GPL-3.0-or-later), PR #824, NereusSDR v2026.12.0.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-04 — Ported from NereusSDR by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude Code. See QrzApplet.h
//                 for what differs from upstream and why.
// =================================================================

#include "QrzApplet.h"

#include "core/AppSettings.h"
#include "core/CredentialStore.h"
#include "core/Maidenhead.h"
#include "core/QrzClient.h"
#include "gui/StyleConstants.h"
#include "gui/widgets/StationPhoto.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QCursor>
#include <QDesktopServices>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <memory>

namespace Longpath {

namespace {

// Settings and keychain names. The username is the one the QRZ account
// dialog keeps; the two secrets go to the keychain, never to settings.
constexpr char kUsernameKey[]   = "QrzUsername";
constexpr char kRememberKey[]   = "QrzRememberPassword";
constexpr char kStayKey[]       = "QrzStayLoggedIn";
constexpr char kCollapsedKey[]  = "QrzPanelCollapsed";
constexpr char kPasswordVault[] = "qrz.password";
constexpr char kSessionVault[]  = "qrz.session";

// Below this width the photo goes under the text instead of beside it.
constexpr int kSideBySideMinWidth = 380;
constexpr int kPhotoWidth  = 200;
constexpr int kPhotoHeight = 150;

bool flag(const char* key)
{
    return AppSettings::instance().value(QString::fromLatin1(key), QStringLiteral("False"))
               .toString() == QLatin1String("True");
}

void setFlag(const char* key, bool on)
{
    AppSettings::instance().setValue(QString::fromLatin1(key),
                                     on ? QStringLiteral("True") : QStringLiteral("False"));
}

QString savedUsername()
{
    return AppSettings::instance().value(QString::fromLatin1(kUsernameKey), QString{})
        .toString().trimmed();
}

// Versalzeile über einer Gruppe (HAUSSTIL Regel 1).
QLabel* groupHead(const QString& text, QWidget* parent)
{
    auto* l = new QLabel(text.toUpper(), parent);
    l->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; font-size: 9px; letter-spacing: 0.18em; background: transparent; }")
        .arg(QString::fromLatin1(Style::kTextGroupHead)));
    return l;
}

QString noteStyle()
{
    return QStringLiteral("QLabel { color: %1; font-size: 11px; background: transparent; }")
        .arg(QString::fromLatin1(Style::kTextTertiary));
}

// From NereusSDR QrzApplet.cpp [@5948bb241] — qthLine, licenseName.
QString qthLine(const CallsignInfo& info)
{
    QString city = info.city;
    if (!info.state.isEmpty()) {
        city = city.isEmpty() ? info.state : city + QStringLiteral(", ") + info.state;
    }
    if (!info.zip.isEmpty()) {
        city = city.isEmpty() ? info.zip : city + QLatin1Char(' ') + info.zip;
    }
    return city;
}

QString licenseName(const QString& code)
{
    const QString trimmed = code.trimmed();
    const QString letter = trimmed.toUpper();
    if (letter == QLatin1String("E")) { return QStringLiteral("Extra"); }
    if (letter == QLatin1String("A")) { return QStringLiteral("Advanced"); }
    if (letter == QLatin1String("G")) { return QStringLiteral("General"); }
    if (letter == QLatin1String("T")) { return QStringLiteral("Technician"); }
    if (letter == QLatin1String("N")) { return QStringLiteral("Novice"); }
    return trimmed;
}

} // namespace

QrzApplet::QrzApplet(RadioModel* model, QrzClient* client, QWidget* parent)
    : AppletWidget(model, parent)
    , m_client(client ? client : new QrzClient(this))
{
    m_collapsed = flag(kCollapsedKey);
    buildUi();

    connect(m_client, &QrzClient::signedIn, this, [this]() {
        if (m_awaitingSignIn) { showSignedIn(); }
    });
    connect(m_client, &QrzClient::sessionStarted, this, [this]() { persistSession(); });
    connect(m_client, &QrzClient::sessionExpired, this, [this]() {
        // Only a lookup this panel waits on is followed by a lookupFailed
        // it would show; the Rotor/Log panel's lookups are not.
        m_sessionJustExpired = !m_pendingCall.isEmpty();
        m_pendingCall.clear();
        m_awaitingSignIn = false;
        clearSavedSession();
        showAccountForm(tr("QRZ ended the session. Sign in again."));
    });
    connect(m_client, &QrzClient::signInFailed, this, [this](const QString& error) {
        if (!m_awaitingSignIn) { return; }
        m_awaitingSignIn = false;
        showAccountForm();
        setLoginStatus(error, true);
    });
    connect(m_client, &QrzClient::lookupSucceeded, this,
            [this](const QString& call, const CallsignInfo& info) {
        if (call != m_pendingCall) { return; }
        m_pendingCall.clear();
        m_sessionJustExpired = false;
        showSignedIn();
        showRecord(info, m_client->noticeFor(call));
    });
    connect(m_client, &QrzClient::lookupFailed, this,
            [this](const QString& call, QrzClient::Error error, const QString& message) {
        if (m_sessionJustExpired) {
            m_sessionJustExpired = false;
            return;
        }
        if (call != m_pendingCall) { return; }
        m_pendingCall.clear();
        const QString lower = message.toLower();
        if (error == QrzClient::Error::AuthFailed
            && (lower.contains(QStringLiteral("password"))
                || lower.contains(QStringLiteral("username")))) {
            showAccountForm();
            setLoginStatus(message, true);
            return;
        }
        if (lower.contains(QStringLiteral("subscription"))) {
            m_resultPane->setVisible(true);
            clearDetails();
            setStatus(call);
            m_notice->setText(message);
            m_notice->setVisible(true);
            showPhotoReason(tr("No photo: QRZ shares photos with XML subscribers only."));
            return;
        }
        showFailure(message);
    });

    loadAccount();
    setCollapsed(m_collapsed);
}

// ── Aufbau ──────────────────────────────────────────────────────────

void QrzApplet::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_body = new QWidget(this);
    m_body->setObjectName(QStringLiteral("qrzBody"));
    auto* vbox = new QVBoxLayout(m_body);
    vbox->setContentsMargins(8, 6, 8, 8);
    vbox->setSpacing(6);
    root->addWidget(m_body);

    const QString valueStyle = QStringLiteral(
        "QLabel { color: %1; background: transparent; }")
        .arg(QString::fromLatin1(Style::kTextPrimary));

    // ── Abfrage ──────────────────────────────────────────────────────
    m_lookupPane = new QWidget(m_body);
    m_lookupPane->setObjectName(QStringLiteral("qrzLookupPane"));
    auto* lookupLayout = new QVBoxLayout(m_lookupPane);
    lookupLayout->setContentsMargins(0, 0, 0, 0);
    lookupLayout->setSpacing(5);
    lookupLayout->addWidget(groupHead(tr("Lookup"), m_lookupPane));

    auto* callRow = new QHBoxLayout;
    callRow->setSpacing(5);
    m_call = new QLineEdit(m_lookupPane);
    m_call->setObjectName(QStringLiteral("qrzCall"));
    m_call->setPlaceholderText(tr("Callsign"));
    m_call->setClearButtonEnabled(true);
    m_call->setFont(Style::monoFont(m_call->font(), 13));
    m_call->setMinimumWidth(60);
    callRow->addWidget(m_call, 1);
    m_lookupButton = new QPushButton(tr("Lookup"), m_lookupPane);
    m_lookupButton->setObjectName(QStringLiteral("qrzLookupButton"));
    callRow->addWidget(m_lookupButton);
    auto* clearButton = new QPushButton(tr("Clear"), m_lookupPane);
    clearButton->setObjectName(QStringLiteral("qrzClearButton"));
    callRow->addWidget(clearButton);
    lookupLayout->addLayout(callRow);

    m_status = new QLabel(m_lookupPane);
    m_status->setObjectName(QStringLiteral("qrzStatus"));
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    lookupLayout->addWidget(m_status);
    setStatus(tr("Enter a callsign."));

    // ── Karte ────────────────────────────────────────────────────────
    m_resultPane = new QWidget(m_lookupPane);
    m_resultPane->setObjectName(QStringLiteral("qrzResult"));
    auto* resultLayout = new QVBoxLayout(m_resultPane);
    resultLayout->setContentsMargins(0, 4, 0, 0);
    resultLayout->setSpacing(6);
    m_resultPane->setVisible(false);

    m_card = new QBoxLayout(QBoxLayout::LeftToRight);
    m_card->setSpacing(10);
    auto* info = new QWidget(m_resultPane);
    auto* infoLayout = new QVBoxLayout(info);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    infoLayout->setSpacing(3);
    m_name = new QLabel(info);
    m_name->setObjectName(QStringLiteral("qrzName"));
    m_name->setWordWrap(true);
    m_name->setTextFormat(Qt::PlainText);
    m_name->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_name->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; font-size: 16px; font-weight: 600; background: transparent; }")
        .arg(QString::fromLatin1(Style::kTextPrimary)));
    m_name->setVisible(false);
    infoLayout->addWidget(m_name);
    auto* details = new QWidget(info);
    details->setObjectName(QStringLiteral("qrzDetails"));
    m_detailsLayout = new QVBoxLayout(details);
    m_detailsLayout->setContentsMargins(0, 0, 0, 0);
    m_detailsLayout->setSpacing(2);
    infoLayout->addWidget(details);
    infoLayout->addStretch(1);
    m_card->addWidget(info, 1);

    auto* photoBox = new QWidget(m_resultPane);
    auto* photoLayout = new QVBoxLayout(photoBox);
    photoLayout->setContentsMargins(0, 0, 0, 0);
    photoLayout->setSpacing(2);
    m_photo = new StationPhoto(photoBox);
    m_photo->setObjectName(QStringLiteral("qrzPhoto"));
    m_photo->setFixedSize(kPhotoWidth, kPhotoHeight);
    photoLayout->addWidget(m_photo, 0, Qt::AlignTop);
    m_photoNote = new QLabel(photoBox);
    m_photoNote->setObjectName(QStringLiteral("qrzPhotoNote"));
    m_photoNote->setWordWrap(true);
    m_photoNote->setTextFormat(Qt::PlainText);
    m_photoNote->setFixedWidth(kPhotoWidth);
    m_photoNote->setStyleSheet(noteStyle());
    m_photoNote->setVisible(false);
    photoLayout->addWidget(m_photoNote);
    photoLayout->addStretch(1);
    m_card->addWidget(photoBox, 0, Qt::AlignTop);
    resultLayout->addLayout(m_card);

    m_notice = new QLabel(m_resultPane);
    m_notice->setObjectName(QStringLiteral("qrzNotice"));
    m_notice->setWordWrap(true);
    m_notice->setTextFormat(Qt::PlainText);
    m_notice->setStyleSheet(noteStyle());
    m_notice->setVisible(false);
    resultLayout->addWidget(m_notice);

    // ── Strahlrichtung ───────────────────────────────────────────────
    resultLayout->addWidget(groupHead(tr("Beam"), m_resultPane));
    auto* beamRow = new QHBoxLayout;
    beamRow->setSpacing(5);
    m_beam = new QLabel(m_resultPane);
    m_beam->setObjectName(QStringLiteral("qrzBeam"));
    m_beam->setWordWrap(true);
    m_beam->setTextFormat(Qt::PlainText);
    m_beam->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_beam->setStyleSheet(valueStyle);
    m_beam->setFont(Style::monoFont(m_beam->font(), 12));
    m_beam->setText(QStringLiteral("——"));
    beamRow->addWidget(m_beam, 1);
    m_turnBeam = new QPushButton(tr("Turn beam"), m_resultPane);
    m_turnBeam->setObjectName(QStringLiteral("qrzTurnBeam"));
    m_turnBeam->setEnabled(false);
    beamRow->addWidget(m_turnBeam, 0, Qt::AlignRight | Qt::AlignTop);
    resultLayout->addLayout(beamRow);
    m_beamStatus = new QLabel(m_resultPane);
    m_beamStatus->setObjectName(QStringLiteral("qrzBeamStatus"));
    m_beamStatus->setWordWrap(true);
    m_beamStatus->setTextFormat(Qt::PlainText);
    m_beamStatus->setStyleSheet(noteStyle());
    m_beamStatus->setVisible(false);
    resultLayout->addWidget(m_beamStatus);

    m_openPage = new QPushButton(tr("Open on QRZ.com"), m_resultPane);
    m_openPage->setObjectName(QStringLiteral("qrzOpenPage"));
    m_openPage->setEnabled(false);
    resultLayout->addWidget(m_openPage, 0, Qt::AlignLeft);
    lookupLayout->addWidget(m_resultPane);
    vbox->addWidget(m_lookupPane);

    // ── Anmeldung ────────────────────────────────────────────────────
    m_accountForm = new QFrame(m_body);
    m_accountForm->setObjectName(QStringLiteral("qrzAccountForm"));
    auto* accountLayout = new QVBoxLayout(m_accountForm);
    accountLayout->setContentsMargins(0, 0, 0, 0);
    accountLayout->setSpacing(5);
    accountLayout->addWidget(groupHead(tr("QRZ account"), m_accountForm));
    m_username = new QLineEdit(m_accountForm);
    m_username->setObjectName(QStringLiteral("qrzUsername"));
    m_username->setPlaceholderText(tr("QRZ username (your callsign)"));
    accountLayout->addWidget(m_username);
    m_password = new QLineEdit(m_accountForm);
    m_password->setObjectName(QStringLiteral("qrzPassword"));
    m_password->setPlaceholderText(tr("Password"));
    m_password->setEchoMode(QLineEdit::Password);
    accountLayout->addWidget(m_password);

    const auto addChoice = [this, accountLayout](QCheckBox* box, const QString& noteText,
                                                 const QString& noteName) {
        auto* note = new QLabel(noteText, m_accountForm);
        note->setObjectName(noteName);
        note->setWordWrap(true);
        note->setTextFormat(Qt::PlainText);
        note->setStyleSheet(noteStyle());
        auto* block = new QVBoxLayout;
        block->setSpacing(1);
        block->setContentsMargins(0, 0, 0, 0);
        block->addWidget(box);
        block->addWidget(note);
        accountLayout->addLayout(block);
    };
    m_remember = new QCheckBox(tr("Remember password"), m_accountForm);
    m_remember->setObjectName(QStringLiteral("qrzRememberPassword"));
    m_remember->setChecked(flag(kRememberKey));
    addChoice(m_remember,
              CredentialStore::isPersistent()
                  ? tr("Kept in your macOS login keychain, not in Longpath's settings file.")
                  : tr("Kept for this session only — re-enter after a restart."),
              QStringLiteral("qrzRememberNote"));
    m_stay = new QCheckBox(tr("Stay logged in"), m_accountForm);
    m_stay->setObjectName(QStringLiteral("qrzStayLoggedIn"));
    m_stay->setChecked(flag(kStayKey));
    addChoice(m_stay,
              tr("Keeps the QRZ session in the keychain until QRZ ends it, "
                 "so lookups need no password."),
              QStringLiteral("qrzStayNote"));
    auto* signIn = new QPushButton(tr("Sign in"), m_accountForm);
    signIn->setObjectName(QStringLiteral("qrzSignIn"));
    accountLayout->addWidget(signIn, 0, Qt::AlignLeft);
    m_loginStatus = new QLabel(m_accountForm);
    m_loginStatus->setObjectName(QStringLiteral("qrzLoginStatus"));
    m_loginStatus->setWordWrap(true);
    m_loginStatus->setTextFormat(Qt::PlainText);
    accountLayout->addWidget(m_loginStatus);
    setLoginStatus(tr("Sign in with your QRZ username and password."));

    // No QRZ login: the call's page still opens in the browser.
    accountLayout->addSpacing(4);
    accountLayout->addWidget(groupHead(tr("Without an account"), m_accountForm));
    auto* browserRow = new QHBoxLayout;
    browserRow->setSpacing(5);
    m_browserCall = new QLineEdit(m_accountForm);
    m_browserCall->setObjectName(QStringLiteral("qrzBrowserCall"));
    m_browserCall->setPlaceholderText(tr("Callsign"));
    m_browserCall->setClearButtonEnabled(true);
    m_browserCall->setMinimumWidth(60);
    browserRow->addWidget(m_browserCall, 1);
    auto* browserOpen = new QPushButton(tr("Open on QRZ.com"), m_accountForm);
    browserOpen->setObjectName(QStringLiteral("qrzBrowserOpenPage"));
    browserOpen->setEnabled(false);
    browserRow->addWidget(browserOpen);
    accountLayout->addLayout(browserRow);
    vbox->addWidget(m_accountForm);
    vbox->addStretch(1);

    connect(m_lookupButton, &QPushButton::clicked, this, [this]() { lookup(m_call->text()); });
    connect(clearButton, &QPushButton::clicked, this, [this]() { clearLookup(); });
    connect(m_call, &QLineEdit::returnPressed, this, [this]() { lookup(m_call->text()); });
    connect(m_call, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_openPage->setEnabled(!Callsigns::normalized(text).isEmpty());
    });
    connect(m_openPage, &QPushButton::clicked, this, [this]() { openPage(m_call->text()); });
    connect(m_turnBeam, &QPushButton::clicked, this, [this]() { turnBeam(); });
    connect(m_browserCall, &QLineEdit::textChanged, this, [browserOpen](const QString& text) {
        browserOpen->setEnabled(!Callsigns::normalized(text).isEmpty());
    });
    connect(browserOpen, &QPushButton::clicked, this, [this]() { openPage(m_browserCall->text()); });
    connect(m_browserCall, &QLineEdit::returnPressed, this, [this]() { openPage(m_browserCall->text()); });
    connect(signIn, &QPushButton::clicked, this, [this]() { beginSignIn(); });
    connect(m_password, &QLineEdit::returnPressed, this, [this]() { beginSignIn(); });
    connect(m_remember, &QCheckBox::toggled, this, [this](bool on) {
        setFlag(kRememberKey, on);
        // Unticked, the stored password goes at once. Ticked, it is saved
        // at the next sign-in. (NereusSDR [@5948bb241])
        if (!on) {
            const QString user = m_username->text().trimmed();
            if (!user.isEmpty()) {
                CredentialStore::erase(QString::fromLatin1(kPasswordVault), user);
            }
        }
    });
    connect(m_stay, &QCheckBox::toggled, this, [this](bool on) { setStay(on); });
}

QWidget* QrzApplet::kopfleistenWidget()
{
    if (!m_collapseButton) {
        m_collapseButton = new QToolButton;
        m_collapseButton->setObjectName(QStringLiteral("qrzCollapse"));
        m_collapseButton->setAutoRaise(true);
        m_collapseButton->setFocusPolicy(Qt::NoFocus);
        m_collapseButton->setCursor(Qt::PointingHandCursor);
        connect(m_collapseButton, &QToolButton::clicked, this,
                [this]() { setCollapsed(!m_collapsed); });
        // Belongs to this panel even before a cell adopts it.
        connect(this, &QObject::destroyed, m_collapseButton, &QObject::deleteLater);
    }
    m_collapseButton->setText(m_collapsed ? QStringLiteral("▸") : QStringLiteral("▾"));
    m_collapseButton->setToolTip(m_collapsed ? tr("Expand the QRZ panel")
                                             : tr("Collapse the QRZ panel to its head"));
    return m_collapseButton;
}

void QrzApplet::setCollapsed(bool collapsed)
{
    m_collapsed = collapsed;
    setFlag(kCollapsedKey, collapsed);
    m_body->setVisible(!collapsed);
    if (m_collapseButton) { kopfleistenWidget(); }
    updateGeometry();
}

QMenu* QrzApplet::buildSettingsMenu()
{
    auto* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("qrzSettingsMenu"));
    const bool signedIn = m_client->hasCredentials() || m_client->hasSession();
    QAction* who = menu->addAction(signedIn
        ? tr("Signed in as %1").arg(m_client->username())
        : tr("Not signed in"));
    who->setEnabled(false);
    QAction* stay = menu->addAction(tr("Stay logged in"));
    stay->setObjectName(QStringLiteral("qrzMenuStay"));
    stay->setCheckable(true);
    stay->setChecked(m_stay->isChecked());
    connect(stay, &QAction::toggled, this, [this](bool on) { m_stay->setChecked(on); });
    menu->addSeparator();
    QAction* account = menu->addAction(tr("QRZ account…"));
    connect(account, &QAction::triggered, this, &QrzApplet::accountDialogRequested);
    QAction* out = menu->addAction(tr("Sign out"));
    out->setObjectName(QStringLiteral("qrzMenuSignOut"));
    out->setEnabled(signedIn);
    connect(out, &QAction::triggered, this, [this]() { signOut(); });
    return menu;
}

void QrzApplet::openExtendedSettings()
{
    QMenu* menu = buildSettingsMenu();
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(QCursor::pos());
}

// ── Konto ──────────────────────────────────────────────────────────

void QrzApplet::loadAccount()
{
    const QString username = savedUsername();
    m_username->setText(username);
    if (username.isEmpty()) {
        showAccountForm();
        return;
    }
    // The window's client usually has the account already (the QRZ
    // account dialog's keychain password). A panel-only client reads it
    // here, and a session saved with Stay logged in.
    if (!m_client->hasCredentials() && m_client->username() != username) {
        m_client->setCredentials(
            username, CredentialStore::retrieve(QString::fromLatin1(kPasswordVault), username));
    }
    const QString remembered = m_client->hasCredentials()
        ? CredentialStore::retrieve(QString::fromLatin1(kPasswordVault), username)
        : QString{};
    if (!remembered.isEmpty()) {
        // The password is in the keychain, so it is remembered — the box
        // says so, whatever the panel's own default.
        QSignalBlocker block(m_remember);
        m_remember->setChecked(true);
    }
    if (!m_client->hasSession() && m_stay->isChecked()) {
        const QString session =
            CredentialStore::retrieve(QString::fromLatin1(kSessionVault), username);
        if (!session.isEmpty()) {
            if (m_client->username() != username) {
                m_client->setCredentials(username, QString{});
            }
            m_client->restoreSession(session);
        }
    }
    if (m_client->hasCredentials() || m_client->hasSession()) {
        showSignedIn();
    } else {
        showAccountForm();
    }
}

void QrzApplet::refreshAccount()
{
    loadAccount();
}

void QrzApplet::persistSession()
{
    if (!m_stay->isChecked()) { return; }
    const QString key = m_client->sessionKey();
    const QString user = m_client->username();
    if (key.isEmpty() || user.isEmpty()) { return; }
    CredentialStore::store(QString::fromLatin1(kSessionVault), user, key);
}

void QrzApplet::clearSavedSession()
{
    const QString user = m_client->username().isEmpty() ? m_username->text().trimmed()
                                                        : m_client->username();
    if (!user.isEmpty()) {
        CredentialStore::erase(QString::fromLatin1(kSessionVault), user);
    }
}

void QrzApplet::setStay(bool on)
{
    setFlag(kStayKey, on);
    if (on) {
        persistSession();
    } else {
        clearSavedSession();
    }
}

void QrzApplet::beginSignIn()
{
    const QString user = m_username->text().trimmed();
    const QString pass = m_password->text();
    if (user.isEmpty() || pass.isEmpty()) {
        setLoginStatus(tr("Enter your QRZ username and password."), true);
        return;
    }
    AppSettings::instance().setValue(QString::fromLatin1(kUsernameKey), user);
    if (m_remember->isChecked()) {
        CredentialStore::store(QString::fromLatin1(kPasswordVault), user, pass);
    } else {
        // Not remembered: nothing of the password stays behind.
        CredentialStore::erase(QString::fromLatin1(kPasswordVault), user);
    }
    m_client->setCredentials(user, pass);
    m_awaitingSignIn = true;
    setLoginStatus(tr("Signing in…"));
    m_client->signIn();
}

void QrzApplet::showSignedIn()
{
    m_awaitingSignIn = false;
    m_accountForm->setVisible(false);
    m_lookupPane->setVisible(true);
    m_password->clear();
    persistSession();
}

void QrzApplet::showAccountForm(const QString& status)
{
    m_lookupPane->setVisible(false);
    m_resultPane->setVisible(false);
    m_accountForm->setVisible(true);
    if (!status.isEmpty()) {
        setLoginStatus(status, true);
    }
}

void QrzApplet::signOut()
{
    m_awaitingSignIn = false;
    m_pendingCall.clear();
    const QString user = m_client->username().isEmpty() ? m_username->text().trimmed()
                                                        : m_client->username();
    m_password->clear();
    if (!user.isEmpty()) {
        CredentialStore::erase(QString::fromLatin1(kPasswordVault), user);
        CredentialStore::erase(QString::fromLatin1(kSessionVault), user);
    }
    m_client->setCredentials(user, QString{});
    m_client->clearCache();
    clearDetails();
    showAccountForm();
    setLoginStatus(tr("Sign in with your QRZ username and password."));
}

bool QrzApplet::credentialsAvailable() const
{
    return m_client->hasCredentials() || m_client->hasSession();
}

// ── Abfrage ────────────────────────────────────────────────────────

void QrzApplet::lookup(const QString& callsign)
{
    const QString call = Callsigns::normalized(callsign);
    if (m_collapsed) { setCollapsed(false); }
    m_call->setText(call);
    clearDetails();
    if (call.isEmpty()) {
        showFailure(tr("Enter a callsign."));
        return;
    }
    if (!credentialsAvailable()) {
        showAccountForm(tr("Sign in to look up %1, or open it on QRZ.com below.").arg(call));
        m_browserCall->setText(call);
        return;
    }
    setStatus(tr("Looking up %1…").arg(call));
    m_pendingCall = call;
    m_client->lookup(call);
}

void QrzApplet::clearLookup()
{
    m_pendingCall.clear();
    m_call->clear();
    m_resultPane->setVisible(false);
    clearDetails();
    setStatus(tr("Enter a callsign."));
}

void QrzApplet::clearDetails()
{
    m_shownCall.clear();
    m_photo->showPlaceholder(QString{});
    m_photoReason.clear();
    m_photoUrl.clear();
    m_photoNote->clear();
    m_photoNote->setVisible(false);
    m_notice->clear();
    m_notice->setVisible(false);
    m_name->clear();
    m_name->setVisible(false);
    showDetailLines({});
    m_position.reset();
    m_beamStatus->clear();
    m_beamStatus->setVisible(false);
    updateBeam();
}

void QrzApplet::setStatus(const QString& text, bool warn)
{
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty());
    m_status->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; background: transparent; }")
        .arg(QString::fromLatin1(warn ? Style::kAmberWarn : Style::kTextSecondary)));
}

void QrzApplet::setLoginStatus(const QString& text, bool warn)
{
    m_loginStatus->setText(text);
    m_loginStatus->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; background: transparent; }")
        .arg(QString::fromLatin1(warn ? Style::kAmberWarn : Style::kTextSecondary)));
}

void QrzApplet::showDetailLines(const QStringList& lines)
{
    while (m_detailsLayout->count() > 0) {
        const std::unique_ptr<QLayoutItem> item(m_detailsLayout->takeAt(0));
        if (QWidget* old = item->widget()) {
            old->hide();
            old->deleteLater();
        }
    }
    const QRegularExpression emailAddress(
        QStringLiteral("^[A-Z0-9._%+\\-]+@[A-Z0-9.\\-]+\\.[A-Z]{2,}$"),
        QRegularExpression::CaseInsensitiveOption);
    for (const QString& line : lines) {
        auto* label = new QLabel(m_detailsLayout->parentWidget());
        label->setObjectName(QStringLiteral("qrzDetail"));
        label->setWordWrap(true);
        label->setStyleSheet(QStringLiteral(
            "QLabel { color: %1; background: transparent; }"
            "QLabel a { color: %2; text-decoration: none; }")
            .arg(QString::fromLatin1(Style::kTextPrimary),
                 QString::fromLatin1(Style::kAccent)));
        if (emailAddress.match(line.trimmed()).hasMatch()) {
            // The email address opens the mail app (NereusSDR [@5948bb241]).
            const QString address = line.trimmed();
            const QUrl mailto(QStringLiteral("mailto:") + address);
            label->setTextFormat(Qt::RichText);
            label->setTextInteractionFlags(Qt::TextBrowserInteraction);
            label->setOpenExternalLinks(true);
            label->setCursor(Qt::PointingHandCursor);
            label->setText(QStringLiteral("<a href=\"%1\">%2</a>")
                               .arg(mailto.toString(QUrl::FullyEncoded).toHtmlEscaped(),
                                    address.toHtmlEscaped()));
        } else {
            // QRZ's text is somebody else's: never rich text.
            label->setTextFormat(Qt::PlainText);
            label->setTextInteractionFlags(Qt::TextSelectableByMouse);
            label->setText(line);
        }
        m_detailsLayout->addWidget(label);
    }
}

// From NereusSDR QrzApplet.cpp [@5948bb241] recordLines.
QStringList QrzApplet::recordLines(const CallsignInfo& info) const
{
    QStringList lines;
    const auto add = [&lines](const QString& line) {
        if (!line.isEmpty()) {
            lines.append(line);
        }
    };
    add(info.call);
    add(info.attn);
    add(info.street);
    add(qthLine(info));
    add(info.country);
    add(info.grid.isEmpty() ? QString{} : tr("Grid %1").arg(info.grid));
    add(info.licenseClass.isEmpty() ? QString{} : tr("Class %1").arg(licenseName(info.licenseClass)));
    add(info.previousCall.isEmpty() ? QString{} : tr("Was %1").arg(info.previousCall));
    add(info.email);
    add(info.url);
    add(info.qslMgr.isEmpty() ? QString{} : tr("QSL via %1").arg(info.qslMgr));
    // Longpath's record keeps the three QSL ways as yes/no; QRZ's "not
    // said" and "no" both read as no here.
    QStringList ways;
    if (info.eqsl)    { ways.append(QStringLiteral("eQSL")); }
    if (info.mailQsl) { ways.append(tr("Paper QSL")); }
    if (info.lotw)    { ways.append(QStringLiteral("LoTW")); }
    add(ways.isEmpty() ? QString{} : tr("QSL: %1").arg(ways.join(QStringLiteral(" · "))));
    return lines;
}

void QrzApplet::showRecord(const CallsignInfo& info, const QString& notice)
{
    m_resultPane->setVisible(true);
    m_shownCall = info.call.isEmpty() ? Callsigns::normalized(m_call->text()) : info.call;
    const QString name = info.displayName() == info.call ? QString{} : info.displayName();
    m_name->setText(name);
    m_name->setVisible(!name.isEmpty());
    showDetailLines(recordLines(info));
    setStatus(QString{});
    m_notice->setText(notice);
    m_notice->setVisible(!notice.isEmpty());
    m_position = QrzBeam::position(info);
    m_beamStatus->clear();
    m_beamStatus->setVisible(false);
    updateBeam();
    if (!info.imageUrl.trimmed().isEmpty()) {
        askPhoto(info.imageUrl.trimmed());
    } else if (notice.contains(QStringLiteral("subscri"), Qt::CaseInsensitive)) {
        // Non-subscribers get no image field; QRZ's notice says so.
        showPhotoReason(tr("No photo: QRZ shares photos with XML subscribers only."));
    } else {
        showPhotoReason(tr("No photo on file at QRZ."));
    }
    placeCard();
}

void QrzApplet::showFailure(const QString& error)
{
    m_resultPane->setVisible(false);
    clearDetails();
    setStatus(error, true);
}

void QrzApplet::askPhoto(const QString& url)
{
    // Photo only from the XML <image>; never scraped from the callsign
    // page (NereusSDR [@5948bb241], JJ's shape change). StationPhoto
    // refuses anything but https and caps the size.
    m_photoReason.clear();
    m_photoUrl = url;
    m_photoNote->setVisible(false);
    if (m_photoLoader) {
        m_photoLoader(url);
        return;
    }
    m_photo->setUrl(url);
}

void QrzApplet::showPhotoReason(const QString& reason)
{
    m_photoReason = reason;
    m_photoUrl.clear();
    m_photo->showPlaceholder(QString{});
    m_photoNote->setText(reason);
    m_photoNote->setVisible(true);
}

void QrzApplet::openPage(const QString& callsign)
{
    const QString call = Callsigns::normalized(callsign);
    if (call.isEmpty()) {
        return;
    }
    const QByteArray encoded = QUrl::toPercentEncoding(call, "/");
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.qrz.com/db/")
                                   + QString::fromUtf8(encoded)));
}

// ── Strahlrichtung ─────────────────────────────────────────────────

QString QrzApplet::stationGrid() const
{
    if (m_stationGrid) {
        return m_stationGrid().trimmed();
    }
    const AppSettings& s = AppSettings::instance();
    QString grid = s.value(QStringLiteral("StationGridSquare"), QString{}).toString().trimmed();
    if (grid.isEmpty()) {
        grid = s.value(QStringLiteral("User/GridSquare"), QString{}).toString().trimmed();
    }
    return grid;
}

void QrzApplet::updateBeam()
{
    if (!m_beam || !m_turnBeam) {
        return;
    }
    const QString grid = stationGrid();
    const std::optional<QrzBeam::Aim> aim =
        m_position ? QrzBeam::aim(grid, *m_position) : std::nullopt;
    // Unknown is a dash, not a zero (HAUSSTIL Regel 7).
    m_beam->setText(aim ? QrzBeam::aimText(*aim) : QStringLiteral("——"));

    // Greyed with the reason, never hidden: no rotor, then no grid
    // square, then no location. (NereusSDR [@5948bb241])
    QString reason;
    if (!m_rotorReason) {
        reason = noRotorReason();
    } else if (const QString why = m_rotorReason(); !why.isEmpty()) {
        reason = why;
    }
    if (reason.isEmpty() && !isValidGridSquare(grid)) {
        reason = noStationGridReason();
    }
    if (reason.isEmpty() && !m_position) {
        reason = noLocationReason();
    }
    m_turnBeam->setEnabled(reason.isEmpty());
    m_turnBeam->setToolTip(reason);
    // The reason under the beam line too, when a station is shown: a
    // tooltip alone is not seen.
    if (!m_shownCall.isEmpty() && !reason.isEmpty()) {
        m_beamStatus->setText(reason);
        m_beamStatus->setVisible(true);
    } else if (!m_shownCall.isEmpty()) {
        m_beamStatus->clear();
        m_beamStatus->setVisible(false);
    }
}

void QrzApplet::turnBeam()
{
    updateBeam();
    if (!m_turnBeam->isEnabled() || !m_position) {
        return;
    }
    const std::optional<QrzBeam::Aim> aim = QrzBeam::aim(stationGrid(), *m_position);
    if (!aim) {
        return;
    }
    emit turnBeamRequested(aim->shortPathDeg, m_shownCall);
}

// ── Breite ─────────────────────────────────────────────────────────

void QrzApplet::placeCard()
{
    if (!m_card) { return; }
    const QBoxLayout::Direction want = width() >= kSideBySideMinWidth
        ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    if (m_card->direction() != want) {
        m_card->setDirection(want);
    }
}

void QrzApplet::resizeEvent(QResizeEvent* event)
{
    AppletWidget::resizeEvent(event);
    placeCard();
}

// ── Weg aus den Spot-Menüs ─────────────────────────────────────────

QUrl qrzBrowserPageUrl(const QString& call)
{
    // The same URL the spot menus opened before the QRZ panel.
    return QUrl(QStringLiteral("https://www.qrz.com/db/") + call);
}

// From NereusSDR QrzApplet.cpp [@5948bb241] routeQrzLookup.
void routeQrzLookup(const QrzApplet* applet, const QString& call,
                    const std::function<void(const QString&)>& showPanel,
                    const std::function<void(const QUrl&)>& openUrl)
{
    if (applet != nullptr && applet->credentialsAvailable()) {
        showPanel(call);
        return;
    }
    openUrl(qrzBrowserPageUrl(call));
}

} // namespace Longpath
