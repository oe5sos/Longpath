#pragma once

// =================================================================
// src/core/strip/StripSettings.h  (Longpath)
// =================================================================
//
// Longpath-original.
//
// Save and restore the channel strip.
//
// Without this the strip is a toy: every setting is lost on restart, so
// an operator spends twenty minutes finding a sound and then never has
// it again. AetherSDR solves the same problem with a preset library
// (ChannelStripPresets); this is the layer below that — one current
// state, always saved, so the radio comes up sounding the way it did
// when it was switched off. Named presets can sit on top later.
//
// Two things deliberately do NOT persist:
//
//   The master switch. It loads off, every time. A strip that comes
//   back on by itself is a strip that changes the operator's transmit
//   audio without them present to hear it — the same reasoning that
//   makes MON load off in TransmitModel.
//
//   Nothing about the radio. These are stage parameters and nothing
//   else; no gain that could reach the modulator by another route.
//
// Everything is written under one prefix and read back with the DSP's
// own defaults as fallbacks, so a settings file from before this
// existed — or one that has been hand-edited into nonsense — produces
// the stage's own default rather than a zero.
//
// =================================================================
// Modification history (Longpath):
//   2026-08-08 — Created in C++20/Qt6 for NereusSDR by Martin Fischer,
//                 AI-assisted via Anthropic Claude (Cowork).
// =================================================================

#include <QString>
#include <QStringList>
#include <QVector>

namespace Longpath {

class StripChain;

namespace StripSettings {

// The prefix every key sits under, exposed so a support bundle or a
// settings-hygiene pass can find them as a group.
inline constexpr char kPrefix[] = "ChannelStrip/";

// Write the chain's current state. Cheap enough to call on every
// control change; AppSettings coalesces its own disk writes.
void save(const StripChain& chain);

// Read it back into a prepared chain. Stage parameters and per-stage
// enables are restored; the master switch is not — see the header note.
void restore(StripChain& chain);

// Alle Parameter einer Kette in eine andere, ohne die Einstellungen
// anzufassen. Fuer den Mithoerer, der eine eigene Kette hat und sie
// SOFORT nachziehen muss -- nicht erst, wenn jemand die Maus
// loslaesst. Ohne Hauptschalter und ohne Einschuebe; Begruendung in
// der .cpp. Nur vom Bedienfaden.
void copyParameters(const StripChain& from, StripChain& to);

// ── The operator's own presets ───────────────────────────────────────
//
// Stored through exactly the same reader and writer as the live
// settings, under their own prefix. One code path means a preset can
// never hold a different set of fields from the live state.

QStringList userPresetNames();

// ── Mitgelieferte Profile ────────────────────────────────────────────
//
// Sie liegen als Werte in StripShippedProfiles.inc. Gewaehlt
// wird eines, indem es als EIGENES Profil uebernommen wird: danach ist
// es wie jedes andere aenderbar und loeschbar.
QStringList shippedProfileNames();

// Legt das Profil unter seinem Namen an, falls es noch keines dieses
// Namens gibt. Ein vorhandenes bleibt unberuehrt.
bool installShippedProfile(const QString& name);

// Kennungen der Plugins, die das Profil verlangt und die nach dem Laden
// nicht in der Kette sitzen (also auf diesem Rechner fehlen).
QStringList missingPlugins(const QString& name, const StripChain& chain);

// Der Name des zuletzt gewaehlten oder gespeicherten Profils, fuer die
// Anzeige im TX-Feld. Leer, solange noch keines gewaehlt wurde.
// Die TX-Bandbreite, die zu einem Profil gehoert. saveUserPreset() loescht
// sie; wer das Funkgeraet kennt, setzt sie danach. Ein mitgeliefertes
// Profil hat eine Vorgabe, auch wenn es schon vor dieser Regel angelegt war.
void setPresetBandwidth(const QString& name, int lowHz, int highHz);
bool presetBandwidth(const QString& name, int& lowHz, int& highHz);

QString activePresetName();
void setActivePresetName(const QString& name);

// Saves under `name`, overwriting an existing one of that name. Refuses
// an empty name or one containing a slash. Returns false on refusal.
bool saveUserPreset(const QString& name, const StripChain& chain);

// Loads a saved preset into the chain. Like the built-ins, this never
// touches the master switch.
bool applyUserPreset(const QString& name, StripChain& chain);

bool removeUserPreset(const QString& name);

// ── Starting points ──────────────────────────────────────────────────
//
// Three built-in settings, because the honest answer to "what should I
// set all this to" is not a manual. Each one is a whole chain, and each
// says out loud what it is for; the operator adjusts from there rather
// than from eight stages at their defaults.
//
// They are starting points and named as such. A preset that claims to
// be the right answer for every voice and every microphone is a preset
// that will be wrong for most of them.
struct Preset {
    QString name;
    QString description;
};

QVector<Preset> builtInPresets();

// Apply one by name. Sets every stage's parameters and which stages are
// on, but never the master switch — the operator decides when the strip
// goes into circuit, not a preset.
bool applyBuiltIn(const QString& name, StripChain& chain);

} // namespace StripSettings
} // namespace Longpath
