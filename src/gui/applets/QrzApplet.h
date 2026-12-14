#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// src/gui/applets/QrzApplet.h  (Longpath)
// =================================================================
//
// QRZ lookup panel (widget id "Qrz", title "QRZ"). A lookup from a spot
// menu, the panadapter or this panel fills the card: name, address,
// grid, class, QSL ways, the photo from the XML record, the beam
// heading and distance from this station's grid square, Turn beam.
//
// --- From NereusSDR src/gui/applets/QrzApplet.{h,cpp} [@5948bb241] ---
//
//   Copyright (C) 2026  Brian Sutton (W4KZO)
//   Copyright (C) 2026  J.J. Boyd (KG4VCF)
//       — NereusSDR, https://github.com/boydsoftprez/NereusSDR
//         (GPL-3.0-or-later). Upstream PR #824 (funsutton/feat/qrz-lookup),
//         released in NereusSDR v2026.12.0. The upstream file is marked
//         "NereusSDR-original" (no Thetis code in it).
//
//   Upstream history, condensed (authors as upstream names them):
//     2026-11-30  New; login is the only view until the session starts;
//                 photo beside the details; the card shows the full-record
//                 fields QRZ returns — Brian Sutton (W4KZO), AI-assisted
//                 via xAI Grok.
//     2026-11-30  Review fixes; Remember password; no callsign-page
//                 download (photo only from the XML image, with a reason
//                 sentence when there is none); routeQrzLookup and
//                 qrzBrowserPageUrl; the beam line and Turn beam —
//                 J.J. Boyd (KG4VCF), AI-assisted via Anthropic Claude Code.
//     2026-12-01  Stay logged in keeps the QRZ session key and restores it
//                 with no password — Brian Sutton (W4KZO), AI-assisted via
//                 xAI Grok; noLocationReason wording — Brian Sutton
//                 (W4KZO), AI-assisted via Anthropic Claude Code;
//                 m_panelLookupPending — J.J. Boyd (KG4VCF), AI-assisted
//                 via Claude Code.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-04 — Ported from NereusSDR by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude Code. Differences from
//                 upstream, each for a Longpath reason:
//                 · No client of its own: the window's one QrzClient, the
//                   same the Rotor/Log panel and the logbook use — one
//                   session, one cache, one account.
//                 · The password and the session key go to the keychain
//                   (CredentialStore "qrz.password" / "qrz.session"),
//                   never to the settings file; the username stays where
//                   the QRZ account dialog keeps it ("QrzUsername").
//                 · The photo is Longpath's StationPhoto (https only,
//                   size cap, disk cache beside the log).
//                 · Turn beam goes to the Rotor/Log panel's rotor
//                   (turnBeamRequested), not to a RotorCommandSink.
//                 · Account and Stay logged in sit behind the ⚙ in the
//                   panel head; the collapse arrow sits in the head too.
//                 · Hausstil colours: no strong red, no selection blue;
//                   the card puts the photo under the text when narrow.
//                 · A saved login does not sign in on show: the first
//                   lookup does, as everywhere else in Longpath.
// =================================================================

#include "AppletWidget.h"

#include "core/CallsignInfo.h"
#include "core/QrzBeam.h"

#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <optional>

class QBoxLayout;
class QCheckBox;
class QFrame;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QToolButton;
class QVBoxLayout;
class QWidget;

namespace Longpath {

class QrzClient;
class StationPhoto;

class QrzApplet : public AppletWidget {
    Q_OBJECT
public:
    // `client` is the window's shared QRZ client and is not owned. With
    // none (tests), the panel makes its own.
    explicit QrzApplet(RadioModel* model, QrzClient* client = nullptr,
                       QWidget* parent = nullptr);

    QString appletId() const override { return QStringLiteral("Qrz"); }
    QString appletTitle() const override { return QStringLiteral("QRZ"); }
    void syncFromModel() override {}

    bool hasExtendedSettings() const override { return true; }
    void openExtendedSettings() override;
    QWidget* kopfleistenWidget() override;

    // Looks the call up and shows the result on this panel.
    void lookup(const QString& callsign);
    QrzClient* client() const { return m_client; }

    // A username and password, or a saved QRZ session, are at hand.
    bool credentialsAvailable() const;

    // The QRZ account dialog changed the username or password: show the
    // account the client now has.
    void refreshAccount();

    // Collapsed to its head (persisted under "QrzPanelCollapsed").
    bool isCollapsed() const { return m_collapsed; }
    void setCollapsed(bool collapsed);

    // This station's grid square for the beam line. The default reads
    // StationGridSquare, then User/GridSquare.
    void setStationGrid(std::function<QString()> grid) { m_stationGrid = std::move(grid); }
    // Whether Turn beam can reach a rotor: empty when it can, else the
    // reason shown on the greyed button. Without one the button is
    // greyed with "No rotator connected.".
    void setRotorAvailability(std::function<QString()> reasonIfNot)
    {
        m_rotorReason = std::move(reasonIfNot);
        updateBeam();
    }

    static QString noLocationReason() { return tr("QRZ has no location for this callsign."); }
    static QString noStationGridReason() { return tr("Set your grid square in Setup to aim the beam."); }
    static QString noRotorReason() { return tr("No rotator connected."); }

    // ── For the test bench ──────────────────────────────────────────
    // Replaces StationPhoto::setUrl, so a test never fetches a picture.
    void setPhotoLoaderForTest(std::function<void(const QString& url)> load)
    {
        m_photoLoader = std::move(load);
    }
    // The sentence shown where the photo would be, or empty while a
    // photo is asked for or none has been.
    QString photoReasonForTest() const { return m_photoReason; }
    QString photoUrlForTest() const { return m_photoUrl; }
    QMenu* buildSettingsMenuForTest() { return buildSettingsMenu(); }

signals:
    // Turn beam: the short-path heading to the shown station.
    void turnBeamRequested(double bearingDeg, const QString& call);
    // ⚙ › QRZ account…: the window's account dialog.
    void accountDialogRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void buildUi();
    QMenu* buildSettingsMenu();
    void loadAccount();
    void persistSession();
    void clearSavedSession();
    void beginSignIn();
    void showSignedIn();
    void showAccountForm(const QString& status = {});
    void signOut();
    void setStay(bool on);
    void showRecord(const CallsignInfo& info, const QString& notice);
    void showFailure(const QString& error);
    void clearDetails();
    void clearLookup();
    void setStatus(const QString& text, bool warn = false);
    void setLoginStatus(const QString& text, bool warn = false);
    void showDetailLines(const QStringList& lines);
    QStringList recordLines(const CallsignInfo& info) const;
    void askPhoto(const QString& url);
    void showPhotoReason(const QString& reason);
    void openPage(const QString& callsign);
    QString stationGrid() const;
    void updateBeam();
    void turnBeam();
    void placeCard();

    QrzClient* m_client{nullptr};

    QWidget*     m_body{nullptr};
    QWidget*     m_lookupPane{nullptr};
    QLineEdit*   m_call{nullptr};
    QPushButton* m_lookupButton{nullptr};
    QLabel*      m_status{nullptr};
    QWidget*     m_resultPane{nullptr};
    QBoxLayout*  m_card{nullptr};
    QLabel*      m_name{nullptr};
    QVBoxLayout* m_detailsLayout{nullptr};
    StationPhoto* m_photo{nullptr};
    QLabel*      m_photoNote{nullptr};
    QLabel*      m_notice{nullptr};
    QLabel*      m_beam{nullptr};
    QPushButton* m_turnBeam{nullptr};
    QLabel*      m_beamStatus{nullptr};
    QPushButton* m_openPage{nullptr};

    QFrame*      m_accountForm{nullptr};
    QLineEdit*   m_username{nullptr};
    QLineEdit*   m_password{nullptr};
    QCheckBox*   m_remember{nullptr};
    QCheckBox*   m_stay{nullptr};
    QLabel*      m_loginStatus{nullptr};
    QLineEdit*   m_browserCall{nullptr};

    QToolButton* m_collapseButton{nullptr};
    bool         m_collapsed{false};

    // The call this panel asked for and still waits on. Answers for
    // other calls (the Rotor/Log panel's own lookups on the same
    // client) are not this panel's.
    QString      m_pendingCall;
    // lookupFailed follows sessionExpired for the same reply. The form
    // is already up, so that failure does not paint over it.
    bool         m_sessionJustExpired{false};
    bool         m_awaitingSignIn{false};
    QString      m_shownCall;
    std::optional<GeoPoint> m_position;

    std::function<QString()> m_stationGrid;
    std::function<QString()> m_rotorReason;
    std::function<void(const QString&)> m_photoLoader;
    QString m_photoReason;
    QString m_photoUrl;
};

// The call's QRZ page in a browser, in the form Lookup on QRZ used
// before this panel existed.
QUrl qrzBrowserPageUrl(const QString& call);

// Lookup on QRZ from a spot menu. With a username and password (or a
// saved session) at hand, showPanel(call) looks it up on the panel;
// otherwise openUrl gets the call's QRZ page. A null applet always
// opens the page.
void routeQrzLookup(const QrzApplet* applet, const QString& call,
                    const std::function<void(const QString&)>& showPanel,
                    const std::function<void(const QUrl&)>& openUrl);

} // namespace Longpath
