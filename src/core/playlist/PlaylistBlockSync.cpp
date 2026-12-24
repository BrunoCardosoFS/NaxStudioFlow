#include "core/playlist/PlaylistBlockSync.h"

#include <QTimer>

#include <algorithm>

#include "core/playlist/PlaylistListModel.h"
#include "core/playlist/PlaylistManager.h"
#include "core/storage/BlockRepository.h"
#include "core/storage/BlockStorageWorker.h"

namespace {
int nextRetryBackoffMs(int currentMs) {
  if (currentMs < 2000) {
    return 2000;
  }
  if (currentMs < 5000) {
    return 5000;
  }
  return 10000;
}
} // namespace

PlaylistBlockSync::PlaylistBlockSync(PlaylistListModel *model,
                                     BlockRepository *repository,
                                     QObject *parent)
    : QObject(parent), m_model(model), m_repository(repository) {
  initCommon();
}

PlaylistBlockSync::PlaylistBlockSync(PlaylistListModel *model,
                                     BlockStorageWorker *worker,
                                     QObject *parent)
    : QObject(parent), m_model(model), m_worker(worker) {
  initCommon();
}

void PlaylistBlockSync::initCommon() {
  m_debounceTimer = new QTimer(this);
  m_debounceTimer->setSingleShot(true);
  connect(m_debounceTimer, &QTimer::timeout, this, &PlaylistBlockSync::flush);

  m_retryTimer = new QTimer(this);
  m_retryTimer->setSingleShot(true);
  connect(m_retryTimer, &QTimer::timeout, this,
          &PlaylistBlockSync::retryPendingSaves);

  if (m_model) {
    connect(m_model, &PlaylistListModel::blocksModified, this,
            &PlaylistBlockSync::onBlocksModified);
  }

  if (m_worker) {
    connect(m_worker, &BlockStorageWorker::saveBlocksFinished, this,
            &PlaylistBlockSync::onSaveBlocksFinished);
    connect(m_worker, &BlockStorageWorker::loadWindowFinished, this,
            &PlaylistBlockSync::onLoadWindowFinished);
    connect(m_worker, &BlockStorageWorker::loadNextBlocksFinished, this,
            &PlaylistBlockSync::onLoadNextBlocksFinished);
  }
}

PlaylistBlockSync::~PlaylistBlockSync() {
  if (m_debounceTimer) {
    m_debounceTimer->stop();
  }
  if (m_retryTimer) {
    m_retryTimer->stop();
  }
}

void PlaylistBlockSync::setDebounceMs(int ms) {
  m_debounceMs = qMax(0, ms);
  if (m_debounceMs == 0 && m_debounceTimer && m_debounceTimer->isActive()) {
    m_debounceTimer->stop();
    if (m_enabled && hasPendingDirtyBlocks()) {
      flush();
    }
  }
}

void PlaylistBlockSync::attachPlaylistManager(PlaylistManager *manager) {
  if (m_manager == manager) {
    return;
  }
  if (m_manager) {
    m_manager->disconnect(this);
  }
  m_manager = manager;
  if (!m_manager) {
    return;
  }

  auto triggerPrune = [this]() {
    if (m_worker) {
      scheduleMaintenance(false, true);
    } else {
      enforceHistoryLimit();
    }
  };

  connect(m_manager, &PlaylistManager::blockChanged, this,
          [this](int blockRow, const QString &, const QString &) {
            onActiveBlockChanged(blockRow);
          });
  connect(m_manager, &PlaylistManager::currentItemChanged, this,
          [triggerPrune](int, const QUuid &) { triggerPrune(); });
  connect(m_manager, &PlaylistManager::commandExecuted, this,
          [triggerPrune](int, const QUuid &, CommandType) { triggerPrune(); });
  connect(m_manager, &PlaylistManager::tailItemFinished, this,
          [triggerPrune](const QUuid &) { triggerPrune(); });
  connect(m_manager, &PlaylistManager::playlistFinished, this, triggerPrune);
  connect(m_manager, &PlaylistManager::statusChanged, this,
          [triggerPrune](PlaylistStatus status) {
            if (status == PlaylistStatus::Stopped) {
              triggerPrune();
            }
          });
}

void PlaylistBlockSync::setWindowConfig(int futureBlocksCount,
                                        int finishedHistoryCount) {
  m_futureBlocksCount =
      std::clamp(futureBlocksCount, PlaylistConfig::kMinFutureBlocksCount,
                 PlaylistConfig::kMaxFutureBlocksCount);
  m_finishedHistoryCount =
      std::clamp(finishedHistoryCount, PlaylistConfig::kMinFinishedHistoryCount,
                 PlaylistConfig::kMaxFinishedHistoryCount);

  if (!m_model || m_model->rowCount() <= 0) {
    return;
  }

  const int anchorRow = findAnchorBlockMarkerRow();
  if (anchorRow >= 0) {
    ensureFutureWindowFromBlock(anchorRow);
  }
  enforceHistoryLimit();
}

quint64 PlaylistBlockSync::requestLoadWindowFromTime(
    const QDate &date, const QTime &referenceTime, int blockCount,
    BlockTimeMatchMode matchMode) {
  if (!m_model || (!m_worker && !m_repository) || !date.isValid()) {
    return 0;
  }

  flush();

  ++m_loadGeneration;
  m_activeNextLoadReqId = 0;

  const quint64 reqId = ++m_nextRequestId;
  m_activeWindowLoadReqId = reqId;
  const int safeCount = qMax(1, blockCount);

  if (m_worker) {
    m_worker->requestLoadWindow(reqId, date, referenceTime, safeCount,
                                matchMode);
    return reqId;
  }

  const QVector<ScheduleBlock> blocks =
      m_repository->loadBlocksWindow(date, referenceTime, safeCount, matchMode);
  m_activeWindowLoadReqId = 0;
  if (!m_repository->lastError().isEmpty()) {
    const QString err = m_repository->lastError();
    emit persistenceError(err);
    emit windowLoadFailed(reqId, err);
    return reqId;
  }

  emit windowLoadReady(reqId, blocks);
  return reqId;
}

void PlaylistBlockSync::applyLoadedBlocks(
    const QVector<ScheduleBlock> &blocks) {
  if (!m_model) {
    return;
  }

  flush();

  ++m_loadGeneration;
  m_activeNextLoadReqId = 0;

  const bool prevEnabled = m_enabled;
  m_enabled = false;
  if (m_debounceTimer) {
    m_debounceTimer->stop();
  }
  m_dirtyBlockIds.clear();

  m_lastActiveBlockUuid = QUuid();
  m_model->loadBlocks(blocks);
  m_enabled = prevEnabled;
  if (m_enabled && !m_dirtyBlockIds.isEmpty()) {
    scheduleFlush();
  }
  syncActiveDatabaseYears();
}

bool PlaylistBlockSync::loadWindowFromTime(const QDate &date,
                                           const QTime &referenceTime,
                                           int blockCount,
                                           BlockTimeMatchMode matchMode) {
  if (!m_model || !m_repository || !date.isValid()) {
    return false;
  }

  flush();

  const bool prevEnabled = m_enabled;
  m_enabled = false;
  if (m_debounceTimer) {
    m_debounceTimer->stop();
  }
  m_dirtyBlockIds.clear();

  const QVector<ScheduleBlock> blocks = m_repository->loadBlocksWindow(
      date, referenceTime, qMax(1, blockCount), matchMode);
  if (!m_repository->lastError().isEmpty()) {
    emit persistenceError(m_repository->lastError());
    m_enabled = prevEnabled;
    return false;
  }

  ++m_loadGeneration;
  m_activeNextLoadReqId = 0;
  m_lastActiveBlockUuid = QUuid();
  m_model->loadBlocks(blocks);
  m_enabled = prevEnabled;
  if (m_enabled && !m_dirtyBlockIds.isEmpty()) {
    scheduleFlush();
  }
  syncActiveDatabaseYears();
  return true;
}

bool PlaylistBlockSync::loadDayFromTime(const QDate &date,
                                        const QTime &referenceTime) {
  if (!m_model || !m_repository || !date.isValid()) {
    return false;
  }

  flush();

  const bool prevEnabled = m_enabled;
  m_enabled = false;
  if (m_debounceTimer) {
    m_debounceTimer->stop();
  }
  m_dirtyBlockIds.clear();

  const QVector<ScheduleBlock> blocks =
      m_repository->loadDayFromTime(date, referenceTime);
  if (!m_repository->lastError().isEmpty()) {
    emit persistenceError(m_repository->lastError());
    m_enabled = prevEnabled;
    return false;
  }

  ++m_loadGeneration;
  m_activeNextLoadReqId = 0;
  m_lastActiveBlockUuid = QUuid();
  m_model->loadBlocks(blocks);
  m_enabled = prevEnabled;
  if (m_enabled && !m_dirtyBlockIds.isEmpty()) {
    scheduleFlush();
  }
  syncActiveDatabaseYears();
  return true;
}

bool PlaylistBlockSync::loadFullDay(const QDate &date) {
  if (!m_model || !m_repository || !date.isValid()) {
    return false;
  }

  flush();

  const bool prevEnabled = m_enabled;
  m_enabled = false;
  if (m_debounceTimer) {
    m_debounceTimer->stop();
  }
  m_dirtyBlockIds.clear();

  const QVector<ScheduleBlock> blocks = m_repository->loadOrCreateDay(date);
  if (!m_repository->lastError().isEmpty()) {
    emit persistenceError(m_repository->lastError());
    m_enabled = prevEnabled;
    return false;
  }

  ++m_loadGeneration;
  m_activeNextLoadReqId = 0;
  m_lastActiveBlockUuid = QUuid();
  m_model->loadBlocks(blocks);
  m_enabled = prevEnabled;
  if (m_enabled && !m_dirtyBlockIds.isEmpty()) {
    scheduleFlush();
  }
  syncActiveDatabaseYears();
  return true;
}

void PlaylistBlockSync::enforceHistoryLimit() {
  if (!m_model) {
    return;
  }
  if (!m_dirtyBlockIds.isEmpty() || !m_retryBlockSnapshots.isEmpty()) {
    flush();
  }
  const int removed = m_model->pruneFinishedHistory(m_finishedHistoryCount);
  if (removed > 0) {
    syncActiveDatabaseYears();
  }
}

void PlaylistBlockSync::scheduleMaintenance(bool checkWindow, bool checkPrune) {
  m_pendingWindowCheck |= checkWindow;
  m_pendingPrune |= checkPrune;
  if (!m_maintenanceScheduled) {
    m_maintenanceScheduled = true;
    QTimer::singleShot(0, this, &PlaylistBlockSync::runPendingMaintenance);
  }
}

void PlaylistBlockSync::runPendingMaintenance() {
  m_maintenanceScheduled = false;
  const bool doWindow = m_pendingWindowCheck;
  const bool doPrune = m_pendingPrune;
  m_pendingWindowCheck = false;
  m_pendingPrune = false;

  if (!m_model) {
    return;
  }

  if (doWindow) {
    const int anchorRow = findAnchorBlockMarkerRow();
    if (anchorRow >= 0) {
      ensureFutureWindowFromBlock(anchorRow);
    }
  }
  if (doPrune) {
    enforceHistoryLimit();
  }
}

void PlaylistBlockSync::onActiveBlockChanged(int blockRow) {
  if (!m_model || (!m_repository && !m_worker) || blockRow < 0) {
    return;
  }

  const PlaylistItem *bm = m_model->itemAt(blockRow);
  if (!bm || bm->type != ItemType::BlockMarker) {
    return;
  }

  const QUuid newBlockUuid = bm->uuid;
  const int blockIdx = m_model->blockIndexForMarkerRow(blockRow);
  const bool crossedBlock =
      (!m_lastActiveBlockUuid.isNull() && newBlockUuid != m_lastActiveBlockUuid) ||
      (m_lastActiveBlockUuid.isNull() && blockIdx > 0);

  m_lastActiveBlockUuid = newBlockUuid;

  const int remaining = m_model->blockCountFromRow(blockRow);
  const bool needsExpand = crossedBlock || (remaining > 0 && remaining <= 1);

  if (m_worker) {
    scheduleMaintenance(needsExpand, true);
    return;
  }

  if (needsExpand) {
    ensureFutureWindowFromBlock(blockRow);
  }
  enforceHistoryLimit();
}

void PlaylistBlockSync::ensureFutureWindowFromBlock(int blockMarkerRow) {
  if (!m_model || (!m_repository && !m_worker) || blockMarkerRow < 0) {
    return;
  }

  const int remaining = m_model->blockCountFromRow(blockMarkerRow);
  if (remaining <= 0 || remaining >= m_futureBlocksCount) {
    return;
  }

  const int needed = m_futureBlocksCount - remaining;
  const auto lastBlk = m_model->lastBlockHeader();
  if (!lastBlk) {
    return;
  }

  if (m_worker) {
    if (m_activeNextLoadReqId != 0 &&
        m_activeNextLoadGeneration == m_loadGeneration) {
      return;
    }
    const quint64 reqId = ++m_nextRequestId;
    m_activeNextLoadReqId = reqId;
    m_activeNextLoadGeneration = m_loadGeneration;
    m_worker->requestLoadNextBlocks(reqId, lastBlk->date, lastBlk->time,
                                    lastBlk->id, needed);
    return;
  }

  const QVector<ScheduleBlock> nextBlocks = m_repository->loadNextBlocksAfter(
      lastBlk->date, lastBlk->time, lastBlk->id, needed);
  if (!m_repository->lastError().isEmpty()) {
    emit persistenceError(m_repository->lastError());
    return;
  }

  if (!nextBlocks.isEmpty()) {
    m_model->appendBlocks(nextBlocks);
    syncActiveDatabaseYears();
  }
}

int PlaylistBlockSync::findAnchorBlockMarkerRow() const {
  if (!m_model || m_model->rowCount() <= 0) {
    return -1;
  }

  const int playingRow = m_model->currentPlayingRow();
  if (playingRow >= 0) {
    const int bmRow = m_model->blockMarkerRowForRow(playingRow);
    return (bmRow >= 0) ? bmRow : playingRow;
  }

  if (!m_lastActiveBlockUuid.isNull()) {
    const int lastRow = m_model->rowForUuid(m_lastActiveBlockUuid);
    if (lastRow >= 0) {
      return lastRow;
    }
  }

  int currentBlockRow = 0;
  for (int i = 0; i < m_model->rowCount(); ++i) {
    const PlaylistItem *it = m_model->itemAt(i);
    if (!it) {
      continue;
    }
    if (it->type == ItemType::BlockMarker) {
      currentBlockRow = i;
    } else if (it->isEntry() && it->status != PlaylistItemStatus::Finished) {
      return currentBlockRow;
    }
  }
  return 0;
}

QVector<ScheduleBlock> PlaylistBlockSync::collectPendingBlocksToSave() {
  QVector<ScheduleBlock> blocksToSave;
  if (!m_model) {
    return blocksToSave;
  }

  blocksToSave.reserve(m_dirtyBlockIds.size() + m_retryBlockSnapshots.size());
  QSet<QUuid> seen;

  for (const QUuid &blockId : std::as_const(m_dirtyBlockIds)) {
    if (blockId.isNull() || seen.contains(blockId)) {
      continue;
    }
    if (auto blk = m_model->extractBlockById(blockId)) {
      seen.insert(blockId);
      blocksToSave.append(std::move(*blk));
    }
  }

  for (auto it = m_retryBlockSnapshots.constBegin();
       it != m_retryBlockSnapshots.constEnd(); ++it) {
    if (it.key().isNull() || seen.contains(it.key())) {
      continue;
    }
    seen.insert(it.key());
    blocksToSave.append(it.value());
  }

  return blocksToSave;
}

void PlaylistBlockSync::flush() {
  if (m_debounceTimer && m_debounceTimer->isActive()) {
    m_debounceTimer->stop();
  }
  if (m_retryTimer && m_retryTimer->isActive()) {
    m_retryTimer->stop();
  }

  const QVector<ScheduleBlock> blocksToSave = collectPendingBlocksToSave();
  m_dirtyBlockIds.clear();
  m_retryBlockSnapshots.clear();

  if (blocksToSave.isEmpty()) {
    return;
  }

  if (m_worker) {
    const quint64 reqId = ++m_nextRequestId;
    m_inFlightSaves.insert(reqId, blocksToSave);
    m_worker->requestSaveBlocks(reqId, blocksToSave);
    return;
  }

  if (m_repository) {
    if (!m_repository->saveBlocks(blocksToSave)) {
      for (const ScheduleBlock &blk : blocksToSave) {
        if (!blk.id.isNull()) {
          m_retryBlockSnapshots.insert(blk.id, blk);
        }
      }
      emit persistenceError(m_repository->lastError());
      scheduleRetry();
    } else {
      m_retryBackoffMs = kInitialRetryBackoffMs;
      syncActiveDatabaseYears();
    }
  }
}

bool PlaylistBlockSync::flushAndShutdown(int timeoutMs) {
  if (m_debounceTimer && m_debounceTimer->isActive()) {
    m_debounceTimer->stop();
  }
  if (m_retryTimer && m_retryTimer->isActive()) {
    m_retryTimer->stop();
  }

  const QVector<ScheduleBlock> finalBlocks = collectPendingBlocksToSave();
  m_dirtyBlockIds.clear();
  m_retryBlockSnapshots.clear();

  if (m_worker) {
    const bool ok = m_worker->flushAndShutdown(finalBlocks, timeoutMs);
    m_inFlightSaves.clear();
    return ok;
  }

  if (m_repository) {
    bool ok = true;
    if (!finalBlocks.isEmpty()) {
      ok = m_repository->saveBlocks(finalBlocks);
    }
    m_repository->closeAll();
    return ok;
  }

  return true;
}

void PlaylistBlockSync::scheduleFlush() {
  if (m_debounceMs <= 0) {
    flush();
    return;
  }
  if (m_debounceTimer) {
    m_debounceTimer->start(m_debounceMs);
  }
}

void PlaylistBlockSync::scheduleRetry() {
  if (!m_retryTimer) {
    return;
  }
  if (!m_retryTimer->isActive()) {
    m_retryTimer->start(m_retryBackoffMs);
    m_retryBackoffMs = nextRetryBackoffMs(m_retryBackoffMs);
  }
}

void PlaylistBlockSync::retryPendingSaves() {
  if (!m_dirtyBlockIds.isEmpty() || !m_retryBlockSnapshots.isEmpty()) {
    flush();
  }
}

void PlaylistBlockSync::onBlocksModified(const QVector<QUuid> &blockIds) {
  for (const QUuid &id : blockIds) {
    if (!id.isNull()) {
      m_dirtyBlockIds.insert(id);
    }
  }
  if (!m_enabled || m_dirtyBlockIds.isEmpty()) {
    return;
  }
  scheduleFlush();
}

void PlaylistBlockSync::onSaveBlocksFinished(quint64 requestId, bool ok,
                                             const QString &error) {
  const QVector<ScheduleBlock> savedSnapshot = m_inFlightSaves.take(requestId);
  if (ok) {
    m_retryBackoffMs = kInitialRetryBackoffMs;
    syncActiveDatabaseYears();
    return;
  }

  for (const ScheduleBlock &blk : savedSnapshot) {
    if (!blk.id.isNull() && !m_dirtyBlockIds.contains(blk.id) &&
        !m_retryBlockSnapshots.contains(blk.id)) {
      m_retryBlockSnapshots.insert(blk.id, blk);
    }
  }
  emit persistenceError(error);
  scheduleRetry();
}

void PlaylistBlockSync::onLoadWindowFinished(
    quint64 requestId, const QVector<ScheduleBlock> &blocks,
    const QString &error) {
  if (requestId != m_activeWindowLoadReqId) {
    return;
  }
  m_activeWindowLoadReqId = 0;

  if (!error.isEmpty()) {
    emit persistenceError(error);
    emit windowLoadFailed(requestId, error);
    return;
  }

  emit windowLoadReady(requestId, blocks);
}

void PlaylistBlockSync::onLoadNextBlocksFinished(
    quint64 requestId, const QVector<ScheduleBlock> &blocks,
    const QString &error) {
  if (requestId != m_activeNextLoadReqId ||
      m_activeNextLoadGeneration != m_loadGeneration) {
    return;
  }
  m_activeNextLoadReqId = 0;

  if (!error.isEmpty()) {
    emit persistenceError(error);
    return;
  }

  if (!m_model) {
    return;
  }

  QVector<ScheduleBlock> filtered;
  filtered.reserve(blocks.size());
  for (const ScheduleBlock &blk : blocks) {
    if (!blk.id.isNull() && m_model->rowForUuid(blk.id) < 0) {
      filtered.append(blk);
    }
  }

  if (!filtered.isEmpty()) {
    m_model->appendBlocks(filtered);
    syncActiveDatabaseYears();

    const int anchorRow = findAnchorBlockMarkerRow();
    if (anchorRow >= 0 &&
        m_model->blockCountFromRow(anchorRow) < m_futureBlocksCount) {
      ensureFutureWindowFromBlock(anchorRow);
    }
  }
}

QSet<int> PlaylistBlockSync::collectActiveDatabaseYears() const {
  QSet<int> years;
  if (m_model) {
    years.unite(m_model->activeBlockYears());
    for (const QUuid &id : std::as_const(m_dirtyBlockIds)) {
      if (const auto blk = m_model->extractBlockById(id)) {
        if (blk->date.isValid()) {
          years.insert(blk->date.year());
        }
      }
    }
  }

  for (auto it = m_retryBlockSnapshots.constBegin();
       it != m_retryBlockSnapshots.constEnd(); ++it) {
    if (it.value().date.isValid()) {
      years.insert(it.value().date.year());
    }
  }

  for (auto it = m_inFlightSaves.constBegin(); it != m_inFlightSaves.constEnd();
       ++it) {
    for (const ScheduleBlock &blk : it.value()) {
      if (blk.date.isValid()) {
        years.insert(blk.date.year());
      }
    }
  }

  return years;
}

void PlaylistBlockSync::syncActiveDatabaseYears() {
  const QSet<int> years = collectActiveDatabaseYears();
  if (m_worker) {
    m_worker->requestSyncOpenYears(years);
  } else if (m_repository) {
    m_repository->closeYearsExcept(years);
  }
}
