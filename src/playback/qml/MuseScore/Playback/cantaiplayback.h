// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "cantaiwaves.h"
#include <QCoreApplication>
#include "musesampler/internal/cantailocalclips.h"
#include <atomic>
#include <set>
#include <tuple>

namespace mu::playback::cantai {
namespace local = muse::musesampler::localclips;
struct Target {
    QString code;
    local::Layer layer;
    uint64_t signature;
    QStringList takes;
    QString choice;
    std::vector<Note> notes;
    std::vector<size_t> indices;
    QString content;
    QMap<QString, QString> recorded;
    ScoreContent events;
    QMap<QString, QByteArray> timings;
};

// Only share immutable samples from the previous plan, never its placement,
// priority or validation. Weak references do not retain discarded recordings.
struct AudioCache {
    using Key = std::tuple<QString, qint64, qint64, int>;
    std::map<Key, std::weak_ptr<const std::vector<int16_t>>> samples;
};

struct Prepared {
    std::shared_ptr<AudioCache> cache = std::make_shared<AudioCache>();
    std::shared_ptr<local::Plan> plan = std::make_shared<local::Plan>();
    QVariantMap active;
    QVariantMap withAudio;
    QVariantMap stale;
    QMap<QString, QString> observed;
    QMap<QString, QByteArray> verifiedTimings;
};

inline QString waveId(const Wave& w)
{
    return w.take.isEmpty() ? w.id : w.take + "-" + w.id;
}

inline bool readAudio(local::Clip& clip, const Wave& w, const QString& dir, qint64& remaining, bool& overBudget,
                      const AudioCache* previous, AudioCache& next, const std::atomic_bool& cancelled)
{
    const qint64 monoBytes = qint64(w.frames) * sizeof(int16_t);
    if (monoBytes > remaining) {
        overBudget = true;
        return false;
    }
    if (w.bytes <= 68 || w.frames < 2) {
        return false;
    }
    const QFileInfo f(QDir(dir), w.id + ".wav");
    if (f.isSymLink() || f.size() != w.bytes || f.lastModified().toMSecsSinceEpoch() != w.modified) {
        return false;
    }
    QFile file(f.filePath());
    Wave info {};
    if (!loadWave(file, info) || info.frames != w.frames || info.leadMs != w.leadMs || !file.seek(44)) {
        return false;
    }
    clip.id = waveId(w).toStdString();
    clip.fileStart = clip.start - info.leadMs / 1000.0;
    clip.end = std::min(clip.end, clip.fileStart + (info.frames - 1) / 44100.0);
    const AudioCache::Key key { f.absoluteFilePath(), w.modified, w.bytes, info.leadMs };
    if (previous) {
        const auto it = previous->samples.find(key);
        if (it != previous->samples.end()) {
            if (auto pcm = it->second.lock()) {
                const auto bytes = qint64(pcm->size()) * qint64(sizeof(int16_t));
                if (bytes > remaining) {
                    overBudget = true;
                    return false;
                }
                clip.mono = bytes == monoBytes;
                clip.pcm = std::move(pcm);
                remaining -= bytes;
                next.samples.emplace(key, clip.pcm);
                return true;
            }
        }
    }
    // Most local renders contain two bit-identical channels. Store one
    // channel only after a full comparison. Even one differing sample
    // requires the original stereo data. No conversion on disk.
    bool mono = true;
    auto samples = std::make_shared<std::vector<int16_t>>(size_t(w.frames));
    std::array<int16_t, 8192> block;
    for (int offset = 0; offset < w.frames;) {
        const int count = std::min(int(block.size() / 2), w.frames - offset);
        if (cancelled.load() || file.read(reinterpret_cast<char*>(block.data()), count * 4) != count * 4) {
            return false;
        }
        auto* dst = samples->data() + offset;
        const auto* src = block.data();
        for (int i = 0; i < count; ++i) {
            if (src[2 * i] != src[2 * i + 1]) {
                mono = false;
                break;
            }
            dst[i] = src[2 * i];
        }
        if (!mono) {
            break;
        }
        offset += count;
    }
    const auto bytes = mono ? monoBytes : 2 * monoBytes;
    if (bytes > remaining) {
        overBudget = true;
        return false;
    }
    if (!mono) {
        samples->resize(size_t(w.frames) * 2);
        if (!file.seek(44) || file.read(reinterpret_cast<char*>(samples->data()), bytes) != bytes) {
            return false;
        }
    }
    qFromLittleEndian<qint16>(samples->data(), qsizetype(samples->size()), samples->data());
    clip.mono = mono;
    clip.pcm = std::move(samples);
    remaining -= bytes;
    next.samples.emplace(key, clip.pcm);
    return true;
}

struct TakeResult {
    std::vector<Wave> waves;
    QString warning;
    bool inferredGlide = false;
    QByteArray verifiedTiming;
};

inline QString takeWarning(TakeIssue issue)
{
    switch (issue) {
    case TakeIssue::Range:
        return QCoreApplication::translate("cantai", "The score range cannot be verified.");
    case TakeIssue::Lyrics:
        return QCoreApplication::translate("cantai", "Lyrics changed.");
    case TakeIssue::Notes:
        return QCoreApplication::translate("cantai", "Notes or duration no longer match.");
    case TakeIssue::Metadata:
        return QCoreApplication::translate("cantai", "The WAV has no usable synthesis data.");
    case TakeIssue::Count:
        return QCoreApplication::translate("cantai", "The take and score have different note counts.");
    case TakeIssue::Melody:
        return QCoreApplication::translate("cantai", "The take does not match the pitches or timing.");
    case TakeIssue::Wave:
        return QCoreApplication::translate("cantai", "The WAV length or start offset does not match the synthesis data.");
    case TakeIssue::SplitFiles:
        return QCoreApplication::translate("cantai", "Cantai split this take into phrases. A WAV is missing or cannot be assigned to a unique phrase. Wait for synthesis to finish, then recheck the links.");
    case TakeIssue::SplitNotes:
        return QCoreApplication::translate("cantai", "The phrases in this take do not cover the score notes in order. Preview them before requesting a new take.");
    case TakeIssue::Ready:
        break;
    }
    return {};
}

// A score range alone cannot prove that the notes and lyrics stayed the same.
inline TakeResult matchingTake(const Target& t, const QString& take, const QString& chunks)
{
    const auto files = isolatedWaves({ take }, chunks);
    // An empty request may still be in the queue.
    if (files.empty()) {
        return {};
    }
    const auto recorded = t.recorded.value(take);
    const auto path = takePath(take, chunks);
    auto inv = readPrepared(QDir::cleanPath(path + "/../prepared"));
    TakeResult result;
    auto issue = checkContent(recorded, t.content);
    if (issue != TakeIssue::Ready && !t.events.notes.isEmpty() && !inv.phrases.empty()) {
        issue = alignTake(inv, t.events, recorded, t.timings.value(take), result.verifiedTiming);
    } else if (issue == TakeIssue::Ready && !t.events.notes.isEmpty() && t.timings.value(take).isEmpty()) {
        result.verifiedTiming = t.events.timing();
    }
    if (issue != TakeIssue::Ready) {
        return { {}, takeWarning(issue) };
    }
    const bool sameContent = !t.content.isEmpty() && !recorded.isEmpty();
    result.inferredGlide = std::any_of(inv.phrases.begin(), inv.phrases.end(), [](const Phrase& p) {
        return p.inferredGlide;
    });
    if (inv.phrases.size() > 1 && std::none_of(inv.phrases.begin(), inv.phrases.end(), [&](const Phrase& p) {
        return p.notes.size() == t.notes.size();
    })) {
        std::vector<WaveTiming> times;
        for (const auto& w : files) {
            times.emplace_back(w.frames, w.leadMs);
        }
        auto parts = splitWaves(inv, times, files, 0);
        if (parts.empty()) {
            return { {}, takeWarning(TakeIssue::SplitFiles) };
        }
        if (!coversNotes(parts, inv, t.notes, sameContent)) {
            return { {}, takeWarning(TakeIssue::SplitNotes) };
        }
        for (size_t i = 0; i < parts.size(); ++i) {
            const auto& part = parts[i];
            for (auto index : part.files) {
                auto w = files[index];
                w.part = int(i);
                w.partCount = int(parts.size());
                w.start = t.notes[part.firstNote].start;
                w.end = t.notes[part.lastNote].end;
                result.waves.push_back(std::move(w));
            }
        }
        return result;
    }
    for (const auto& w : files) {
        issue = checkWave(inv, t.notes, sameContent, w.frames, w.leadMs);
        if (issue == TakeIssue::Ready) {
            result.waves.push_back(w);
        }
    }
    if (result.waves.empty()) {
        result.warning = takeWarning(issue);
    }
    return result;
}

// The dry run must preserve the actual playback windows, including split
// clips and overlapping selections. An ID match alone is insufficient.
inline bool samePlayback(const local::Plan& current, const local::Plan& proposed)
{
    if (current.size() != proposed.size()) {
        return false;
    }
    for (const auto& [layer, lane] : current) {
        const auto it = proposed.find(layer);
        if (it == proposed.end() || it->second.signature != lane.signature || it->second.clips.size() != lane.clips.size()) {
            return false;
        }
        for (size_t i = 0; i < lane.clips.size(); ++i) {
            const auto& a = lane.clips[i];
            const auto& b = it->second.clips[i];
            if (a.id != b.id || a.code != b.code || a.start != b.start || a.end != b.end || a.fileStart != b.fileStart
                || a.replace != b.replace || a.mono != b.mono || !a.pcm || a.pcm != b.pcm) {
                return false;
            }
        }
    }
    return true;
}

inline Prepared prepare(const Inventory& inv, std::vector<Target> targets, const std::atomic_bool& cancelled,
                        const AudioCache* previous = nullptr, const QSet<QString>& omitted = {})
{
    Prepared out;
    // Load only one WAV per interval. Favour explicit assignments, then
    // isolated takes, then the best existing note match for manual mode.
    auto priority = [](const Target& t) {
        return !t.choice.isEmpty() ? 2 : (!t.takes.isEmpty() ? 1 : 0);
    };
    std::stable_sort(targets.begin(), targets.end(), [&](const Target& a, const Target& b) {
        if (priority(a) != priority(b)) {
            return priority(a) > priority(b);
        }
        // Keep the most specific interval when two recordings overlap.
        // A longer phrase can still supply the gaps on either side.
        auto span = [](const Target& t) {
            return t.notes.empty() ? 0.0 : t.notes.back().end - t.notes.front().start;
        };
        return span(a) < span(b);
    });
    constexpr int budgetMiB = 256;
    qint64 available = qint64(budgetMiB) * 1024 * 1024;
    const auto files = QDir(inv.chunksPath).entryInfoList({ "*.wav" }, QDir::Files | QDir::NoSymLinks);
    // A selected range may span multiple existing takes or only part of one.
    // Key by score events from the same snapshot, never by approximate WAV length.
    using NoteKey = std::tuple<local::Layer, double, double, int>;
    std::set<NoteKey> covered;
    const auto key = [](const Target& t, const Note& n) {
        return NoteKey { t.layer, n.start, n.end, n.pitch };
    };
    for (const Target& t : targets) {
        if (cancelled.load()) {
            return {};
        }
        if ((t.takes.isEmpty() && t.indices.empty()) || inv.chunksPath.isEmpty()) {
            continue;
        }
        QString choice = t.choice;
        std::vector<Wave> eligible;
        std::vector<Wave> glides;
        for (const auto& take : t.takes) {
            if (cancelled.load()) {
                return {};
            }
            if (omitted.contains(take)) {
                continue;
            }
            const auto result = matchingTake(t, take, inv.chunksPath);
            const auto& waves = result.waves;
            if (waves.empty()) {
                if (!result.warning.isEmpty()) {
                    out.stale[take] = result.warning;
                    // Takes are newest first. An older alternative should
                    // not hide the latest result or a pinned selection.
                    const bool chosen = choice.startsWith(take + "-");
                    if (chosen || !out.stale.contains(t.code)) {
                        out.stale[t.code] = result.warning;
                    }
                }
                continue;
            }
            if (t.recorded.value(take).isEmpty() && !t.content.isEmpty()) {
                // Pre-0.8: the melody matches, but original lyrics are unavailable.
                out.observed[take] = t.content;
            }
            if (!result.verifiedTiming.isEmpty()) {
                out.verifiedTimings[take] = result.verifiedTiming;
            }
            // A short y/w can also be syllabic. Prefer a direct match when
            // available. Keep both sets in request order for explicit choices.
            auto& candidates = result.inferredGlide ? glides : eligible;
            candidates.insert(candidates.end(), waves.begin(), waves.end());
        }
        eligible.insert(eligible.end(), glides.begin(), glides.end());
        if (t.notes.empty()) {
            continue;
        }
        // Candidate availability is independent of playback priority, the
        // selected layer and the PCM budget. An empty request is not audio.
        std::vector<Wave> existing;
        if (eligible.empty() && !t.indices.empty() && !out.stale.contains(t.code)) {
            existing = candidates(inv, t.indices, &files);
        }
        if (!eligible.empty() || !existing.empty()) {
            for (const auto& note : t.notes) {
                covered.insert(key(t, note));
            }
        }
        auto& lane = (*out.plan)[t.layer];
        lane.signature = t.signature;
        local::Clip clip;
        clip.start = t.notes.front().start;
        clip.end = t.notes.back().end;
        clip.code = t.code.toStdString();
        // A short take must not silence the rest of a longer cached phrase.
        // Cut playback windows only, leaving the PCM and its time origin intact.
        std::vector<std::pair<double, double>> windows { { clip.start, clip.end } };
        bool partial = false;
        for (const auto& c : lane.clips) {
            std::vector<std::pair<double, double>> next;
            for (const auto& [a, b] : windows) {
                if (c.end <= a || c.start >= b) {
                    next.emplace_back(a, b);
                    continue;
                }
                partial = true;
                if (c.start - a > 0.01) {
                    next.emplace_back(a, c.start);
                }
                if (b - c.end > 0.01) {
                    next.emplace_back(c.end, b);
                }
            }
            windows.swap(next);
        }
        if (windows.empty()) {
            continue;
        }
        std::vector<local::Clip> loaded;
        QString selected;
        bool loadFailed = false;
        bool overBudget = false;
        auto accept = [&](const Wave& w, bool alternate = false) {
            const bool fixed = !choice.isEmpty() && choice == waveId(w) + "/" + QString::number(w.modified);
            if (!choice.isEmpty() && !fixed && !alternate) {
                return false;
            }
            if (!fixed && w.take.isEmpty() && (w.tested < 2 || w.hits != w.tested)) {
                return false;
            }
            const auto dir = w.take.isEmpty() ? inv.chunksPath : takePath(w.take, inv.chunksPath);
            // Stage the entire take before committing any playback window or
            // charging the PCM budget. A pinned layer overrides only its phrase.
            auto remaining = available;
            std::vector<local::Clip> pending;
            for (int i = 0; i < w.partCount; ++i) {
                const Wave* source = &w;
                if (i != w.part) {
                    auto it = std::find_if(eligible.begin(), eligible.end(), [&](const Wave& other) {
                        return other.take == w.take && other.part == i;
                    });
                    if (it == eligible.end()) {
                        return false;
                    }
                    source = &*it;
                }
                auto part = clip;
                if (w.partCount > 1) {
                    part.start = source->start;
                    part.end = source->end;
                }
                if (cancelled.load() || !readAudio(part, *source, dir, remaining, overBudget, previous, *out.cache, cancelled)) {
                    loadFailed = true;
                    return false;
                }
                part.replace = fixed || !w.take.isEmpty();
                pending.push_back(std::move(part));
            }
            available = remaining;
            selected = waveId(w);
            loaded = std::move(pending);
            return true;
        };
        for (const auto& w : eligible) {
            if (accept(w)) {
                break;
            }
        }
        if (loaded.empty() && !t.indices.empty() && !out.stale.contains(t.code)) {
            if (!eligible.empty()) {
                existing = candidates(inv, t.indices, &files);
            }
            for (const auto& wave : existing) {
                if (accept(wave)) {
                    break;
                }
            }
        }
        // A saved choice can disappear, change on disk, or belong to an
        // earlier edit. Keep it for Undo. Never guess a different layer of
        // that take or substitute an estimated match from the general cache.
        bool recovered = false;
        const auto pinned = choice.section('-', 0, 0);
        if (loaded.empty() && validTake(pinned) && t.takes.contains(pinned) && !t.content.isEmpty()) {
            for (const auto& w : eligible) {
                if (w.take != pinned && !t.recorded.value(w.take).isEmpty() && accept(w, true)) {
                    recovered = true;
                    break;
                }
            }
        }
        if (loaded.empty() && !choice.isEmpty() && !loadFailed && !out.stale.contains(t.code)) {
            out.stale[t.code] = QCoreApplication::translate("cantai", "No active link. Check the saved choice and other overlapping takes.");
        }
        if (loaded.empty() && loadFailed) {
            out.stale[t.code] = overBudget
                                ? QCoreApplication::translate("cantai", "Playback memory limit reached (%1 MiB). The WAV is saved. Regenerating will not free memory.").arg(budgetMiB)
                                : QCoreApplication::translate("cantai", "The audio could not be loaded. Check the files and available playback memory.");
        }
        QStringList playing;
        for (const auto& part : loaded) {
            for (const auto& [a, b] : windows) {
                auto window = part;
                window.start = std::max(a, part.start);
                window.end = std::min(b, part.end);
                if (window.start < window.end) {
                    lane.clips.push_back(std::move(window));
                    const auto id = QString::fromStdString(part.id);
                    if (!playing.contains(id)) {
                        playing.append(id);
                    }
                }
            }
        }
        if (!playing.empty()) {
            out.stale.remove(t.code);
            QVariantMap active { { "id", playing.contains(selected) ? selected : playing.front() },
                                 { "partial", partial }, { "fixed", !choice.isEmpty() && !recovered }, { "replace", loaded.front().replace } };
            if (recovered) {
                active["recovered"] = true;
            }
            if (loaded.size() > 1) {
                active["parts"] = playing;
            }
            out.active[t.code] = active;
        }
    }
    for (const auto& t : targets) {
        if (!t.notes.empty() && std::all_of(t.notes.begin(), t.notes.end(), [&](const Note& n) {
            return covered.count(key(t, n)) != 0;
        })) {
            out.withAudio.insert(t.code, true);
        }
    }
    return out;
}
}
