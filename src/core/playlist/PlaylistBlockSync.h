#ifndef PLAYLISTBLOCKSYNC_H
#define PLAYLISTBLOCKSYNC_H

#include <QDate>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTime>
#include <QUuid>
#include <QVector>

#include "core/config/AppConfig.h"
#include "core/storage/BlockModels.h"
#include "core/storage/BlockRepository.h"

class QTimer;
class BlockStorageWorker;
class PlaylistListModel;
class PlaylistManager;

class PlaylistBlockSync : public QObject {
  Q_OBJECT
public:
  static constexpr int kDefaultDebounceMs = 200;

  PlaylistBlockSync(PlaylistListModel *model, BlockRepository *repository,
                    QObject *parent = nullptr);
  PlaylistBlockSync(PlaylistListModel *model, BlockStorageWorker *worker,
                    QObject *parent = nullptr);
  ~PlaylistBlockSync() override;

  bool isEnabled() const { return m_enabled; }
  void setEnabled(bool enabled) { m_enabled = enabled; }

  int debounceMs() const { return m_debounceMs; }
  void setDebounceMs(int ms);
  bool hasPendingDirtyBlocks() const {
    return !m_dirtyBlockIds.isEmpty() || !m_retryBlockSnapshots.isEmpty() ||
           !m_inFlightSaves.isEmpty();
  }

  void attachPlaylistManager(PlaylistManager *manager);
  void setWindowConfig(int futureBlocksCount, int finishedHistoryCount);
  int futureBlocksCount() const { return m_futureBlocksCount; }
  int finishedHistoryCount() const { return m_finishedHistoryCount; }

  quint64 requestLoadWindowFromTime(
      const QDate &date, const QTime &referenceTime, int blockCount,
      BlockTimeMatchMode matchMode = BlockTimeMatchMode::OngoingOrFirst);
  void applyLoadedBlocks(const QVector<ScheduleBlock> &blocks);

  bool loadWindowFromTime(const QDate &date, const QTime &referenceTime,
                          int blockCount,
                          BlockTimeMatchMode matchMode =
                              BlockTimeMatchMode::OngoingOrFirst);
  bool loadDayFromTime(const QDate &date, const QTime &referenceTime);
  bool loadFullDay(const QDate &date);
  void enforceHistoryLimit();
  void flush();
  bool flushAndShutdown(int timeoutMs = 5000);

signals:
  void persistenceError(const QString &message);
  void windowLoadReady(quint64 requestId, const QVector<ScheduleBlock> &blocks);
  void windowLoadFailed(quint64 requestId, const QString &error);

private slots:
  void onBlocksModified(const QVector<QUuid> &blockIds);
  void onActiveBlockChanged(int blockRow);
  void runPendingMaintenance();
  void retryPendingSaves();
  void onSaveBlocksFinished(quint64 requestId, bool ok, const QString &error);
  void onLoadWindowFinished(quint64 requestId,
                            const QVector<ScheduleBlock> &blocks,
                            const QString &error);
  void onLoadNextBlocksFinished(quint64 requestId,
                                const QVector<ScheduleBlock> &blocks,
                                const QString &error);

private:
  static constexpr int kInitialRetryBackoffMs = 1000;
  static constexpr int kMaxRetryBackoffMs = 10000;

  QPointer<PlaylistListModel> m_model;
  BlockRepository *m_repository = nullptr;
  QPointer<BlockStorageWorker> m_worker;
  QPointer<PlaylistManager> m_manager;
  QTimer *m_debounceTimer = nullptr;
  QTimer *m_retryTimer = nullptr;
  int m_debounceMs = kDefaultDebounceMs;
  int m_retryBackoffMs = kInitialRetryBackoffMs;
  bool m_enabled = true;
  QSet<QUuid> m_dirtyBlockIds;
  QHash<QUuid, ScheduleBlock> m_retryBlockSnapshots;
  QHash<quint64, QVector<ScheduleBlock>> m_inFlightSaves;

  int m_futureBlocksCount = PlaylistConfig::kDefaultFutureBlocksCount;
  int m_finishedHistoryCount = PlaylistConfig::kDefaultFinishedHistoryCount;
  QUuid m_lastActiveBlockUuid;

  quint64 m_nextRequestId = 0;
  quint64 m_loadGeneration = 0;
  quint64 m_activeWindowLoadReqId = 0;
  quint64 m_activeNextLoadReqId = 0;
  quint64 m_activeNextLoadGeneration = 0;

  bool m_maintenanceScheduled = false;
  bool m_pendingWindowCheck = false;
  bool m_pendingPrune = false;

  void initCommon();
  void scheduleMaintenance(bool checkWindow, bool checkPrune);
  QVector<ScheduleBlock> collectPendingBlocksToSave();
  QSet<int> collectActiveDatabaseYears() const;
  void syncActiveDatabaseYears();
  void scheduleFlush();
  void scheduleRetry();
  void ensureFutureWindowFromBlock(int blockMarkerRow);
  int findAnchorBlockMarkerRow() const;
};

#endif // PLAYLISTBLOCKSYNC_H
