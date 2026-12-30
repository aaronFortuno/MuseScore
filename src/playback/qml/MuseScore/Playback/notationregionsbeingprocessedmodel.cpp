/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "notationregionsbeingprocessedmodel.h"
#include "log.h"
#include "cantaifragments.h"
#include "cantaicontrol.h"
#include "notation/inotationinteraction.h"
#include "notation/inotationselection.h"
#include <QUuid>
#include "cantaiwaves.h"
#include <QCoreApplication>
#include "cantaiplayback.h"
#include "cantaiindex.h"
#include <QPointer>
#include <QMouseEvent>
#include <algorithm>
#include <set>

#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QCryptographicHash>
#include "engraving/dom/masterscore.h"
#include "notation/inotationundostack.h"

#include <QTransform>
#include <QVariant>

#include "engraving/dom/chordrest.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/system.h"

#include "notation/imasternotation.h"
#include "notation/inotation.h"
#include "notation/inotationparts.h" // IWYU pragma: keep
#include "notation/inotationplayback.h" // IWYU pragma: keep
#include "project/inotationproject.h"
#include "cantaidocument.h"

using namespace muse::audio;
using namespace mu::playback;
using namespace mu::engraving;
using namespace mu::notation;

static const Segment* findSegmentFrom(const Score* score, const System* system,
                                      const int tickFrom, const staff_idx_t staffIdx)
{
    const Segment* segment = score->tick2leftSegment(Fraction::fromTicks(tickFrom), /*MM*/ true, SegmentType::ChordRest);
    if (!segment || segment->system() != system) {
        return nullptr;
    }

    const track_idx_t trackIdx = staff2track(staffIdx);
    const EngravingItem* item = segment->element(trackIdx);
    if (!item) {
        return nullptr;
    }

    if (!item->isRest()) {
        return segment;
    }

    while (segment && item && item->isRest()) {
        segment = segment->next1(SegmentType::ChordRest);
        item = segment ? segment->element(trackIdx) : nullptr;
    }

    return segment;
}

static const Segment* findSegmentTo(const Score* score, const System* system, const Segment* segmentFrom,
                                    const int tickTo, const staff_idx_t staffIdx)
{
    const Segment* segment = score->tick2leftSegment(Fraction::fromTicks(tickTo), /*MM*/ true, SegmentType::ChordRest);
    if (!segment || segment->system() != system) {
        return nullptr;
    }

    if (segment == segmentFrom) {
        return segment;
    }

    const track_idx_t trackIdx = staff2track(staffIdx);
    const EngravingItem* item = segment->element(trackIdx);
    if (!item) {
        return nullptr;
    }

    if (!item->isRest()) {
        return segment;
    }

    while (segment && item && item->isRest()) {
        segment = segment->prev1(SegmentType::ChordRest);
        item = segment ? segment->element(trackIdx) : nullptr;
    }

    return segment;
}

NotationRegionsBeingProcessedModel::NotationRegionsBeingProcessedModel(QObject* parent)
    : QAbstractListModel(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    gainProfile(); // Load the saved scale even if Cantai controls stay hidden.
    m_noticeTimer.setSingleShot(true);
    connect(&m_noticeTimer, &QTimer::timeout, this, &NotationRegionsBeingProcessedModel::clearMessage);
    m_nextJob.setSingleShot(true);
    connect(&m_nextJob, &QTimer::timeout, this, &NotationRegionsBeingProcessedModel::startNextJob);
    m_responseTimer.setSingleShot(true);
    connect(&m_responseTimer, &QTimer::timeout, this, [this]() {
        if (!m_rendering || (!m_jobFolder.isEmpty() && !cantai::isolatedWaves({ m_jobFolder }).empty())) {
            return;
        }
        m_offerNoOoh = bool(m_retry);
        reportJob(QCoreApplication::translate("cantai", "No progress after 15 s"));
    });
    m_jobTimer.setSingleShot(true);
    connect(&m_jobTimer, &QTimer::timeout, this, [this]() {
        if (m_rendering) {
            finishJob(QCoreApplication::translate("cantai", "No progress for 3 min. Check WAV files before retrying."));
        }
    });
    m_clipTimer.setSingleShot(true);
    connect(&m_clipTimer, &QTimer::timeout, this, &NotationRegionsBeingProcessedModel::stopClip);
}

NotationRegionsBeingProcessedModel::~NotationRegionsBeingProcessedModel()
{
    if (m_cancelPlan) {
        m_cancelPlan->store(true);
    }
    releaseTrack();
    stopClip();
}

QVariant NotationRegionsBeingProcessedModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= rowCount()) {
        return QVariant();
    }

    const RegionInfo& region = m_regions.at(index.row());

    switch (role) {
    case RectRole: return region.viewRect;
    case ProgressRole: {
        auto it = m_tracksBeingProcessed.find(region.trackId);
        return it != m_tracksBeingProcessed.end() ? it->second.progress : 0;
    }
    }

    return QVariant();
}

int NotationRegionsBeingProcessedModel::rowCount(const QModelIndex&) const
{
    return m_regions.size();
}

QHash<int, QByteArray> NotationRegionsBeingProcessedModel::roleNames() const
{
    static const QHash<int, QByteArray> roles {
        { RectRole, "rect" },
        { ProgressRole, "progress" },
    };

    return roles;
}

void NotationRegionsBeingProcessedModel::load()
{
    audioConfiguration()->autoProcessOnlineSoundsInBackgroundChanged().onReceive(this, [this](bool) {
        emit manualChanged();
    });
    m_scanTimer.setSingleShot(true);
    m_layoutTimer.setSingleShot(true);
    connect(&m_scanTimer, &QTimer::timeout, this, &NotationRegionsBeingProcessedModel::refreshFragments);
    connect(&m_layoutTimer, &QTimer::timeout, this, &NotationRegionsBeingProcessedModel::layoutFragments);
    clear();
    projectSession()->masterNotationChanged().onNotify(this, [this]() {
        clear();
        scheduleScan();
    });

    onOnlineSoundsChanged();
    playbackController()->onlineSoundsChanged().onNotify(this, [this]() {
        onOnlineSoundsChanged();
    });

    listenViewModeChanges();
    scheduleScan();

    projectSession()->currentNotationChanged().onNotify(this, [this]() {
        listenViewModeChanges();
        rebuildFragments();
        scheduleScan();
        setRegions(calculateRegions(m_tracksBeingProcessed));
    });

    playbackController()->isPlayingChanged().onReceive(this, [this](bool) {
        onIsPlayingChanged();
    });

    configuration()->onlineSoundsShowProgressBarModeChanged().onNotify(this, [this]() {
        initShouldShowRegions();
        setRegions(calculateRegions(m_tracksBeingProcessed));
    });
}

QVariant NotationRegionsBeingProcessedModel::notationViewMatrix() const
{
    return m_notationViewMatrix;
}

bool NotationRegionsBeingProcessedModel::isEmpty() const
{
    return m_regions.empty();
}

QColor NotationRegionsBeingProcessedModel::progressBackgroundColor() const
{
    return notationConfiguration()->selectionColor(VOICES); // "all voices" color
}

QColor NotationRegionsBeingProcessedModel::progressTextColor() const
{
    return notationConfiguration()->notationColor();
}

void NotationRegionsBeingProcessedModel::setNotationViewMatrix(const QVariant& matrix)
{
    if (m_notationViewMatrix == matrix) {
        return;
    }

    m_notationViewMatrix = matrix.value<QTransform>();
    emit notationViewMatrixChanged();
    emit fragmentRectsChanged();

    onViewMatrixChanged();
}

bool NotationRegionsBeingProcessedModel::isPlaying() const
{
    return playbackController()->isPlaying();
}

void NotationRegionsBeingProcessedModel::clear()
{
    if (m_cancelPlan) {
        m_cancelPlan->store(true);
    }
    invalidateStorage();
    m_planLifetime.reset();
    m_audioCache.reset();
    m_linkTargets.reset();
    m_assignments.clear();
    m_withAudio.clear();
    m_outdated.clear();
    m_preparing = false;
    emit assignmentsChanged();
    m_nextJob.stop();
    m_queue.clear();
    m_failures.clear();
    releaseTrack();
    notice({});
    m_selectStaff = m_selectStaffEnd = -1;
    resetClips();
    m_phraseIndices.clear();
    ++m_generation;
    m_processingConfirmation.invalidate();
    m_inventory.reset();
    m_catalogDocument.clear();
    m_locations.clear();
    m_fragments.clear();
    m_fragmentRects.clear();
    m_markerObstacles.clear();
    m_inventoryInfo.clear();
    m_onlineSounds.clear();
    emit fragmentsChanged();
    emit fragmentRectsChanged();
    m_tracksBeingProcessed.clear();
    initShouldShowRegions();
    setRegions({});
}

void NotationRegionsBeingProcessedModel::setRegions(const QList<RegionInfo>& regions)
{
    if (m_regions == regions) {
        return;
    }

    const bool wasEmpty = m_regions.empty();
    beginResetModel();
    m_regions = regions;
    endResetModel();

    if (wasEmpty != m_regions.empty()) {
        emit isEmptyChanged();
    }
}

void NotationRegionsBeingProcessedModel::onOnlineSoundsChanged()
{
    const std::map<TrackId, AudioResourceMeta>& newSounds = playbackController()->onlineSounds();

    for (const auto& pair : newSounds) {
        auto it = m_onlineSounds.find(pair.first);
        if (it == m_onlineSounds.end() || it->second != pair.second) {
            startListeningToProgress(pair.first);
        }
    }

    for (const auto& pair : m_onlineSounds) {
        if (!muse::contains(newSounds, pair.first)) {
            stopListeningToProgress(pair.first);
        }
    }

    m_processingConfirmation.invalidate();
    m_onlineSounds = newSounds;
    scheduleScan();
    emit fragmentsChanged();
}

void NotationRegionsBeingProcessedModel::onIsPlayingChanged()
{
    if (isPlaying()) {
        stopClip();
    }
    const OnlineSoundsShowProgressBarMode mode = configuration()->onlineSoundsShowProgressBarMode();
    if (mode != OnlineSoundsShowProgressBarMode::DuringPlayback) {
        return;
    }

    if (!isPlaying()) {
        m_shouldShowRegions = !m_tracksBeingProcessed.empty();
        return;
    }

    m_shouldShowRegions = true;
    setRegions(calculateRegions(m_tracksBeingProcessed));
}

void NotationRegionsBeingProcessedModel::listenViewModeChanges()
{
    INotationPtr notation = projectSession()->currentNotation();
    if (!notation) {
        return;
    }

    notation->viewModeChanged().onNotify(this, [this]() {
        m_layoutTimer.start(80);
        setRegions(calculateRegions(m_tracksBeingProcessed));
    }, Asyncable::Mode::SetReplace /* FIXME */);
    notation->notationChanged().onReceive(this, [this](const muse::RectF&) {
        if (!m_locations.empty() && !m_layoutTimer.isActive()) {
            m_layoutTimer.start(80);
        }
    }, Asyncable::Mode::SetReplace);
    // Save As can create a copy without changing any notes. Saving in
    // place can replace the physical file. Observe both after the save.
    if (const auto project = projectSession()->project()) {
        auto afterSave = [this]() {
            QTimer::singleShot(0, this, [this]() {
                const auto current = projectSession()->project();
                if (current && !current->isNeedSave() && !m_fragments.empty()) {
                    documentId(true);
                }
            });
        };
        project->pathChanged().onNotify(this, afterSave, Asyncable::Mode::SetReplace);
        project->needSaveChanged().onNotify(this, afterSave, Asyncable::Mode::SetReplace);
    }
    // Only rescan after a score transaction. Selection and undo-stack UI
    // notifications are not edits. Requests (including the no-Ooh retry)
    // own their event snapshots, so editing or undoing cannot mutate them.
    const auto master = projectSession()->masterNotation();
    if (master && master->notation()) {
        master->notation()->undoStack()->changesChannel().onReceive(this, [this](const ScoreChanges&) {
            m_selectStaff = m_selectStaffEnd = -1;
            scheduleScan();
        }, Asyncable::Mode::SetReplace);
    }
}

void NotationRegionsBeingProcessedModel::startListeningToProgress(const TrackId trackId)
{
    const IPlaybackController::InstrumentTrackIdMap& instrumentTrackIdMap = playbackController()->instrumentTrackIdMap();
    const InstrumentTrackId instrumentTrackId = muse::key(instrumentTrackIdMap, trackId);
    if (!instrumentTrackId.isValid()) {
        return;
    }

    playback()->inputProcessingProgress(trackId)
    .onResolve(this, [this, instrumentTrackId](InputProcessingProgress inputProgress) {
        if (inputProgress.isStarted) {
            onProgressStarted(instrumentTrackId);
        }

        inputProgress.processedChannel.onReceive(this, [this, instrumentTrackId]
                                                 (const InputProcessingProgress::StatusInfo& status,
                                                  const InputProcessingProgress::ChunkInfoList& chunks,
                                                  const InputProcessingProgress::ProgressInfo& progress)
        {
            switch (status.status) {
                case InputProcessingProgress::Undefined:
                    break;
                case InputProcessingProgress::Started: {
                    onProgressStarted(instrumentTrackId);
                } break;
                case InputProcessingProgress::Processing: {
                    if (!chunks.empty()) {
                        onChunksReceived(instrumentTrackId, chunks);
                    }
                    onProgressChanged(instrumentTrackId, progress.current);
                } break;
                case InputProcessingProgress::Finished: {
                    onProgressFinished(instrumentTrackId);
                } break;
            }
        });
    });
}

void NotationRegionsBeingProcessedModel::stopListeningToProgress(const muse::audio::TrackId trackId)
{
    const IPlaybackController::InstrumentTrackIdMap& instrumentTrackIdMap = playbackController()->instrumentTrackIdMap();
    const InstrumentTrackId instrumentTrackId = muse::key(instrumentTrackIdMap, trackId);
    if (!instrumentTrackId.isValid()) {
        return;
    }

    onProgressFinished(instrumentTrackId);
}

void NotationRegionsBeingProcessedModel::onProgressStarted(const InstrumentTrackId& instrumentTrackId)
{
    if (!muse::contains(m_tracksBeingProcessed, instrumentTrackId)) {
        m_tracksBeingProcessed[instrumentTrackId] = TrackInfo();
    }
}

void NotationRegionsBeingProcessedModel::onChunksReceived(const InstrumentTrackId& instrumentTrackId, const ChunkInfoList& chunks)
{
    const notation::IMasterNotationPtr master = projectSession()->masterNotation();
    if (!master) {
        return;
    }

    auto it = m_tracksBeingProcessed.find(instrumentTrackId);
    if (it == m_tracksBeingProcessed.end()) {
        return;
    }

    TrackInfo& info = it->second;
    info.ranges.clear();

    bool shouldUpdate = false;

    for (const InputProcessingProgress::ChunkInfo& chunk : chunks) {
        TickRange range;
        range.tickFrom = master->playback()->secToTick(chunk.start);
        range.tickTo = master->playback()->secToTick(chunk.end);

        if (!muse::contains(info.ranges, range)) {
            info.ranges.push_back(range);
            shouldUpdate = true;
        }
    }

    if (!shouldUpdate) {
        return;
    }

    QList<RegionInfo> newRegions = m_regions;
    newRegions.removeIf([&instrumentTrackId](const RegionInfo& r) {
        return r.trackId == instrumentTrackId;
    });

    newRegions.append(calculateRegions({ { instrumentTrackId, info } }));
    setRegions(newRegions);
}

void NotationRegionsBeingProcessedModel::onProgressChanged(const InstrumentTrackId& instrumentTrackId, int progress)
{
    auto trackIt = m_tracksBeingProcessed.find(instrumentTrackId);
    if (trackIt == m_tracksBeingProcessed.end()) {
        return;
    }

    if (trackIt->second.progress == progress) {
        return;
    }

    trackIt->second.progress = progress;

    for (int i = 0; i < m_regions.size(); ++i) {
        const RegionInfo& region = m_regions.at(i);
        if (region.trackId != instrumentTrackId) {
            continue;
        }

        QModelIndex modelIdx = index(i);
        emit dataChanged(modelIdx, modelIdx, { ProgressRole });
    }
}

void NotationRegionsBeingProcessedModel::onProgressFinished(const InstrumentTrackId& instrumentTrackId)
{
    scheduleScan();
    muse::remove(m_tracksBeingProcessed, instrumentTrackId);

    const QList<RegionInfo> regionsCopy = m_regions;
    const bool wasEmpty = m_regions.empty();

    for (const RegionInfo& region : regionsCopy) {
        if (region.trackId != instrumentTrackId) {
            continue;
        }

        const int idx = m_regions.indexOf(region);
        if (idx < 0) {
            continue;
        }

        beginRemoveRows(QModelIndex(), idx, idx);
        m_regions.removeAt(idx);
        endRemoveRows();
    }

    if (wasEmpty != m_regions.empty()) {
        initShouldShowRegions();
        emit isEmptyChanged();
    }
}

void NotationRegionsBeingProcessedModel::onViewMatrixChanged()
{
    if (m_regions.empty()) {
        return;
    }

    for (RegionInfo& region : m_regions) {
        region.viewRect = m_notationViewMatrix.mapRect(region.logicRect);
    }

    emit dataChanged(index(0), index(m_regions.size() - 1), { RectRole });
}

static QPointer<NotationRegionsBeingProcessedModel> clipOwner;

static QString gainSettingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/cantai-dynamics.ini";
}

static QVariantList defaultGains()
{
    const cantai::local::GainScale scale;
    QVariantList levels;
    for (double db : scale.db) {
        levels.append(db);
    }
    return levels;
}

CantaiGainProfile::CantaiGainProfile(QObject* parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(300);
    connect(&m_timer, &QTimer::timeout, this, &CantaiGainProfile::flush);
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this]() {
        if (m_timer.isActive() || m_saveError) {
            flush();
        }
    });
    QSettings settings(gainSettingsPath(), QSettings::IniFormat);
    const auto saved = settings.value("scale/decibels").toStringList();
    QVariantList values;
    for (const auto& value : saved) {
        values.append(value);
    }
    if (settings.status() == QSettings::NoError) {
        apply(values, false);
    }
    if (m_levels.isEmpty()) {
        apply(defaultGains(), false);
    }
}

void CantaiGainProfile::apply(const QVariantList& values, bool write)
{
    cantai::local::GainScale scale;
    if (values.size() != int(scale.db.size())) {
        return;
    }
    QVariantList levels;
    for (int i = 0; i < values.size(); ++i) {
        bool ok = false;
        const double db = values[i].toDouble(&ok);
        if (!ok || !std::isfinite(db) || db < -48.0 || db > 0.0) {
            return;
        }
        scale.db[i] = std::round(db * 2.0) / 2.0;
        levels.append(scale.db[i]);
    }
    if (m_levels == levels) {
        return;
    }
    m_levels = levels;
    cantai::local::gainSettings.store(scale.pack(), std::memory_order_relaxed);
    if (write) {
        m_timer.start();
    }
    emit levelsChanged();
}

void CantaiGainProfile::adjust(int index, double db)
{
    if (index >= 0 && index < m_levels.size()) {
        auto updated = m_levels;
        updated[index] = db;
        apply(updated, true);
    }
}

void CantaiGainProfile::restore(const QVariantList& values)
{
    apply(values, true);
}

void CantaiGainProfile::reset()
{
    apply(defaultGains(), true);
}

void CantaiGainProfile::flush()
{
    m_timer.stop();
    QStringList values;
    for (const auto& value : std::as_const(m_levels)) {
        values.append(QString::number(value.toDouble()));
    }
    QSettings settings(gainSettingsPath(), QSettings::IniFormat);
    settings.setValue("scale/decibels", values);
    settings.sync();
    const bool failed = settings.status() != QSettings::NoError;
    if (m_saveError != failed) {
        m_saveError = failed;
        emit saveErrorChanged();
    }
}

QObject* NotationRegionsBeingProcessedModel::gainProfile() const
{
    static auto* profile = new CantaiGainProfile(QCoreApplication::instance());
    return profile;
}

static QString favouritesPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/cantai-favourites.ini";
}

static QString favouriteKey(const QString& eid, const QVariantMap& row)
{
    return eid + "/" + row.value("id").toString() + "_" + row.value("bytes").toString()
           + "_" + row.value("mtime").toString();
}

QString NotationRegionsBeingProcessedModel::documentId(bool remember) const
{
    const auto master = projectSession()->masterNotation();
    if (!master || !master->masterScore() || !master->masterScore()->fileInfo()) {
        return {};
    }
    const auto info = master->masterScore()->fileInfo();
    const auto path = QFileInfo(info->path().toString().toQString()).canonicalFilePath();
    if (info->isNewlyCreated() || path.isEmpty()) {
        return {};
    }
    QSettings prefs(favouritesPath(), QSettings::IniFormat);
    return cantai::identifyDocument(prefs, cacheId(), path, info->fileName(false).toString().toQString(), remember);
}

QVariantMap NotationRegionsBeingProcessedModel::linkHistory() const
{
    if (!m_storage) {
        return {};
    }
    return { { "scores", m_storage->scores }, { "entries", m_storage->history },
             { "disk", m_storage->disk },
             { "cleanupReady", hasCleanupPlan() },
             { "unique", m_storage->unique }, { "count", m_storage->links.size() } };
}

void NotationRegionsBeingProcessedModel::changeSnapshot(const QString& action, const QString& key)
{
    if (m_storageBusy) {
        return;
    }
    if (!canCleanStorage() || !m_storage->unique || !m_linkTargets) {
        m_storageStatus = QCoreApplication::translate("cantai", "Stop playback, wait for the queue to finish and refresh.");
        emit storageChanged();
        return;
    }
    const auto path = favouritesPath();
    const auto eid = m_storageScore;
    const auto document = m_storageDocument;
    const auto& prefs = m_storage->preferences;
    const auto index = cantai::references(prefs);
    const auto snap = index.snapshots.value(key);
    if ((action != "save" && action != "restore" && action != "forget")
        || (action != "save" && (snap["score"].toString() != eid || snap["document"].toString() != document))
        || (action == "save" && (!key.isEmpty() || m_storage->links.isEmpty()))
        || cantai::storagePreferences(path) != prefs) {
        invalidateStorage();
        return;
    }

    const auto revision = ++m_storageRevision;
    const auto wanted = snap["links"].toObject();
    auto finish = [this, revision, path, eid, document, key, action, wanted](const QVariantMap& restored) {
        if (revision != m_storageRevision) {
            return;
        }
        m_storageBusy = false;
        if (!canCleanStorage() || cantai::storagePreferences(path) != m_storage->preferences) {
            invalidateStorage();
            return;
        }
        const auto& links = m_storage->links;
        if ((action == "restore" && (restored.isEmpty() || wanted != cantai::captureLinks(
                                         m_storage->preferences, eid, m_inventory->chunksPath, restored)))
            || (action != "forget" && links != cantai::captureLinks(
                                m_storage->preferences, eid, m_inventory->chunksPath, m_assignments))) {
            m_storageStatus = QCoreApplication::translate("cantai", "Score or audio mismatch. No links changed. Refresh and check the takes.");
            emit storageChanged();
            return;
        }
        QSettings settings(path, QSettings::IniFormat);
        if (action == "forget") {
            settings.remove(key);
        } else {
            // Save a return point and apply all pins in the same atomic INI sync.
            if (!links.isEmpty()) {
                const auto id = QString::number(QDateTime::currentMSecsSinceEpoch()) + "-" + QUuid::createUuid().toString(QUuid::Id128);
                settings.setValue("snapshots/" + eid + "/" + id,
                                  QJsonDocument(cantai::makeSnapshot(eid, document, links)).toJson(QJsonDocument::Compact));
            }
            if (action == "restore") {
                for (auto it = wanted.begin(); it != wanted.end(); ++it) {
                    settings.setValue("play/" + eid + "/" + it.key(), it.value().toObject()["choice"].toString());
                }
            }
        }
        settings.sync();
        if (settings.status() != QSettings::NoError) {
            invalidateStorage();
            m_storageStatus = QCoreApplication::translate("cantai", "Could not save the choice.");
            emit storageChanged();
            return;
        }
        if (action != "restore") {
            scanStorage({}, action == "save" ? QCoreApplication::translate("cantai", "Snapshot saved.")
                                              : QCoreApplication::translate("cantai", "Snapshot removed. Audio kept."));
            return;
        }
        stopClip();
        rebuildFragments();
        const auto expected = m_storageRevision;
        connect(this, &NotationRegionsBeingProcessedModel::assignmentsChanged, this, [this, expected, wanted]() {
            if (expected == m_storageRevision && !m_preparing) {
                bool matched = true;
                for (auto it = wanted.begin(); it != wanted.end(); ++it) {
                    const auto row = m_assignments.value(it.key()).toMap();
                    matched &= row["fixed"].toBool() && row["id"].toString() == it.value().toObject()["choice"].toString().section('/', 0, 0);
                }
                scanStorage({}, matched ? QCoreApplication::translate("cantai", "Links restored and verified.")
                                         : QCoreApplication::translate("cantai", "Check playback. Some restored links are inactive."));
            }
        }, Qt::SingleShotConnection);
    };
    if (action != "restore") {
        finish({});
        return;
    }

    // Exercise the real playback planner before persisting a single choice.
    // Overlaps, stale lyrics, split parts and the PCM budget all matter here.
    m_storageBusy = true;
    m_storageStatus = QCoreApplication::translate("cantai", "Checking selection…");
    emit storageChanged();
    auto* watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [watcher, finish]() {
        watcher->deleteLater();
        finish(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([wanted, prefs, eid, inventory = m_inventory, current = m_assignments,
                                          source = m_linkTargets, cancel = m_cancelPlan, previous = m_storage->links,
                                          audio = m_audioCache]() {
        auto targets = *source;
        for (auto& target : targets) {
            if (wanted.contains(target.code)) {
                target.choice = wanted[target.code].toObject()["choice"].toString();
            }
        }
        const auto plan = cantai::prepare(*inventory, std::move(targets), *cancel, audio.get());
        QVariantMap restored;
        for (auto it = wanted.begin(); it != wanted.end(); ++it) {
            const auto row = plan.active.value(it.key()).toMap();
            if (!row["fixed"].toBool() || (!previous.contains(it.key())
                && (current.contains(it.key()) || prefs.contains("play/" + eid + "/" + it.key())))) {
                return QVariantMap{};
            }
            restored.insert(it.key(), row);
        }
        for (auto it = current.cbegin(); it != current.cend(); ++it) {
            if (!wanted.contains(it.key()) && plan.active.value(it.key()) != it.value()) {
                return QVariantMap{};
            }
        }
        return cancel->load() ? QVariantMap{} : restored;
    }));
}

QVariantList NotationRegionsBeingProcessedModel::storageRows() const
{
    return m_storage ? m_storage->rows : QVariantList{};
}

void NotationRegionsBeingProcessedModel::invalidateStorage()
{
    ++m_storageRevision;
    if (m_storage || m_storageBusy) {
        m_storage.reset();
        m_storageBusy = false;
        m_storageStatus = QCoreApplication::translate("cantai", "Data changed. Refresh the inventory.");
        emit storageChanged();
    }
}

bool NotationRegionsBeingProcessedModel::canCleanStorage() const
{
    return m_inventory && m_storage && m_storageScore == cacheId() && m_storageDocument == documentId()
           && !isPlaying() && !rendering()
           && !m_scanning && !m_preparing && !m_scanTimer.isActive() && m_tracksBeingProcessed.empty();
}

void NotationRegionsBeingProcessedModel::inspectStorage()
{
    if (!m_storageBusy) {
        scanStorage({});
    }
}

void NotationRegionsBeingProcessedModel::trashTakes(const QStringList& ids)
{
    if (ids.isEmpty() || m_storageBusy) {
        return;
    }
    if (!canCleanStorage()) {
        m_storageStatus = QCoreApplication::translate("cantai", "Stop playback, wait for the queue to finish and refresh.");
        emit storageChanged();
        return;
    }
    QSet<QString> eligible;
    for (const auto& value : std::as_const(m_storage->rows)) {
        const auto row = value.toMap();
        if (row["reason"].toString().isEmpty()) {
            eligible.insert(row["take"].toString());
        }
    }
    for (const auto& id : ids) {
        if (!eligible.remove(id)) {
            invalidateStorage();
            return;
        }
    }
    stopClip();
    scanStorage(ids);
}

bool NotationRegionsBeingProcessedModel::hasCleanupPlan() const
{
    const auto master = projectSession()->masterNotation();
    return master && master->notation() && master->notation() == projectSession()->currentNotation()
           && !m_assignments.isEmpty() && m_planLifetime && m_linkTargets && m_cancelPlan && !m_cancelPlan->load()
           && m_storage && m_storage->unique && !m_storage->disk.value("partial", true).toBool();
}

void NotationRegionsBeingProcessedModel::trashInactive(const QStringList& ids)
{
    if (ids.isEmpty() || m_storageBusy) {
        return;
    }
    if (!canCleanStorage()) {
        m_storageStatus = QCoreApplication::translate("cantai", "Stop playback, wait for the queue to finish and refresh.");
        emit storageChanged();
        return;
    }
    if (!hasCleanupPlan() || ids != cantai::inactiveTakeIds(*m_storage)) {
        invalidateStorage();
        return;
    }
    stopClip();
    scanStorage(ids, {}, Cleanup::Inactive);
}

void NotationRegionsBeingProcessedModel::trashOrphans(const QStringList& ids)
{
    if (ids.isEmpty() || m_storageBusy) {
        return;
    }
    if (!canCleanStorage() || !m_playingClip.isEmpty()) {
        m_storageStatus = QCoreApplication::translate("cantai", "Stop playback, wait for the queue to finish and refresh.");
        emit storageChanged();
        return;
    }
    if (!cantai::catalog::sameOrphans(ids, *m_storage, *m_storage)) {
        invalidateStorage();
        return;
    }
    scanStorage(ids, {}, Cleanup::Orphans);
}

void NotationRegionsBeingProcessedModel::scanStorage(const QStringList& ids, const QString& result, Cleanup mode)
{
    const auto eid = cacheId();
    if (!m_inventory || eid.isEmpty() || m_scanning || m_preparing || rendering() || !m_tracksBeingProcessed.empty()) {
        m_storage.reset();
        m_storageStatus = QCoreApplication::translate("cantai", "Wait for processing to finish and press Refresh.");
        emit storageChanged();
        return;
    }
    if (ids.isEmpty()) {
        m_storage.reset();
    }
    m_storageScore = eid;
    m_storageDocument = documentId();
    const auto revision = ++m_storageRevision;
    m_storageBusy = true;
    m_storageStatus = ids.isEmpty() ? QCoreApplication::translate("cantai", "Reading takes…") : QCoreApplication::translate("cantai", "Checking selection…");
    emit storageChanged();
    using Scan = QFutureWatcher<cantai::StorageReport>;
    auto* watcher = new Scan(this);
    connect(watcher, &Scan::finished, this, [this, watcher, revision, ids, result, mode]() {
        watcher->deleteLater();
        if (revision != m_storageRevision) {
            return;
        }
        const auto report = watcher->result();
        if (!report.valid || m_storageScore != cacheId() || rendering() || m_scanning || m_preparing) {
            invalidateStorage();
            return;
        }
        if (!ids.isEmpty()) {
            if (!canCleanStorage() || (mode == Cleanup::Inactive && !hasCleanupPlan())
                || (mode == Cleanup::Orphans && !cantai::catalog::sameOrphans(ids, *m_storage, report))
                || report.rows != m_storage->rows || report.preferences != m_storage->preferences) {
                invalidateStorage();
                return;
            }
            m_storage = std::make_shared<cantai::StorageReport>(report);
            moveTakes(ids, 0, revision, mode);
            return;
        }
        m_storage = std::make_shared<cantai::StorageReport>(report);
        m_storageBusy = false;
        m_storageStatus = result;
        emit storageChanged();
    });
    watcher->setFuture(QtConcurrent::run([eid, chunks = m_inventory->chunksPath, path = favouritesPath(),
                                          fragments = m_fragments, links = m_assignments, stale = m_outdated, document = m_storageDocument,
                                          mode, ids, source = m_linkTargets, cancel = m_cancelPlan, inventory = m_inventory,
                                          audio = m_audioCache, current = m_planLifetime]() {
        auto report = cantai::storageReport(path, eid, chunks, fragments, links, stale, document);
        cantai::catalog::record(report, path, chunks, eid);
        if (mode == Cleanup::Inactive || mode == Cleanup::Orphans) {
            if (!source || !current || !cancel || cancel->load()
                || (mode == Cleanup::Inactive && ids != cantai::inactiveTakeIds(report))
                || (mode == Cleanup::Orphans && !cantai::catalog::sameOrphans(ids, report, report))) {
                return cantai::StorageReport{};
            }
            const QSet<QString> omitted(ids.cbegin(), ids.cend());
            const auto after = cantai::prepare(*inventory, *source, *cancel, audio.get(), omitted);
            const auto plan = std::static_pointer_cast<const cantai::local::Plan>(current);
            if (cancel->load() || after.active != links || !cantai::samePlayback(*plan, *after.plan)) {
                return cantai::StorageReport{};
            }
        }
        return report;
    }));
}

// Yield between takes. Recheck both the selected files and the surviving
// linked take, so a change after confirmation can only stop the operation.
void NotationRegionsBeingProcessedModel::moveTakes(QStringList ids, int moved, int revision, Cleanup mode)
{
    if (revision != m_storageRevision) {
        return;
    }
    bool ok = canCleanStorage() && cantai::storagePreferences(favouritesPath()) == m_storage->preferences;
    const auto take = ids.takeFirst();
    QVariantMap selected;
    cantai::catalog::ScanGuard guard;
    if (ok && mode == Cleanup::Orphans) {
        const auto proof = m_storage->orphans.value(take);
        bool verified = false;
        const auto files = cantai::storageFiles(take, m_inventory->chunksPath, verified);
        ok = verified && !files.isEmpty() && files == proof.value("layers").toList()
             && m_playingClip.isEmpty() && guard.acquire(favouritesPath(), *m_storage);
        selected["files"] = files;
    } else if (ok) {
        const bool inactive = mode == Cleanup::Inactive;
        const auto check = [this](const QString& id) -> QVariantMap {
            for (const auto& value : std::as_const(m_storage->rows)) {
                const auto row = value.toMap();
                if (row["take"].toString() == id) {
                    bool verified = false;
                    const auto files = cantai::storageFiles(id, m_inventory->chunksPath, verified);
                    if (verified && files == row["files"].toList()) {
                        return row;
                    }
                    break;
                }
            }
            return {};
        };
        selected = check(take);
        const auto link = m_assignments.value(selected["code"].toString()).toMap();
        const auto kept = link.value("id").toString().section('-', 0, 0);
        const bool eligible = inactive ? hasCleanupPlan() && selected.value("inactive").toBool()
                                      : selected["reason"].toString().isEmpty();
        const bool needsBackup = !inactive || selected.value("replacement").toBool();
        ok = selected.contains("files") && eligible && kept != take && (!needsBackup || !check(kept).isEmpty());
    }
    if (ok) {
        const auto files = selected["files"].toList();
        for (const auto& file : files) {
            if (mode == Cleanup::Orphans && (!canCleanStorage() || !m_playingClip.isEmpty()
                || cantai::storagePreferences(favouritesPath()) != m_storage->preferences)) {
                ok = false;
                break;
            }
            auto row = file.toMap();
            row["take"] = take;
            const auto filePath = clipPath(row);
            if (filePath.isEmpty() || !cantai::directPath(QFileInfo(filePath)) || !QFile::moveToTrash(filePath)) {
                ok = false;
                break;
            }
            ++moved;
        }
    }
    if (ok && !ids.isEmpty()) {
        m_storageStatus = QCoreApplication::translate("cantai", "WAVs moved to Recycle Bin: %1. Takes remaining: %2.").arg(moved).arg(ids.size());
        emit storageChanged();
        QTimer::singleShot(0, this, [this, ids, moved, revision, mode]() { moveTakes(ids, moved, revision, mode); });
        return;
    }
    invalidateStorage();
    const auto message = (ok ? QCoreApplication::translate("cantai", "Done.") + QStringLiteral(" ") : QCoreApplication::translate("cantai", "Cleanup stopped.") + QStringLiteral(" "))
                         + QCoreApplication::translate("cantai", "WAVs moved to Recycle Bin: %1.").arg(moved);
    if (mode == Cleanup::Orphans) {
        scanStorage({}, message);
        return;
    }
    if (moved) {
        rebuildFragments();
        if (m_preparing) {
            connect(this, &NotationRegionsBeingProcessedModel::assignmentsChanged, this,
                    [this, expected = m_storageRevision, message]() {
                if (expected == m_storageRevision && !m_preparing) {
                    scanStorage({}, message);
                }
            }, Qt::SingleShotConnection);
        }
    }
    m_storageStatus = message + QStringLiteral(" ") + QCoreApplication::translate("cantai", "Refresh to review takes.");
    emit storageChanged();
}

static QString takeKey(const QString& eid, const QString& code)
{
    return "takes/" + eid + "/" + code;
}

bool NotationRegionsBeingProcessedModel::manual() const
{
    return !audioConfiguration()->autoProcessOnlineSoundsInBackground();
}

void NotationRegionsBeingProcessedModel::setManual(bool on)
{
    if (isPlaying()) {
        notice(QCoreApplication::translate("cantai", "Stop playback before changing mode."));
        return;
    }
    if (on == manual() || rendering()) {
        return;
    }
    const auto applyMode = [this, on]() {
        if (rendering() || isPlaying() || on == manual()) {
            return;
        }
        audioConfiguration()->setAutoProcessOnlineSoundsInBackground(!on);
        notice(on ? QCoreApplication::translate("cantai", "Manual · Unlinked passages are silent, including on export.")
                  : QCoreApplication::translate("cantai", "Automatic rendering enabled for all scores."));
    };
    if (!on && cantai::containsCantai(m_onlineSounds)) {
        m_processingConfirmation.request(*interactive(), cantai::ProcessingConfirmation::Action::Automatic, m_onlineSounds.size(),
                                         applyMode);
    } else {
        applyMode();
    }
}

void NotationRegionsBeingProcessedModel::notice(const QString& msg, bool transient)
{
    m_noticeTimer.stop();
    m_message = msg;
    if (transient) {
        m_noticeTimer.start(3500);
    }
    emit jobChanged();
}

void NotationRegionsBeingProcessedModel::clearMessage()
{
    if (!m_message.isEmpty()) {
        notice({});
    }
}

void NotationRegionsBeingProcessedModel::reportJob(const QString& status)
{
    m_jobStatus = status;
    emit jobChanged();
}

bool NotationRegionsBeingProcessedModel::selectRange(bool allStaves)
{
    const auto notation = projectSession()->currentNotation();
    const auto master = projectSession()->masterNotation();
    if (!notation || !master || !master->masterScore() || !m_inventory) {
        notice(QCoreApplication::translate("cantai", "Wait for the score to be ready."));
        return false;
    }
    const auto selection = notation->interaction()->selection();
    const auto range = selection && selection->isRange() ? selection->range() : nullptr;
    if (!range || notation != master->notation() || range->endTick() <= range->startTick()) {
        notice(QCoreApplication::translate("cantai", "Select measures on one or more staves in the full score."));
        return false;
    }
    m_selectStaff = allStaves ? 0 : int(range->startStaffIndex());
    m_selectStaffEnd = allStaves ? int(master->masterScore()->nstaves()) : int(range->endStaffIndex());
    m_selectFrom = range->startTick().ticks();
    m_selectTo = range->endTick().ticks();
    rebuildFragments();
    return true;
}

static QString selectedKey(const QString& eid, const QString& code)
{
    return "play/" + eid + "/" + code;
}

// An isolated request owns every file in its CM folder. For an estimated
// candidate only the exact file in the score cache can be protected.
static QString protectionKey(const QVariantMap& row)
{
    const auto take = row.value("take").toString();
    return "protected/" + (take.isEmpty() ? row.value("stamp").toString() : take);
}

// CM folders can be shared by scores. Ordinary WAV ids are only unique
// within one score's cache. Also preserve choices temporarily inactive on Undo.
static QSet<QString> chosenWaves(QSettings& prefs, const QString& eid)
{
    QSet<QString> result;
    const auto prefix = "play/" + eid + "/";
    const auto keys = prefs.allKeys();
    for (const auto& key : keys) {
        if (key.startsWith("play/")) {
            const auto id = prefs.value(key).toString().section('/', 0, 0);
            if (id.startsWith("CM") || key.startsWith(prefix)) {
                result.insert(id);
            }
        }
    }
    return result;
}

// A pinned phrase also needs its companion WAVs to replay the full take.
static bool isChosenWave(const QSet<QString>& chosen, const QVariantMap& row)
{
    if (chosen.contains(row.value("id").toString())) {
        return true;
    }
    if (row.value("partCount").toInt() > 1) {
        const auto prefix = row.value("take").toString() + "-";
        return std::any_of(chosen.cbegin(), chosen.cend(), [&](const QString& id) { return id.startsWith(prefix); });
    }
    return false;
}

void NotationRegionsBeingProcessedModel::assignClip(const QString& code, const QString& id, const QString& stamp, bool protect)
{
    if (isPlaying() || rendering() || m_storageBusy || m_scanning || m_scanTimer.isActive() || m_preparing) {
        notice(QCoreApplication::translate("cantai", "Stop playback and wait for processing to finish before choosing."));
        return;
    }
    if (code.isEmpty() || code != m_clipCode || !m_phraseIndices.count(code) || (protect && id.isEmpty())) {
        notice(QCoreApplication::translate("cantai", "Reopen the fragment."));
        return;
    }
    QSettings prefs(favouritesPath(), QSettings::IniFormat);
    const auto key = selectedKey(cacheId(), code);
    if (id.isEmpty()) {
        prefs.remove(key);
    } else {
        const auto it = std::find_if(m_clips.cbegin(), m_clips.cend(), [&](const QVariant& item) {
            const auto row = item.toMap();
            return row["id"].toString() == id && row["stamp"].toString() == stamp
                   && stamp == favouriteKey(cacheId(), row) && !clipPath(row).isEmpty();
        });
        if (it == m_clips.cend()) {
            notice(QCoreApplication::translate("cantai", "The sample changed. Reopen the fragment."));
            return;
        }
        const auto row = it->toMap();
        const auto take = row["take"].toString();
        if (m_outdated.contains(take) || (take.isEmpty() && m_outdated.contains(code))) {
            notice(QCoreApplication::translate("cantai", "Generate an updated take before choosing."));
            return;
        }
        // Persist both changes in one INI sync. A new choice never unlocks the old take.
        if (protect) {
            prefs.setValue(protectionKey(row), true);
        }
        prefs.setValue(key, id + "/" + row["mtime"].toString());
    }
    prefs.sync();
    if (prefs.status() != QSettings::NoError) {
        notice(QCoreApplication::translate("cantai", "Could not save the choice."));
        return;
    }
    stopClip();
    notice(id.isEmpty() ? QCoreApplication::translate("cantai", "Automatic selection. Protections are preserved.")
           : protect ? QCoreApplication::translate("cantai", "Choice saved and protected.")
                     : QCoreApplication::translate("cantai", "Choice saved."), true);
    rebuildFragments();
}

void NotationRegionsBeingProcessedModel::setProtected(const QString& id, const QString& stamp, bool protect)
{
    for (const auto& clip : std::as_const(m_clips)) {
        const auto row = clip.toMap();
        if (row["id"].toString() != id || row["stamp"].toString() != stamp) {
            continue;
        }
        if (stamp != favouriteKey(cacheId(), row) || clipPath(row).isEmpty()) {
            break;
        }
        QSettings prefs(favouritesPath(), QSettings::IniFormat);
        const auto key = protectionKey(row);
        if (protect) {
            prefs.setValue(key, true);
        } else {
            prefs.remove(key);
        }
        prefs.sync();
        if (prefs.status() != QSettings::NoError) {
            notice(QCoreApplication::translate("cantai", "Could not save protection."));
            return;
        }
        invalidateStorage();
        for (auto& item : m_clips) {
            auto sibling = item.toMap();
            if (protectionKey(sibling) == key) {
                sibling["locked"] = protect;
                item = sibling;
            }
        }
        emit clipsChanged();
        return;
    }
    notice(QCoreApplication::translate("cantai", "The sample changed. Reopen the fragment."));
}

void NotationRegionsBeingProcessedModel::trashClip(const QString& id, const QString& stamp)
{
    if (rendering() || isPlaying() || !m_tracksBeingProcessed.empty() || scanning() || m_preparing || m_storageBusy) {
        notice(QCoreApplication::translate("cantai", "Wait for processing to finish and stop playback."));
        return;
    }
    for (const auto& clip : m_clips) {
        const auto row = clip.toMap();
        if (row["id"].toString() != id || row["stamp"].toString() != stamp) {
            continue;
        }
        const auto path = clipPath(row);
        QSettings prefs(favouritesPath(), QSettings::IniFormat);
        prefs.sync();
        if (prefs.status() != QSettings::NoError || row["locked"].toBool() || prefs.value(protectionKey(row), false).toBool()) {
            notice(QCoreApplication::translate("cantai", "Protection active or unverifiable. No WAV was moved."));
            return;
        }
        const auto take = row["take"].toString();
        const auto index = cantai::references(cantai::storagePreferences(favouritesPath()));
        if (!index.unique(cacheId(), documentId()) || !index.exclusive(cacheId(), m_clipCode, take)
            || !cantai::catalog::allowsSingle(favouritesPath(), cacheId(), documentId(), m_clipCode, take)
            || std::any_of(m_assignments.cbegin(), m_assignments.cend(), [&](const QVariant& link) {
                return link.toMap()["id"].toString().startsWith(take + "-");
            })) {
            notice(QCoreApplication::translate("cantai", "Linked, shared, saved or unverified take. No WAV was moved."));
            return;
        }
        if (isChosenWave(chosenWaves(prefs, cacheId()), row)) {
            notice(QCoreApplication::translate("cantai", "This WAV is a saved choice. Clear the choice before deleting it."));
            return;
        }
        const QFileInfo file(path);
        if (stamp != favouriteKey(cacheId(), row) || path.isEmpty()
            || file.canonicalFilePath().compare(file.absoluteFilePath(), Qt::CaseInsensitive) != 0
            || row["starred"].toBool() || prefs.value(favouriteKey(cacheId(), row), false).toBool()) {
            notice(QCoreApplication::translate("cantai", "File marked as favorite, changed or unverifiable. It was not moved."));
            return;
        }
        stopClip();
        if (!QFile::moveToTrash(path)) {
            notice(QCoreApplication::translate("cantai", "Could not move the WAV to the Recycle Bin."));
            return;
        }
        notice(QCoreApplication::translate("cantai", "WAV moved to the Recycle Bin."), true);
        rebuildFragments();
        return;
    }
    notice(QCoreApplication::translate("cantai", "The sample changed. Select it again."));
}

void NotationRegionsBeingProcessedModel::releaseTrack()
{
    ++m_jobNumber;
    m_verifyingOutput = false;
    m_jobTimer.stop();
    m_responseTimer.stop();
    m_retry.reset();
    m_offerNoOoh = false;
    m_activeCode.clear();
    m_rendering = false;
    m_jobStatus.clear();
    if (m_highestProgress != 0) {
        m_highestProgress = 0;
        emit jobProgressChanged();
    }
    if (m_renderTrack != INVALID_TRACK_ID) {
        const auto track = m_renderTrack;
        m_renderTrack = INVALID_TRACK_ID;
        if (playback() && playback()->isInited()) {
            playback()->removeTrack(track);
        }
    }
}

// The engine's Finished notification can precede the last WAV footer or
// prepared JSON. Keep the queue sequential, but never block the UI or resubmit.
void NotationRegionsBeingProcessedModel::verifyFinishedTake(int job, int attempt)
{
    if (job != m_jobNumber || !m_verifyingOutput) {
        return;
    }
    using Watcher = QFutureWatcher<cantai::TakeOutput>;
    auto* watcher = new Watcher(this);
    connect(watcher, &Watcher::finished, this, [this, watcher, job, attempt]() {
        watcher->deleteLater();
        if (job != m_jobNumber || !m_verifyingOutput) {
            return;
        }
        const auto result = watcher->result();
        if (result.issue == cantai::TakeIssue::Ready) {
            finishJob(QCoreApplication::translate("cantai", "WAVs in new take: %1.").arg(result.count), true);
            return;
        }
        if (attempt < 4) {
            QTimer::singleShot(250 << attempt, this, [this, job, attempt]() {
                verifyFinishedTake(job, attempt + 1);
            });
            return;
        }
        finishJob(result.count ? cantai::takeWarning(result.issue) : QCoreApplication::translate("cantai", "No new WAV verified."));
    });
    watcher->setFuture(QtConcurrent::run([folder = m_jobFolder]() {
        return cantai::verifyOutput(folder);
    }));
}

void NotationRegionsBeingProcessedModel::finishJob(const QString& msg, bool success)
{
    LOGI() << "[CantaiQueue] finished " << m_jobNumber << " success=" << success << " playing=" << isPlaying();
    if (!success) {
        m_failures.push_back(m_jobLabel + " · " + msg);
    }
    releaseTrack();
    m_catalogDocument.clear(); // refresh once when the queue drains
    scheduleScan();
    if (!m_queue.empty()) {
        m_nextJob.start(250);
        reportJob({});
    } else if (!m_failures.empty()) {
        notice(QCoreApplication::translate("cantai", "Issues (%1) · %2").arg(m_failures.size()).arg(m_failures.last()));
    } else {
        notice(m_jobLabel + " · " + msg, true);
    }
}

QVariantMap NotationRegionsBeingProcessedModel::queuePositions() const
{
    QVariantMap result;
    if (m_rendering) {
        result.insert(m_activeCode, 0);
    }
    int position = 0;
    for (const auto& request : m_queue) {
        result.insert(request.code, ++position);
    }
    return result;
}

QStringList NotationRegionsBeingProcessedModel::pending() const
{
    QStringList labels;
    for (const auto& req : m_queue) {
        labels.push_back(req.label);
    }
    return labels;
}

void NotationRegionsBeingProcessedModel::removePending(int index)
{
    if (index >= 0 && size_t(index) < m_queue.size()) {
        m_queue.erase(m_queue.begin() + index);
        if (!rendering()) {
            m_nextJob.stop();
            m_jobStatus.clear();
            if (!m_failures.empty()) {
                notice(QCoreApplication::translate("cantai", "Issues (%1) · %2").arg(m_failures.size()).arg(m_failures.last()));
            } else {
                notice(QCoreApplication::translate("cantai", "Queue empty."), true);
            }
        } else {
            emit jobChanged();
        }
    }
}

void NotationRegionsBeingProcessedModel::promotePending(int index)
{
    if (index <= 0 || size_t(index) >= m_queue.size()) {
        return;
    }
    std::rotate(m_queue.begin(), m_queue.begin() + index, m_queue.begin() + index + 1);
    emit jobChanged();
}

void NotationRegionsBeingProcessedModel::skipActive(int job)
{
    // The active job may have changed between mouse press and release.
    if (!m_rendering || job != m_jobNumber || m_queue.empty()) {
        return;
    }
    finishJob(QCoreApplication::translate("cantai", "Request skipped. The engine may still finish it."));
}

void NotationRegionsBeingProcessedModel::updateJobProgress(int progress)
{
    // Identical progress reports (including a stream of zeroes) are not
    // evidence of progress. Never extend the watchdog for them.
    progress = std::clamp(progress, 0, 100);
    if (progress <= m_highestProgress) {
        return;
    }
    m_highestProgress = progress;
    m_jobTimer.start(180000);
    m_responseTimer.stop();
    // Do not rebuild the pending list and every marker on each percentage change.
    if (!m_jobStatus.isEmpty() || m_offerNoOoh) {
        m_offerNoOoh = false;
        reportJob({});
    }
    emit jobProgressChanged();
}

void NotationRegionsBeingProcessedModel::retryNoOoh()
{
    if (!m_offerNoOoh || !m_retry || !m_rendering) {
        return;
    }
    m_queue.insert(m_queue.begin(), std::move(*m_retry));
    releaseTrack();
    reportJob(QCoreApplication::translate("cantai", "Retrying without Ooh…"));
    m_nextJob.start(250);
}

void NotationRegionsBeingProcessedModel::cancelRender()
{
    m_nextJob.stop();
    m_queue.clear();
    if (m_rendering) {
        releaseTrack();
        scheduleScan();
    }
    m_jobStatus.clear();
    notice(QCoreApplication::translate("cantai", "Queue stopped. The engine may finish requests already sent."));
}

int NotationRegionsBeingProcessedModel::enqueueFragments(const QStringList& codes)
{
    if (!m_inventory || scanning() || m_preparing) {
        notice(QCoreApplication::translate("cantai", "Wait for the score to be ready."));
        return 0;
    }
    if (!rendering()) {
        m_failures.clear();
        clearMessage();
    }
    int accepted = 0;
    for (const auto& code : codes) {
        // A refresh can complete after the user has checked a row. Only the
        // explicit per-fragment command may request another take in this case.
        if (m_withAudio.contains(code)) {
            continue;
        }
        if (appendRequest(code, true, false)) {
            ++accepted;
        } else {
            m_failures.push_back(code + " · " + m_message);
        }
    }
    if (!accepted && !m_failures.empty()) {
        notice(QCoreApplication::translate("cantai", "Issues (%1) · %2").arg(m_failures.size()).arg(m_failures.last()));
    } else if (accepted && !m_rendering && !m_nextJob.isActive()) {
        startNextJob();
    } else if (accepted) {
        emit jobChanged();
    }
    return accepted;
}

void NotationRegionsBeingProcessedModel::renderPhrase(const QString& code)
{
    for (const auto& fragment : m_fragments) {
        const auto row = fragment.toMap();
        if (row.value("code").toString() != code) {
            continue;
        }
        const auto members = row.value("phrase").toStringList();
        if (members.isEmpty()) {
            renderFragment(code, true, false, {}, {});
            return;
        }
        // Capture every part before starting the first job. A rejected
        // member must leave any previously queued work exactly as it was.
        const auto before = m_queue.size();
        if (!rendering()) {
            m_failures.clear();
            clearMessage();
        }
        for (const auto& member : members) {
            if (!appendRequest(member, true, false)) {
                m_queue.erase(m_queue.begin() + before, m_queue.end());
                emit jobChanged();
                return;
            }
        }
        if (m_rendering || m_nextJob.isActive()) {
            emit jobChanged();
        } else {
            startNextJob();
        }
        return;
    }
    notice(QCoreApplication::translate("cantai", "Outdated fragment. Refresh the list."));
}

void NotationRegionsBeingProcessedModel::renderFragment(const QString& code, bool separate, bool skipOoh,
                                                       const QStringList& original, const QStringList& pronunciation)
{
    if (!rendering()) {
        m_failures.clear();
        clearMessage();
    }
    if (appendRequest(code, separate, skipOoh, original, pronunciation)) {
        if (m_rendering || m_nextJob.isActive()) {
            emit jobChanged();
        } else {
            startNextJob();
        }
    }
}

bool NotationRegionsBeingProcessedModel::appendRequest(const QString& code, bool separate, bool skipOoh,
                                                      const QStringList& original, const QStringList& pronunciation)
{
    const auto master = projectSession()->masterNotation();
    if (!master || !master->masterScore() || !master->playback() || !playback()->isInited()) {
        notice(QCoreApplication::translate("cantai", "Wait for the score to be ready."));
        return false;
    }
    if (m_activeCode == code || std::any_of(m_queue.begin(), m_queue.end(), [&](const Request& r) { return r.code == code; })) {
        notice(QCoreApplication::translate("cantai", "This fragment is already queued."));
        return false;
    }
    int row = -1;
    for (int i = 0; i < m_fragments.size(); ++i) {
        if (m_fragments.at(i).toMap()["code"].toString() == code) {
            row = i;
            break;
        }
    }
    if (row < 0 || code.isEmpty() || cacheId().isEmpty()) {
        notice(QCoreApplication::translate("cantai", "Outdated fragment. Refresh the list."));
        return false;
    }
    const auto item = m_locations.at(row);
    const auto& tracks = playbackController()->instrumentTrackIdMap();
    const auto source = tracks.find(item.track);
    const auto* part = master->masterScore()->partById(item.track.partId);
    if (!part || source == tracks.end() || !muse::contains(m_onlineSounds, source->second)) {
        notice(QCoreApplication::translate("cantai", "This track no longer uses Cantai."));
        return false;
    }
    const auto play = master->playback();
    const int staff = int(track2staff(part->trackRange().startTrack)) + item.staff;
    auto passage = cantai::extract(play->trackPlaybackData(item.track), staff, item.voice, item.from, item.to,
                                   [play](double time) { return int(play->secToTick(time)); }, separate && skipOoh);
    if (skipOoh && !passage.omittedOoh && !passage.crossesBoundary && !passage.repeated) {
        notice(QCoreApplication::translate("cantai", "This passage has no Ooh marking."));
        return false;
    }
    if (passage.crossesBoundary || passage.repeated) {
        notice(QCoreApplication::translate("cantai", "Extend the range to include entire ties and avoid repeats."));
        return false;
    }
    if (!passage.count || !passage.data.isValid()) {
        notice(QCoreApplication::translate("cantai", "No playable notes in this voice."));
        return false;
    }
    if (!pronunciation.isEmpty() || !original.isEmpty()) {
        if (!separate || original != cantai::syllables(passage) || pronunciation.size() != original.size()
            || std::any_of(pronunciation.cbegin(), pronunciation.cend(), [](const QString& s) { return s.trimmed().isEmpty(); })) {
            notice(QCoreApplication::translate("cantai", "Check the syllables and reopen the fragment."));
            return false;
        }
        passage.pronunciation = pronunciation;
    }
    const auto entry = m_fragments.at(row).toMap();
    const auto label = entry["name"].toString().simplified() + " · V" + QString::number(item.voice + 1)
                       + " · " + entry["span"].toString() + (skipOoh ? QStringLiteral(" · ") + QCoreApplication::translate("cantai", "Without Ooh") : QString());
    // Snapshot the isolated events at click time. A later selection can
    // replace the transient fragment row without changing this request.
    std::shared_ptr<cantai::Passage> alternative;
    if (!skipOoh && entry["ooh"].toBool()) {
        auto alt = cantai::extract(play->trackPlaybackData(item.track), staff, item.voice, item.from, item.to,
                                   [play](double time) { return int(play->secToTick(time)); }, true);
        if (alt.omittedOoh && cantai::contentKey(alt) == cantai::contentKey(passage)) {
            alt.pronunciation = passage.pronunciation;
            alternative = std::make_shared<cantai::Passage>(std::move(alt));
        }
    }
    m_queue.push_back({ code, cacheId(), label, item, staff, separate, skipOoh, m_onlineSounds.at(source->second),
                        std::make_shared<cantai::Passage>(std::move(passage)), std::move(alternative) });
    return true;
}

void NotationRegionsBeingProcessedModel::startNextJob()
{
    if (m_rendering || m_queue.empty()) {
        return;
    }
    // Score-track progress can outlive a take during playback. In manual mode
    // only the muted worker track owns the queue. Automatic mode still shares
    // the renderer with background requests from the score.
    if (!manual() && !m_tracksBeingProcessed.empty()) {
        reportJob(QCoreApplication::translate("cantai", "Waiting for the engine…"));
        m_nextJob.start(500);
        return;
    }
    auto req = std::move(m_queue.front());
    m_queue.erase(m_queue.begin());
    m_jobLabel = req.label;
    m_activeCode = req.code;
    m_rendering = true;
    const auto& item = req.item;
    const auto& code = req.code;
    const int staff = req.staff;
    auto& passage = *req.passage;
    const auto& tracks = playbackController()->instrumentTrackIdMap();
    const auto source = tracks.find(item.track);
    if (req.eid != cacheId() || !playback()->isInited() || source == tracks.end()
        || !muse::contains(m_onlineSounds, source->second) || m_onlineSounds.at(source->second) != req.sound) {
        finishJob(QCoreApplication::translate("cantai", "The score or sound changed."));
        return;
    }
    if (req.alternative) {
        m_retry = std::make_unique<Request>(req);
        m_retry->passage = std::move(m_retry->alternative);
        m_retry->separate = true;
        m_retry->skipOoh = true;
        m_retry->label += QStringLiteral(" · ") + QCoreApplication::translate("cantai", "Without Ooh");
    }
    m_jobFolder.clear();
    const auto scoreContent = cantai::scoreContent(passage);
    if (!cantai::prepareSyllables(passage)) {
        finishJob(QCoreApplication::translate("cantai", "Check the syllables and reopen the fragment."));
        return;
    }
    if (req.separate) {
        m_jobFolder = "CM" + QUuid::createUuid().toString(QUuid::Id128).left(20);
        passage.data.setupData.scoreId = m_jobFolder.toStdString();
        QSettings prefs(favouritesPath(), QSettings::IniFormat);
        const auto key = takeKey(cacheId(), code);
        QStringList ids = prefs.value(key).toStringList();
        ids.prepend(m_jobFolder);
        prefs.setValue(key, ids);
        prefs.setValue("content/" + m_jobFolder, scoreContent.key());
        prefs.setValue("timing/" + m_jobFolder, scoreContent.timing());
        if (!passage.pronunciation.isEmpty()) {
            prefs.setValue("pronunciation/" + m_jobFolder, true);
        }
        if (passage.omittedOoh) {
            prefs.setValue("noOoh/" + m_jobFolder, true);
        }
        prefs.setValue("ranges/" + cacheId() + "/" + code, QStringList{
            item.track.partId.toQString(), QString::number(staff), QString::number(item.voice),
            QString::number(item.from), QString::number(item.to) });
        prefs.sync();
        if (prefs.status() != QSettings::NoError) {
            finishJob(QCoreApplication::translate("cantai", "Could not register the take. Request canceled."));
            return;
        }
    }
    stopClip();
    const int job = ++m_jobNumber;
    LOGI() << "[CantaiQueue] preparing " << job << " playing=" << isPlaying() << " pending=" << m_queue.size();
    m_highestProgress = 0;
    m_jobTimer.start(180000);
    reportJob(QCoreApplication::translate("cantai", "Preparing…"));
    const auto reject = [this, job](int, const std::string&) {
        if (job == m_jobNumber) {
            finishJob(QCoreApplication::translate("cantai", "The engine could not prepare the temporary track."));
        }
    };
    const auto expected = m_onlineSounds.at(source->second);
    playback()->params(source->second)
    .onResolve(this, [this, job, expected, data = std::move(passage.data), reject](const TrackParams& params) {
        if (job != m_jobNumber) {
            return;
        }
        if (params.source.resourceMeta != expected) {
            finishJob(QCoreApplication::translate("cantai", "The sound changed."));
            return;
        }
        TrackParams solo;
        solo.source = params.source;
        solo.control.muted = true;
        playback()->addTrack("Cantai", data, solo)
        .onResolve(this, [this, job, expected, reject](TrackId id, const TrackParams& applied) {
            if (job != m_jobNumber) {
                playback()->removeTrack(id);
                return;
            }
            m_renderTrack = id;
            if (applied.source.resourceMeta != expected) {
                finishJob(QCoreApplication::translate("cantai", "Cantai is unavailable for this track."));
                return;
            }
            playback()->inputProcessingProgress(id)
            .onResolve(this, [this, job, id](InputProcessingProgress input) {
                if (job != m_jobNumber) {
                    return;
                }
                input.processedChannel.onReceive(this, [this, job](const InputProcessingProgress::StatusInfo& status,
                                                                  const ChunkInfoList&,
                                                                  const InputProcessingProgress::ProgressInfo& progress) {
                    if (job != m_jobNumber || m_verifyingOutput) {
                        return;
                    }
                    if (status.status == InputProcessingProgress::Finished) {
                        if (status.errorCode) {
                            finishJob(QCoreApplication::translate("cantai", "Cantai error (%1).").arg(status.errorCode));
                        } else if (m_jobFolder.isEmpty()) {
                            finishJob(QCoreApplication::translate("cantai", "Request complete. Audio may have been reused."), true);
                        } else {
                            m_verifyingOutput = true;
                            m_responseTimer.stop();
                            m_offerNoOoh = false;
                            reportJob(QCoreApplication::translate("cantai", "Checking WAVs…"));
                            verifyFinishedTake(job, 0);
                        }
                    } else {
                        updateJobProgress(progress.current);
                    }
                });
                m_responseTimer.start(15000);
                reportJob(QCoreApplication::translate("cantai", "Waiting for Cantai…"));
                if (!input.isStarted) {
                    LOGI() << "[CantaiQueue] submitting " << job << " playing=" << isPlaying();
                    playback()->processInput(id);
                }
            }).onReject(this, reject);
        }).onReject(this, reject);
    }).onReject(this, reject);
}

void NotationRegionsBeingProcessedModel::setWatchWindow(QObject* window)
{
    if (m_watchWindow == window) {
        return;
    }
    if (m_watchWindow) {
        m_watchWindow->removeEventFilter(this);
    }
    m_watchWindow = window;
    if (window) {
        window->installEventFilter(this);
    }
}

bool NotationRegionsBeingProcessedModel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_watchWindow && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)) {
        emit windowPressed(static_cast<QMouseEvent*>(event)->position());
    }
    // Preserve the original click, including selection and drag on the score.
    return QAbstractListModel::eventFilter(watched, event);
}

void NotationRegionsBeingProcessedModel::resetClips()
{
    stopClip();
    ++m_clipGeneration;
    m_clips.clear();
    m_clipState = ClipState::Idle;
    m_clipStatus.clear();
    emit clipsChanged();
}

void NotationRegionsBeingProcessedModel::inspectClips(const QString& code)
{
    resetClips();
    const auto found = m_phraseIndices.find(code);
    if (!m_inventory || found == m_phraseIndices.end()) {
        return;
    }
    m_clipCode = code;
    const auto takes = QSettings(favouritesPath(), QSettings::IniFormat).value(takeKey(cacheId(), code)).toStringList();
    const auto current = m_clipGeneration;
    const auto inventory = m_inventory;
    const auto indices = found->second;
    m_clipState = ClipState::Scanning;
    m_clipStatus = QCoreApplication::translate("cantai", "Comparing notes with WAVs…");
    emit clipsChanged();
    using Scan = QFutureWatcher<std::vector<cantai::Wave>>;
    auto* watcher = new Scan(this);
    connect(watcher, &Scan::finished, this, [this, watcher, current]() {
        watcher->deleteLater();
        if (current != m_clipGeneration) {
            return;
        }
        QSettings prefs(favouritesPath(), QSettings::IniFormat);
        const QString eid = cacheId();
        const auto chosen = chosenWaves(prefs, eid);
        const auto index = cantai::references(cantai::storagePreferences(favouritesPath()));
        const bool unique = index.unique(eid, documentId());
        QSet<QString> playing;
        for (const auto& link : std::as_const(m_assignments)) {
            playing.insert(link.toMap()["id"].toString().section('-', 0, 0));
        }
        for (const auto& w : watcher->result()) {
            QVariantMap row {
                { "take", w.take }, { "file", w.id }, { "id", w.take.isEmpty() ? w.id : w.take + "-" + w.id }, { "bytes", w.bytes }, { "mtime", w.modified },
                { "ms", qRound(w.frames / 44.1) }, { "hits", w.hits }, { "tested", w.tested },
                { "heard", w.heard }, { "date", QDateTime::fromMSecsSinceEpoch(w.modified).toString("dd/MM/yy HH:mm") }
            };
            row["noOoh"] = !w.take.isEmpty() && prefs.value("noOoh/" + w.take, false).toBool();
            row["customLyrics"] = !w.take.isEmpty() && prefs.value("pronunciation/" + w.take, false).toBool();
            row["stamp"] = favouriteKey(eid, row);
            row["part"] = w.part + 1;
            row["partCount"] = w.partCount;
            row["groupId"] = w.partCount > 1 ? QVariant(w.take + "/" + QString::number(w.part))
                             : w.layered ? QVariant(w.take) : row.value("id");
            row["locked"] = prefs.value(protectionKey(row), false).toBool();
            row["chosen"] = isChosenWave(chosen, row);
            row["retained"] = !unique || !index.exclusive(eid, m_clipCode, w.take) || playing.contains(w.take);
            row["starred"] = prefs.value(favouriteKey(eid, row), false).toBool();
            m_clips.append(row);
        }
        m_clipState = ClipState::Idle;
        m_clipStatus = m_clips.isEmpty() ? QCoreApplication::translate("cantai", "No WAV with compatible duration and padding.") : QString();
        emit clipsChanged();
    });
    watcher->setFuture(QtConcurrent::run([inventory, indices, takes]() {
        auto waves = cantai::isolatedWaves(takes, inventory->chunksPath, true);
        const auto existing = cantai::candidates(*inventory, indices);
        waves.insert(waves.end(), existing.begin(), existing.end());
        return waves;
    }));
}

QString NotationRegionsBeingProcessedModel::clipPath(const QVariantMap& row) const
{
    if (!m_inventory) {
        return {};
    }
    const auto take = row["take"].toString();
    const auto folder = take.isEmpty() ? m_inventory->chunksPath : cantai::takePath(take, m_inventory->chunksPath);
    if (folder.isEmpty() || !QRegularExpression("^[0-9]{1,20}$").match(row["file"].toString()).hasMatch()) {
        return {};
    }
    const QFileInfo f(QDir(folder), row["file"].toString() + ".wav");
    if (!f.isFile() || f.isSymLink() || f.size() != row.value("bytes").toLongLong()
        || f.lastModified().toMSecsSinceEpoch() != row.value("mtime").toLongLong()) {
        return {};
    }
    return f.absoluteFilePath();
}

void NotationRegionsBeingProcessedModel::stopClip()
{
    m_clipTimer.stop();
    if (clipOwner == this) {
        cantai::playClip({});
        clipOwner = nullptr;
    }
    if (!m_playingClip.isEmpty()) {
        m_playingClip.clear();
        emit playingClipChanged();
    }
}

void NotationRegionsBeingProcessedModel::previewClip(const QString& id)
{
    const bool stop = id == m_playingClip;
    if (clipOwner) {
        clipOwner->stopClip();
    }
    if (stop) {
        return;
    }
    for (const auto& item : m_clips) {
        const auto row = item.toMap();
        if (row.value("id").toString() != id) {
            continue;
        }
        const auto path = clipPath(row);
        if (isPlaying()) {
            m_clipState = ClipState::Error;
            m_clipStatus = QCoreApplication::translate("cantai", "Stop playback before previewing.");
        } else if (path.isEmpty()) {
            m_clipState = ClipState::Error;
            m_clipStatus = QCoreApplication::translate("cantai", "The file changed. Press Refresh.");
        } else if (!cantai::playClip(path)) {
            m_clipState = ClipState::Error;
            m_clipStatus = QCoreApplication::translate("cantai", "Could not play the WAV.");
        } else {
            m_clipState = ClipState::Idle;
            m_clipStatus.clear();
            clipOwner = this;
            m_playingClip = id;
            m_clipTimer.start(row.value("ms").toInt() + 200);
            emit playingClipChanged();
        }
        emit clipsChanged();
        return;
    }
}

void NotationRegionsBeingProcessedModel::toggleFavourite(const QString& id)
{
    for (auto& item : m_clips) {
        auto row = item.toMap();
        if (row.value("id").toString() != id) {
            continue;
        }
        if (clipPath(row).isEmpty()) {
            m_clipState = ClipState::Error;
            m_clipStatus = QCoreApplication::translate("cantai", "The file changed. Press Refresh.");
        } else {
            QSettings prefs(favouritesPath(), QSettings::IniFormat);
            const auto key = favouriteKey(cacheId(), row);
            const bool starred = !row.value("starred").toBool();
            if (starred) {
                prefs.setValue(key, true);
            } else {
                prefs.remove(key);
            }
            prefs.sync();
            if (prefs.status() == QSettings::NoError) {
                row["starred"] = starred;
                item = row;
                m_clipState = ClipState::Idle;
                m_clipStatus.clear();
            } else {
                m_clipState = ClipState::Error;
                m_clipStatus = QCoreApplication::translate("cantai", "Could not save the favorite.");
            }
        }
        emit clipsChanged();
        return;
    }
}

QString NotationRegionsBeingProcessedModel::cacheId() const
{
    const auto master = projectSession()->masterNotation();
    if (!master || !master->masterScore() || !master->masterScore()->eid().isValid()) {
        return {};
    }
    return QString::fromStdString(master->masterScore()->eid().toStdString()).replace('/', '_');
}

void NotationRegionsBeingProcessedModel::scheduleScan()
{
    const bool notify = !scanning();
    m_scanTimer.start(450);
    if (notify) {
        emit scanningChanged();
    }
}

void NotationRegionsBeingProcessedModel::refreshFragments()
{
    m_scanTimer.stop();
    if (m_scanning) {
        m_rescan = true;
        return;
    }
    const QString eid = cacheId();
    if (eid.isEmpty()) {
        return;
    }
    m_scanning = true;
    emit scanningChanged();
    const int generation = m_generation;
    using Scan = QFutureWatcher<std::shared_ptr<cantai::Inventory>>;
    auto* watcher = new Scan(this);
    connect(watcher, &Scan::finished, this, [this, watcher, generation, eid]() {
        watcher->deleteLater();
        if (generation == m_generation && cacheId() == eid) {
            m_inventory = watcher->result();
            rebuildFragments();
        }
        m_scanning = false;
        emit scanningChanged();
        if (m_rescan) {
            m_rescan = false;
            scheduleScan();
        }
    });
    // The worker only reads plain JSON. Never dereference a score off the UI thread.
    watcher->setFuture(QtConcurrent::run([eid]() {
        return std::make_shared<cantai::Inventory>(cantai::readScore(eid));
    }));
}

void NotationRegionsBeingProcessedModel::rebuildFragments()
{
    invalidateStorage();
    if (m_cancelPlan) {
        m_cancelPlan->store(true);
    }
    m_preparing = false;
    resetClips();
    m_phraseIndices.clear();
    m_fragments.clear();
    m_locations.clear();
    m_inventoryInfo.clear();
    const auto master = projectSession()->masterNotation();
    const auto notation = projectSession()->currentNotation();
    if (!master || !master->masterScore() || !notation || !m_inventory || !master->playback()) {
        layoutFragments();
        emit fragmentsChanged();
        return;
    }

    const auto play = master->playback();
    const auto score = master->masterScore();
    using VocalLine = std::tuple<InstrumentTrackId, int, int>;
    std::map<VocalLine, std::vector<cantai::Note>> lines;
    std::map<cantai::local::Layer, uint64_t> fingerprints;
    std::vector<cantai::Target> targets;
    std::map<VocalLine, std::map<int, bool>> presets;
    const auto& tracks = playbackController()->instrumentTrackIdMap();
    for (const auto& pair : tracks) {
        if (!muse::contains(m_onlineSounds, pair.second) || !notation->parts()->part(pair.first.partId)) {
            continue;
        }
        const auto& events = play->trackPlaybackData(pair.first).originEvents;
        const auto hashes = cantai::local::signatures(events);
        fingerprints.insert(hashes.begin(), hashes.end());
        for (const auto& bucket : events) {
            for (const auto& event : bucket.second) {
                if (const auto* preset = std::get_if<muse::mpe::SoundPresetChangeEvent>(&event)) {
                    const int layer = int(preset->layerIdx);
                    const int voices = int(muse::mpe::MAX_VOICES);
                    auto& state = presets[{ pair.first, layer / voices, layer % voices }][play->secToTick(bucket.first / 1e6)];
                    state = state || preset->code == u"Ooh";
                }
                const auto* note = std::get_if<muse::mpe::NoteEvent>(&event);
                if (!note) {
                    continue;
                }
                const auto& a = note->arrangementCtx();
                const int pitch = muse::mpe::ZERO_PITCH_LEVEL_MIDI_EQUIVALENT
                                  + qRound(double(note->pitchCtx().nominalPitchLevel) / muse::mpe::PITCH_LEVEL_STEP);
                lines[{ pair.first, int(a.staffLayerIndex), int(a.voiceLayerIndex) }].push_back(
                    { a.nominalTimestamp / 1e6, (double(a.nominalTimestamp) + a.nominalDuration) / 1e6, pitch,
                      note->expressionCtx().articulations.contains(muse::mpe::ArticulationType::Breath) });
            }
        }
    }
    for (auto& pair : lines) {
        std::sort(pair.second.begin(), pair.second.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
    }

    // Group matching requests by staff, voice and score span. The request id
    // alone is insufficient: the same request can span multiple separate phrases.
    using FragmentKey = std::tuple<int, VocalLine, int>;
    std::map<FragmentKey, QStringList> groups;
    std::map<FragmentKey, std::vector<size_t>> phraseIndices;
    int unmatched = 0;
    for (size_t idx = 0; idx < m_inventory->phrases.size(); ++idx) {
        const auto& phrase = m_inventory->phrases[idx];
        int matches = 0;
        FragmentKey key;
        for (const auto& pair : lines) {
            const int pos = cantai::match(phrase, pair.second);
            if (pos < 0) {
                continue;
            }
            const auto& run = pair.second;
            const int from = play->secToTick(run[pos].start);
            const int to = int(play->secToTick(run[pos + phrase.notes.size() - 1].end - 0.00001));
            // Reject a jump within a phrase instead of painting through a repeat.
            bool contiguous = from >= 0 && to > from && to <= score->endTick().ticks();
            int previous = from - 1;
            for (size_t i = 0; contiguous && i < phrase.notes.size(); ++i) {
                const int tick = play->secToTick(run[pos + i].start);
                if (tick <= previous || tick >= to) {
                    contiguous = false;
                }
                previous = tick;
            }
            if (contiguous) {
                key = { from, pair.first, to };
                ++matches;
            }
        }
        if (matches != 1) {
            ++unmatched;
            continue;
        }
        const auto detail = QStringLiteral("%1   ·   %2 s   ·   %3   ·   ×%4")
                            .arg(phrase.request, QString::number(phrase.offset, 'f', 3), phrase.language)
                            .arg(phrase.layers);
        phraseIndices[key].push_back(idx);
        if (!groups[key].contains(detail)) {
            groups[key].push_back(detail);
        }
    }
    // A missing unique match is not evidence that sound is missing. Give the
    // user a target for a manual request even in unisons and empty caches.
    std::set<FragmentKey> selected;
    std::set<FragmentKey> scorePhrases;
    for (const auto& match : groups) {
        scorePhrases.insert(match.first);
    }
    QSettings prefs(favouritesPath(), QSettings::IniFormat);
    prefs.beginGroup("ranges/" + cacheId());
    const auto ranges = prefs.childKeys();
    for (const auto& pair : lines) {
        const auto& [instrument, staff, voice] = pair.first;
        std::vector<std::pair<int, int>> covered;
        for (const auto& existing : groups) {
            if (std::get<1>(existing.first) == pair.first) {
                covered.emplace_back(std::get<0>(existing.first), std::get<2>(existing.first));
            }
        }
        auto addRange = [&](int from, int to) -> FragmentKey {
            FragmentKey k { from, pair.first, to };
            groups.try_emplace(k);
            phraseIndices.try_emplace(k);
            return k;
        };
        int begin = -1;
        int limit = -1;
        int bar = -1;
        auto flush = [&]() {
            if (begin >= 0 && limit > begin) {
                scorePhrases.insert(addRange(begin, limit));
            }
            begin = -1;
        };
        int selectionFrom = -1;
        int selectionTo = -1;
        bool partialNote = false;
        std::vector<std::pair<int, int>> noteTicks;
        noteTicks.reserve(pair.second.size());
        for (const auto& note : pair.second) {
            const int tick = play->secToTick(note.start);
            const int end = play->secToTick(note.end - 0.00001);
            if (tick < 0 || end <= tick || end > score->endTick().ticks()) {
                flush();
                continue;
            }
            noteTicks.emplace_back(tick, end);
            if (tick < m_selectTo && end > m_selectFrom) {
                if (tick < m_selectFrom || end > m_selectTo) {
                    partialNote = true;
                } else {
                    selectionFrom = selectionFrom < 0 ? tick : std::min(tick, selectionFrom);
                    selectionTo = std::max(end, selectionTo);
                }
            }
            if (std::any_of(covered.begin(), covered.end(), [tick](const auto& interval) {
                return tick >= interval.first && tick < interval.second;
            })) {
                flush();
                continue;
            }
            auto* measure = score->tick2measure(Fraction::fromTicks(tick));
            if (!measure) {
                continue;
            }
            const int number = measure->measureNumber();
            if (begin >= 0 && (tick > limit + 2 || number >= bar + 3 || tick < begin)) {
                flush();
            }
            if (begin < 0) {
                begin = tick;
                bar = number;
                limit = end;
            }
            limit = std::max(limit, end);
        }
        flush();
        for (const auto& code : ranges) {
            const auto v = prefs.value(code).toStringList();
            if (v.size() == 5 && v[0] == instrument.partId.toQString() && v[1].toInt() == staff && v[2].toInt() == voice
                && v[3].toInt() >= 0 && v[4].toInt() > v[3].toInt() && v[4].toInt() <= score->endTick().ticks()) {
                // Do not put obsolete inserts into phrase packs or batch requests.
                // Keep their keys and files intact so Undo can restore them.
                if (cantai::currentTakeRange(noteTicks, v[3].toInt(), v[4].toInt())) {
                    addRange(v[3].toInt(), v[4].toInt());
                }
            }
        }
        // A measure selection can include rests around exactly the same notes as
        // a marker. Use the same key in both cases, without silently truncating ties.
        if ((selectionFrom >= 0 || partialNote) && staff >= m_selectStaff && staff < m_selectStaffEnd) {
            selected.insert(partialNote ? addRange(m_selectFrom, m_selectTo) : addRange(selectionFrom, selectionTo));
        }
        // Keep earlier selections visible until their individual takes are registered.
        for (const auto& pending : m_queue) {
            if (pending.item.track == instrument && pending.staff == staff && pending.item.voice == voice
                && pending.item.to <= score->endTick().ticks()) {
                addRange(pending.item.from, pending.item.to);
            }
        }
    }
    prefs.endGroup();
    std::map<VocalLine, std::vector<int>> phraseRows;
    std::map<VocalLine, std::vector<int>> takeRows;
    for (const auto& pair : groups) {
        const auto& [from, line, to] = pair.first;
        const auto& [track, staff, voice] = line;
        const auto* first = score->tick2measure(Fraction::fromTicks(from));
        const auto* last = score->tick2measure(Fraction::fromTicks(to - 1));
        const auto* part = score->partById(track.partId);
        if (!first || !last || !part || part->staves().empty()) {
            continue;
        }
        const int localStaff = staff - int(track2staff(part->trackRange().startTrack));
        if (localStaff < 0 || size_t(localStaff) >= part->staves().size()) {
            continue;
        }
        const QString span = first == last ? QCoreApplication::translate("cantai", "m. %1").arg(first->measureNumber() + 1)
                             : QCoreApplication::translate("cantai", "mm. %1–%2").arg(first->measureNumber() + 1).arg(last->measureNumber() + 1);
        const auto key = QStringList{ cacheId(), track.partId.toQString(), track.instrumentId.toQString(),
                                     QString::number(staff), QString::number(voice), QString::number(from), QString::number(to) }.join('|');
        const auto hash = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex().toUpper();
        auto code = hash.left(8);
        while (code.size() < hash.size() && m_phraseIndices.count(QString::fromLatin1(code))) {
            code = hash.left(code.size() + 2);
        }
        m_phraseIndices.emplace(QString::fromLatin1(code), std::move(phraseIndices.at(pair.first)));
        const QString name = part->partName().toQString();
        bool hasOoh = false;
        for (const auto& preset : presets[line]) {
            if (preset.first >= to) {
                break;
            }
            hasOoh = preset.first <= from ? preset.second : (hasOoh || preset.second);
        }
        const auto tag = QString::fromLatin1(code);
        const auto takes = prefs.value(takeKey(cacheId(), tag)).toStringList();
        const bool inSelection = selected.count(pair.first) != 0;
        QString issue;
        if (inSelection) {
            const auto preview = cantai::extract(play->trackPlaybackData(track), staff, voice, from, to,
                                                 [play](double time) { return int(play->secToTick(time)); });
            if (preview.crossesBoundary || preview.repeated) {
                issue = QCoreApplication::translate("cantai", "Tie or repeat");
            } else if (!preview.count || !preview.data.isValid()) {
                issue = QCoreApplication::translate("cantai", "No playable notes in this voice.");
            }
        }
        const auto choice = prefs.value(selectedKey(cacheId(), tag)).toString();
        const auto layer = muse::mpe::makeLayerIdx(staff, voice);
        cantai::Target t { tag, layer, fingerprints[layer], takes, choice, {}, m_phraseIndices.at(tag), {}, {}, {}, {} };
        QStringList words;
        if (!takes.empty()) {
            const auto passage = cantai::extract(play->trackPlaybackData(track), staff, voice, from, to,
                                                  [play](double time) { return int(play->secToTick(time)); });
            t.events = cantai::scoreContent(passage);
            t.content = t.events.key();
            words = cantai::syllables(passage);
            for (const auto& take : takes) {
                t.recorded[take] = prefs.value("content/" + take).toString();
                t.timings[take] = prefs.value("timing/" + take).toByteArray();
            }
        }
        for (const auto& note : lines.at(line)) {
            const int start = play->secToTick(note.start);
            if (start >= from && start < to) {
                t.notes.push_back(note);
            }
        }
        targets.push_back(std::move(t));
        if (issue.isEmpty()) {
            if (scorePhrases.count(pair.first)) {
                phraseRows[line].push_back(int(m_fragments.size()));
            } else if (!takes.empty()) {
                takeRows[line].push_back(int(m_fragments.size()));
            }
        }
        m_locations.push_back({ track, from, to, localStaff, voice });
        m_fragments.push_back(QVariantMap{
            { "code", QString::fromLatin1(code) }, { "span", span }, { "name", name },
            { "partId", track.partId.toQString() }, { "syllables", words },
            { "inSelection", inSelection }, { "staff", staff + 1 }, { "rangeIssue", issue },
            { "previewOnly", !issue.isEmpty() && takes.empty() && pair.second.empty() }, { "row", int(m_fragments.size()) },
            { "ooh", hasOoh }, { "unlinked", pair.second.isEmpty() }, { "isolated", !takes.empty() }, { "hasChoice", !choice.isEmpty() },
            { "ink", notationConfiguration()->selectionColor(voice) },
            { "voice", voice + 1 }, { "requests", pair.second }, { "from", from }, { "to", to }
        });
    }
    // A recorded insert inside a single score phrase participates in its
    // playback. Never grow a phrase through selection previews, adjacent
    // phrases, other layers, or an ambiguous overlap between two phrases.
    std::map<int, std::vector<int>> inserts;
    for (const auto& [line, rows] : takeRows) {
        for (int child : rows) {
            const auto& part = m_locations.at(child);
            int owner = -1;
            for (int candidate : phraseRows[line]) {
                const auto& phrase = m_locations.at(candidate);
                if (phrase.from > part.from) {
                    break;
                }
                if (phrase.to >= part.to) {
                    if (owner >= 0) {
                        owner = -1;
                        break;
                    }
                    owner = candidate;
                }
            }
            if (owner >= 0) {
                inserts[owner].push_back(child);
            }
        }
    }
    for (auto& [owner, rows] : inserts) {
        rows.insert(rows.begin(), owner);
        QStringList members;
        for (int row : rows) {
            members.append(m_fragments.at(row).toMap().value("code").toString());
        }
        for (int row : rows) {
            auto entry = m_fragments.at(row).toMap();
            entry.insert("phrase", members);
            m_fragments[row] = entry;
        }
    }
    m_inventoryInfo = QCoreApplication::translate("cantai", "Segments without a unique link: %1").arg(unmatched);
    if (m_inventory->skipped) {
        m_inventoryInfo += QStringLiteral(" · ") + QCoreApplication::translate("cantai", "Skipped: %1").arg(m_inventory->skipped);
    }
    const auto inventory = m_inventory;
    const auto eid = cacheId();
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_cancelPlan = cancel;
    m_linkTargets = std::make_shared<const std::vector<cantai::Target>>(targets);
    m_preparing = true;
    emit assignmentsChanged();
    using PlanWatcher = QFutureWatcher<cantai::Prepared>;
    auto* watcher = new PlanWatcher(this);
    connect(watcher, &PlanWatcher::finished, this, [this, watcher, cancel, eid]() {
        watcher->deleteLater();
        if (cancel->load() || cacheId() != eid) {
            return;
        }
        auto prepared = watcher->result();
        // Publish the replacement before releasing the previous snapshot.
        cantai::local::publish(eid.toStdString(), prepared.plan);
        m_planLifetime = prepared.plan;
        m_audioCache = prepared.cache;
        m_assignments = prepared.active;
        m_withAudio = prepared.withAudio;
        m_outdated = prepared.stale;
        const auto doc = documentId(!m_fragments.empty());
        if (!prepared.observed.isEmpty() || !prepared.verifiedTimings.isEmpty()) {
            QSettings storage(favouritesPath(), QSettings::IniFormat);
            // Backfill only after a successful match. Never overwrite the
            // original score fingerprint, selection or snapshot on a shift.
            for (auto it = prepared.verifiedTimings.cbegin(); it != prepared.verifiedTimings.cend(); ++it) {
                const auto key = "timing/" + it.key();
                if (!storage.contains(key)) {
                    storage.setValue(key, it.value());
                }
            }
            for (auto it = prepared.observed.cbegin(); it != prepared.observed.cend(); ++it) {
                const auto key = "content/" + it.key();
                if (!storage.contains(key)) {
                    storage.setValue(key, it.value());
                }
            }
        }
        // A saved score (including Save As) or a finished batch contributes
        // history even if the user never opens the inventory panel.
        if (!doc.isEmpty() && !m_fragments.empty() && !rendering() && m_inventory
            && m_catalogDocument != eid + "/" + doc) {
            m_catalogDocument = eid + "/" + doc;
            (void)QtConcurrent::run([settings = favouritesPath(), chunks = m_inventory->chunksPath, eid, fragments = m_fragments]() {
                cantai::StorageReport report;
                for (const auto& fragment : fragments) {
                    const auto row = fragment.toMap();
                    report.spans[eid + "/" + row.value("code").toString()] = row.value("span").toString();
                }
                report.preferences = cantai::storagePreferences(settings);
                const auto index = cantai::references(report.preferences);
                cantai::inspectCache(report, index, chunks);
                report.valid = index.valid;
                cantai::catalog::record(report, settings, chunks, eid);
            });
        }
        m_preparing = false;
        emit assignmentsChanged();
    });
    watcher->setFuture(QtConcurrent::run([inventory, cancel, previous = m_audioCache, targets = std::move(targets)]() mutable {
        return cantai::prepare(*inventory, std::move(targets), *cancel, previous.get());
    }));
    layoutFragments();
    emit fragmentsChanged();
}

// Keep geometry in canvas coordinates. Zooming and scrolling then need only a transform.
static void collectMarkerObstacles(const System* system, std::vector<QRectF>& obstacles)
{
    const auto add = [&obstacles](const EngravingItem* item) {
        if (item && item->visible()) {
            const auto rect = item->canvasBoundingRect().toQRectF();
            if (rect.isValid()) {
                obstacles.push_back(rect);
            }
        }
    };
    for (const auto* line : system->spannerSegments()) {
        if (line->isHairpinSegment() || line->isTextLineSegment() || line->isGradualTempoChangeSegment()) {
            add(line);
        }
    }
    for (const auto* base : system->measures()) {
        if (!base->isMeasure()) {
            continue;
        }
        for (const auto* seg = toMeasure(base)->first(); seg; seg = seg->next()) {
            if (!seg->enabled()) {
                continue;
            }
            for (const auto* annotation : seg->annotations()) {
                if (annotation->isDynamic() || annotation->isStaffText() || annotation->isExpression()) {
                    add(annotation);
                }
            }
            for (const auto* item : seg->elist()) {
                if (item && item->isChordRest()) {
                    for (const auto* lyric : toChordRest(item)->lyrics()) {
                        add(lyric);
                    }
                }
            }
        }
    }
}

QVariantList NotationRegionsBeingProcessedModel::markerObstacles(double width, double height) const
{
    const QRectF viewport(0, 0, width, height);
    QVariantList result;
    for (const auto& obstacle : m_markerObstacles) {
        const auto rect = m_notationViewMatrix.mapRect(obstacle);
        if (viewport.intersects(rect)) {
            result.push_back(rect);
        }
    }
    return result;
}

void NotationRegionsBeingProcessedModel::layoutFragments()
{
    m_fragmentRects.clear();
    m_markerObstacles.clear();
    std::set<const System*> visited;
    const auto notation = projectSession()->currentNotation();
    if (notation) {
        for (size_t i = 0; i < m_locations.size(); ++i) {
            if (m_fragments.at(i).toMap().value("previewOnly").toBool()) {
                continue;
            }
            const auto& item = m_locations[i];
            const auto* part = notation->parts()->part(item.track.partId);
            if (!part || size_t(item.staff) >= part->staves().size()) {
                continue;
            }
            const auto staff = track2staff(part->trackRange().startTrack) + item.staff;
            const auto* score = part->score();
            for (const auto* system : score->systems()) {
                const auto* first = system->firstMeasure();
                const auto* last = system->lastMeasure();
                if (!first || !last || staff >= system->staves().size()
                    || first->tick().ticks() >= item.to || last->endTick().ticks() <= item.from) {
                    continue;
                }
                const auto* s = system->staff(staff);
                if (!s || !s->show()) {
                    continue;
                }
                const int from = std::max(item.from, first->tick().ticks());
                const int to = std::min(item.to, last->endTick().ticks());
                const auto* left = score->tick2measureMM(Fraction::fromTicks(from));
                const auto* right = score->tick2measureMM(Fraction::fromTicks(to - 1));
                if (!left || !right || left->system() != system || right->system() != system) {
                    continue;
                }
                auto rect = s->bbox().translated(system->canvasPos()).toQRectF();
                const auto* begin = score->tick2leftSegment(Fraction::fromTicks(from), true, SegmentType::ChordRest);
                const auto* end = score->tick2leftSegment(Fraction::fromTicks(to), true, SegmentType::ChordRest);
                rect.setLeft(begin && begin->measure() == left ? begin->canvasPos().x() : left->canvasPos().x());
                if (end && end->measure() == right && end->tick().ticks() == to) {
                    rect.setRight(end->canvasPos().x());
                } else if (to == right->endTick().ticks()) {
                    rect.setRight(right->canvasPos().x() + right->width());
                } else {
                    const auto* prev = score->tick2leftSegment(Fraction::fromTicks(to - 1), true, SegmentType::ChordRest);
                    rect.setRight(prev && prev->measure() == right ? prev->canvasPos().x() + prev->width()
                                                                   : right->canvasPos().x() + right->width());
                }
                if (rect.isValid()) {
                    m_fragmentRects.push_back({ int(i), rect });
                    if (visited.insert(system).second) {
                        collectMarkerObstacles(system, m_markerObstacles);
                    }
                }
            }
        }
    }
    emit fragmentRectsChanged();
}

QVariantList NotationRegionsBeingProcessedModel::fragmentRects() const
{
    QVariantList result;
    for (const auto& piece : m_fragmentRects) {
        const auto box = m_notationViewMatrix.mapRect(piece.rect);
        result.push_back(QVariantMap{ { "row", piece.row }, { "box", box } });
    }
    return result;
}

QPointF NotationRegionsBeingProcessedModel::canvasShift(int row, double x, double y) const
{
    for (const auto& piece : m_fragmentRects) {
        if (piece.row == row && m_notationViewMatrix.isInvertible()) {
            return m_notationViewMatrix.inverted().map(QPointF(x, y)) - piece.rect.topLeft();
        }
    }
    return {};
}

void NotationRegionsBeingProcessedModel::initShouldShowRegions()
{
    switch (configuration()->onlineSoundsShowProgressBarMode()) {
    case OnlineSoundsShowProgressBarMode::Always:
        m_shouldShowRegions = true;
        break;
    case OnlineSoundsShowProgressBarMode::Never:
        m_shouldShowRegions = false;
        break;
    case OnlineSoundsShowProgressBarMode::DuringPlayback:
        m_shouldShowRegions = isPlaying();
        break;
    }
}

QList<NotationRegionsBeingProcessedModel::RegionInfo> NotationRegionsBeingProcessedModel::calculateRegions(
    const TracksBeingProcessed& tracks) const
{
    if (!m_shouldShowRegions || tracks.empty()) {
        return {};
    }

    const notation::INotationPtr notation = projectSession()->currentNotation();
    if (!notation) {
        return {};
    }

    QList<RegionInfo> regions;

    for (const auto& pair : tracks) {
        const Part* part = notation->parts()->part(pair.first.partId);
        if (!part) {
            continue;
        }

        const std::vector<QRectF> newRects = calculateRects(part, pair.second.ranges);
        regions.reserve(regions.size() + newRects.size());

        for (const QRectF& rect : newRects) {
            RegionInfo region;
            region.trackId = pair.first;
            region.logicRect = rect;
            region.viewRect = m_notationViewMatrix.mapRect(rect);
            regions.push_back(region);
        }
    }

    return regions;
}

std::vector<QRectF> NotationRegionsBeingProcessedModel::calculateRects(const Part* part, const std::vector<TickRange>& ranges) const
{
    std::vector<QRectF> result;

    for (const System* system : part->score()->systems()) {
        if (system->measures().empty() || system->staves().empty()) {
            continue;
        }

        std::vector<QRectF> systemRects = calculateRects(part, system, ranges);
        result.insert(result.end(), std::make_move_iterator(systemRects.begin()),
                      std::make_move_iterator(systemRects.end()));
    }

    return result;
}

std::vector<QRectF> NotationRegionsBeingProcessedModel::calculateRects(const Part* part, const System* system,
                                                                       const std::vector<TickRange>& ranges) const
{
    const staff_idx_t staffIdx = system->firstVisibleSysStaffOfPart(part);
    const SysStaff* sysStaff = system->staff(staffIdx);
    if (!sysStaff) {
        return {};
    }

    const Score* score = system->score();
    const Measure* lastMeasure = score->lastMeasureMM();
    const double lastMeasureEndX = lastMeasure ? lastMeasure->canvasPos().x() + lastMeasure->width() : 0.0;

    std::vector<QRectF> result;

    for (const TickRange& range : ranges) {
        if (system->last()->tick().ticks() < range.tickFrom) {
            continue;
        }

        if (system->first()->tick().ticks() > range.tickTo) {
            continue;
        }

        const muse::PointF systemPos = system->canvasPos();
        QRectF logicRect = sysStaff->bbox().translated(systemPos).toQRectF();

        const Segment* segmentFrom = findSegmentFrom(score, system, range.tickFrom, staffIdx);
        if (segmentFrom) {
            const double segmentFromStartX = segmentFrom->canvasPos().x();
            const double startX = std::max(segmentFromStartX, logicRect.x());
            logicRect.setLeft(startX);
        } else {
            const double firstNoteRestX = systemPos.x() + system->firstNoteRestSegmentX();
            logicRect.setLeft(firstNoteRestX);
        }

        const Segment* segmentTo = findSegmentTo(score, system, segmentFrom, range.tickTo, staffIdx);
        if (segmentTo) {
            const double segmentToEndX = segmentTo->canvasPos().x() + segmentTo->width();
            const double endX = std::min(systemPos.x() + system->width(), segmentToEndX);
            logicRect.setRight(endX);
        } else if (lastMeasure) {
            const double width = std::min(logicRect.width(), lastMeasureEndX - logicRect.x());
            logicRect.setWidth(width);
        }

        // Merge with overlapping rects
        for (auto it = result.begin(); it != result.end();) {
            if (logicRect.intersects(*it)) {
                logicRect = logicRect.united(*it);
                it = result.erase(it);
            } else {
                ++it;
            }
        }

        result.push_back(logicRect);
    }

    return result;
}
