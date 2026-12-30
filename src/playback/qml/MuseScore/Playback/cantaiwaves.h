// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "cantaifragments.h"
#include <QDateTime>
#include <QLibrary>
#include <QSettings>
#include <QtEndian>
#include <QVariantList>
#include <array>

namespace mu::playback::cantai {
struct Wave {
    QString id;
    qint64 bytes;
    qint64 modified;
    int frames;
    int leadMs;
    int hits = 0;
    int tested = 0;
    int heard = 0;
    QString take;
    bool layered = false;
    int part = 0;
    int partCount = 1;
    double start = 0;
    double end = 0;
};

// This reader deliberately supports only the local 44.1 kHz PCM16 stereo
// layout we observed. Do not interpret an arbitrary extra RIFF field as PST.
inline bool loadWave(QFile& file, Wave& out)
{
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const auto header = file.read(44);
    if (header.size() != 44 || !header.startsWith("RIFF") || header.mid(8, 8) != "WAVEfmt "
        || qFromLittleEndian<quint32>(header.data() + 16) != 16
        || qFromLittleEndian<quint16>(header.data() + 20) != 1
        || qFromLittleEndian<quint16>(header.data() + 22) != 2
        || qFromLittleEndian<quint32>(header.data() + 24) != 44100
        || qFromLittleEndian<quint16>(header.data() + 34) != 16 || header.mid(36, 4) != "data") {
        return false;
    }
    const qint64 size = qFromLittleEndian<quint32>(header.data() + 40);
    if (size < 4 || size % 4 != 0 || size + 68 != file.size() || !file.seek(size + 44)) {
        return false;
    }
    const auto footer = file.read(24);
    if (footer.size() != 24 || footer.left(8) != QByteArray::fromHex("444d505301001000")) {
        return false;
    }
    const double pst = qFromLittleEndian<double>(footer.data() + 8);
    if (!std::isfinite(pst) || pst < -1 || pst > 0) {
        return false;
    }
    out.frames = int(size / 4);
    out.leadMs = qRound(-pst * 1000);
    return true;
}

// Estimate a sung fundamental around the middle of a note. Read only short
// windows from disk. A weak, unvoiced window never counts as a pitch match.
inline double estimateMidi(QFile& file, int frames, double centerSec)
{
    constexpr int stride = 5;
    constexpr int count = 720;
    constexpr int maxLag = 154;
    constexpr int window = count + maxLag;
    if (frames < window * stride || centerSec < 0 || centerSec > frames / 44100.0) {
        return -1;
    }
    const int first = std::clamp(qRound(centerSec * 44100) - window * stride / 2, 0, frames - window * stride);
    if (!file.seek(44 + 4LL * first)) {
        return -1;
    }
    const auto samples = file.read(4 * window * stride);
    if (samples.size() != 4 * window * stride) {
        return -1;
    }
    std::array<double, window> x {};
    double mean = 0;
    for (int i = 0; i < window; ++i) {
        for (int j = 0; j < stride; ++j) {
            const char* p = samples.constData() + (stride * i + j) * 4;
            x[i] += qFromLittleEndian<qint16>(p) + qFromLittleEndian<qint16>(p + 2);
        }
        mean += x[i];
    }
    for (auto& sample : x) {
        sample -= mean / window;
    }
    std::array<double, maxLag + 1> corr {};
    double best = 0;
    for (int lag = 6; lag <= maxLag; ++lag) {
        double dot = 0, power = 0;
        for (int i = 0; i < count; ++i) {
            dot += x[i] * x[i + lag];
            power += x[i] * x[i] + x[i + lag] * x[i + lag];
        }
        if (power < count * 10000.0) {
            return -1;
        }
        corr[lag] = 2 * dot / power;
        best = std::max(best, corr[lag]);
    }
    for (int lag = 7; lag < maxLag; ++lag) {
        const double a = corr[lag - 1], b = corr[lag], c = corr[lag + 1];
        if (b >= std::max(0.52, best * 0.88) && b > a && b >= c) {
            const double period = lag + 0.5 * (a - c) / (a - 2 * b + c);
            return 69 + 12 * std::log2(8820 / (period * 440));
        }
    }
    return -1;
}

inline std::vector<Wave> candidates(const Inventory& inventory, const std::vector<size_t>& indices,
                                    const QFileInfoList* indexed = nullptr)
{
    std::vector<Wave> result;
    QSet<qint64> sizes;
    for (size_t idx : indices) {
        for (const auto& timing : inventory.phrases.at(idx).timings) {
            sizes.insert(timing.first);
        }
    }
    if (sizes.empty() || inventory.chunksPath.isEmpty()) {
        return result;
    }
    const QRegularExpression numeric("^[0-9]{1,20}$");
    const auto files = indexed ? *indexed : QDir(inventory.chunksPath).entryInfoList({ "*.wav" }, QDir::Files | QDir::NoSymLinks);
    for (const QFileInfo& entry : files) {
        if (!numeric.match(entry.completeBaseName()).hasMatch() || !sizes.contains((entry.size() - 68) / 4)) {
            continue;
        }
        QFile file(entry.filePath());
        Wave w { entry.completeBaseName(), entry.size(), entry.lastModified().toMSecsSinceEpoch(), 0, 0 };
        if (!loadWave(file, w)) {
            continue;
        }
        for (size_t idx : indices) {
            const auto& phrase = inventory.phrases.at(idx);
            if (!phrase.timings.count({ w.frames, w.leadMs })) {
                continue;
            }
            // All matching requests in a row refer to the same score notes.
            w.tested = std::min(int(phrase.notes.size()), 12);
            for (int j = 0; j < w.tested; ++j) {
                const auto& n = phrase.notes.at(w.tested == 1 ? 0 : j * (phrase.notes.size() - 1) / (w.tested - 1));
                const double t = (n.start + n.end) / 2 - phrase.offset + w.leadMs / 1000.0;
                const double midi = estimateMidi(file, w.frames, t);
                if (midi > 0) {
                    ++w.heard;
                    if (std::abs(midi - n.pitch) < 0.85) {
                        ++w.hits;
                    }
                }
            }
            result.push_back(w);
            break;
        }
    }
    std::stable_sort(result.begin(), result.end(), [](const Wave& a, const Wave& b) {
        const int sa = 3 * a.hits - a.heard;
        const int sb = 3 * b.hits - b.heard;
        return sa == sb ? a.modified > b.modified : sa > sb;
    });
    return result;
}

inline bool validTake(const QString& take)
{
    static const QRegularExpression pattern(QStringLiteral("^CM[0-9a-f]{20}$"));
    return pattern.match(take).hasMatch();
}

inline QString takePath(const QString& take, const QString& chunks = {})
{
    if (!validTake(take)) {
        return {};
    }
    if (!chunks.isEmpty()) {
        return QDir::cleanPath(chunks + "/../../../" + take + "/render_cache/chunks");
    }
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + "/MuseSampler/Cache/" + take + "/render_cache/chunks";
}

inline int sustainedPitch(const QSet<int>& pitches, const std::array<double, 5>& samples)
{
    int pitch = -1;
    int hits = 0;
    for (double sample : samples) {
        if (sample < 0) {
            continue;
        }
        int found = -1;
        for (int candidate : pitches) {
            if (std::abs(sample - candidate) < 0.85) {
                if (found >= 0) {
                    return -1;
                }
                found = candidate;
            }
        }
        if (found >= 0) {
            if (pitch >= 0 && pitch != found) {
                return -1;
            }
            pitch = found;
            ++hits;
        }
    }
    return hits >= 3 ? pitch : -1;
}

// Timing cannot distinguish simultaneous sustained notes of equal length.
// Only retry this special case with consistent pitch evidence from the WAVs.
// Do not use filenames, file dates or the order of the singers as evidence.
inline std::vector<PhrasePart> splitWaves(const Inventory& inv, const std::vector<WaveTiming>& times,
                                          const std::vector<Wave>& waves, size_t first)
{
    auto parts = splitLayout(inv, times);
    if (!parts.empty() || inv.skipped || inv.phrases.size() < 2 || times.size() > waves.size()
        || first != waves.size() - times.size()) {
        return parts;
    }
    const auto& base = inv.phrases.front();
    QSet<int> pitches;
    for (size_t i = 0; i < inv.phrases.size(); ++i) {
        const auto& p = inv.phrases[i];
        if (p.notes.size() != 1 || p.notes.front().end - p.offset < 0.6
            || std::abs(p.offset - base.offset) > 0.001 || std::abs(p.notes.front().end - base.notes.front().end) > 0.035
            || p.timings.empty() || *p.timings.begin() != *p.timings.rbegin()
            || *p.timings.begin() != *base.timings.begin() || pitches.contains(p.notes.front().pitch)) {
            return {};
        }
        pitches.insert(p.notes.front().pitch);
        parts.push_back({ i, {} });
    }
    for (size_t i = 0; i < times.size(); ++i) {
        const auto& wave = waves[first + i];
        if (!base.timings.count({ wave.frames, wave.leadMs })) {
            return {};
        }
        QFile file(takePath(wave.take, inv.chunksPath) + "/" + wave.id + ".wav");
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        std::array<double, 5> samples;
        for (size_t j = 0; j < samples.size(); ++j) {
            const double at = wave.leadMs / 1000.0 + (0.25 + 0.125 * j) * (base.notes.front().end - base.offset);
            samples[j] = estimateMidi(file, wave.frames, at);
        }
        const int pitch = sustainedPitch(pitches, samples);
        if (pitch < 0) {
            return {};
        }
        for (auto& part : parts) {
            if (inv.phrases[part.phrase].notes.front().pitch == pitch) {
                part.files.push_back(i);
            }
        }
    }
    for (const auto& part : parts) {
        if (part.files.empty() || part.files.size() != size_t(inv.phrases[part.phrase].layers)) {
            return {};
        }
    }
    return parts;
}

// Require every expected file for a freshly completed render or an inventory
// decision. Playback can still use a remaining layer after deliberate removal.
inline bool completeOutput(const Inventory& inv, const std::vector<Wave>& waves, size_t first = 0)
{
    if (inv.skipped || inv.phrases.empty() || first >= waves.size()) {
        return false;
    }
    std::multiset<WaveTiming> expected;
    for (const auto& p : inv.phrases) {
        if (p.timings.size() != size_t(p.layers)) {
            return false;
        }
        expected.insert(p.timings.begin(), p.timings.end());
    }
    for (size_t i = first; i < waves.size(); ++i) {
        auto it = expected.find({ waves[i].frames, waves[i].leadMs });
        if (it == expected.end()) {
            return false;
        }
        expected.erase(it);
    }
    return expected.empty();
}

// The sampler may return several layers for one isolated request. Keep each
// file separately addressable, including identical filenames in different takes.
inline std::vector<Wave> isolatedWaves(const QStringList& takes, const QString& chunks = {}, bool identifyLayers = false)
{
    std::vector<Wave> result;
    for (const auto& take : takes) {
        if (!validTake(take)) {
            continue;
        }
        const auto folder = takePath(take, chunks);
        const auto first = result.size();
        const auto files = QDir(folder).entryInfoList({ "*.wav" }, QDir::Files | QDir::NoSymLinks, QDir::Time);
        for (const QFileInfo& entry : files) {
            if (!QRegularExpression("^[0-9]{1,20}$").match(entry.completeBaseName()).hasMatch()) {
                continue;
            }
            Wave w { entry.completeBaseName(), entry.size(), entry.lastModified().toMSecsSinceEpoch(), 0, 0 };
            QFile file(entry.filePath());
            if (loadWave(file, w)) {
                w.take = take;
                result.push_back(w);
            }
        }
        // Group layers within each uniquely identified phrase.
        // Leave playback order and the keys of existing choices untouched.
        const auto count = result.size() - first;
        if (!identifyLayers || count < 2 || count != size_t(files.size())) {
            continue;
        }
        const auto data = readPrepared(QDir::cleanPath(folder + "/../prepared"));
        if (data.phrases.size() > 1) {
            std::vector<WaveTiming> times;
            for (size_t i = first; i < result.size(); ++i) {
                times.emplace_back(result[i].frames, result[i].leadMs);
            }
            const auto parts = splitWaves(data, times, result, first);
            for (size_t i = 0; i < parts.size(); ++i) {
                for (auto index : parts[i].files) {
                    auto& w = result[first + index];
                    w.part = int(i);
                    w.partCount = int(parts.size());
                    w.layered = true;
                }
            }
            std::stable_sort(result.begin() + first, result.end(), [](const Wave& a, const Wave& b) {
                return a.part < b.part;
            });
            continue;
        }
        if (data.skipped || data.phrases.size() != 1) {
            continue;
        }
        auto begin = result.begin() + first;
        if (completeOutput(data, result, first)) {
            for (auto it = begin; it != result.end(); ++it) {
                it->layered = true;
            }
        }
    }
    return result;
}

struct TakeOutput {
    int count = 0;
    TakeIssue issue = TakeIssue::Metadata;
};

inline TakeOutput verifyOutput(const QString& take, const QString& chunks = {})
{
    const auto path = takePath(take, chunks);
    if (path.isEmpty()) {
        return {};
    }
    const auto waves = isolatedWaves({ take }, chunks);
    const auto inv = readPrepared(QDir::cleanPath(path + "/../prepared"));
    const int count = int(waves.size());
    if (completeOutput(inv, waves)) {
        return { count, TakeIssue::Ready };
    }
    if (inv.skipped || inv.phrases.empty()) {
        return { count, TakeIssue::Metadata };
    }
    return { count, inv.phrases.size() > 1 ? TakeIssue::SplitFiles : TakeIssue::Wave };
}

inline bool playClip(const QString& path)
{
#ifdef Q_OS_WIN
    using Player = int (__stdcall *)(const wchar_t*, void*, unsigned long);
    static const auto player = reinterpret_cast<Player>(QLibrary::resolve(QStringLiteral("winmm"), "PlaySoundW"));
    if (!player) {
        return false;
    }
    if (path.isEmpty()) {
        return player(nullptr, nullptr, 0) != 0;
    }
    const auto native = QDir::toNativeSeparators(path);
    // SND_FILENAME | SND_ASYNC | SND_NODEFAULT. No file association or shell.
    return player(reinterpret_cast<const wchar_t*>(native.utf16()), nullptr, 0x20003) != 0;
#else
    Q_UNUSED(path);
    return false;
#endif
}
}
