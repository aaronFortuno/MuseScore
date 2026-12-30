// SPDX-License-Identifier: GPL-3.0-only
// Regression tests for the Windows bundle. Use generated metadata only.
#include <QTemporaryDir>
#include <cstdio>
#include "../src/playback/qml/MuseScore/Playback/cantaiindex.h"
#include "../src/playback/qml/MuseScore/Playback/cantaidocument.h"

using namespace mu::playback::cantai;

static bool check(const char* label, const QJsonObject& segment, const std::vector<Note>& score, bool expected,
                  bool sameContent = false, bool inferredGlide = false)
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
    if (phrase.inferredGlide != inferredGlide) {
        std::fprintf(stderr, "Unexpected glide classification in %s\n", label);
        return false;
    }
    const bool matched = phrase.notes.size() == score.size() && match(phrase, score, sameContent) == 0;
    if (matched != expected || phrase.timings.size() != 1 || phrase.timings.begin()->second != 100) {
        std::fprintf(stderr, "Cantai fragment check failed: %s\n", label);
        return false;
    }
    return true;
}

static bool checkDiagnostics()
{
    const std::vector<Note> notes { { 1, 2, 60 }, { 2, 3, 62 } };
    Inventory inv;
    const auto expect = [&](TakeIssue expected) {
        return checkWave(inv, notes, true, 44100, 100) == expected;
    };
    if (checkContent("a/b", "a/c") != TakeIssue::Lyrics || checkContent("a/b", "c/b") != TakeIssue::Notes
        || checkContent("a/b", "") != TakeIssue::Range || checkContent("a/b", "a/b") != TakeIssue::Ready
        || checkContent("", "a/b") != TakeIssue::Ready || !expect(TakeIssue::Metadata)) {
        return false;
    }
    Phrase p;
    p.offset = 1;
    p.notes = notes;
    p.notes.pop_back();
    inv.phrases.push_back(p);
    if (!expect(TakeIssue::Count)) {
        return false;
    }
    p.notes.push_back({ 2, 3, 63 });
    inv.phrases.push_back(p);
    if (!expect(TakeIssue::Melody)) {
        return false;
    }
    p.notes = notes;
    inv.phrases.push_back(p);
    if (!expect(TakeIssue::Metadata)) {
        return false;
    }
    p.timings = { { 44100, 99 } };
    inv.phrases.push_back(p);
    if (!expect(TakeIssue::Wave)) {
        return false;
    }
    // A length from one phrase and an offset from another cannot prove a match.
    p.timings = { { 44099, 100 } };
    inv.phrases.push_back(p);
    if (!expect(TakeIssue::Wave)) {
        return false;
    }
    p.timings.emplace(44100, 100);
    inv.phrases.push_back(p);
    return expect(TakeIssue::Ready) && checkWave(inv, {}, true, 44100, 100) == TakeIssue::Range;
}

// A pause before a passage moves every note and word by the same amount.
// Keep exact compatibility with absolute fingerprints recorded before 0.21.7.
static bool checkEarlierPause()
{
    auto events = [](int start, int second = 1500000, const char* text = "la", bool hyphen = true) {
        ScoreContent data;
        data.notes = QJsonArray { QJsonArray { start, 1000000, 60 }, QJsonArray { start + second, 500000, 62 } };
        data.words = QJsonArray { QJsonArray { start, "so", hyphen }, QJsonArray { start + 1500000, text, false } };
        return data;
    };
    const auto original = events(3000000);
    const auto recorded = original.key();
    const auto timing = original.timing();
    Inventory inv;
    Phrase a, b;
    a.offset = 3.0;
    a.notes = { { 3, 4, 60 } };
    a.request = "1";
    b.offset = 4.5;
    b.notes = { { 4.5, 5, 62 } };
    b.request = "1";
    inv.phrases = { b, a }; // the first file need not be the earliest phrase
    const auto moved = events(5750000);
    QByteArray learned;
    auto aligned = inv;
    if (moved.key() == recorded || alignTake(aligned, moved, recorded, {}, learned) != TakeIssue::Ready
        || learned != timing || aligned.phrases[1].offset != 5.75 || aligned.phrases[0].offset != 7.25) {
        return false;
    }
    const std::vector<Note> notes { { 5.75, 6.75, 60 }, { 7.25, 7.75, 62 } };
    std::vector<PhrasePart> parts { { 1, { 0 } }, { 0, { 1 } } };
    if (!coversNotes(parts, aligned, notes, true)) {
        return false;
    }
    auto earlier = inv;
    QByteArray unused;
    if (alignTake(earlier, events(500000, 1500001), recorded, timing, unused) != TakeIssue::Ready
        || earlier.phrases[1].notes.front().start != 0.5 || earlier.phrases[0].notes.front().end != 2.5) {
        return false;
    }
    auto pitch = moved;
    pitch.notes[0] = QJsonArray { 5750000, 1000000, 65 };
    auto held = moved;
    held.notes[0] = QJsonArray { 5750000, 1200000, 60 };
    auto missingWord = moved;
    missingWord.words.removeLast();
    auto lateWord = moved;
    lateWord.words[1] = QJsonArray { 7400000, "la", false };
    return alignTake(inv, pitch, recorded, timing, unused) == TakeIssue::Notes
           && alignTake(inv, held, recorded, timing, unused) == TakeIssue::Notes
           && alignTake(inv, events(5750000, 1510000), recorded, timing, unused) == TakeIssue::Notes
           && alignTake(inv, events(5750000, 1500000, "le"), recorded, {}, unused) == TakeIssue::Lyrics
           && alignTake(inv, events(5750000, 1500000, "la", false), recorded, timing, unused) == TakeIssue::Lyrics
           && alignTake(inv, missingWord, recorded, timing, unused) == TakeIssue::Lyrics
           && alignTake(inv, lateWord, recorded, timing, unused) == TakeIssue::Lyrics
           && alignTake(inv, moved, {}, timing, unused) == TakeIssue::Range
           && alignTake(inv, moved, recorded, "invalid", unused) != TakeIssue::Ready
           && inv.phrases[1].offset == 3 && inv.phrases[0].offset == 4.5;
}

static bool checkLayerTiming()
{
    QTemporaryDir dir;
    QFile json(dir.filePath("1.json"));
    if (!dir.isValid() || !json.open(QIODevice::WriteOnly)) {
        return false;
    }
    json.write(R"({"response":[
        {"segment":{"note_seq":"0 60 0","note_dur":"0.1 1 0.1","offset":1,"duration":1.2,"pst":-0.1}},
        {"segment":{"note_seq":"0 60 0","note_dur":"0.2 1 0.1","offset":1,"duration":1.3,"pst":-0.2}}
    ]})");
    json.close();
    auto inv = readPrepared(dir.path());
    if (inv.phrases.size() != 1 || inv.phrases.front().timings.size() != 2) {
        return false;
    }
    const auto& notes = inv.phrases.front().notes;
    Wave a { "1", 0, 0, 104 * 512, 100 };
    Wave b { "2", 0, 0, 112 * 512, 200 };
    if (checkWave(inv, notes, true, a.frames, b.leadMs) != TakeIssue::Wave
        || checkWave(inv, notes, true, b.frames, a.leadMs) != TakeIssue::Wave
        || checkWave(inv, notes, true, a.frames, a.leadMs) != TakeIssue::Ready
        || completeOutput(inv, {}) || completeOutput(inv, { a }) || completeOutput(inv, { a, a })
        || !completeOutput(inv, { b, a }) || !completeOutput(inv, { b, b, a }, 1)) {
        return false;
    }
    inv.skipped = 1;
    return !completeOutput(inv, { a, b });
}

static bool checkSplit()
{
    const std::vector<Note> notes { { 1, 2, 60 }, { 2, 3.5, 62, true }, { 4.5, 5, 64 } };
    Inventory inv;
    Phrase a;
    a.request = "1";
    a.offset = 1;
    a.layers = 2;
    a.notes = { notes[0], { 2, 3.08, 62 } };
    a.timings = { { 100000, 180 }, { 100000, 180 } };
    Phrase b = a;
    b.notes = { notes[2] };
    b.offset = 4.5;
    b.timings = { { 34000, 180 }, { 34000, 180 } };
    inv.phrases = { b, a };
    const std::vector<WaveTiming> files { { 34000, 180 }, { 100000, 180 }, { 34000, 180 }, { 100000, 180 } };
    auto parts = splitLayout(inv, files);
    if (parts.size() != 2 || parts[0].files != std::vector<size_t> { 1, 3 }
        || parts[1].files != std::vector<size_t> { 0, 2 } || !coversNotes(parts, inv, notes, true)
        || parts[0].firstNote != 0 || parts[1].firstNote != 2 || coversNotes(parts, inv, notes, false)
        || !splitLayout(inv, { files[0], files[2] }).empty()
        || !splitLayout(inv, { files[0], { 100000, 100 } }).empty()) {
        return false;
    }
    auto changed = notes;
    changed.back().pitch++;
    if (coversNotes(parts, inv, changed, true)) {
        return false;
    }
    changed = notes;
    changed[1].breath = false;
    if (coversNotes(parts, inv, changed, true)) {
        return false;
    }
    changed = notes;
    changed.insert(changed.begin() + 2, { 3.6, 4, 60 });
    if (coversNotes(parts, inv, changed, true)) {
        return false;
    }
    inv.phrases[0].timings = { { 34000, 180 }, { 35000, 190 } };
    if (!splitLayout(inv, files).empty()
        || splitLayout(inv, { files[0], files[1], { 35000, 190 }, files[3] }).size() != 2) {
        return false;
    }
    inv.phrases[0] = b;
    inv.phrases[0].request = "2";
    if (!splitLayout(inv, files).empty()) {
        return false;
    }
    inv.phrases[0].request = "1";
    inv.phrases[0].timings = a.timings;
    return splitLayout(inv, { files[1], files[3] }).empty();
}

static bool checkDivisi()
{
    const std::vector<Note> notes { { 1, 2, 60 }, { 2, 4, 62 }, { 2, 4, 65 }, { 4, 5, 64 }, { 4, 5, 67 } };
    Inventory inv;
    Phrase a;
    a.request = "1";
    a.offset = 1;
    a.layers = 1;
    a.notes = { notes[0], notes[2], notes[4] };
    a.timings.emplace(190000, 180);
    Phrase b = a;
    b.request = "2";
    b.offset = 2;
    b.notes = { notes[1], notes[3] };
    b.timings = { { 145000, 180 } };
    inv.phrases = { b, a };
    const std::vector<WaveTiming> files { { 145000, 180 }, { 190000, 180 } };
    auto parts = splitLayout(inv, files);
    if (!coversNotes(parts, inv, notes, true) || parts.front().lastNote != 4 || parts.back().lastNote != 3
        || coversNotes(parts, inv, notes, false) || !splitLayout(inv, { files.front() }).empty()) {
        return false;
    }
    auto changed = notes;
    changed.back().pitch++;
    if (coversNotes(parts, inv, changed, true)) {
        return false;
    }
    changed = notes;
    changed[1].pitch = changed[2].pitch;
    if (coversNotes(parts, inv, changed, true)) {
        return false;
    }
    changed = notes;
    changed[2].end -= 0.6;
    if (coversNotes(parts, inv, changed, true)) {
        return false;
    }
    changed = notes;
    changed.push_back({ 4, 5, 72 });
    return !coversNotes(parts, inv, changed, true);
}

static bool checkInternalBreath()
{
    std::vector<Note> notes { { 1, 4, 60, true }, { 4, 6, 62 } };
    Phrase p;
    p.offset = 1;
    p.notes = { { 1, 3.61, 60 }, { 4.02, 6, 62 } };
    if (match(p, notes, true) != 0 || match(p, notes, false) != -1) {
        return false;
    }
    notes[0].breath = false;
    if (match(p, notes, true) != -1) {
        return false;
    }
    notes[0].breath = true;
    p.notes[1].start = 4.1;
    if (match(p, notes, true) != -1) {
        return false;
    }
    p.notes[1].start = 4;
    p.notes[0].end = 3.3;
    return match(p, notes, true) == -1;
}

static bool checkStorage()
{
    QTemporaryDir root;
    if (!root.isValid()) {
        return false;
    }
    const auto path = root.filePath("test.ini");
    const auto chunks = root.filePath("A/render_cache/chunks");
    const QString take = "CMaaaaaaaaaaaaaaaaaaaa";
    const QString other = "CMbbbbbbbbbbbbbbbbbbbb";
    const QStringList range { "1", "0", "0", "20", "60" };
    const QStringList ids { take + "-1", take + "-2" };
    const QVariantMap active { { "F1", QVariantMap{ { "id", ids.first() }, { "parts", ids } } } };
    const auto folder = takePath(take, chunks);
    if (!QDir().mkpath(folder) || !QDir().mkpath(chunks)) {
        return false;
    }
    for (const auto& file : { "1.wav", "2.wav" }) {
        QFile wav(folder + "/" + file);
        if (!wav.open(QIODevice::WriteOnly) || wav.write(QByteArray(100, 'a')) != 100) {
            return false;
        }
    }
    QJsonObject links;
    {
        QSettings p(path, QSettings::IniFormat);
        p.setValue("documents/A/doc", "First");
        p.setValue("documents/B/doc2", "Second");
        p.setValue("takes/A/F1", QStringList{ take, other });
        p.setValue("takes/B/F2", QStringList{ other });
        p.setValue("ranges/A/F1", range);
        p.setValue("content/" + take, "original");
        p.sync();
        const auto prefs = storagePreferences(path);
        const auto index = references(prefs);
        if (!index.unique("A", "doc") || !index.exclusive("A", "F1", take)
            || index.exclusive("A", "F1", other) || index.exclusive("B", "F2", other)
            || index.exclusive("B", "F2", take) || index.exclusive("A", "F1", "unknown")) {
            return false;
        }
        links = captureLinks(prefs, "A", chunks, active);
        if (links.size() != 1 || links["F1"].toObject()["files"].toArray().size() != 2) {
            return false;
        }
        p.setValue("snapshots/A/first", QJsonDocument(makeSnapshot("A", "doc", links)).toJson(QJsonDocument::Compact));
    }
    auto prefs = storagePreferences(path);
    auto index = references(prefs);
    StorageReport report;
    report.preferences = prefs;
    describeStorage(report, index, "A", "doc", chunks);
    if (report.scores.first().toMap()["files"].toInt() != 2 || report.scores.first().toMap()["bytes"].toLongLong() != 200
        || index.exclusive("A", "F1", take) || !report.unique || report.history.size() != 1 || report.scores.size() != 2
        || report.scores.first().toMap()["shared"].toInt() != 1 || captureLinks(prefs, "A", chunks, active) != links
        || !captureLinks(prefs, "B", chunks, active).isEmpty()) {
        return false;
    }
    prefs.insert("documents/A/copy", "Copy");
    if (references(prefs).unique("A", "doc")) {
        return false;
    }
    prefs.remove("documents/A/copy");
    prefs["content/" + take] = "changed";
    if (links == captureLinks(prefs, "A", chunks, active)) {
        return false;
    }
    prefs["content/" + take] = "original";
    prefs["snapshots/A/first"] = QByteArray("broken");
    if (references(prefs).valid || !QFile::remove(folder + "/2.wav")) {
        return false;
    }
    return captureLinks(prefs, "A", chunks, active).isEmpty() && QFileInfo::exists(folder + "/1.wav");
}

static bool checkDiskInventory()
{
    QTemporaryDir root;
    if (!root.isValid()) {
        return false;
    }
    const auto chunks = root.filePath("A/render_cache/chunks");
    auto folder = [&](const QString& name) { return root.filePath(name + "/render_cache/chunks"); };
    auto add = [&](const QString& name, int bytes) {
        QFile wav(folder(name) + "/1.wav");
        return QDir().mkpath(folder(name)) && wav.open(QIODevice::WriteOnly) && wav.write(QByteArray(bytes, 'x')) == bytes;
    };
    const QString shared = "CMaaaaaaaaaaaaaaaaaaaa", alt = "CMbbbbbbbbbbbbbbbbbbbb", mainTake = "CMcccccccccccccccccccc";
    const QString unknown = "CMdddddddddddddddddddd", locked = "CMeeeeeeeeeeeeeeeeeeee", missing = "CMffffffffffffffffffff";
    if (!add(shared, 10) || !add(alt, 20) || !add(mainTake, 30) || !add(unknown, 40) || !add(locked, 50)
        || !add("A", 60) || !add("CMlegacy", 70)) {
        return false;
    }
    StorageReport report;
    report.preferences = { { "documents/A/doc", "Score A" }, { "takes/A/F1", QStringList{ shared, mainTake, alt } },
                           { "takes/B/F2", QStringList{ shared, missing } }, { "protected/" + locked, true },
                           { "content/" + unknown, "old" } };
    describeStorage(report, references(report.preferences), "A", "doc", chunks);
    const auto disk = report.disk;
    const auto score = report.scores.first().toMap();
    if (disk.value("partial").toBool() || disk.value("missing").toInt() != 1
        || disk.value("total").toMap()["bytes"].toLongLong() != 280
        || disk.value("registered").toMap()["folders"].toInt() != 3
        || disk.value("unknown").toMap()["bytes"].toLongLong() != 40
        || disk.value("held").toMap()["bytes"].toLongLong() != 50
        || disk.value("general").toMap()["bytes"].toLongLong() != 130
        || disk.value("details").toList().size() != 2 || !report.rows.isEmpty()
        || score.value("multiple").toInt() != 1 || score.value("shared").toInt() != 1) {
        return false;
    }
    report.preferences.insert("B/" + unknown + "-1_40_123", true);
    inspectCache(report, references(report.preferences), chunks);
    if (report.disk.value("held").toMap()["folders"].toInt() != 2) {
        return false;
    }
    report.preferences.insert("snapshots/B/bad", QByteArray("invalid"));
    inspectCache(report, references(report.preferences), chunks);
    return report.disk.value("partial").toBool() && report.disk.value("details").toList().isEmpty()
           && QFileInfo(folder(unknown) + "/1.wav").size() == 40;
}

static bool checkInactiveTakes()
{
    QTemporaryDir root;
    if (!root.isValid()) {
        return false;
    }
    const auto settings = root.filePath("local.ini");
    const auto chunks = root.filePath("A/render_cache/chunks");
    const QString live = "CMaaaaaaaaaaaaaaaaaaaa", alt = "CMbbbbbbbbbbbbbbbbbbbb";
    const QString old = "CMcccccccccccccccccccc", foreign = "CMdddddddddddddddddddd";
    const QStringList range { "1", "0", "0", "0", "480" };
    const QVariantList fragments { QVariantMap{ { "code", "F1" }, { "partId", "1" } } };
    const QVariantMap active { { "F1", QVariantMap{ { "id", live + "-1" } } } };
    QSettings prefs(settings, QSettings::IniFormat);
    prefs.setValue("documents/A/doc", "Score");
    prefs.setValue("takes/A/F1", QStringList{ live, alt, foreign });
    prefs.setValue("takes/A/old", QStringList{ old });
    prefs.setValue("takes/B/F2", QStringList{ foreign });
    prefs.setValue("ranges/A/F1", range);
    prefs.setValue("ranges/A/old", range);
    const int size = 104 * 512 * 4;
    auto bytes = QByteArray::fromHex("524946460000000057415645666d7420100000000100020044ac000010b10200040010006461746100000000");
    qToLittleEndian<quint32>(size + 60, bytes.data() + 4);
    qToLittleEndian<quint32>(size, bytes.data() + 40);
    bytes += QByteArray(size, 0);
    bytes += QByteArray::fromHex("444d50530100100000000000000000000000000000000000");
    qToLittleEndian<double>(-0.1, bytes.data() + size + 52);
    for (const auto& take : { live, alt, old, foreign }) {
        prefs.setValue("content/" + take, "original");
        const auto folder = takePath(take, chunks);
        const auto prepared = QDir::cleanPath(folder + "/../prepared");
        QFile json(prepared + "/1.json"), wav(folder + "/1.wav");
        if (!QDir().mkpath(prepared) || !QDir().mkpath(folder) || !wav.open(QIODevice::WriteOnly)
            || wav.write(bytes) != bytes.size() || !json.open(QIODevice::WriteOnly)) {
            return false;
        }
        json.write(R"({"response":[{"segment":{"note_seq":"0 60 0","note_dur":"0.1 1 0.1","offset":1,"duration":1.2,"pst":-0.1}}]})");
    }
    auto review = [&](const QVariantMap& links) {
        prefs.sync();
        return inactiveTakeIds(storageReport(settings, "A", chunks, fragments, links, {}, "doc"));
    };
    if (review(active) != QStringList{ alt, old } || !review({}).isEmpty()) {
        return false;
    }
    QVariantMap split = active;
    split["F1"] = QVariantMap{ { "id", live + "-1" }, { "parts", QStringList{ live + "-1", alt + "-1" } } };
    if (review(split) != QStringList{ old }) {
        return false;
    }
    prefs.setValue("protected/" + old, true);
    for (const auto& key : { "protected/" + alt, "A/" + alt + "-1_5_123" }) {
        prefs.setValue(key, true);
        if (!review(active).isEmpty()) {
            return false;
        }
        prefs.remove(key);
    }
    prefs.setValue("play/A/F1", alt + "-1/123");
    if (!review(active).isEmpty()) {
        return false;
    }
    prefs.remove("play/A/F1");
    prefs.setValue("documents/A/copy", "Copy");
    if (!review(active).isEmpty()) {
        return false;
    }
    prefs.remove("documents/A/copy");
#ifdef Q_OS_WIN
    // Reopen the catalog on every observation, as separate application sessions do.
    prefs.remove("protected/" + old);
    prefs.setValue("documents/B/doc2", "Second");
    // Same title or same audio metadata do not identify a file.
    const QStringList sourceA{ locationDigest("path A"), locationDigest("file A"), "original" };
    const QStringList sourceB{ locationDigest("path B"), locationDigest("file B"), "moved" };
    prefs.setValue("locations/A/doc", sourceA);
    prefs.setValue("ranges/B/F2", range);
    auto scan = [&]() {
        prefs.sync();
        auto report = storageReport(settings, "A", chunks, fragments, active, {}, "doc");
        catalog::record(report, settings, chunks, "A");
        return report;
    };
    auto count = [](const StorageReport& report, const QString& name) {
        return report.disk.value(name).toMap().value("folders", -1).toInt();
    };
    const auto initial = scan();
    if (initial.disk.value("generation").toInt() != 1 || count(initial, "shared") != 1
        || count(initial, "lost") != 0 || count(initial, "registered") != 4) {
        return false;
    }
    prefs.remove("takes/B/F2");
    const auto oneLeft = scan();
    if (count(oneLeft, "lost") != 0 || count(oneLeft, "shared") != 1 || inactiveTakeIds(oneLeft).contains(foreign)
        || catalog::allowsSingle(settings, "A", "doc", "F1", foreign)) {
        return false;
    }
    prefs.setValue("takes/A/F1", QStringList{ live, alt });
    const auto legacy = scan();
    const auto locations = legacy.disk.value("locations").toList();
    const auto details = legacy.disk.value("details").toList();
    if (locations.size() != 2 || !locations.first().toMap()["current"].toBool()
        || locations.first().toMap()["review"].toBool() || !locations.last().toMap()["review"].toBool()
        || !legacy.orphans.isEmpty() || details.size() != 1 || details.first().toMap()["reason"].toString().isEmpty()) {
        return false;
    }
    prefs.setValue("locations/B/doc2", QStringList{ sourceB.front(), "broken", "moved" });
    if (!scan().orphans.isEmpty()) {
        return false;
    }
    prefs.setValue("locations/B/doc2", sourceB);
    const auto lost = scan();
    if (!lost.orphans.value(foreign)["origin"].toString().isEmpty()
        || catalog::sameOrphans({ foreign }, legacy, lost)) {
        return false;
    }
    const auto origins = lost.orphans.value(foreign).value("scores").toString();
    if (!origins.contains("Score · F1") || !origins.contains("Second · F2")
        || !catalog::sameOrphans({ foreign }, lost, lost)
        || catalog::sameOrphans({ foreign, foreign }, lost, lost)
        || catalog::sameOrphans({ foreign, alt }, lost, lost)
        || catalog::sameOrphans({ foreign }, lost, oneLeft)) {
        return false;
    }
    {
        catalog::ScanGuard stale, current;
        if (stale.acquire(settings, oneLeft) || !current.acquire(settings, lost)) {
            return false;
        }
    }
    if (count(lost, "lost") != 1 || count(lost, "unknown") != 0 || count(lost, "shared") != 0
        || lost.disk.value("details").toList().size() != 1
        || !lost.disk.value("details").toList().first().toMap().value("scores").toString().contains("Second")) {
        return false;
    }
    // A changed source between collection and commit must roll back *all* rows.
    auto staleScan = storageReport(settings, "A", chunks, fragments, active, {}, "doc");
    prefs.setValue("protected/" + foreign, true);
    prefs.sync();
    catalog::record(staleScan, settings, chunks, "A");
    if (!staleScan.disk.value("unavailable").toBool() || !inactiveTakeIds(staleScan).isEmpty()) {
        return false;
    }
    const auto held = scan();
    if (held.disk.value("generation").toInt() != lost.disk.value("generation").toInt() + 1 || count(held, "held") != 1 || count(held, "lost") != 0) {
        return false;
    }
    if (!held.orphans.isEmpty() || catalog::sameOrphans({ foreign }, lost, held)) {
        return false;
    }
    prefs.remove("protected/" + foreign);
    prefs.setValue("takes/A/F1", QStringList{ live, alt, foreign });
    prefs.setValue("takes/B/F2", QStringList{ foreign });
    if (count(scan(), "shared") != 1) {
        return false;
    }
    prefs.remove("takes/A/old");
    const auto otherLost = scan();
    if (otherLost.orphans.value(old)["origin"].toString() != "A" || otherLost.orphans.value(old)["title"].toString() != "Score") {
        return false;
    }
    auto otherPlaying = active;
    otherPlaying["F1"] = QVariantMap{ { "id", live + "-1" }, { "parts", QStringList{live + "-1", old + "-1"} } };
    auto mixed = storageReport(settings, "A", chunks, fragments, otherPlaying, {}, "doc");
    catalog::record(mixed, settings, chunks, "A");
    if (!otherLost.orphans.contains(old) || mixed.orphans.contains(old) || catalog::sameOrphans({old}, otherLost, mixed)) {
        return false;
    }
    QFile modified(takePath(old, chunks) + "/1.wav");
    if (!modified.resize(44) || count(scan(), "unknown") != 1 || count(scan(), "lost") != 0) {
        return false;
    }
    prefs.setValue("takes/A/old", QStringList{ old });
    prefs.setValue("documents/A/copy", "Copy");
    if (!inactiveTakeIds(scan()).isEmpty()) {
        return false;
    }
    prefs.remove("documents/A/copy");
    const auto historyOnly = scan();
    const auto archived = historyOnly.disk.value("locations").toList();
    if (archived.size() != 3 || !archived.first().toMap()["review"].toBool()) {
        return false;
    }
    if (!inactiveTakeIds(scan()).isEmpty() || catalog::allowsSingle(settings, "A", "doc", "F1", alt)) {
        return false;
    }
    catalog::Database verify;
    if (!verify.open(catalog::databasePath(settings), false)) {
        return false;
    }
    catalog::Statement sizes(verify, "SELECT (SELECT count(*) FROM owners),(SELECT count(*) FROM files),"
                                    "(SELECT count(*) FROM documents),(SELECT count(*) FROM takes)");
    if (sizes.step() != SQLITE_ROW || sizes.text(0) != "5" || sizes.text(1) != "4"
        || sizes.text(2) != "3" || sizes.text(3) != "4") {
        return false;
    }
    // A profile seeing these files for the first time has no history.
    QTemporaryDir second;
    if (!second.isValid()) {
        return false;
    }
    const auto fresh = second.filePath("local.ini");
    QSettings local(fresh, QSettings::IniFormat);
    local.setValue("documents/A/doc", "Score");
    local.setValue("takes/A/F1", QStringList{ live, alt });
    local.setValue("ranges/A/F1", range);
    local.setValue("content/" + live, "original");
    local.setValue("content/" + alt, "original");
    local.sync();
    auto first = storageReport(fresh, "A", chunks, fragments, active, {}, "doc");
    catalog::record(first, fresh, chunks, "A");
    if (count(first, "unknown") != 2 || count(first, "lost") != 0 || inactiveTakeIds(first) != QStringList{ alt }) {
        return false;
    }
    // A broken database must not silently reset protection or permit removal.
    QFile broken(catalog::databasePath(fresh));
    if (!broken.open(QIODevice::WriteOnly | QIODevice::Truncate) || broken.write("invalid") != 7) {
        return false;
    }
    broken.close();
    auto invalid = storageReport(fresh, "A", chunks, fragments, active, {}, "doc");
    catalog::record(invalid, fresh, chunks, "A");
    if (!invalid.disk.value("unavailable").toBool() || !inactiveTakeIds(invalid).isEmpty()
        || catalog::allowsSingle(fresh, "A", "doc", "F1", alt) || broken.size() != 7) {
        return false;
    }
#endif
    QFile truncated(takePath(alt, chunks) + "/1.wav");
    return truncated.resize(44) && review(active).isEmpty();
}

static bool checkSavedRanges()
{
    const std::vector<std::pair<int, int>> sustained { { 0, 960 }, { 960, 1440 } };
    const std::vector<std::pair<int, int>> delayed { { 240, 960 }, { 960, 1440 } };
    return currentTakeRange(sustained, 0, 1440)
           && !currentTakeRange(sustained, 240, 1440)
           && !currentTakeRange(sustained, 0, 480)
           && currentTakeRange(sustained, 960, 1440)
           && !currentTakeRange(delayed, 0, 1440)
           && !currentTakeRange(delayed, 240, 1680)
           && currentTakeRange(delayed, 240, 1440)
           && !currentTakeRange({}, 0, 1440)
           && currentTakeRange({ { 0, 480 }, { 720, 960 } }, 0, 960)
           && !currentTakeRange({ { 0, 480 }, { 240, 960 } }, 240, 960);
}

static bool checkDocumentIdentity()
{
    QTemporaryDir root;
    if (!root.isValid()) {
        return false;
    }
    const auto settings = root.filePath("local.ini");
    const auto chunks = root.filePath("A/render_cache/chunks");
    const auto path = root.filePath("before.mscz");
    const auto moved = root.filePath("other/after.mscz");
    QFile score(path);
    if (!QDir().mkpath(chunks) || !QDir().mkpath(root.filePath("other"))
        || !score.open(QIODevice::NewOnly | QIODevice::WriteOnly) || score.write("fixture") != 7) {
        return false;
    }
    score.close();
    QSettings prefs(settings, QSettings::IniFormat);
    auto identify = [&](const QString& filename, bool remember = true) {
        const QFileInfo f(filename);
        return identifyDocument(prefs, "A", f.canonicalFilePath(), f.baseName(), remember);
    };
    auto scan = [&](const QString& id) {
        auto report = storageReport(settings, "A", chunks, {}, {}, {}, id);
        catalog::record(report, settings, chunks, "A");
        return report;
    };
    const auto legacy = locationDigest(QFileInfo(path).canonicalFilePath().toCaseFolded().toUtf8());
    prefs.setValue("documents/A/" + legacy, "before");
    const auto original = identify(path);
    const QString take = "CMaaaaaaaaaaaaaaaaaaaa";
    const auto snapshot = makeSnapshot("A", original, { { "F1", QJsonObject { { "choice", take + "-1/42" } } } });
    prefs.setValue("snapshots/A/first", QJsonDocument(snapshot).toJson(QJsonDocument::Compact));
    prefs.sync();
    const auto known = !physicalDocument(QFileInfo(path).canonicalFilePath()).isEmpty();
    if (original != legacy || !scan(original).unique || !QFile::rename(path, moved)) {
        return false;
    }
    const auto current = identify(moved);
    const auto report = scan(current);
    if (!known) {
        std::puts("No supported physical file ID. Checking conservative path fallback.");
        return original != current && !report.unique;
    }
    if (current != original || !report.unique || report.history.size() != 1 || report.scores.isEmpty()
        || report.scores.first().toMap()["locationStatus"].toString().isEmpty()
        || prefs.value("documents/A/" + original).toString() != "after"
        || !QFile::copy(moved, path)) {
        return false;
    }
    // A copy may now occupy the first path. A read-only query cannot
    // register it, and registering it cannot move the snapshot.
    const auto query = identify(path, false);
    if (query == original || query.isEmpty() || prefs.contains("documents/A/" + query)) {
        return false;
    }
    const auto copy = identify(path);
    const auto shared = scan(copy);
    const auto rows = shared.disk.value("locations").toList();
    if (rows.size() != 2 || !rows.first().toMap()["shared"].toBool() || !rows.last().toMap()["review"].toBool()) {
        return false;
    }
    return query == copy && identify(moved) == original && !shared.unique && shared.history.isEmpty()
           && !catalog::allowsSingle(settings, "A", original, "F1", take)
           && scan(original).history.size() == 1 && !scan(original).unique;
}

int main()
{
    if (!checkDocumentIdentity()) {
        std::fprintf(stderr, "Moved scores or copies changed document ownership\n");
        return 1;
    }
    if (!checkInactiveTakes()) {
        std::fprintf(stderr, "Unsafe or incomplete inactive take selection\n");
        return 1;
    }
    if (!checkDiskInventory()) {
        std::fprintf(stderr, "Disk inventory lost an owner or double-counted WAV files\n");
        return 1;
    }
    if (!checkSavedRanges()) {
        std::fprintf(stderr, "Saved range no longer follows note boundaries\n");
        return 1;
    }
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
    auto affricate = single;
    affricate["ph_seq"] = "SP a ch SP";
    auto syllabicAffricate = plain;
    syllabicAffricate["ph_seq"] = "SP a e i ch SP";
    auto longAffricate = affricate;
    longAffricate["note_dur"] = "0.1 1 1 2 0.5 0.1";
    longAffricate["duration"] = 4.7;
    auto sungAffricate = affricate;
    sungAffricate["ph_num"] = "1 1 2 1";
    sungAffricate["ph_seq"] = "SP a ch e SP";
    auto changedAffricate = affricate;
    changedAffricate["note_seq"] = "0 60 62 64 65 0";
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
    if (!checkDivisi() || !checkInternalBreath()) {
        std::fprintf(stderr, "Cantai divisi or internal breath check failed\n");
        return 1;
    }
    if (!checkEarlierPause()) {
        std::fprintf(stderr, "Cantai earlier pause or internal edit check failed\n");
        return 1;
    }
    if (!checkLayerTiming() || !checkSplit()) {
        std::fprintf(stderr, "Cantai split phrase check failed\n");
        return 1;
    }
    if (!checkDiagnostics()) {
        std::fprintf(stderr, "Cantai link diagnostics failed\n");
        return 1;
    }
    auto cluster = single;
    cluster["ph_num"] = "1 1 3 1";
    cluster["ph_seq"] = "SP a n t sh SP";
    cluster["note_dur"] = "0.1 1 1 2 0.219 0.101";
    cluster["duration"] = 4.42;
    auto internal = single;
    internal["note_seq"] = "0 60 60 0 62 64 64 0";
    internal["note_dur"] = "0.1 0.65 0.1 0.25 1 2 0.1 0.1";
    internal["note_slur"] = "0 0 0 0 0 0 0 0";
    internal["ph_num"] = "1 1 1 2 1 1 1 1";
    internal["ph_seq"] = "SP a l SP k e o w SP";
    auto firstBreath = notes;
    firstBreath.front().breath = true;
    auto sungVowel = internal;
    sungVowel["ph_seq"] = "SP a e SP k e o w SP";
    const QSet<int> chord { 67, 71 };
    const bool ok = checkStorage() && check("melisma with one consonant", single, notes, true)
                    && check("short ch after a melisma", affricate, notes, true)
                    && check("short ch after separate syllables", syllabicAffricate, notes, true)
                    && check("ch followed by a vowel is sung", sungAffricate, repeated, true)
                    && check("long ch carrier is not inferred", longAffricate, notes, false)
                    && check("ch on another pitch is not inferred", changedAffricate, notes, false)
                    && check("three phones before SP", cluster, notes, true)
                    && check("consonants at two rests", internal, firstBreath, true, true, true)
                    && check("do not remove a syllable", sungVowel, firstBreath, false, true, true)
                    && check("release requires a breath", internal, notes, false, true, true)
                    && sustainedPitch(chord, { 67.1, 66.8, -1, 67.4, -1 }) == 67
                    && sustainedPitch(chord, { 71, 71, 71, 67, 71 }) == -1
                    && sustainedPitch(chord, { -1, 71, -1, 71, -1 }) == -1
                    && sustainedPitch({ 67, 68 }, { 67.5, 67.5, 67.5, 67.5, 67.5 }) == -1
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
