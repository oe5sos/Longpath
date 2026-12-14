"""Der woechentliche Veroeffentlichungslauf (scripts/weekly_release.py).

Betreiber 2026-11-29: "einmal nachts - aber es reicht einmal pro woche!!!!
ausser ich sage es". Hier steht, WANN veroeffentlicht wird und was dabei in
CMakeLists.txt und CHANGELOG.md geschrieben wird -- ohne Netz.
"""
import subprocess
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))

import weekly_release as wr  # noqa: E402


def test_next_version_is_one_patch_above_everything_known():
    assert wr.next_version(["v0.11.0", "v0.9.0"], "0.11.0") == "0.11.1"
    # Ein Tag ohne Veroeffentlichung (Bau gescheitert) verbraucht die Nummer.
    assert wr.next_version(["v0.11.0", "v0.11.1"], "0.11.1") == "0.11.2"
    # Zahlen, nicht Zeichenketten: 0.11.9 -> 0.11.10, nicht unter 0.9.
    assert wr.next_version(["v0.11.9", "v0.9.30"], "0.11.9") == "0.11.10"
    # CMake kann schon weiter sein als die Tags.
    assert wr.next_version(["v0.11.0"], "0.12.0") == "0.12.1"
    # Vorabfassungen zaehlen nicht als Nummer.
    assert wr.next_version(["v0.11.0", "v0.13.0-rc1"], "0.11.0") == "0.11.1"


def test_a_wanted_version_must_be_new_and_well_formed():
    assert wr.next_version(["v0.11.0"], "0.11.0", "0.12.0") == "0.12.0"
    for bad in ("0.11.0", "0.10.5", "0.12", "v0.12.0", "0.12.0-rc1", "x"):
        with pytest.raises(ValueError):
            wr.next_version(["v0.11.0"], "0.11.0", bad)


def test_nothing_new_means_no_release():
    assert wr.decide([], [], lambda sha: True)[0] is False
    # Nur der eigene Nummern-Eintrag seit der letzten Veroeffentlichung.
    own = [("a1", "Fassung 0.11.1 (automatisch)")]
    ok, why = wr.decide(own, own, lambda sha: True)
    assert not ok
    assert "nothing new" in why


def test_only_a_green_main_is_released():
    changes = [("b2", "Panadapter: Fehler behoben (#7)")]
    asked = []

    def red(sha):
        asked.append(sha)
        return False

    ok, why = wr.decide(changes, changes, red)
    assert not ok
    assert asked == ["b2"]
    assert "b2" in why
    assert wr.decide(changes, changes, lambda sha: True)[0] is True


def test_the_check_asks_about_the_commit_main_was_tested_at():
    # Bei einem Zusammenfuehr-Commit lief die Pruefung auf IHM, nicht auf den
    # Staenden im Zweig; der eigene Nummern-Eintrag hat gar keine.
    first_parent = [("own", "Fassung 0.11.1 (automatisch)"),
                    ("merge", "Merge pull request #8 from x/y")]
    commits = [("own", "Fassung 0.11.1 (automatisch)"),
               ("inner", "Neues im Zweig")]
    asked = []
    wr.decide(commits, first_parent, lambda sha: asked.append(sha) or True)
    assert asked == ["merge"]


def test_once_a_week_unless_asked_for():
    now = "2026-12-06T21:17:00Z"
    # Der Zeitplan setzt aus, wenn in dieser Woche schon veroeffentlicht
    # wurde (von Hand, "ausser ich sage es").
    assert wr.too_soon("2026-12-03T10:00:00Z", now)
    # Der Bau vom letzten Lauf wurde erst Stunden spaeter freigegeben: eine
    # Woche danach muss der Zeitplan trotzdem wieder duerfen.
    assert not wr.too_soon("2026-11-30T06:00:00Z", now)
    changes = [("b2", "Neu")]
    ok, why = wr.decide(changes, changes, lambda sha: True, hold="running")
    assert not ok
    assert why == "running"


def test_notes_list_the_changes_without_release_entries():
    text = wr.changelog_section(
        "0.11.1", "2026-12-06",
        ["Neu A (#1)", "Fassung 0.11.0 (#484)", "Neu B"])
    assert text.startswith("## [0.11.1] - 2026-12-06\n")
    assert "- Neu A (#1)\n" in text
    assert "- Neu B\n" in text
    assert "Fassung 0.11.0" not in text


def test_long_notes_are_cut_and_say_so():
    text = wr.changelog_section("1.0.0", "2026-12-06",
                                [f"Stand {i}" for i in range(130)], limit=100)
    assert text.count("\n- Stand ") == 100
    assert "30 weitere" in text


def test_the_section_goes_above_the_newest_one():
    old = "# Changelog\n\n## [0.11.0] - 2026-11-18\n\nAlt.\n"
    new = wr.insert_changelog(old, "## [0.11.1] - 2026-12-06\n\n- Neu\n")
    assert new.index("[0.11.1]") < new.index("[0.11.0]")
    assert new.startswith("# Changelog\n\n## [0.11.1]")
    assert new.endswith("## [0.11.0] - 2026-11-18\n\nAlt.\n")
    with pytest.raises(ValueError):
        wr.insert_changelog("# Changelog\n", "## [0.11.1]\n")


def test_the_version_in_cmake_is_replaced_exactly_once():
    text = "cmake_minimum_required(VERSION 3.20)\nproject(Longpath VERSION 0.11.0 LANGUAGES C CXX)\n"
    new = wr.bump_cmake(text, "0.11.1")
    assert "project(Longpath VERSION 0.11.1 LANGUAGES C CXX)" in new
    assert "cmake_minimum_required(VERSION 3.20)" in new
    assert wr.cmake_version(new) == "0.11.1"
    with pytest.raises(ValueError):
        wr.bump_cmake("project(Other VERSION 1.0.0)\n", "0.11.1")


def test_the_real_files_can_be_edited():
    root = Path(__file__).resolve().parents[2]
    cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8")
    changelog = (root / "CHANGELOG.md").read_text(encoding="utf-8")
    assert wr.cmake_version(wr.bump_cmake(cmake, "99.0.0")) == "99.0.0"
    assert "## [99.0.0]" in wr.insert_changelog(changelog, "## [99.0.0] - x\n\n- y\n")


def test_tags_of_another_project_do_not_count(tmp_path, monkeypatch):
    def git(*args):
        subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t",
                        "-c", "commit.gpgsign=false", "-c", "tag.gpgsign=false",
                        *args], cwd=tmp_path, check=True, capture_output=True)
    git("init", "-q", "-b", "main")
    git("commit", "-q", "--allow-empty", "-m", "eigen")
    git("tag", "v0.11.0")
    git("checkout", "-q", "-b", "fremd")
    git("commit", "-q", "--allow-empty", "-m", "Ursprung")
    git("tag", "v2026.11.1")
    git("checkout", "-q", "main")
    monkeypatch.setattr(wr, "ROOT", tmp_path)
    assert wr.own_tags() == ["v0.11.0"]


def test_the_workflows_fit_together():
    root = Path(__file__).resolve().parents[2] / ".github" / "workflows"
    weekly = (root / "weekly-release.yml").read_text(encoding="utf-8")
    release = (root / "release.yml").read_text(encoding="utf-8")
    # Einmal pro Woche, nicht oefter -- und von Hand ausloesbar.
    crons = [l for l in weekly.splitlines() if "cron:" in l]
    assert len(crons) == 1
    fields = crons[0].split("'")[1].split()
    assert len(fields) == 5 and fields[2] == "*" and fields[3] == "*"
    assert fields[4].isdigit(), "genau ein Wochentag"
    assert fields[0].isdigit() and fields[1].isdigit()
    assert "workflow_dispatch:" in weekly
    # Der Lauf stoesst den Bau an und laesst ihn selbst freigeben.
    assert "gh workflow run release.yml" in weekly
    assert "-f publish=true" in weekly
    assert "publish:" in release
    assert "--draft=false" in release
    # Von Hand oder per Tag bleibt es beim Entwurf.
    assert "inputs.publish" in release
