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
};

struct Prepared {
    std::shared_ptr<local::Plan> plan = std::make_shared<local::Plan>();
    QVariantMap active;
    QVariantMap withAudio;
    QVariantMap stale;
    QMap<QString, QString> observed;
};

inline QString waveId(const Wave& w)
{
    return w.take.isEmpty() ? w.id : w.take + "-" + w.id;
}

inline bool readAudio(local::Clip& clip, const Wave& w, const QString& dir, qint64& remaining)
{
    if (w.bytes > remaining || w.bytes <= 68) {
        return false;
    }
    const QFileInfo f(QDir(dir), w.id + ".wav");
    if (f.isSymLink() || f.size() != w.bytes || f.lastModified().toMSecsSinceEpoch() != w.modified) {
        return false;
    }
    QFile file(f.filePath());
    Wave info {};
    if (!loadWave(file, info) || info.frames != w.frames || !file.seek(44)) {
        return false;
    }
    auto samples = std::make_shared<std::vector<int16_t>>(size_t(w.frames) * 2);
    const auto bytes = qint64(w.frames) * 4;
    if (file.read(reinterpret_cast<char*>(samples->data()), bytes) != bytes) {
        return false;
    }
    qFromLittleEndian<qint16>(samples->data(), qsizetype(samples->size()), samples->data());
    clip.pcm = std::move(samples);
    remaining -= bytes;
    clip.id = waveId(w).toStdString();
    clip.fileStart = clip.start - info.leadMs / 1000.0;
    clip.end = std::min(clip.end, clip.fileStart + (info.frames - 1) / 44100.0);
    return true;
}

// Require all notes of the isolated take at the recorded position. The
// passage hash alone deliberately does not change on edits of pitch or tempo.
inline std::vector<Wave> matchingTake(const Target& t, const QString& take, const QString& chunks)
{
    if (!validTake(take) || t.notes.empty()) {
        return {};
    }
    const auto path = takePath(take, chunks);
    const auto inv = readPrepared(QDir::cleanPath(path + "/../prepared"));
    const auto files = isolatedWaves({ take }, chunks);
    const bool sameContent = !t.content.isEmpty() && t.recorded.value(take) == t.content;
    std::vector<Wave> matches;
    for (const auto& w : files) {
        for (const auto& p : inv.phrases) {
            if (p.notes.size() == t.notes.size() && match(p, t.notes, sameContent) == 0
                && p.frameCounts.contains(w.frames) && p.preRollMs.contains(w.leadMs)) {
                matches.push_back(w);
                break;
            }
        }
    }
    return matches;
}

inline Prepared prepare(const Inventory& inv, std::vector<Target> targets, const std::atomic_bool& cancelled)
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
    qint64 available = 256LL * 1024 * 1024;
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
        for (const auto& take : t.takes) {
            if (cancelled.load()) {
                return {};
            }
            const auto old = t.recorded.value(take);
            const bool changed = !old.isEmpty() && old != t.content;
            const auto waves = changed ? std::vector<Wave>{} : matchingTake(t, take, inv.chunksPath);
            if (waves.empty()) {
                // A failed/queued request has no WAV. It is not an outdated recording.
                if (!isolatedWaves({ take }, inv.chunksPath).empty()) {
                    const auto reason = changed && old.section('/', 0, 0) == t.content.section('/', 0, 0)
                                        ? QCoreApplication::translate("cantai", "Lyrics changed.")
                                        : QCoreApplication::translate("cantai", "Notes or duration no longer match.");
                    out.stale[take] = reason;
                    out.stale[t.code] = reason;
                    if (choice.startsWith(take + "-")) {
                        choice.clear(); // keep the original preference on disk for Undo
                    }
                }
                continue;
            }
            if (old.isEmpty() && !t.content.isEmpty()) {
                // Pre-0.8: the melody matches, but original lyrics are unavailable.
                out.observed[take] = t.content;
            }
            eligible.insert(eligible.end(), waves.begin(), waves.end());
        }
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
        auto accept = [&](const Wave& w) {
            const bool fixed = !choice.isEmpty() && choice == waveId(w) + "/" + QString::number(w.modified);
            if (!choice.isEmpty() && !fixed) {
                return false;
            }
            if (!fixed && w.take.isEmpty() && (w.tested < 2 || w.hits != w.tested)) {
                return false;
            }
            const auto dir = w.take.isEmpty() ? inv.chunksPath : takePath(w.take, inv.chunksPath);
            if (!readAudio(clip, w, dir, available)) {
                return false;
            }
            clip.replace = fixed || !w.take.isEmpty();
            return true;
        };
        for (const auto& w : eligible) {
            if (accept(w)) {
                break;
            }
        }
        if (clip.id.empty() && !t.indices.empty() && !out.stale.contains(t.code)) {
            if (!eligible.empty()) {
                existing = candidates(inv, t.indices, &files);
            }
            for (const auto& wave : existing) {
                if (accept(wave)) {
                    break;
                }
            }
        }
        if (!clip.id.empty()) {
            const auto fileEnd = clip.end;
            for (const auto& [a, b] : windows) {
                clip.start = a;
                clip.end = std::min(b, fileEnd);
                if (clip.start < clip.end) {
                    lane.clips.push_back(clip);
                }
            }
            if (!lane.clips.empty() && lane.clips.back().code == clip.code) {
                out.stale.remove(t.code);
                out.active[t.code] = QVariantMap{ { "id", QString::fromStdString(clip.id) },
                                                 { "partial", partial }, { "fixed", !choice.isEmpty() }, { "replace", clip.replace } };
            }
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
