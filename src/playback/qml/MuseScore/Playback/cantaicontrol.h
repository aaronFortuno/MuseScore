// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "mpe/events.h"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <limits>
#include <optional>

namespace mu::playback::cantai {
// Use a new PlaybackData, never a copy with live mainStream/offStream channels.
// The temporary sampler receives the same absolute times, articulation, language,
// lyrics and dynamics but no notes from another layer or outside the range.
struct Passage {
    muse::mpe::PlaybackData data;
    int count = 0;
    bool crossesBoundary = false;
    bool repeated = false;
    bool omittedOoh = false;
    QStringList pronunciation;
};

inline QStringList syllables(const Passage& passage)
{
    QStringList words;
    for (const auto& bucket : passage.data.originEvents) {
        for (const auto& e : bucket.second) {
            const auto* word = std::get_if<muse::mpe::SyllableEvent>(&e);
            if (word && !word->text.empty()) {
                words.append(word->text.toQString());
            }
        }
    }
    return words;
}

// Only change the temporary track, after recording its score fingerprint.
// A dangling hyphen can leave an entire word buffered at end of input.
inline bool prepareSyllables(Passage& passage)
{
    using muse::mpe::SyllableEvent;
    std::vector<SyllableEvent*> words;
    for (auto& bucket : passage.data.originEvents) {
        for (auto& e : bucket.second) {
            auto* word = std::get_if<SyllableEvent>(&e);
            if (word && !word->text.empty()) {
                words.push_back(word);
            }
        }
    }
    if (!passage.pronunciation.isEmpty()) {
        if (size_t(passage.pronunciation.size()) != words.size()
            || std::any_of(passage.pronunciation.cbegin(), passage.pronunciation.cend(),
                           [](const QString& text) { return text.trimmed().isEmpty(); })) {
            return false;
        }
        for (size_t i = 0; i < words.size(); ++i) {
            words[i]->text = muse::String::fromQString(passage.pronunciation.at(i));
        }
    }
    if (!words.empty()) {
        words.back()->flags.setFlag(SyllableEvent::HyphenedToNext, false);
    }
    return true;
}

// Hash the score as written, independently of per-take pronunciation.
// Separate lyrics from pitches and timings to explain a mismatch.
inline QString contentKey(const Passage& passage)
{
    if (!passage.count || passage.crossesBoundary || passage.repeated) {
        return {};
    }
    QJsonArray notes, words;
    for (const auto& bucket : passage.data.originEvents) {
        for (const auto& e : bucket.second) {
            if (const auto* n = std::get_if<muse::mpe::NoteEvent>(&e)) {
                const auto& a = n->arrangementCtx();
                notes.append(QJsonArray{ double(a.nominalTimestamp), double(a.nominalDuration),
                                         double(n->pitchCtx().nominalPitchLevel) });
            } else if (const auto* word = std::get_if<muse::mpe::SyllableEvent>(&e)) {
                words.append(QJsonArray{ double(bucket.first), word->text.toQString(),
                                         word->flags.testFlag(muse::mpe::SyllableEvent::HyphenedToNext) });
            }
        }
    }
    auto digest = [](const QJsonArray& list) {
        return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(list).toJson(QJsonDocument::Compact),
                                                           QCryptographicHash::Sha256).toHex());
    };
    return digest(notes) + '/' + digest(words);
}

template<typename TickAt>
Passage extract(const muse::mpe::PlaybackData& source, int staff, int voice, int from, int to, TickAt tickAt, bool skipOoh = false)
{
    using namespace muse::mpe;
    Passage result;
    result.data.setupData = source.setupData;
    const auto layer = makeLayerIdx(staff, voice);
    auto first = std::numeric_limits<timestamp_t>::max();
    auto last = std::numeric_limits<timestamp_t>::lowest();
    int previous = -1;
    timestamp_t previousTime = 0;
    for (const auto& bucket : source.originEvents) {
        for (const auto& event : bucket.second) {
            const auto* note = std::get_if<muse::mpe::NoteEvent>(&event);
            if (!note) {
                continue;
            }
            const auto& a = note->arrangementCtx();
            if (int(a.staffLayerIndex) != staff || int(a.voiceLayerIndex) != voice || a.nominalDuration <= 0) {
                continue;
            }
            const int start = tickAt(a.nominalTimestamp / 1e6);
            const auto endUs = a.nominalTimestamp + a.nominalDuration;
            const int end = tickAt((double(endUs) - 10.0) / 1e6);
            if (start >= to || (start < from && end <= from)) {
                continue;
            }
            if (start < from || end > to || end < start) {
                result.crossesBoundary = true;
                continue;
            }
            if (start < previous || (start == previous && previousTime != a.nominalTimestamp)) {
                result.repeated = true;
            }
            previous = start;
            previousTime = a.nominalTimestamp;
            first = std::min(first, a.nominalTimestamp);
            last = std::max(last, timestamp_t(endUs));
            ++result.count;
        }
    }
    if (!result.count || result.crossesBoundary || result.repeated) {
        return result;
    }
    std::optional<SyllableEvent> held;
    bool startsWithText = false;
    bool connected = false;
    for (const auto& bucket : source.originEvents) {
        for (const auto& event : bucket.second) {
            bool include = false;
            if (const auto* n = std::get_if<muse::mpe::NoteEvent>(&event)) {
                const auto& a = n->arrangementCtx();
                if (int(a.staffLayerIndex) != staff || int(a.voiceLayerIndex) != voice) {
                    continue;
                }
                if (a.nominalTimestamp < first && std::abs(double(a.nominalTimestamp + a.nominalDuration - first)) < 1000) {
                    connected = true;
                }
                include = a.nominalTimestamp >= first && a.nominalTimestamp < last
                          && a.nominalDuration > 0 && a.nominalTimestamp + a.nominalDuration <= last
                          && tickAt(a.nominalTimestamp / 1e6) >= from && tickAt(a.nominalTimestamp / 1e6) < to;
            } else if (const auto* syllable = std::get_if<SyllableEvent>(&event)) {
                if (syllable->layerIdx != layer) {
                    continue;
                }
                if (bucket.first < first) {
                    held = *syllable;
                } else if (bucket.first == first) {
                    startsWithText = true;
                }
                include = bucket.first >= first && bucket.first < last;
            } else if (const auto* preset = std::get_if<SoundPresetChangeEvent>(&event)) {
                include = preset->layerIdx == layer && bucket.first < last;
                if (include && skipOoh && preset->code == u"Ooh") {
                    result.omittedOoh = true;
                    include = false;
                }
            } else if (const auto* text = std::get_if<TextArticulationEvent>(&event)) {
                include = text->layerIdx == layer && bucket.first < last;
            }
            if (include) {
                result.data.originEvents[bucket.first].push_back(event);
            }
        }
    }
    // A phrase can start within a melisma. Carry its text only across a
    // continuous note boundary, never across a rest or from another voice.
    if (connected && held && !startsWithText) {
        result.data.originEvents[first].push_back(*held);
    }
    for (const auto& dyn : source.dynamics) {
        if (dyn.first == layer) {
            result.data.dynamics[layer] = dyn.second;
        }
    }
    return result;
}
}
