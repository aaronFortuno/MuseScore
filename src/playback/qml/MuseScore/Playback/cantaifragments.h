// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>
#include <vector>

// The prepared cache contains requests, not a manifest of currently playing WAVs.
// Match only complete melodic runs. Never infer ownership from a score EID alone.
namespace mu::playback::cantai {
struct Note {
    double start;
    double end;
    int pitch;
    bool breath = false;
};

// Saved ranges are historical. Only restore one as a render target if
// both ends still delimit whole notes in this staff and voice. In particular,
// a former rest may now be part of a sustained note (or vice versa).
inline bool currentTakeRange(const std::vector<std::pair<int, int>>& notes, int from, int to)
{
    bool startsHere = false;
    bool endsHere = false;
    for (const auto& [start, end] : notes) {
        if (end <= from || start >= to) {
            continue;
        }
        if (start < from || end > to) {
            return false;
        }
        startsHere |= start == from;
        endsHere |= end == to;
    }
    return startsHere && endsHere;
}

using WaveTiming = std::pair<qint64, int>;

struct Phrase {
    QString request;
    QString language;
    double offset = 0;
    std::vector<Note> notes;
    int layers = 0;
    // Each singer contributes a pair. Mixing the length of one layer with
    // the padding of another can admit a WAV that belongs to neither.
    std::multiset<WaveTiming> timings;
    double lead = 0;
    bool inferredGlide = false;
};

struct Inventory {
    std::vector<Phrase> phrases;
    QString chunksPath;
    int skipped = 0;
};

// A consonant before a rest can have its own same-pitch carrier. Keep
// its time in the WAV and in subsequent onsets, but do not count it as
// a written note. Validate the entire alignment before removing anything.
inline void trimConsonant(Phrase& phrase, const QJsonObject& seg, const QStringList& pitches)
{
    if (phrase.notes.size() < 2) {
        return;
    }
    const auto counts = seg.value("ph_num").toString().simplified().split(' ', Qt::SkipEmptyParts);
    const auto phones = seg.value("ph_seq").toString().simplified().split(' ', Qt::SkipEmptyParts);
    const auto slurs = seg.value("note_slur").toString().simplified().split(' ', Qt::SkipEmptyParts);
    if (!slurs.empty() && (slurs.size() != pitches.size() || slurs.front() != "0")) {
        return;
    }
    static const QSet<QString> consonants { "m", "n", "s", "r", "sh", "ch", "z", "t", "v", "l", "w", "y" };
    qsizetype group = 0, phone = 0;
    size_t note = 0;
    std::vector<size_t> carriers;
    bool glide = false;
    for (qsizetype i = 0; i < pitches.size(); ++i) {
        const bool rest = pitches[i] == "0";
        if (!rest) {
            ++note;
        }
        if (!slurs.empty() && slurs[i] == "1" && !rest) {
            continue;
        }
        if ((!slurs.empty() && slurs[i] != "0") || group >= counts.size()) {
            return;
        }
        const int count = counts[group++].toInt();
        if (count < 1 || count > phones.size() - phone) {
            return;
        }
        const auto first = phone;
        phone += count;
        if (rest || note < 2 || note > phrase.notes.size() || pitches[i - 1] != pitches[i]
            || i + 1 >= pitches.size() || pitches[i + 1] != "0"
            || group >= counts.size() || phone >= phones.size() || phones[phone] != "SP"
            || (i + 2 == pitches.size() && counts[group] != "1")) {
            continue;
        }
        const auto& carrier = phrase.notes[note - 1];
        const double duration = carrier.end - carrier.start;
        const bool cluster = count == 3 && phones[first] == "n" && phones[first + 1] == "t" && phones[first + 2] == "sh";
        if (cluster ? std::abs(duration - 0.22) > 0.012
                    : (count > 2 || std::abs(duration - 0.1 * count) > 0.012)) {
            continue;
        }
        if (std::all_of(phones.cbegin() + first, phones.cbegin() + phone,
                        [](const auto& ph) { return consonants.contains(ph); })) {
            carriers.push_back(note - 1);
            glide |= phones[first] == "y" || phones[first] == "w";
        }
    }
    if (group == counts.size() && phone == phones.size() && note == phrase.notes.size()) {
        phrase.inferredGlide = glide;
        for (auto it = carriers.rbegin(); it != carriers.rend(); ++it) {
            // Inside a phrase the rest can also contain the onset phones
            // of the next word. Measure that rest from the consonant's end.
            if (*it + 1 < phrase.notes.size()) {
                phrase.notes[*it - 1].end = phrase.notes[*it].end;
            }
            phrase.notes.erase(phrase.notes.begin() + *it);
        }
    }
}

inline Inventory readPrepared(const QString& path)
{
    Inventory result;
    QDir dir(path);
    result.chunksPath = QDir::cleanPath(dir.absoluteFilePath("../chunks"));
    const QRegularExpression numeric(QStringLiteral("^[0-9]{1,20}$"));
    for (const QFileInfo& entry : dir.entryInfoList({ "*.json" }, QDir::Files | QDir::NoSymLinks, QDir::Name)) {
        const QString id = entry.completeBaseName();
        if (!numeric.match(id).hasMatch()) {
            continue;
        }
        QFile file(entry.filePath());
        if (entry.size() > 8 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) {
            ++result.skipped;
            continue;
        }
        const auto responses = QJsonDocument::fromJson(file.readAll()).object().value("response").toArray();
        if (responses.isEmpty()) {
            ++result.skipped;
            continue;
        }
        // One request can contain several phrases. Separate singers rendering the
        // same notes at the same offset are layers, not different takes.
        QMap<QString, size_t> groups;
        for (const auto& response : responses) {
            const auto seg = response.toObject().value("segment").toObject();
            const QString seq = seg.value("note_seq").toString().simplified();
            const auto pitches = seq.split(' ', Qt::SkipEmptyParts);
            const auto durations = seg.value("note_dur").toString().simplified().split(' ', Qt::SkipEmptyParts);
            Phrase p;
            p.request = id;
            p.language = seg.value("language").toString();
            p.offset = seg.value("offset").toDouble(-1);
            if (p.offset < 0 || p.offset > 86400 || pitches.size() != durations.size() || pitches.isEmpty()) {
                ++result.skipped;
                continue;
            }
            double time = p.offset;
            for (qsizetype i = 0; i < pitches.size(); ++i) {
                bool ok = false;
                const int pitch = pitches[i].toInt(&ok);
                const double duration = durations[i].toDouble();
                if (!ok || pitch < 0 || pitch > 127 || !(duration > 0 && duration < 600)) {
                    p.notes.clear();
                    break;
                }
                // Leading/trailing SP durations are audio padding around the
                // musical offset. Internal silences do occupy score time.
                if (pitch == 0 && p.notes.empty()) {
                    p.lead += duration;
                    continue;
                }
                if (pitch != 0) {
                    p.notes.push_back({ time, time + duration, pitch });
                }
                time += duration;
            }
            if (p.notes.empty()) {
                ++result.skipped;
                continue;
            }
            trimConsonant(p, seg, pitches);
            const double seconds = seg.value("duration").toDouble();
            if (seconds > 0 && seconds < 3600 && std::abs(seconds - (time - p.offset + p.lead)) < 0.02) {
                // Observed 44.1 kHz PCM cache, padded to the next 512-frame block.
                // This is a candidate filter, never proof of a link.
                const qint64 frames = qint64(std::ceil(seconds * 44100 / 512 - 1e-8)) * 512;
                const double pst = seg.value("pst").toDouble(2);
                if (pst >= -1 && pst <= 0) {
                    p.timings.emplace(frames, qRound(-1000 * pst));
                }
            }
            const QString key = QString::number(qRound64(p.offset * 1000000.0)) + "/" + seq + "/" + p.language;
            if (groups.contains(key)) {
                auto& known = result.phrases[groups.value(key)];
                ++known.layers;
                known.timings.merge(p.timings);
            } else {
                groups.insert(key, result.phrases.size());
                p.layers = 1;
                result.phrases.push_back(std::move(p));
            }
        }
    }
    return result;
}

inline Inventory readScore(const QString& eid)
{
    if (!QRegularExpression("^[a-zA-Z0-9+_]{3,23}$").match(eid).hasMatch()) {
        return {};
    }
    const auto base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return readPrepared(base + "/MuseSampler/Cache/" + eid + "/render_cache/prepared");
}

// Starts are nominal, durations have singer-specific timing jitter. Reject
// polyphonic ambiguity inside a layer, partial sequences and different rhythms.
inline int match(const Phrase& phrase, const std::vector<Note>& line, bool sameContent = false)
{
    if (phrase.notes.empty()) {
        return -1;
    }
    const auto start = std::lower_bound(line.begin(), line.end(), phrase.offset - 0.035,
                                        [](const Note& n, double t) { return n.start < t; });
    if (size_t(line.end() - start) < phrase.notes.size() || std::abs(start->start - phrase.offset) > 0.035) {
        return -1;
    }
    if (std::any_of(line.begin(), start, [&](const Note& prev) { return prev.end > start->start + 0.0001; })) {
        return -1;
    }
    for (size_t i = 0; i < phrase.notes.size(); ++i) {
        const auto& a = phrase.notes[i];
        const auto& b = start[i];
        // In sustained phrases small per-note timing changes accumulate and
        // then cancel. Keep ordinary phrase boundaries strict.
        const bool last = i + 1 == phrase.notes.size();
        const double onset = std::abs(a.start - b.start);
        const double release = std::abs(a.end - b.end);
        const double length = b.end - b.start;
        const bool drift = phrase.notes.size() >= 3 && onset <= 0.30 && release <= (last ? 0.15 : 0.30)
                           && std::abs((a.end - a.start) - length) <= 0.015 + 0.045 * length;
        // A breath can end a phrase or introduce a silence inside it.
        // For an internal release, the next note must still start on time.
        const bool resumes = !last && phrase.notes[i + 1].start - a.end >= 0.15
                             && std::abs(phrase.notes[i + 1].start - start[i + 1].start) <= 0.085;
        const bool breathRelease = sameContent && (last || resumes) && b.breath && onset <= 0.125
                                   && a.end < b.end && release <= std::min(0.5, length * 0.4);
        if (a.pitch != b.pitch || (!drift && !breathRelease && (onset > 0.125 || release > 0.15))
            || (start + i + 1 != line.end() && start[i + 1].start < b.end - 0.0001)) {
            return -1;
        }
    }
    return int(start - line.begin());
}

// Only a stored fingerprint can prove an edit. A rejected render can also
// be an unchanged score with incomplete or incompatible synthesis data.
enum class TakeIssue { Ready, Range, Lyrics, Notes, Metadata, Count, Melody, Wave, SplitFiles, SplitNotes };

inline TakeIssue checkContent(const QString& recorded, const QString& current)
{
    if (!recorded.isEmpty() && recorded != current) {
        if (current.isEmpty()) {
            return TakeIssue::Range;
        }
        return recorded.section('/', 0, 0) == current.section('/', 0, 0) ? TakeIssue::Lyrics : TakeIssue::Notes;
    }
    return TakeIssue::Ready;
}

// Preserve the original fingerprint format for choices, snapshots and older
// versions. The extra timing record contains no lyrics or audio.
struct ScoreContent {
    QJsonArray notes; // nominal start (us), duration (us), pitch
    QJsonArray words; // nominal start (us), text, continuation

    QString key() const
    {
        if (notes.isEmpty()) {
            return {};
        }
        auto digest = [](const QJsonArray& list) {
            return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(list).toJson(QJsonDocument::Compact),
                                                               QCryptographicHash::Sha256).toHex());
        };
        return digest(notes) + '/' + digest(words);
    }

    qint64 origin() const
    {
        qint64 first = notes.first().toArray().at(0).toInteger();
        for (const auto& note : notes) {
            first = std::min(first, note.toArray().at(0).toInteger());
        }
        return first;
    }

    QByteArray timing() const
    {
        QJsonArray times;
        for (const auto& note : notes) {
            const auto row = note.toArray();
            times.append(row.at(0));
            times.append(row.at(1));
        }
        for (const auto& word : words) {
            times.append(word.toArray().at(0));
        }
        return QJsonDocument(times).toJson(QJsonDocument::Compact);
    }
};

// Only for a known isolated take of this exact score range and vocal line.
// Validate all note and syllable times under ONE translation, then demand
// the original fingerprint with the current pitches, text and hyphens.
inline TakeIssue alignTake(Inventory& inv, const ScoreContent& current, const QString& recorded,
                           const QByteArray& savedTiming, QByteArray& verifiedTiming)
{
    if (recorded.isEmpty() || current.notes.isEmpty() || inv.phrases.empty()) {
        return TakeIssue::Range;
    }
    const auto times = QJsonDocument::fromJson(savedTiming).array();
    const auto first = std::min_element(inv.phrases.begin(), inv.phrases.end(), [](const Phrase& a, const Phrase& b) {
        return a.offset < b.offset;
    });
    // Before 0.21.7 the prepared request is the only source of the original
    // onset. In that case shift exactly, without changing internal timing.
    const bool legacy = savedTiming.isEmpty();
    if (!legacy && times.size() < 2 * current.notes.size()) {
        return TakeIssue::Notes;
    }
    auto anchor = qRound64(first->offset * 1e6);
    if (!legacy) {
        anchor = times.at(0).toInteger(-1);
        for (qsizetype j = 1; j < current.notes.size(); ++j) {
            anchor = std::min(anchor, times.at(2 * j).toInteger(-1));
        }
    }
    if (anchor < 0 || anchor > 86400000000LL) {
        return TakeIssue::Range;
    }
    const auto delta = current.origin() - anchor;
    ScoreContent projected;
    qsizetype i = 0;
    // Rounding two absolute playback timestamps to microseconds can change
    // their difference by one unit, even for an unchanged score duration.
    auto restore = [&](QJsonArray& row, int field, qint64 translation) {
        const auto value = row.at(field).toInteger() - translation;
        const auto original = legacy ? value : times.at(i++).toInteger(-1);
        if (original < 0 || std::abs(double(value) - double(original)) > 2.0) {
            return false;
        }
        row[field] = original;
        return true;
    };
    for (const auto& note : current.notes) {
        auto row = note.toArray();
        if (!restore(row, 0, delta) || !restore(row, 1, 0)) {
            return TakeIssue::Notes;
        }
        projected.notes.append(row);
    }
    if (!legacy && times.size() != i + current.words.size()) {
        return TakeIssue::Lyrics;
    }
    for (const auto& word : current.words) {
        auto row = word.toArray();
        if (!restore(row, 0, delta)) {
            return TakeIssue::Lyrics;
        }
        projected.words.append(row);
    }
    const auto issue = checkContent(recorded, projected.key());
    if (issue != TakeIssue::Ready) {
        return issue;
    }
    // Move only this temporary copy. Keep the gaps between split phrases
    // and the offsets of simultaneous lines. Do not edit the WAV or JSON.
    const double seconds = delta / 1e6;
    for (auto& phrase : inv.phrases) {
        phrase.offset += seconds;
        for (auto& note : phrase.notes) {
            note.start += seconds;
            note.end += seconds;
        }
    }
    if (legacy) {
        verifiedTiming = projected.timing();
    }
    return TakeIssue::Ready;
}

inline TakeIssue checkWave(const Inventory& inv, const std::vector<Note>& notes, bool sameContent, int frames, int leadMs)
{
    if (notes.empty()) {
        return TakeIssue::Range;
    }
    TakeIssue issue = inv.phrases.empty() ? TakeIssue::Metadata : TakeIssue::Count;
    for (const auto& p : inv.phrases) {
        if (p.notes.size() != notes.size()) {
            continue;
        }
        if (match(p, notes, sameContent) != 0) {
            if (issue == TakeIssue::Count) {
                issue = TakeIssue::Melody;
            }
            continue;
        }
        if (p.timings.count({ frames, leadMs })) {
            return TakeIssue::Ready;
        }
        if (issue != TakeIssue::Wave) {
            issue = p.timings.empty() ? TakeIssue::Metadata : TakeIssue::Wave;
        }
    }
    return issue;
}

// A single isolated request can span several phrases separated by rests.
// Assign files by their exact padding and length, never by directory order.
struct PhrasePart {
    size_t phrase;
    std::vector<size_t> files;
    size_t firstNote = 0;
    size_t lastNote = 0;
};

inline std::vector<PhrasePart> splitLayout(const Inventory& inv, const std::vector<WaveTiming>& files)
{
    if (inv.skipped || inv.phrases.size() < 2 || inv.phrases.size() > files.size()) {
        return {};
    }
    std::vector<PhrasePart> layout;
    std::map<WaveTiming, size_t> owner;
    for (size_t i = 0; i < inv.phrases.size(); ++i) {
        const auto& p = inv.phrases[i];
        if (p.notes.empty() || p.timings.empty()) {
            return {};
        }
        for (const auto& timing : p.timings) {
            if (owner.emplace(timing, i).first->second != i) {
                return {}; // ambiguous between phrases, not just layers
            }
        }
        layout.push_back({ i, {} });
    }
    std::map<WaveTiming, size_t> used;
    for (size_t i = 0; i < files.size(); ++i) {
        auto it = owner.find(files[i]);
        if (it == owner.end() || ++used[files[i]] > inv.phrases[it->second].timings.count(files[i])) {
            return {};
        }
        layout[it->second].files.push_back(i);
    }
    for (const auto& part : layout) {
        if (part.files.empty() || part.files.size() > size_t(inv.phrases[part.phrase].layers)) {
            return {};
        }
    }
    std::sort(layout.begin(), layout.end(), [&](const PhrasePart& a, const PhrasePart& b) {
        return inv.phrases[a.phrase].offset < inv.phrases[b.phrase].offset;
    });
    // Cantai writes one request per simultaneous line of a chord. Never
    // splice unrelated sequential requests from the same directory.
    double until = inv.phrases[layout.front().phrase].notes.back().end;
    const auto& request = inv.phrases[layout.front().phrase].request;
    for (const auto& part : layout) {
        const auto& p = inv.phrases[part.phrase];
        if (p.request != request && p.offset >= until - 0.035) {
            return {};
        }
        until = std::max(until, p.notes.back().end);
    }
    return layout;
}

// For divisi, a phrase may skip over simultaneous score events belonging
// to another line. Require a unique written event for every rendered note,
// then check the full rhythm of each line with the normal matcher.
inline bool coversChord(std::vector<PhrasePart>& parts, const Inventory& inv, const std::vector<Note>& notes)
{
    std::vector<bool> used(notes.size(), false);
    for (auto& part : parts) {
        const auto& phrase = inv.phrases[part.phrase];
        std::vector<Note> line;
        for (const auto& sung : phrase.notes) {
            size_t index = notes.size();
            for (size_t i = 0; i < notes.size(); ++i) {
                if (notes[i].pitch != sung.pitch || std::abs(notes[i].start - sung.start) > 0.125) {
                    continue;
                }
                if (index != notes.size() || used[i]) {
                    return false;
                }
                index = i;
            }
            if (index == notes.size() || (!line.empty() && index <= part.lastNote)) {
                return false;
            }
            if (line.empty()) {
                part.firstNote = index;
            }
            part.lastNote = index;
            line.push_back(notes[index]);
            used[index] = true;
        }
        if (match(phrase, line, true) != 0) {
            return false;
        }
    }
    return std::all_of(used.begin(), used.end(), [](bool covered) { return covered; });
}

inline bool coversNotes(std::vector<PhrasePart>& parts, const Inventory& inv, const std::vector<Note>& notes, bool sameContent)
{
    if (!sameContent || parts.empty() || notes.empty()) {
        return false;
    }
    for (size_t i = 1; i < notes.size(); ++i) {
        if (notes[i].start < notes[i - 1].end - 0.0001) {
            return coversChord(parts, inv, notes);
        }
    }
    size_t next = 0;
    for (auto& part : parts) {
        const auto& p = inv.phrases[part.phrase];
        if (match(p, notes, true) != int(next)) {
            return false;
        }
        part.firstNote = next;
        next += p.notes.size();
        part.lastNote = next - 1;
    }
    return next == notes.size();
}
}
