#!/usr/bin/env python3
"""Einmal pro Woche eine neue Longpath-Fassung -- die Entscheidung und die
zwei Dateien, die dafuer geaendert werden.

Betreiber 2026-11-29: "ich will, dass jede aenderung von mir, die auf github
ersichtlicht ist, dann fuer alle anderen auch ... zum automatischen download
bereit steht" und dann "eimal nachts - aber es reicht einmal pro woche!!!!
ausser ich sage es".

Aufgerufen von .github/workflows/weekly-release.yml:

    python3 scripts/weekly_release.py --repo OWNER/NAME [--version X.Y.Z]
                                      [--scheduled] [--dry-run]

Veroeffentlicht wird nur, wenn seit der letzten Veroeffentlichung etwas auf
den Hauptzweig gekommen ist UND dessen Pruefung (ci.yml) gruen war. Dann
bekommen CMakeLists.txt die neue Nummer und CHANGELOG.md einen Abschnitt;
Commit, Tag und Bau macht der Workflow.

Ohne Netz geprueft in tests/compliance/test_weekly_release.py.
"""
from __future__ import annotations

import argparse
import datetime
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

_VERSION = re.compile(r"^(\d+)\.(\d+)\.(\d+)$")
_CMAKE = re.compile(r"(project\(Longpath VERSION )(\d+\.\d+\.\d+)")
# "Fassung 0.11.0 (#484)", "Fassung 0.11.1 (automatisch)"
_RELEASE_SUBJECT = re.compile(r"^Fassung \d+\.\d+\.\d+\b")


def _parse(version: str):
    m = _VERSION.match(version)
    return tuple(int(p) for p in m.groups()) if m else None


def next_version(tags, cmake: str, wanted: str | None = None) -> str:
    """Eine Patch-Stufe ueber allem, was es schon gibt -- oder die verlangte
    Nummer, wenn sie hoeher ist als alles."""
    known = [_parse(t[1:]) for t in tags if t.startswith("v")]
    known.append(_parse(cmake))
    highest = max(k for k in known if k is not None)
    if wanted:
        number = _parse(wanted)
        if number is None:
            raise ValueError(f"version '{wanted}' is not MAJOR.MINOR.PATCH")
        if number <= highest:
            raise ValueError(f"version {wanted} is not higher than "
                             f"{'.'.join(map(str, highest))}")
        return wanted
    return f"{highest[0]}.{highest[1]}.{highest[2] + 1}"


def is_release_commit(subject: str) -> bool:
    return bool(_RELEASE_SUBJECT.match(subject))


def too_soon(published: str, now: str, days: int = 5) -> bool:
    """War die letzte Veroeffentlichung vor weniger als `days` Tagen? Fuenf,
    nicht sieben: freigegeben wird erst Stunden nach dem Lauf, und GitHub
    startet Zeitplaene verspaetet."""
    def read(text):
        return datetime.datetime.fromisoformat(text.replace("Z", "+00:00"))
    return read(now) - read(published) < datetime.timedelta(days=days)


def decide(commits, first_parent, is_green, hold: str = ""):
    """(ja/nein, Begruendung). `commits` und `first_parent` sind
    (sha, Betreff)-Paare seit der letzten Veroeffentlichung, neueste zuerst;
    `first_parent` nur die Staende, auf denen main selbst stand. `hold` ist
    ein Grund, jetzt nicht zu veroeffentlichen."""
    if hold:
        return False, hold
    if not [c for c in commits if not is_release_commit(c[1])]:
        return False, "nothing new since the last release"
    tested = [c for c in first_parent if not is_release_commit(c[1])]
    if not tested:
        return False, "nothing new since the last release"
    sha = tested[0][0]
    if not is_green(sha):
        return False, f"the checks (ci.yml) for {sha} are not green"
    return True, f"releasing the changes up to {sha}"


def changelog_section(version: str, date: str, subjects, limit: int = 100) -> str:
    changes = [s for s in subjects if not is_release_commit(s)]
    lines = [f"## [{version}] - {date}", "",
             f"Wöchentliche Fassung: {len(changes)} Änderungen seit der "
             "vorigen Veröffentlichung.", ""]
    lines += [f"- {s}" for s in changes[:limit]]
    if len(changes) > limit:
        lines.append(f"- ... und {len(changes) - limit} weitere")
    return "\n".join(lines) + "\n"


def insert_changelog(text: str, section: str) -> str:
    at = text.find("\n## [")
    if at < 0:
        raise ValueError("CHANGELOG.md has no '## [version]' heading")
    return text[:at + 1] + section + "\n" + text[at + 1:]


def cmake_version(text: str) -> str:
    m = _CMAKE.search(text)
    if not m:
        raise ValueError("no 'project(Longpath VERSION x.y.z' in CMakeLists.txt")
    return m.group(2)


def bump_cmake(text: str, version: str) -> str:
    new, count = _CMAKE.subn(lambda m: m.group(1) + version, text)
    if count != 1:
        raise ValueError(f"expected exactly one Longpath version, found {count}")
    return new


# -- ab hier: Netz und Dateien ------------------------------------------

def _run(*args: str) -> str:
    return subprocess.run(args, cwd=ROOT, check=True, capture_output=True,
                          text=True).stdout


def _log(since: str, *flags: str):
    out = _run("git", "log", *flags, "--format=%H%x09%s", f"{since}..HEAD")
    return [tuple(line.split("\t", 1)) for line in out.splitlines() if line]


def own_tags():
    """Nur Tags, die auf unserem Stand liegen. Wer das Ursprungsprojekt als
    zweite Quelle holt, hat auch dessen Nummern im Archiv (2026.11.1)."""
    return _run("git", "tag", "--merged", "HEAD", "--list", "v*").split()


def _is_green(repo: str, sha: str) -> bool:
    runs = json.loads(_run("gh", "run", "list", "-R", repo, "--workflow",
                           "ci.yml", "--commit", sha, "--json", "conclusion"))
    return any(r["conclusion"] == "success" for r in runs)


def _output(**values: str) -> None:
    path = os.environ.get("GITHUB_OUTPUT")
    if path:
        with open(path, "a", encoding="utf-8") as f:
            for key, value in values.items():
                f.write(f"{key}={value}\n")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--repo", required=True)
    ap.add_argument("--version", default="")
    ap.add_argument("--scheduled", action="store_true",
                    help="timed run: at most one release a week")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args(argv)

    # Die letzte FREIGEGEBENE Veroeffentlichung: ein Entwurf, dessen Bau
    # gescheitert ist, zaehlt nicht -- seine Aenderungen sind noch offen.
    latest = json.loads(_run("gh", "release", "view", "-R", args.repo,
                             "--json", "tagName,publishedAt"))
    last = latest["tagName"]
    now = datetime.datetime.now(datetime.timezone.utc).isoformat()
    runs = json.loads(_run("gh", "run", "list", "-R", args.repo, "--workflow",
                           "release.yml", "--limit", "10", "--json", "status"))
    hold = ""
    if any(r["status"] != "completed" for r in runs):
        hold = "a release build is already running"
    elif args.scheduled and too_soon(latest["publishedAt"], now):
        hold = f"{last} was published less than five days ago"
    commits = _log(last, "--no-merges")
    ok, why = decide(commits, _log(last, "--first-parent"),
                     lambda sha: _is_green(args.repo, sha), hold)
    print(f"last release: {last}")
    print(why)
    if not ok:
        _output(release="false")
        return 0

    cmake_path = ROOT / "CMakeLists.txt"
    changelog_path = ROOT / "CHANGELOG.md"
    cmake = cmake_path.read_text(encoding="utf-8")
    version = next_version(own_tags(), cmake_version(cmake), args.version or None)
    today = datetime.datetime.now(datetime.timezone.utc).date().isoformat()
    section = changelog_section(version, today, [s for _, s in commits])
    print(f"next version: {version}\n")
    print(section)

    if not args.dry_run:
        cmake_path.write_text(bump_cmake(cmake, version), encoding="utf-8")
        changelog_path.write_text(
            insert_changelog(changelog_path.read_text(encoding="utf-8"), section),
            encoding="utf-8")
    _output(release="false" if args.dry_run else "true",
            version=version, tag=f"v{version}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
