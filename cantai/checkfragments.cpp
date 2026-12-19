// SPDX-License-Identifier: GPL-3.0-only
// Regression tests for the Windows bundle. Use generated metadata only.
#include <QTemporaryDir>
#include <cstdio>
#include "../src/playback/qml/MuseScore/Playback/cantaifragments.h"

using namespace mu::playback::cantai;

static bool check(const char* label, const QJsonObject& segment, const std::vector<Note>& score, bool expected,
                  bool sameContent = false)
{
    QTemporaryDir dir;
    if (!dir.isValid()) {
        return false;
    }
    const QJsonArray rows { QJsonObject { { "segment", segment } } };
    const auto json = QJsonDocument(QJsonObject { { "response", rows } }).toJson();
    QFile file(dir.filePath("1.json"));
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size()) {
        return false;
    }
    file.close();
    const auto inv = readPrepared(dir.path());
    if (inv.phrases.size() != 1) {
        return false;
    }
    const auto& phrase = inv.phrases.front();
    const bool matched = phrase.notes.size() == score.size() && match(phrase, score, sameContent) == 0;
    if (matched != expected || phrase.frameCounts.empty() || !phrase.preRollMs.contains(100)) {
        std::fprintf(stderr, "Cantai fragment check failed: %s\n", label);
        return false;
    }
    return true;
}

int main()
{
    const std::vector<Note> notes { { 1, 2, 60 }, { 2, 3, 62 }, { 3, 5, 64 } };
    QJsonObject single {
        { "note_seq", "0 60 62 64 64 0" }, { "note_slur", "0 0 1 1 0 0" },
        { "ph_num", "1 1 1 1" }, { "ph_seq", "SP a m SP" },
        { "note_dur", "0.1 1.01 0.99 2.0 0.099 0.101" },
        { "offset", 1.0 }, { "duration", 4.3 }, { "pst", -0.1 }
    };
    auto doubled = single;
    doubled["ph_num"] = "1 2 2 1";
    doubled["ph_seq"] = "SP a a m m SP";
    doubled["note_dur"] = "0.1 1 1 2 0.203 0.097";
    doubled["duration"] = 4.4;
    auto plain = single;
    plain["note_slur"] = "0 0 0 0 0 0";
    plain["ph_num"] = "1 1 1 1 1 1";
    plain["ph_seq"] = "SP a a a n SP";
    auto vowel = single;
    vowel["ph_seq"] = "SP a u SP";
    auto repeated = notes;
    repeated.push_back({ 5, 5.099, 64 });
    auto changed = notes;
    changed[1].pitch = 61;
    auto continuation = single;
    continuation["note_slur"] = "0 0 1 0 1 0";
    auto malformed = doubled;
    malformed["ph_num"] = "1 1 2 1";
    auto longNote = single;
    longNote["note_dur"] = "0.1 1 1 2 0.5 0.1";
    longNote["duration"] = 4.7;
    auto newPitch = single;
    newPitch["note_seq"] = "0 60 62 64 65 0";
    auto finalCluster = doubled;
    finalCluster["ph_seq"] = "SP a a v r SP";
    auto finalVowel = doubled;
    finalVowel["ph_seq"] = "SP a a v e SP";

    auto breath = notes;
    breath.back().breath = true;
    auto shortEnding = plain;
    shortEnding["note_dur"] = "0.1 1 1 1.58 0.1 0.1";
    shortEnding["duration"] = 3.88;
    auto truncated = plain;
    truncated["note_dur"] = "0.1 1 1 1.2 0.1 0.1";
    truncated["duration"] = 3.5;
    auto late = plain;
    late["note_dur"] = "0.1 1 1 2.42 0.1 0.1";
    late["duration"] = 4.72;
    auto wrongPitch = breath;
    wrongPitch.back().pitch = 62;
    auto interior = plain;
    interior["note_dur"] = "0.1 1 0.58 2.42 0.1 0.1";
    auto interiorBreath = notes;
    interiorBreath[1].breath = true;
    const bool ok = check("melisma with one consonant", single, notes, true)
                    && check("melisma with two consonants", doubled, notes, true)
                    && check("syllabic phrase", plain, notes, true)
                    && check("changed melody", single, changed, false)
                    && check("short repeated vowel", vowel, repeated, true)
                    && check("continued syllable", continuation, repeated, true)
                    && check("inconsistent phone count", malformed, notes, false)
                    && check("long note", longNote, notes, false)
                    && check("other pitch", newPitch, notes, false)
                    && check("final v r", finalCluster, notes, true)
                    && check("v followed by a vowel", finalVowel, notes, false)
                    && check("short release at a breath", shortEnding, breath, true, true)
                    && check("unknown take", shortEnding, breath, false)
                    && check("no breath", shortEnding, notes, false, true)
                    && check("truncated note", truncated, breath, false, true)
                    && check("late release", late, breath, false, true)
                    && check("wrong pitch at breath", shortEnding, wrongPitch, false, true)
                    && check("interior breath", interior, interiorBreath, false, true);
    if (ok) {
        std::puts("Cantai fragment checks passed");
    }
    return ok ? 0 : 1;
}
