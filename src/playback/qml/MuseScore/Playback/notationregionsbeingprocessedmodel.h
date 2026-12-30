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

#pragma once

#include <QAbstractListModel>
#include <QTransform>
#include <QTimer>
#include <QPointer>
#include <atomic>
#include <QVariantList>
#include <qqmlintegration.h>

#include "async/asyncable.h"
#include "modularity/ioc.h"

#include "project/iprojectsession.h"
#include "audio/main/iplayback.h"
#include "audio/main/iaudioconfiguration.h"
#include "playback/cantaiprocessing.h"
#include "iplaybackcontroller.h"
#include "iplaybackconfiguration.h"
#include "notation/inotationconfiguration.h"

namespace mu::playback {
namespace cantai { struct AudioCache; struct Inventory; struct Passage; struct StorageReport; struct Target; }
// One gain scale for every open score in this application profile.
class CantaiGainProfile final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList levels READ levels NOTIFY levelsChanged)
    Q_PROPERTY(bool saveError READ saveError NOTIFY saveErrorChanged)
public:
    explicit CantaiGainProfile(QObject* parent);
    QVariantList levels() const { return m_levels; }
    bool saveError() const { return m_saveError; }
    Q_INVOKABLE void adjust(int index, double db);
    Q_INVOKABLE void restore(const QVariantList& values);
    Q_INVOKABLE void reset();
    Q_INVOKABLE void flush();

signals:
    void levelsChanged();
    void saveErrorChanged();

private:
    void apply(const QVariantList& values, bool write);
    QTimer m_timer;
    QVariantList m_levels;
    bool m_saveError = false;
};

class NotationRegionsBeingProcessedModel : public QAbstractListModel, public muse::async::Asyncable, public muse::Contextable
{
    Q_OBJECT

    Q_PROPERTY(QVariant notationViewMatrix READ notationViewMatrix WRITE setNotationViewMatrix NOTIFY notationViewMatrixChanged)

    Q_PROPERTY(QObject* watchWindow READ watchWindow WRITE setWatchWindow)
    Q_PROPERTY(QObject* gainProfile READ gainProfile CONSTANT)
    Q_PROPERTY(bool isEmpty READ isEmpty NOTIFY isEmptyChanged)
    Q_PROPERTY(QVariantList fragments READ fragments NOTIFY fragmentsChanged)
    Q_PROPERTY(bool hasCantai READ hasCantai NOTIFY fragmentsChanged)
    Q_PROPERTY(QString inventoryInfo READ inventoryInfo NOTIFY fragmentsChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(QVariantList fragmentRects READ fragmentRects NOTIFY fragmentRectsChanged)
    Q_PROPERTY(QVariantList clips READ clips NOTIFY clipsChanged)
    Q_PROPERTY(QVariantList storageRows READ storageRows NOTIFY storageChanged)
    Q_PROPERTY(QVariantMap linkHistory READ linkHistory NOTIFY storageChanged)
    Q_PROPERTY(bool storageBusy READ storageBusy NOTIFY storageChanged)
    Q_PROPERTY(QString storageStatus READ storageStatus NOTIFY storageChanged)
    Q_PROPERTY(bool clipScanning READ clipScanning NOTIFY clipsChanged)
    Q_PROPERTY(bool clipError READ clipError NOTIFY clipsChanged)
    Q_PROPERTY(QString clipStatus READ clipStatus NOTIFY clipsChanged)
    Q_PROPERTY(QVariantMap withAudio READ withAudio NOTIFY assignmentsChanged)
    Q_PROPERTY(QVariantMap assignments READ assignments NOTIFY assignmentsChanged)
    Q_PROPERTY(QVariantMap outdated READ outdated NOTIFY assignmentsChanged)
    Q_PROPERTY(bool offerNoOoh READ offerNoOoh NOTIFY jobChanged)
    Q_PROPERTY(bool preparing READ preparing NOTIFY assignmentsChanged)
    Q_PROPERTY(bool manual READ manual WRITE setManual NOTIFY manualChanged)
    Q_PROPERTY(bool rendering READ rendering NOTIFY jobChanged)
    Q_PROPERTY(QVariantMap queuePositions READ queuePositions NOTIFY jobChanged)
    Q_PROPERTY(int jobProgress READ jobProgress NOTIFY jobProgressChanged)
    Q_PROPERTY(QString jobStatus READ jobStatus NOTIFY jobChanged)
    Q_PROPERTY(QStringList pending READ pending NOTIFY jobChanged)
    Q_PROPERTY(int activeJob READ activeJob NOTIFY jobChanged)
    Q_PROPERTY(QString activeLabel READ activeLabel NOTIFY jobChanged)
    Q_PROPERTY(QString message READ message NOTIFY jobChanged)
    Q_PROPERTY(QString playingClip READ playingClip NOTIFY playingClipChanged)

    Q_PROPERTY(QColor progressBackgroundColor READ progressBackgroundColor CONSTANT)
    Q_PROPERTY(QColor progressTextColor READ progressTextColor CONSTANT)

    QML_ELEMENT

    muse::GlobalInject<muse::audio::IAudioConfiguration> audioConfiguration;
    muse::GlobalInject<IPlaybackConfiguration> configuration;
    muse::GlobalInject<notation::INotationConfiguration> notationConfiguration;
    muse::ContextInject<muse::IInteractive> interactive = { this };
    muse::ContextInject<muse::audio::IPlayback> playback = { this };
    muse::ContextInject<mu::project::IProjectSession> projectSession = { this };
    muse::ContextInject<IPlaybackController> playbackController = { this };

public:
    explicit NotationRegionsBeingProcessedModel(QObject* parent = nullptr);
    ~NotationRegionsBeingProcessedModel() override;

    QVariant data(const QModelIndex& index, int role) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;

    QObject* watchWindow() const { return m_watchWindow.data(); }
    void setWatchWindow(QObject* window);
    Q_INVOKABLE void load();
    Q_INVOKABLE void refreshFragments();
    Q_INVOKABLE void inspectClips(const QString& code);
    Q_INVOKABLE void previewClip(const QString& id);
    Q_INVOKABLE void stopClip();
    Q_INVOKABLE void toggleFavourite(const QString& id);
    Q_INVOKABLE bool selectRange(bool allStaves);
    Q_INVOKABLE int enqueueFragments(const QStringList& codes);
    Q_INVOKABLE void renderPhrase(const QString& code);
    Q_INVOKABLE void renderFragment(const QString& code, bool separate, bool skipOoh, const QStringList& original,
                                    const QStringList& pronunciation);
    Q_INVOKABLE void trashClip(const QString& id, const QString& stamp);
    Q_INVOKABLE void setProtected(const QString& id, const QString& stamp, bool protect);
    QObject* gainProfile() const;
    Q_INVOKABLE void inspectStorage();
    Q_INVOKABLE void changeSnapshot(const QString& action, const QString& key);
    QVariantMap linkHistory() const;
    Q_INVOKABLE void trashTakes(const QStringList& ids);
    Q_INVOKABLE void trashInactive(const QStringList& ids);
    Q_INVOKABLE void trashOrphans(const QStringList& ids);
    QVariantList storageRows() const;
    bool storageBusy() const { return m_storageBusy; }
    QString storageStatus() const { return m_storageStatus; }
    Q_INVOKABLE void cancelRender();
    Q_INVOKABLE void retryNoOoh();
    bool offerNoOoh() const { return m_offerNoOoh; }
    QVariantMap outdated() const { return m_outdated; }
    Q_INVOKABLE void removePending(int index);
    Q_INVOKABLE void promotePending(int index);
    Q_INVOKABLE void skipActive(int job);
    int activeJob() const { return m_rendering ? m_jobNumber : -1; }
    QString activeLabel() const { return m_rendering ? m_jobLabel : QString(); }
    QStringList pending() const;
    QVariantMap queuePositions() const;
    int jobProgress() const { return m_rendering ? m_highestProgress : 0; }
    QString jobStatus() const { return m_jobStatus; }
    Q_INVOKABLE void clearMessage();
    Q_INVOKABLE void assignClip(const QString& code, const QString& id, const QString& stamp, bool protect);
    QVariantMap withAudio() const { return m_withAudio; }
    QVariantMap assignments() const { return m_assignments; }
    bool preparing() const { return m_preparing; }
    bool manual() const;
    void setManual(bool on);
    bool rendering() const { return m_rendering || !m_queue.empty(); }
    QString message() const { return m_message; }
    QVariantList clips() const { return m_clips; }
    bool clipScanning() const { return m_clipState == ClipState::Scanning; }
    bool clipError() const { return m_clipState == ClipState::Error; }
    QString clipStatus() const { return m_clipStatus; }
    QString playingClip() const { return m_playingClip; }
    Q_INVOKABLE QVariantList markerObstacles(double width, double height) const;
    Q_INVOKABLE QPointF canvasShift(int row, double x, double y) const;
    QVariantList fragments() const { return m_fragments; }
    QVariantList fragmentRects() const;
    QString inventoryInfo() const { return m_inventoryInfo; }
    bool hasCantai() const { return !m_onlineSounds.empty() || !m_fragments.empty(); }
    bool scanning() const { return m_scanning || m_scanTimer.isActive(); }

    QVariant notationViewMatrix() const;

    bool isEmpty() const;

    QColor progressBackgroundColor() const;
    QColor progressTextColor() const;

public slots:
    void setNotationViewMatrix(const QVariant& matrix);

signals:
    void windowPressed(QPointF scenePos);
    void assignmentsChanged();
    void manualChanged();
    void jobChanged();
    void jobProgressChanged();
    void clipsChanged();
    void storageChanged();
    void playingClipChanged();
    void fragmentsChanged();
    void fragmentRectsChanged();
    void scanningChanged();
    void notationViewMatrixChanged();

    void isEmptyChanged();

private:
    QPointer<QObject> m_watchWindow;
    bool eventFilter(QObject* watched, QEvent* event) override;
    enum Roles {
        RectRole = Qt::UserRole + 1,
        ProgressRole,
    };

    struct RegionInfo {
        mu::engraving::InstrumentTrackId trackId;
        QRectF logicRect;
        QRectF viewRect;

        bool operator==(const RegionInfo& r) const
        {
            return trackId == r.trackId && logicRect == r.logicRect && viewRect == r.viewRect;
        }
    };

    struct TickRange {
        int tickFrom = -1;
        int tickTo = -1;

        bool operator==(const TickRange& r) const
        {
            return tickFrom == r.tickFrom && tickTo == r.tickTo;
        }
    };

    struct TrackInfo {
        std::vector<TickRange> ranges;
        int progress = 0; // 0 - 100%

        bool operator==(const TrackInfo& t) const
        {
            return ranges == t.ranges && progress == t.progress;
        }
    };

    using TracksBeingProcessed = std::unordered_map<mu::engraving::InstrumentTrackId, TrackInfo>;
    using ChunkInfoList = muse::audio::InputProcessingProgress::ChunkInfoList;

    bool isPlaying() const;
    void rebuildFragments();
    void scheduleScan();
    void layoutFragments();
    QString cacheId() const;
    struct FragmentLocation {
        mu::engraving::InstrumentTrackId track;
        int from;
        int to;
        int staff;
        int voice;
    };
    struct FragmentRect {
        int row;
        QRectF rect;
    };
    std::shared_ptr<cantai::Inventory> m_inventory;
    std::map<QString, std::vector<size_t>> m_phraseIndices;
    QVariantList m_clips;
    std::shared_ptr<cantai::StorageReport> m_storage;
    int m_storageRevision = 0;
    bool m_storageBusy = false;
    QString m_storageStatus;
    QString m_storageScore;
    QString m_catalogDocument;
    QString m_storageDocument;
    QString documentId(bool remember = false) const;
    std::shared_ptr<const std::vector<cantai::Target>> m_linkTargets;
    void invalidateStorage();
    bool canCleanStorage() const;
    bool hasCleanupPlan() const;
    enum class Cleanup { Alternatives, Inactive, Orphans };
    void scanStorage(const QStringList& ids, const QString& result = {}, Cleanup mode = Cleanup::Alternatives);
    void moveTakes(QStringList ids, int moved, int revision, Cleanup mode);
    enum class ClipState { Idle, Scanning, Error };
    ClipState m_clipState = ClipState::Idle;
    QString m_clipStatus;
    QString m_playingClip;
    QTimer m_clipTimer;
    QVariantMap m_withAudio;
    QVariantMap m_assignments;
    QVariantMap m_outdated;
    bool m_preparing = false;
    std::shared_ptr<std::atomic_bool> m_cancelPlan;
    std::shared_ptr<const void> m_planLifetime;
    std::shared_ptr<const cantai::AudioCache> m_audioCache;
    struct Request {
        QString code;
        QString eid;
        QString label;
        FragmentLocation item;
        int staff;
        bool separate;
        bool skipOoh;
        muse::audio::AudioResourceMeta sound;
        std::shared_ptr<cantai::Passage> passage;
        std::shared_ptr<cantai::Passage> alternative;
    };
    std::vector<Request> m_queue;
    QString m_activeCode;
    QStringList m_failures;
    std::unique_ptr<Request> m_retry;
    bool m_offerNoOoh = false;
    QTimer m_responseTimer;
    QTimer m_nextJob;
    bool appendRequest(const QString& code, bool separate, bool skipOoh, const QStringList& original = {},
                       const QStringList& pronunciation = {});
    void startNextJob();
    QTimer m_jobTimer;
    QTimer m_noticeTimer;
    QString m_jobStatus;
    QString m_message;
    QString m_jobLabel;
    QString m_jobFolder;
    QString m_clipCode;
    int m_selectStaff = -1;
    int m_selectStaffEnd = -1;
    int m_selectFrom = 0;
    int m_selectTo = 0;
    bool m_rendering = false;
    bool m_verifyingOutput = false;
    void verifyFinishedTake(int job, int attempt);
    int m_jobNumber = 0;
    int m_highestProgress = 0;
    void updateJobProgress(int progress);
    muse::audio::TrackId m_renderTrack = muse::audio::INVALID_TRACK_ID;
    void notice(const QString& msg, bool transient = false);
    void reportJob(const QString& status);
    void finishJob(const QString& msg, bool success = false);
    void releaseTrack();
    int m_clipGeneration = 0;
    void resetClips();
    QString clipPath(const QVariantMap& row) const;
    QVariantList m_fragments;
    QString m_inventoryInfo;
    std::vector<FragmentLocation> m_locations;
    std::vector<FragmentRect> m_fragmentRects;
    std::vector<QRectF> m_markerObstacles;
    QTimer m_scanTimer;
    QTimer m_layoutTimer;
    bool m_scanning = false;
    bool m_rescan = false;
    int m_generation = 0;
    cantai::ProcessingConfirmation m_processingConfirmation;

    void clear();
    void setRegions(const QList<RegionInfo>& regions);

    void onOnlineSoundsChanged();
    void onIsPlayingChanged();

    void listenViewModeChanges();

    void startListeningToProgress(const muse::audio::TrackId trackId);
    void stopListeningToProgress(const muse::audio::TrackId trackId);

    void onProgressStarted(const mu::engraving::InstrumentTrackId& instrumentTrackId);
    void onChunksReceived(const mu::engraving::InstrumentTrackId& instrumentTrackId, const ChunkInfoList& chunks);
    void onProgressChanged(const mu::engraving::InstrumentTrackId& instrumentTrackId, int progress);
    void onProgressFinished(const mu::engraving::InstrumentTrackId& instrumentTrackId);
    void onViewMatrixChanged();

    void initShouldShowRegions();

    QList<RegionInfo> calculateRegions(const TracksBeingProcessed& tracks) const;
    std::vector<QRectF> calculateRects(const mu::engraving::Part* part, const std::vector<TickRange>& ranges) const;
    std::vector<QRectF> calculateRects(const mu::engraving::Part* part, const mu::engraving::System* system,
                                       const std::vector<TickRange>& ranges) const;

    QTransform m_notationViewMatrix;
    std::map<muse::audio::TrackId, muse::audio::AudioResourceMeta> m_onlineSounds;
    TracksBeingProcessed m_tracksBeingProcessed;
    QList<RegionInfo> m_regions; // main model
    bool m_shouldShowRegions = true;
};
}
