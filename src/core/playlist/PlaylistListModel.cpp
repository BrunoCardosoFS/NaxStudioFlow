#include "./PlaylistListModel.h"

#include <QFileInfo>

#include <algorithm>
#include <cmath>

namespace {
qint64 computeEffectiveDurationMs(const PlaylistItem &item,
                                  const PlaylistItem *nextEntry) {
  const qint64 endPtOrDur =
      (item.endPoint > item.startPoint) ? item.endPoint : item.durationMs;
  const bool nextIsPauseCommand =
      (nextEntry && nextEntry->type == ItemType::Command &&
       nextEntry->commandType == CommandType::Pause);
  const qint64 effectiveEnd =
      (!nextIsPauseCommand && item.mixEnd > item.startPoint) ? item.mixEnd
                                                             : endPtOrDur;
  qint64 effectiveDuration = effectiveEnd - item.startPoint;
  if (nextEntry && nextEntry->type == ItemType::Media &&
      nextEntry->mixStart > nextEntry->startPoint) {
    effectiveDuration -= (nextEntry->mixStart - nextEntry->startPoint);
  }
  return qMax<qint64>(0, effectiveDuration);
}
} // namespace

PlaylistListModel::PlaylistListModel(QObject *parent)
    : QAbstractListModel(parent),
      m_durationProber(new MediaDurationProber(
          [this](const QUuid &uuid) -> std::optional<QString> {
            const int row = rowForUuid(uuid);
            const PlaylistItem *it = itemAt(row);
            if (!it || it->type != ItemType::Media || it->durationMs > 0 ||
                it->path.isEmpty()) {
              return std::nullopt;
            }
            return it->path;
          },
          this)) {
  connect(m_durationProber, &MediaDurationProber::durationProbed, this,
          &PlaylistListModel::applyProbedDuration);
}

PlaylistListModel::~PlaylistListModel() {
  if (m_durationProber) {
    m_durationProber->cancelAll();
  }
}

int PlaylistListModel::rowCount(const QModelIndex &parent) const {
  if (parent.isValid()) {
    return 0;
  }
  return m_items.size();
}

const PlaylistItem *PlaylistListModel::itemAt(int row) const {
  if (row >= 0 && row < m_items.size()) {
    return &m_items.at(row);
  }
  return nullptr;
}

QVariant PlaylistListModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
    return QVariant();
  }

  const PlaylistItem &item = m_items.at(index.row());

  switch (role) {
  case Qt::DisplayRole:
  case Qt::ToolTipRole:
  case TitleRole:
    return item.title;
  case BlockTitleRole:
    return item.blockTitle;
  case UuidRole:
    return item.uuid;
  case StatusRole:
    return static_cast<int>(item.status);
  case PathRole:
    return item.path;
  case DurationRole:
    return item.durationMs;
  case PositionRole:
    return item.positionMs;
  case MixStartRole:
    return item.mixStart;
  case MixEndRole:
    return item.mixEnd;
  case StartPointRole:
    return item.startPoint;
  case EndPointRole:
    return item.endPoint;
  case FadeInEndPointRole:
    return item.fadeInEndPoint;
  case FadeOutStartPointRole:
    return item.fadeOutStartPoint;
  case StartVolumeRole:
    return item.startVolume;
  case EndVolumeRole:
    return item.endVolume;
  case VolumeUpStartPointRole:
    return item.volumeUpStartPoint;
  case VolumeUpEndPointRole:
    return item.volumeUpEndPoint;
  case VolumeDownStartPointRole:
    return item.volumeDownStartPoint;
  case VolumeDownEndPointRole:
    return item.volumeDownEndPoint;
  case BlockTypeRole:
    return static_cast<int>(item.blockType);
  case TypeRole:
    return static_cast<int>(item.type);
  case MediaTypeRole:
    return static_cast<int>(item.mediaType);
  case EstimatedTimeRole:
    return item.estimatedTime;
  case TotalDurationRole:
    return item.totalDurationMs;
  case ItemsCountRole:
    return item.itemsCount;
  case MarkerTextRole:
    return item.markerText;
  case CommandTypeRole:
    return static_cast<int>(item.commandType);
  case CommandIdRole:
    return item.commandId;
  case OriginRole:
    return static_cast<int>(item.origin);
  case ServerIdRole:
    return item.serverId;
  case AuthorRole:
    return item.author;
  case BlockDateRole:
    return item.blockDate;
  case HasCustomMixRole:
    return item.hasCustomMix;
  default:
    return QVariant();
  }
}

Qt::ItemFlags PlaylistListModel::flags(const QModelIndex &index) const {
  if (!index.isValid()) {
    return Qt::ItemIsDropEnabled;
  }

  if (index.row() < 0 || index.row() >= m_items.size()) {
    return Qt::NoItemFlags;
  }

  const PlaylistItem &item = m_items.at(index.row());

  if (!item.isEntry()) {
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
  }

  // Items at or above the playing/finished lock row are locked.
  int lockedRow = lastLockedRow();
  if (lockedRow >= 0 && index.row() <= lockedRow) {
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
  }

  return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;
}

Qt::DropActions PlaylistListModel::supportedDropActions() const {
  return Qt::MoveAction | Qt::CopyAction;
}

Qt::DropActions PlaylistListModel::supportedDragActions() const {
  return Qt::MoveAction;
}

int PlaylistListModel::rowForUuid(const QUuid &uuid) const {
  if (uuid.isNull()) {
    return -1;
  }
  return m_uuidRowMap.value(uuid, -1);
}

int PlaylistListModel::findNextMediaRow(int afterRow) const {
  const int start = qMax(0, afterRow + 1);
  for (int i = start; i < m_items.size(); ++i) {
    if (m_items.at(i).type == ItemType::Media) {
      return i;
    }
  }
  return -1;
}

int PlaylistListModel::findNextEntryRow(int afterRow) const {
  const int start = qMax(0, afterRow + 1);
  for (int i = start; i < m_items.size(); ++i) {
    if (m_items.at(i).isEntry()) {
      return i;
    }
  }
  return -1;
}

int PlaylistListModel::findNextPlayableRow() const {
  for (int i = 0; i < m_items.size(); ++i) {
    const PlaylistItem &item = m_items.at(i);
    if (item.isEntry() && item.status == PlaylistItemStatus::Next) {
      return i;
    }
  }
  for (int i = 0; i < m_items.size(); ++i) {
    const PlaylistItem &item = m_items.at(i);
    if (item.isEntry() && item.status == PlaylistItemStatus::Default) {
      return i;
    }
  }
  return -1;
}

int PlaylistListModel::blockMarkerRowForRow(int row) const {
  if (m_items.isEmpty() || row < 0) {
    return -1;
  }
  for (int i = qMin(row, m_items.size() - 1); i >= 0; --i) {
    if (m_items.at(i).type == ItemType::BlockMarker) {
      return i;
    }
  }
  return -1;
}

int PlaylistListModel::currentPlayingRow() const {
  // Cached; refreshed by recalculateBlockMetadata().
  return m_playingRow;
}

int PlaylistListModel::lastLockedRow() const {
  // Cached; refreshed by recalculateBlockMetadata().
  return m_lastLockedRow;
}

bool PlaylistListModel::isDropRowBetweenMarkers(int row) const {
  if (row < 0 || row >= m_items.size()) {
    return false;
  }

  if (row == 0) {
    return m_prunedLeadingBlock.isActive() && m_items.at(0).isEntry();
  }

  const PlaylistItem &prev = m_items.at(row - 1);
  const PlaylistItem &next = m_items.at(row);

  bool prevValid = (prev.type == ItemType::StartMarker || prev.isEntry());
  bool nextValid = (next.type == ItemType::EndMarker || next.isEntry());

  return prevValid && nextValid;
}

bool PlaylistListModel::canRemoveRow(int row) const {
  if (row < 0 || row >= m_items.size()) {
    return false;
  }
  if (!m_items.at(row).isEntry()) {
    return false;
  }
  const int lockedRow = lastLockedRow();
  if (lockedRow >= 0 && row <= lockedRow) {
    return false;
  }
  return true;
}

void PlaylistListModel::addItem(const PlaylistItem &item) {
  PlaylistItem copy = item;
  if (copy.uuid.isNull()) {
    copy.uuid = QUuid::createUuid();
  }
  if (copy.type == ItemType::Media && copy.durationMs > 0) {
    if (copy.endPoint <= 0) {
      copy.endPoint = copy.durationMs;
    }
    if (copy.mixEnd <= copy.startPoint) {
      copy.mixEnd = copy.endPoint;
    }
    if (copy.fadeOutStartPoint <= 0) {
      copy.fadeOutStartPoint = copy.endPoint;
    }
  }

  beginInsertRows(QModelIndex(), m_items.size(), m_items.size());
  m_items.append(copy);
  m_uuidRowMap.insert(copy.uuid, m_items.size() - 1);
  endInsertRows();

  recalculateBlockMetadata();

  if (copy.isEntry()) {
    if (copy.isLocallyModified) {
      markBlockLocallyModified(m_items.size() - 1);
    }
    const QUuid blkId = blockUuidForRow(m_items.size() - 1);
    if (!blkId.isNull()) {
      emitBlocksModified({blkId});
    }
  }

  if (copy.type == ItemType::Media && copy.durationMs <= 0 &&
      !copy.path.isEmpty()) {
    enqueueDurationProbe(copy.uuid);
  }
}

void PlaylistListModel::insertItem(int row, const PlaylistItem &item) {
  const int lockedRow = lastLockedRow();
  if (lockedRow >= 0 && row <= lockedRow) {
    return;
  }

  PlaylistItem copy = item;
  if (copy.uuid.isNull()) {
    copy.uuid = QUuid::createUuid();
  }
  if (copy.isEntry() && !isDropRowBetweenMarkers(row)) {
    return;
  }
  if (copy.type == ItemType::Media && copy.durationMs > 0) {
    if (copy.endPoint <= 0) {
      copy.endPoint = copy.durationMs;
    }
    if (copy.mixEnd <= copy.startPoint) {
      copy.mixEnd = copy.endPoint;
    }
    if (copy.fadeOutStartPoint <= 0) {
      copy.fadeOutStartPoint = copy.endPoint;
    }
  }

  const int targetRow = qBound(0, row, m_items.size());
  beginInsertRows(QModelIndex(), targetRow, targetRow);
  m_items.insert(targetRow, copy);
  updateUuidMapFrom(targetRow);
  endInsertRows();

  recalculateBlockMetadata();

  if (copy.isEntry()) {
    if (copy.isLocallyModified) {
      markBlockLocallyModified(targetRow);
    }
    const QUuid blkId = blockUuidForRow(targetRow);
    if (!blkId.isNull()) {
      emitBlocksModified({blkId});
    }
  }

  if (copy.type == ItemType::Media && copy.durationMs <= 0 &&
      !copy.path.isEmpty()) {
    enqueueDurationProbe(copy.uuid);
  }
}

bool PlaylistListModel::insertCatalogItem(int row, const QString &title,
                                          const QString &path,
                                          MediaType mediaType,
                                          qint64 durationMs) {
  const int lockedRow = lastLockedRow();
  if (lockedRow >= 0 && row <= lockedRow) {
    return false;
  }
  if (!isDropRowBetweenMarkers(row)) {
    return false;
  }

  PlaylistItem item;
  item.uuid = QUuid::createUuid();
  item.type = ItemType::Media;
  item.mediaType = mediaType;
  item.title = title.isEmpty() ? QFileInfo(path).fileName() : title;
  item.path = path;
  item.durationMs = qMax<qint64>(0, durationMs);
  item.status = PlaylistItemStatus::Default;
  item.origin = ItemOrigin::Manual;
  item.isLocallyModified = true;

  insertItem(row, item);
  return true;
}

bool PlaylistListModel::insertCommandItem(int row, const QString &title,
                                          CommandType commandType,
                                          const QString &commandId) {
  if (commandType == CommandType::None) {
    return false;
  }
  const int lockedRow = lastLockedRow();
  if (lockedRow >= 0 && row <= lockedRow) {
    return false;
  }
  if (!isDropRowBetweenMarkers(row)) {
    return false;
  }

  PlaylistItem item;
  item.uuid = QUuid::createUuid();
  item.type = ItemType::Command;
  item.mediaType = MediaType::Command;
  item.commandType = commandType;
  item.commandId = commandId.trimmed().isEmpty()
                       ? commandTypeToString(commandType)
                       : commandId.trimmed().toLower();
  item.title = title.trimmed().isEmpty() ? ((commandType == CommandType::Pause)
                                                ? QStringLiteral("Pausa")
                                                : item.commandId)
                                         : title.trimmed();
  item.durationMs = 0;
  item.status = PlaylistItemStatus::Default;
  item.origin = ItemOrigin::Manual;
  item.isLocallyModified = true;

  insertItem(row, item);
  return true;
}

bool PlaylistListModel::removeItem(int row) {
  if (!canRemoveRow(row)) {
    return false;
  }

  const QUuid removedUuid = m_items.at(row).uuid;
  const QUuid affectedBlockUuid = blockUuidForRow(row);
  markBlockLocallyModified(row);
  if (m_durationProber) {
    m_durationProber->cancelItem(removedUuid);
  }

  beginRemoveRows(QModelIndex(), row, row);
  m_items.removeAt(row);
  m_uuidRowMap.remove(removedUuid);
  updateUuidMapFrom(row);
  endRemoveRows();

  recalculateBlockMetadata();
  if (!affectedBlockUuid.isNull()) {
    emitBlocksModified({affectedBlockUuid});
  }
  return true;
}

void PlaylistListModel::clear() {
  if (m_durationProber) {
    m_durationProber->cancelAll();
  }
  beginResetModel();
  m_items.clear();
  m_uuidRowMap.clear();
  m_prunedLeadingBlock.clear();
  m_playingRow = -1;
  m_lastLockedRow = -1;
  m_pendingOverlayUuid = QUuid();
  m_playingStartTime = QTime();
  m_playingStartUuid = QUuid();
  endResetModel();
}

void PlaylistListModel::cancelDurationProbes() {
  if (m_durationProber) {
    m_durationProber->cancelAll();
  }
}

void PlaylistListModel::setDurationResolver(DurationResolver resolver) {
  if (m_durationProber) {
    m_durationProber->setDurationResolver(std::move(resolver));
  }
}

void PlaylistListModel::setMediaPathResolver(MediaPathResolverFn resolver) {
  if (m_durationProber) {
    m_durationProber->setMediaPathResolver(std::move(resolver));
  }
}

void PlaylistListModel::setClockProvider(ClockProvider provider) {
  m_clockProvider = std::move(provider);
  recalculateBlockMetadata();
}

void PlaylistListModel::refreshEstimatedTimes() {
  if (m_items.isEmpty()) {
    return;
  }

  const QTime now = currentClockTime();
  if (m_playingRow >= 0 && m_playingRow < m_items.size()) {
    const QUuid activeUuid = m_items.at(m_playingRow).uuid;
    if (activeUuid != m_playingStartUuid || !m_playingStartTime.isValid()) {
      m_playingStartUuid = activeUuid;
      m_playingStartTime = now;
    }
  } else {
    m_playingStartUuid = QUuid();
    m_playingStartTime = QTime();
  }

  const int n = m_items.size();
  QVector<const PlaylistItem *> nextGlobal(n, nullptr);
  const PlaylistItem *curNext = nullptr;
  for (int i = n - 1; i >= 0; --i) {
    nextGlobal[i] = curNext;
    if (m_items.at(i).isEntry()) {
      curNext = &m_items.at(i);
    }
  }

  int firstChanged = -1;
  int lastChanged = -1;
  auto assignEstimatedTime = [&](int rowIdx, const QTime &t) {
    const qint64 secMs =
        static_cast<qint64>(t.msecsSinceStartOfDay() / 1000) * 1000;
    PlaylistItem &target = m_items[rowIdx];
    if (target.estimatedTimeMs != secMs || target.estimatedTime.isEmpty()) {
      target.estimatedTimeMs = secMs;
      target.estimatedTime = QString::asprintf("%02d:%02d:%02d", t.hour(),
                                               t.minute(), t.second());
      if (firstChanged < 0) {
        firstChanged = rowIdx;
      }
      lastChanged = rowIdx;
    }
  };

  QTime accumulatedTime = now;
  for (int i = 0; i < n; ++i) {
    const PlaylistItem &item = m_items.at(i);
    if (item.type == ItemType::Media) {
      if (item.status == PlaylistItemStatus::Finished ||
          item.status == PlaylistItemStatus::Mixing) {
        if (item.estimatedTime.isEmpty()) {
          assignEstimatedTime(i, accumulatedTime);
        }
      } else if (i == m_playingRow) {
        assignEstimatedTime(
            i, m_playingStartTime.isValid() ? m_playingStartTime : now);
        const qint64 effectiveDur =
            computeEffectiveDurationMs(item, nextGlobal.at(i));
        const qint64 playedMs =
            qMax<qint64>(0, item.positionMs - item.startPoint);
        const qint64 remainingMs = qMax<qint64>(0, effectiveDur - playedMs);
        accumulatedTime =
            now.addMSecs(static_cast<int>(remainingMs % 86400000));
      } else {
        assignEstimatedTime(i, accumulatedTime);
        const qint64 effectiveDur =
            computeEffectiveDurationMs(item, nextGlobal.at(i));
        accumulatedTime =
            accumulatedTime.addMSecs(static_cast<int>(effectiveDur % 86400000));
      }
    } else if (item.type == ItemType::Command) {
      if (item.status == PlaylistItemStatus::Finished) {
        if (item.estimatedTime.isEmpty()) {
          assignEstimatedTime(i, accumulatedTime);
        }
      } else {
        assignEstimatedTime(i, accumulatedTime);
      }
    }
  }

  if (firstChanged >= 0) {
    emit dataChanged(index(firstChanged, 0), index(lastChanged, 0),
                     {EstimatedTimeRole});
  }
}

QTime PlaylistListModel::currentClockTime() const {
  const QTime t = m_clockProvider ? m_clockProvider() : QTime::currentTime();
  if (!t.isValid()) {
    return QTime(0, 0, 0);
  }
  return QTime(t.hour(), t.minute(), t.second(), 0);
}

QString PlaylistListModel::resolveMediaPath(const QString &path) const {
  return m_durationProber ? m_durationProber->resolveMediaPath(path) : path;
}

void PlaylistListModel::cacheDuration(const QString &path, qint64 durationMs) {
  if (m_durationProber) {
    m_durationProber->cacheDuration(path, durationMs);
  }
}

void PlaylistListModel::setPlayingRow(int row, int mixingOutgoingRow) {
  if (row < 0 || row >= m_items.size() || !m_items.at(row).isEntry()) {
    return;
  }

  // Single-pass status + metadata recalculation avoids emitting StatusRole
  // twice.
  recalculateBlockMetadataInternal(row, mixingOutgoingRow);
}

void PlaylistListModel::stopPlayingRow(bool markAsFinished) {
  m_pendingOverlayUuid = QUuid();
  bool anyChanged = false;
  for (int i = 0; i < m_items.size(); ++i) {
    PlaylistItem &item = m_items[i];
    if (!item.isEntry()) {
      continue;
    }

    if (item.status == PlaylistItemStatus::Mixing) {
      item.playerId = -1;
      item.status = PlaylistItemStatus::Finished;
      const QModelIndex idx = index(i, 0);
      emit dataChanged(idx, idx, {StatusRole});
      anyChanged = true;
    } else if (item.status == PlaylistItemStatus::Playing ||
               i == m_playingRow) {
      item.playerId = -1;

      QList<int> changedRoles;
      const PlaylistItemStatus newStatus = markAsFinished
                                               ? PlaylistItemStatus::Finished
                                               : PlaylistItemStatus::Next;
      if (item.status != newStatus) {
        item.status = newStatus;
        changedRoles.append(StatusRole);
      }
      if (!markAsFinished && item.positionMs != 0) {
        item.positionMs = 0;
        changedRoles.append(PositionRole);
      }

      if (!changedRoles.isEmpty()) {
        const QModelIndex idx = index(i, 0);
        emit dataChanged(idx, idx, changedRoles);
        anyChanged = true;
      }
    }
  }

  if (anyChanged || m_playingRow >= 0) {
    recalculateBlockMetadata();
  }
}

void PlaylistListModel::finishThroughRow(int row) {
  if (row < 0 || row >= m_items.size()) {
    return;
  }

  m_pendingOverlayUuid = QUuid();
  for (int i = 0; i < m_items.size(); ++i) {
    PlaylistItem &item = m_items[i];
    if (!item.isEntry()) {
      continue;
    }

    if (i <= row) {
      item.playerId = -1;
      item.status = PlaylistItemStatus::Finished;
    } else if (item.status == PlaylistItemStatus::Playing ||
               item.status == PlaylistItemStatus::Mixing) {
      item.playerId = -1;
      item.status = PlaylistItemStatus::Finished;
    }
  }

  recalculateBlockMetadata();
}

void PlaylistListModel::markRowMixing(int row) {
  if (row < 0 || row >= m_items.size() ||
      m_items.at(row).type != ItemType::Media) {
    return;
  }

  if (m_items[row].status != PlaylistItemStatus::Mixing) {
    m_items[row].status = PlaylistItemStatus::Mixing;
    const QModelIndex idx = index(row, 0);
    emit dataChanged(idx, idx, {StatusRole});
  }
  recalculateBlockMetadata();
}

void PlaylistListModel::markRowFinished(int row) {
  if (row < 0 || row >= m_items.size() || !m_items.at(row).isEntry()) {
    return;
  }

  m_items[row].playerId = -1;
  if (m_items[row].uuid == m_pendingOverlayUuid) {
    m_pendingOverlayUuid = QUuid();
  }
  if (m_items[row].status != PlaylistItemStatus::Finished) {
    m_items[row].status = PlaylistItemStatus::Finished;
    const QModelIndex idx = index(row, 0);
    emit dataChanged(idx, idx, {StatusRole});
  }
  recalculateBlockMetadata();
}

void PlaylistListModel::setPendingOverlayUuid(const QUuid &uuid) {
  if (m_pendingOverlayUuid == uuid) {
    return;
  }
  m_pendingOverlayUuid = uuid;
  recalculateBlockMetadata();
}

void PlaylistListModel::setItemPosition(int row, qint64 positionMs) {
  if (row < 0 || row >= m_items.size() ||
      m_items.at(row).type != ItemType::Media) {
    return;
  }

  if (m_items.at(row).positionMs == positionMs) {
    return;
  }

  m_items[row].positionMs = positionMs;
  const QModelIndex idx = index(row, 0);
  emit dataChanged(idx, idx, {PositionRole});
}

void PlaylistListModel::setItemPlayerId(int row, int playerId) {
  if (row < 0 || row >= m_items.size()) {
    return;
  }
  m_items[row].playerId = playerId;
}

void PlaylistListModel::updateItemAudioMetadata(int row, qint64 durationMs,
                                                qint64 startPoint,
                                                qint64 endPoint,
                                                qint64 mixStart, qint64 mixEnd,
                                                qint64 fadeInEndPoint,
                                                qint64 fadeOutStartPoint) {
  if (row < 0 || row >= m_items.size() ||
      m_items.at(row).type != ItemType::Media) {
    return;
  }

  const PlaylistItem &item = m_items.at(row);
  updateItemMixMetadata(row, durationMs, startPoint, endPoint, mixStart, mixEnd,
                        fadeInEndPoint, fadeOutStartPoint, item.startVolume,
                        item.endVolume, item.volumeUpStartPoint,
                        item.volumeUpEndPoint, item.volumeDownStartPoint,
                        item.volumeDownEndPoint);
}

void PlaylistListModel::updateItemMixMetadata(
    int row, qint64 durationMs, qint64 startPoint, qint64 endPoint,
    qint64 mixStart, qint64 mixEnd, qint64 fadeInEndPoint,
    qint64 fadeOutStartPoint, float startVolume, float endVolume,
    qint64 volumeUpStartPoint, qint64 volumeUpEndPoint,
    qint64 volumeDownStartPoint, qint64 volumeDownEndPoint,
    bool markCustomMix) {
  if (row < 0 || row >= m_items.size() ||
      m_items.at(row).type != ItemType::Media) {
    return;
  }

  PlaylistItem &item = m_items[row];
  QList<int> changedRoles;
  bool affectsSchedule = false;

  if (markCustomMix) {
    if (!item.hasCustomMix) {
      item.hasCustomMix = true;
      changedRoles.append(HasCustomMixRole);
    }
    item.isLocallyModified = true;
    markBlockLocallyModified(row);
  }

  if (item.durationMs != durationMs) {
    item.durationMs = durationMs;
    changedRoles.append(DurationRole);
    affectsSchedule = true;
  }
  if (item.startPoint != startPoint) {
    item.startPoint = startPoint;
    changedRoles.append(StartPointRole);
    affectsSchedule = true;
  }
  if (item.endPoint != endPoint) {
    item.endPoint = endPoint;
    changedRoles.append(EndPointRole);
    affectsSchedule = true;
  }
  if (item.mixStart != mixStart) {
    item.mixStart = mixStart;
    changedRoles.append(MixStartRole);
    affectsSchedule = true;
  }
  if (item.mixEnd != mixEnd) {
    item.mixEnd = mixEnd;
    changedRoles.append(MixEndRole);
    affectsSchedule = true;
  }
  if (item.fadeInEndPoint != fadeInEndPoint) {
    item.fadeInEndPoint = fadeInEndPoint;
    changedRoles.append(FadeInEndPointRole);
  }
  if (item.fadeOutStartPoint != fadeOutStartPoint) {
    item.fadeOutStartPoint = fadeOutStartPoint;
    changedRoles.append(FadeOutStartPointRole);
  }
  if (std::abs(item.startVolume - startVolume) > 1e-4f) {
    item.startVolume = startVolume;
    changedRoles.append(StartVolumeRole);
  }
  if (std::abs(item.endVolume - endVolume) > 1e-4f) {
    item.endVolume = endVolume;
    changedRoles.append(EndVolumeRole);
  }
  if (item.volumeUpStartPoint != volumeUpStartPoint) {
    item.volumeUpStartPoint = volumeUpStartPoint;
    changedRoles.append(VolumeUpStartPointRole);
  }
  if (item.volumeUpEndPoint != volumeUpEndPoint) {
    item.volumeUpEndPoint = volumeUpEndPoint;
    changedRoles.append(VolumeUpEndPointRole);
  }
  if (item.volumeDownStartPoint != volumeDownStartPoint) {
    item.volumeDownStartPoint = volumeDownStartPoint;
    changedRoles.append(VolumeDownStartPointRole);
  }
  if (item.volumeDownEndPoint != volumeDownEndPoint) {
    item.volumeDownEndPoint = volumeDownEndPoint;
    changedRoles.append(VolumeDownEndPointRole);
  }

  if (changedRoles.isEmpty()) {
    return;
  }

  const QModelIndex idx = index(row, 0);
  emit dataChanged(idx, idx, changedRoles);

  if (affectsSchedule) {
    recalculateBlockMetadata();
  }

  const QUuid blkId = blockUuidForRow(row);
  if (!blkId.isNull()) {
    emitBlocksModified({blkId});
  }
}

bool PlaylistListModel::moveItem(int fromRow, int toRow) {
  if (fromRow < 0 || fromRow >= m_items.size() || toRow < 0 ||
      toRow >= m_items.size()) {
    return false;
  }
  if (fromRow == toRow)
    return false;

  if (!m_items.at(fromRow).isEntry()) {
    return false;
  }

  int lockedRow = lastLockedRow();
  if (lockedRow >= 0 && (fromRow <= lockedRow || toRow <= lockedRow)) {
    return false;
  }

  const int dropRow = (toRow > fromRow) ? (toRow + 1) : toRow;
  if (!isDropRowBetweenMarkers(dropRow)) {
    return false;
  }

  const QUuid fromBlockId = blockUuidForRow(fromRow);

  int destination = toRow > fromRow ? toRow + 1 : toRow;
  beginMoveRows(QModelIndex(), fromRow, fromRow, QModelIndex(), destination);
  m_items.move(fromRow, toRow);
  const int rangeStart = qMin(fromRow, toRow);
  const int rangeEnd = qMax(fromRow, toRow);
  for (int i = rangeStart; i <= rangeEnd; ++i) {
    m_uuidRowMap.insert(m_items.at(i).uuid, i);
  }
  m_items[toRow].isLocallyModified = true;
  endMoveRows();

  recalculateBlockMetadata();

  const QUuid toBlockId = blockUuidForRow(toRow);
  QVector<QUuid> affected;
  if (!toBlockId.isNull()) {
    markBlockLocallyModified(toRow);
    affected.append(toBlockId);
  }
  if (!fromBlockId.isNull() && fromBlockId != toBlockId) {
    const int fromMarkerRow = rowForUuid(fromBlockId);
    if (fromMarkerRow >= 0) {
      m_items[fromMarkerRow].isLocallyModified = true;
    } else if (m_prunedLeadingBlock.matches(fromBlockId)) {
      m_prunedLeadingBlock.header->isLocallyModified = true;
    }
    affected.append(fromBlockId);
  }
  if (!affected.isEmpty()) {
    emitBlocksModified(affected);
  }
  return true;
}

void PlaylistListModel::recalculateBlockMetadata() {
  recalculateBlockMetadataInternal(-2, -1, true);
}

void PlaylistListModel::recalculateBlockMetadataInternal(
    int overridePlayingRow, int mixingOutgoingRow, bool emitDataChanged) {
  if (m_items.isEmpty()) {
    m_playingRow = -1;
    m_lastLockedRow = -1;
    return;
  }

  // Snapshot derived fields without QString copies when dataChanged is enabled.
  struct Derived {
    qint64 estimatedTimeMs;
    qint64 totalDurationMs;
    int itemsCount;
    PlaylistItemStatus status;
    BlockType blockType;
    bool hasMarkerText;
  };
  QVector<Derived> before;
  if (emitDataChanged) {
    before.reserve(m_items.size());
    for (const PlaylistItem &it : std::as_const(m_items)) {
      before.append({it.estimatedTimeMs, it.totalDurationMs, it.itemsCount,
                     it.status, it.blockType, !it.markerText.isEmpty()});
    }
  }

  if (overridePlayingRow >= 0 && overridePlayingRow < m_items.size()) {
    m_playingRow = overridePlayingRow;
    for (int i = 0; i < m_items.size(); ++i) {
      if (i != overridePlayingRow && i != mixingOutgoingRow &&
          m_items.at(i).status == PlaylistItemStatus::Playing) {
        m_items[i].playerId = -1;
      }
    }
  } else {
    m_playingRow = -1;
    for (int i = 0; i < m_items.size(); ++i) {
      const PlaylistItem &it = m_items.at(i);
      if (it.isEntry() && it.status == PlaylistItemStatus::Playing) {
        m_playingRow = i;
        break;
      }
    }
  }

  const int playingRow = m_playingRow;
  m_lastLockedRow = playingRow;
  bool foundNext = false;

  for (int i = 0; i < m_items.size(); ++i) {
    PlaylistItem &item = m_items[i];
    if (!item.isEntry())
      continue;

    if (playingRow >= 0) {
      if (i < playingRow) {
        if (i == mixingOutgoingRow ||
            item.status == PlaylistItemStatus::Mixing) {
          item.status = PlaylistItemStatus::Mixing;
        } else if (!m_pendingOverlayUuid.isNull() &&
                   item.uuid == m_pendingOverlayUuid) {
          item.status = PlaylistItemStatus::Default;
        } else {
          item.status = PlaylistItemStatus::Finished;
        }
      } else if (i == playingRow) {
        item.status = PlaylistItemStatus::Playing;
      } else if (!foundNext) {
        item.status = PlaylistItemStatus::Next;
        foundNext = true;
      } else {
        item.status = PlaylistItemStatus::Default;
      }
    } else {
      if (item.status == PlaylistItemStatus::Finished ||
          item.status == PlaylistItemStatus::Mixing) {
        m_lastLockedRow = qMax(m_lastLockedRow, i);
        continue;
      }
      if (!foundNext) {
        item.status = PlaylistItemStatus::Next;
        foundNext = true;
      } else {
        item.status = PlaylistItemStatus::Default;
      }
    }

    if (item.status == PlaylistItemStatus::Playing ||
        item.status == PlaylistItemStatus::Mixing ||
        item.status == PlaylistItemStatus::Finished) {
      m_lastLockedRow = qMax(m_lastLockedRow, i);
    }
  }

  const QTime now = currentClockTime();
  if (m_playingRow >= 0 && m_playingRow < m_items.size()) {
    const QUuid activeUuid = m_items.at(m_playingRow).uuid;
    if (activeUuid != m_playingStartUuid || !m_playingStartTime.isValid()) {
      m_playingStartUuid = activeUuid;
      m_playingStartTime = now;
    }
  } else {
    m_playingStartUuid = QUuid();
    m_playingStartTime = QTime();
  }

  auto assignEstimatedTime = [](PlaylistItem &target, const QTime &t) {
    const qint64 secMs =
        static_cast<qint64>(t.msecsSinceStartOfDay() / 1000) * 1000;
    if (target.estimatedTimeMs != secMs || target.estimatedTime.isEmpty()) {
      target.estimatedTimeMs = secMs;
      target.estimatedTime = QString::asprintf("%02d:%02d:%02d", t.hour(),
                                               t.minute(), t.second());
    }
  };

  QTime accumulatedTime = now;
  BlockType activeBlockType = BlockType::Commercial;
  if (!m_items.isEmpty() && m_items.first().type != ItemType::BlockMarker &&
      m_items.first().type != ItemType::StartMarker) {
    bool resolvedInitialType = false;
    for (int i = 0; i < m_items.size(); ++i) {
      const PlaylistItem &it = m_items.at(i);
      if (it.type == ItemType::BlockMarker ||
          it.type == ItemType::StartMarker) {
        break;
      }
      if (it.type == ItemType::EndMarker) {
        activeBlockType = it.blockType;
        resolvedInitialType = true;
        break;
      }
    }
    if (!resolvedInitialType) {
      activeBlockType = m_items.first().blockType;
    }
  }

  const int n = m_items.size();
  QVector<const PlaylistItem *> nextInBlock(n, nullptr);
  QVector<const PlaylistItem *> nextGlobal(n, nullptr);
  const PlaylistItem *curNextGlobal = nullptr;
  const PlaylistItem *curNextInBlock = nullptr;
  for (int i = n - 1; i >= 0; --i) {
    nextGlobal[i] = curNextGlobal;
    nextInBlock[i] = curNextInBlock;
    const PlaylistItem &it = m_items.at(i);
    if (it.type == ItemType::BlockMarker) {
      curNextInBlock = nullptr;
    } else if (it.isEntry()) {
      curNextGlobal = &it;
      curNextInBlock = &it;
    }
  }

  int commercialCount = 0;
  qint64 commercialDurationMs = 0;

  int musicCount = 0;
  qint64 musicDurationMs = 0;

  int currentBlockMarkerIdx = -1;
  qint64 currentBlockDurationMs = 0;

  for (int i = 0; i < m_items.size(); ++i) {
    PlaylistItem &item = m_items[i];

    if (item.type == ItemType::BlockMarker) {
      if (currentBlockMarkerIdx >= 0) {
        m_items[currentBlockMarkerIdx].totalDurationMs = currentBlockDurationMs;
      }
      currentBlockMarkerIdx = i;
      currentBlockDurationMs = 0;

      if (!item.blockStartTime.isValid()) {
        item.blockStartTime =
            QTime::fromString(item.title.trimmed(), QStringLiteral("hh:mm"));
      }
      commercialCount = 0;
      commercialDurationMs = 0;
      musicCount = 0;
      musicDurationMs = 0;
    } else if (item.type == ItemType::StartMarker) {
      activeBlockType = item.blockType;
      if (item.blockType == BlockType::Commercial) {
        if (item.markerText.isEmpty()) {
          item.markerText = QStringLiteral("BLOCO COMERCIAL");
        }
        commercialCount = 0;
        commercialDurationMs = 0;
      } else {
        item.markerText.clear();
        musicCount = 0;
        musicDurationMs = 0;
      }
    } else if (item.type == ItemType::Media) {
      item.blockType = activeBlockType;

      const qint64 effectiveDuration =
          computeEffectiveDurationMs(item, nextInBlock.at(i));

      currentBlockDurationMs += effectiveDuration;

      if (activeBlockType == BlockType::Commercial) {
        commercialCount++;
        commercialDurationMs += effectiveDuration;
      } else {
        musicCount++;
        musicDurationMs += effectiveDuration;
      }

      const qint64 effectiveDurationForSchedule =
          (nextGlobal.at(i) == nextInBlock.at(i))
              ? effectiveDuration
              : computeEffectiveDurationMs(item, nextGlobal.at(i));

      if (item.status == PlaylistItemStatus::Finished ||
          item.status == PlaylistItemStatus::Mixing) {
        if (item.estimatedTime.isEmpty()) {
          assignEstimatedTime(item, accumulatedTime);
        }
      } else if (i == m_playingRow) {
        assignEstimatedTime(
            item, m_playingStartTime.isValid() ? m_playingStartTime : now);
        const qint64 playedMs =
            qMax<qint64>(0, item.positionMs - item.startPoint);
        const qint64 remainingMs =
            qMax<qint64>(0, effectiveDurationForSchedule - playedMs);
        accumulatedTime =
            now.addMSecs(static_cast<int>(remainingMs % 86400000));
      } else {
        assignEstimatedTime(item, accumulatedTime);
        accumulatedTime = accumulatedTime.addMSecs(
            static_cast<int>(effectiveDurationForSchedule % 86400000));
      }
    } else if (item.type == ItemType::Command) {
      item.blockType = activeBlockType;
      if (item.status == PlaylistItemStatus::Finished) {
        if (item.estimatedTime.isEmpty()) {
          assignEstimatedTime(item, accumulatedTime);
        }
      } else {
        assignEstimatedTime(item, accumulatedTime);
      }
      if (activeBlockType == BlockType::Commercial) {
        commercialCount++;
      } else {
        musicCount++;
      }
    } else if (item.type == ItemType::EndMarker) {
      if (item.blockType == BlockType::Commercial) {
        if (item.markerText.isEmpty()) {
          item.markerText = QStringLiteral("BLOCO COMERCIAL");
        }
        item.itemsCount = commercialCount;
        item.totalDurationMs = commercialDurationMs;
      } else {
        item.markerText.clear();
        item.itemsCount = musicCount;
        item.totalDurationMs = musicDurationMs;
      }
    }
  }

  if (currentBlockMarkerIdx >= 0) {
    m_items[currentBlockMarkerIdx].totalDurationMs = currentBlockDurationMs;
  }

  if (!emitDataChanged) {
    return;
  }

  // Coalesce changed rows into contiguous dataChanged ranges with exact roles.
  int runStart = -1;
  bool runStatus = false;
  bool runBlockType = false;
  bool runTotalDur = false;
  bool runItemsCount = false;
  bool runEstTime = false;
  bool runMarkerText = false;

  for (int i = 0; i <= m_items.size(); ++i) {
    bool changed = false;
    bool statusCh = false;
    bool blockTypeCh = false;
    bool totalDurCh = false;
    bool itemsCountCh = false;
    bool estTimeCh = false;
    bool markerTextCh = false;

    if (i < m_items.size()) {
      const PlaylistItem &it = m_items.at(i);
      const Derived &b = before.at(i);
      statusCh = (it.status != b.status);
      blockTypeCh = (it.blockType != b.blockType);
      totalDurCh = (it.totalDurationMs != b.totalDurationMs);
      itemsCountCh = (it.itemsCount != b.itemsCount);
      estTimeCh = (it.estimatedTimeMs != b.estimatedTimeMs);
      markerTextCh = ((!it.markerText.isEmpty()) != b.hasMarkerText);
      changed = statusCh || blockTypeCh || totalDurCh || itemsCountCh ||
                estTimeCh || markerTextCh;
    }

    if (changed) {
      if (runStart < 0) {
        runStart = i;
      }
      runStatus |= statusCh;
      runBlockType |= blockTypeCh;
      runTotalDur |= totalDurCh;
      runItemsCount |= itemsCountCh;
      runEstTime |= estTimeCh;
      runMarkerText |= markerTextCh;
    } else if (runStart >= 0) {
      QList<int> roles;
      roles.reserve(6);
      if (runStatus)
        roles.append(StatusRole);
      if (runBlockType)
        roles.append(BlockTypeRole);
      if (runTotalDur)
        roles.append(TotalDurationRole);
      if (runItemsCount)
        roles.append(ItemsCountRole);
      if (runEstTime)
        roles.append(EstimatedTimeRole);
      if (runMarkerText)
        roles.append(MarkerTextRole);

      emit dataChanged(index(runStart, 0), index(i - 1, 0), roles);
      runStart = -1;
      runStatus = runBlockType = runTotalDur = runItemsCount = runEstTime =
          runMarkerText = false;
    }
  }
}

void PlaylistListModel::rebuildUuidMap() {
  m_uuidRowMap.clear();
  m_uuidRowMap.reserve(m_items.size());
  for (int i = 0; i < m_items.size(); ++i) {
    m_uuidRowMap.insert(m_items.at(i).uuid, i);
  }
}

void PlaylistListModel::updateUuidMapFrom(int startRow) {
  for (int i = qMax(0, startRow); i < m_items.size(); ++i) {
    m_uuidRowMap.insert(m_items.at(i).uuid, i);
  }
}

void PlaylistListModel::enqueueDurationProbe(const QUuid &uuid) {
  if (!m_durationProber) {
    return;
  }
  const int row = rowForUuid(uuid);
  const PlaylistItem *item = itemAt(row);
  if (!item || item->type != ItemType::Media || item->durationMs > 0 ||
      item->path.isEmpty()) {
    return;
  }
  m_durationProber->enqueue(uuid, item->path);
}

void PlaylistListModel::applyProbedDuration(const QUuid &uuid,
                                            qint64 durationMs,
                                            const QString &resolvedPath) {
  const int row = rowForUuid(uuid);
  const PlaylistItem *item = itemAt(row);
  if (item && item->type == ItemType::Media && item->durationMs <= 0 &&
      durationMs > 0) {
    if (!item->path.isEmpty()) {
      cacheDuration(item->path, durationMs);
    }
    if (!resolvedPath.isEmpty() && resolvedPath != item->path) {
      cacheDuration(resolvedPath, durationMs);
    }
    const qint64 endPt = (item->endPoint > 0 && item->endPoint <= durationMs)
                             ? item->endPoint
                             : durationMs;
    const qint64 startPt = qBound<qint64>(0, item->startPoint, endPt);
    const qint64 mixSt = qBound<qint64>(startPt, item->mixStart, endPt);
    const qint64 mixEd =
        (item->mixEnd > startPt && item->mixEnd <= endPt) ? item->mixEnd
                                                          : endPt;
    const qint64 fadeInEnd =
        qBound<qint64>(startPt, item->fadeInEndPoint, endPt);
    const qint64 fadeOutStart =
        (item->fadeOutStartPoint > 0)
            ? qBound<qint64>(startPt, item->fadeOutStartPoint, endPt)
            : endPt;

    updateItemAudioMetadata(row, durationMs, startPt, endPt, mixSt, mixEd,
                            fadeInEnd, fadeOutStart);
    emit itemDurationLoaded(row, uuid, durationMs);
  }
}

QUuid PlaylistListModel::blockUuidForRow(int row) const {
  const int markerRow = blockMarkerRowForRow(row);
  if (markerRow >= 0 && markerRow < m_items.size()) {
    return m_items.at(markerRow).uuid;
  }
  if (row >= 0 && row < m_items.size() && m_prunedLeadingBlock.isActive()) {
    return m_prunedLeadingBlock.header->id;
  }
  return QUuid();
}

void PlaylistListModel::markBlockLocallyModified(int row) {
  const int markerRow = blockMarkerRowForRow(row);
  if (markerRow >= 0 && markerRow < m_items.size()) {
    m_items[markerRow].isLocallyModified = true;
    return;
  }
  if (row >= 0 && row < m_items.size() && m_prunedLeadingBlock.isActive()) {
    m_prunedLeadingBlock.header->isLocallyModified = true;
  }
}

void PlaylistListModel::emitBlocksModified(const QVector<QUuid> &blockIds) {
  if (m_suppressBlockModifiedSignals || blockIds.isEmpty()) {
    return;
  }
  emit blocksModified(blockIds);
}

void PlaylistListModel::appendScheduleBlockInternal(
    const ScheduleBlock &block, QVector<QUuid> &mediaToProbe) {
  const QUuid blockId = block.id.isNull() ? QUuid::createUuid() : block.id;

  PlaylistItem marker;
  marker.uuid = blockId;
  marker.type = ItemType::BlockMarker;
  marker.blockType = BlockType::Commercial;
  marker.mediaType = MediaType::Other;
  marker.title = block.time;
  marker.blockTitle = block.title;
  marker.blockDate = block.date;
  marker.blockStartTime =
      QTime::fromString(block.time.trimmed(), QStringLiteral("hh:mm"));
  marker.origin = block.origin;
  marker.serverId = block.serverBlockId;
  marker.isLocallyModified = block.isLocallyModified;
  m_items.append(std::move(marker));

  auto appendSection = [&](BlockType sectionType,
                           const QVector<BlockInsertionRecord> &records) {
    PlaylistItem startMarker;
    startMarker.uuid = QUuid::createUuid();
    startMarker.type = ItemType::StartMarker;
    startMarker.blockType = sectionType;
    startMarker.mediaType = MediaType::Other;
    if (sectionType == BlockType::Commercial) {
      startMarker.markerText = QStringLiteral("BLOCO COMERCIAL");
    }
    m_items.append(std::move(startMarker));

    for (const BlockInsertionRecord &rec : records) {
      if (rec.isRemoved) {
        continue;
      }
      PlaylistItem entry = rec.toPlaylistItem(block.date);
      if (entry.type == ItemType::Media && entry.durationMs <= 0 &&
          !entry.path.isEmpty()) {
        mediaToProbe.append(entry.uuid);
      }
      m_items.append(std::move(entry));
    }

    PlaylistItem endMarker;
    endMarker.uuid = QUuid::createUuid();
    endMarker.type = ItemType::EndMarker;
    endMarker.blockType = sectionType;
    endMarker.mediaType = MediaType::Other;
    if (sectionType == BlockType::Commercial) {
      endMarker.markerText = QStringLiteral("BLOCO COMERCIAL");
    }
    m_items.append(std::move(endMarker));
  };

  appendSection(BlockType::Commercial, block.commercialItems);
  appendSection(BlockType::Music, block.musicItems);
}

void PlaylistListModel::loadBlocks(const QVector<ScheduleBlock> &blocks) {
  m_suppressBlockModifiedSignals = true;
  cancelDurationProbes();

  int totalRows = 0;
  for (const ScheduleBlock &block : blocks) {
    totalRows += 5;
    for (const BlockInsertionRecord &rec : block.commercialItems) {
      if (!rec.isRemoved) {
        ++totalRows;
      }
    }
    for (const BlockInsertionRecord &rec : block.musicItems) {
      if (!rec.isRemoved) {
        ++totalRows;
      }
    }
  }

  QVector<QUuid> mediaToProbe;
  beginResetModel();
  m_items.clear();
  m_items.reserve(totalRows);
  m_uuidRowMap.clear();
  m_prunedLeadingBlock.clear();
  m_playingRow = -1;
  m_lastLockedRow = -1;
  m_pendingOverlayUuid = QUuid();
  m_playingStartTime = QTime();
  m_playingStartUuid = QUuid();

  for (const ScheduleBlock &block : blocks) {
    appendScheduleBlockInternal(block, mediaToProbe);
  }
  rebuildUuidMap();
  recalculateBlockMetadataInternal(-2, -1, false);
  endResetModel();

  m_suppressBlockModifiedSignals = false;

  for (const QUuid &uuid : std::as_const(mediaToProbe)) {
    enqueueDurationProbe(uuid);
  }
}

void PlaylistListModel::appendBlocks(const QVector<ScheduleBlock> &blocks) {
  if (blocks.isEmpty()) {
    return;
  }

  m_suppressBlockModifiedSignals = true;
  QVector<QUuid> mediaToProbe;
  const int startRow = m_items.size();

  int totalNewRows = 0;
  for (const ScheduleBlock &block : blocks) {
    totalNewRows += 5; // BlockMarker + 2*StartMarker + 2*EndMarker
    for (const BlockInsertionRecord &rec : block.commercialItems) {
      if (!rec.isRemoved) {
        ++totalNewRows;
      }
    }
    for (const BlockInsertionRecord &rec : block.musicItems) {
      if (!rec.isRemoved) {
        ++totalNewRows;
      }
    }
  }

  m_items.reserve(startRow + totalNewRows);
  beginInsertRows(QModelIndex(), startRow, startRow + totalNewRows - 1);
  for (const ScheduleBlock &block : blocks) {
    appendScheduleBlockInternal(block, mediaToProbe);
  }
  updateUuidMapFrom(startRow);
  recalculateBlockMetadataInternal(-2, -1, false);
  endInsertRows();

  m_suppressBlockModifiedSignals = false;

  for (const QUuid &uuid : std::as_const(mediaToProbe)) {
    enqueueDurationProbe(uuid);
  }
}

ScheduleBlock PlaylistListModel::extractBlockWithHeader(
    const ScheduleBlock &header, int firstRowAfterHeader,
    bool isHeadless) const {
  ScheduleBlock block = header;
  block.commercialItems.clear();
  block.musicItems.clear();

  int commPos = 0;
  int musicPos = 0;

  if (m_prunedLeadingBlock.matches(block.id)) {
    block.commercialItems.reserve(m_prunedLeadingBlock.commercialItems.size());
    for (BlockInsertionRecord rec : m_prunedLeadingBlock.commercialItems) {
      rec.section = BlockType::Commercial;
      rec.position = commPos++;
      block.commercialItems.append(std::move(rec));
    }

    block.musicItems.reserve(m_prunedLeadingBlock.musicItems.size());
    for (BlockInsertionRecord rec : m_prunedLeadingBlock.musicItems) {
      rec.section = BlockType::Music;
      rec.position = musicPos++;
      block.musicItems.append(std::move(rec));
    }
  }

  BlockType activeSection = BlockType::Commercial;
  for (int i = firstRowAfterHeader; i < m_items.size(); ++i) {
    const PlaylistItem &it = m_items.at(i);
    if (it.type == ItemType::BlockMarker) {
      break;
    }
    if (it.type == ItemType::StartMarker) {
      activeSection = it.blockType;
      continue;
    }
    if (it.type == ItemType::EndMarker) {
      continue;
    }
    if (it.isEntry()) {
      const BlockType sec = isHeadless ? it.blockType : activeSection;
      if (sec == BlockType::Commercial) {
        block.commercialItems.append(BlockInsertionRecord::fromPlaylistItem(
            it, BlockType::Commercial, commPos++));
      } else {
        block.musicItems.append(
            BlockInsertionRecord::fromPlaylistItem(it, BlockType::Music, musicPos++));
      }
    }
  }

  return block;
}

std::optional<ScheduleBlock>
PlaylistListModel::extractBlockAtMarkerRow(int blockMarkerRow) const {
  if (blockMarkerRow < 0 || blockMarkerRow >= m_items.size()) {
    return std::nullopt;
  }
  const PlaylistItem &marker = m_items.at(blockMarkerRow);
  if (marker.type != ItemType::BlockMarker) {
    return std::nullopt;
  }

  ScheduleBlock header;
  header.id = marker.uuid;
  header.date = marker.blockDate;
  header.time = marker.title;
  header.title = marker.blockTitle;
  header.origin = marker.origin;
  header.serverBlockId = marker.serverId;
  header.isLocallyModified = marker.isLocallyModified;

  return extractBlockWithHeader(header, blockMarkerRow + 1, false);
}

std::optional<ScheduleBlock>
PlaylistListModel::extractBlockById(const QUuid &blockId) const {
  if (blockId.isNull()) {
    return std::nullopt;
  }

  const int markerRow = rowForUuid(blockId);
  if (markerRow >= 0) {
    return extractBlockAtMarkerRow(markerRow);
  }

  if (!m_prunedLeadingBlock.matches(blockId)) {
    return std::nullopt;
  }

  return extractBlockWithHeader(*m_prunedLeadingBlock.header, 0, true);
}

QVector<ScheduleBlock> PlaylistListModel::extractAllBlocks() const {
  QVector<ScheduleBlock> result;
  if (m_prunedLeadingBlock.isActive() && !m_items.isEmpty() &&
      m_items.first().type != ItemType::BlockMarker) {
    result.append(extractBlockWithHeader(*m_prunedLeadingBlock.header, 0, true));
  }
  for (int i = 0; i < m_items.size(); ++i) {
    if (m_items.at(i).type == ItemType::BlockMarker) {
      if (auto blk = extractBlockAtMarkerRow(i)) {
        result.append(std::move(*blk));
      }
    }
  }
  return result;
}

int PlaylistListModel::blockCountFromMarkerRow(int blockMarkerRow) const {
  if (blockMarkerRow < 0 || blockMarkerRow >= m_items.size() ||
      m_items.at(blockMarkerRow).type != ItemType::BlockMarker) {
    return 0;
  }
  int count = 0;
  for (int i = blockMarkerRow; i < m_items.size(); ++i) {
    if (m_items.at(i).type == ItemType::BlockMarker) {
      ++count;
    }
  }
  return count;
}

int PlaylistListModel::blockCountFromRow(int row) const {
  if (row < 0 || row >= m_items.size()) {
    return 0;
  }
  const int bmRow = blockMarkerRowForRow(row);
  if (bmRow >= 0) {
    return blockCountFromMarkerRow(bmRow);
  }
  int count = 1; // headless leading block
  for (int i = 0; i < m_items.size(); ++i) {
    if (m_items.at(i).type == ItemType::BlockMarker) {
      ++count;
    }
  }
  return count;
}

int PlaylistListModel::blockIndexForMarkerRow(int blockMarkerRow) const {
  if (blockMarkerRow < 0 || blockMarkerRow >= m_items.size() ||
      m_items.at(blockMarkerRow).type != ItemType::BlockMarker) {
    return -1;
  }
  int idx = 0;
  for (int i = 0; i < blockMarkerRow; ++i) {
    if (m_items.at(i).type == ItemType::BlockMarker) {
      ++idx;
    }
  }
  return idx;
}

std::optional<ScheduleBlock>
PlaylistListModel::blockHeaderForRow(int row) const {
  if (row < 0 || row >= m_items.size()) {
    return std::nullopt;
  }
  const int bmRow = blockMarkerRowForRow(row);
  if (bmRow >= 0) {
    const PlaylistItem &marker = m_items.at(bmRow);
    ScheduleBlock block;
    block.id = marker.uuid;
    block.date = marker.blockDate;
    block.time = marker.title;
    block.title = marker.blockTitle;
    block.origin = marker.origin;
    block.serverBlockId = marker.serverId;
    block.isLocallyModified = marker.isLocallyModified;
    return block;
  }
  if (m_prunedLeadingBlock.isActive()) {
    return m_prunedLeadingBlock.header;
  }
  return std::nullopt;
}

std::optional<ScheduleBlock> PlaylistListModel::lastBlockHeader() const {
  for (int i = m_items.size() - 1; i >= 0; --i) {
    const PlaylistItem &marker = m_items.at(i);
    if (marker.type == ItemType::BlockMarker) {
      ScheduleBlock block;
      block.id = marker.uuid;
      block.date = marker.blockDate;
      block.time = marker.title;
      block.title = marker.blockTitle;
      block.origin = marker.origin;
      block.serverBlockId = marker.serverId;
      block.isLocallyModified = marker.isLocallyModified;
      return block;
    }
  }
  if (m_prunedLeadingBlock.isActive()) {
    return m_prunedLeadingBlock.header;
  }
  return std::nullopt;
}

QSet<int> PlaylistListModel::activeBlockYears() const {
  QSet<int> years;
  if (m_prunedLeadingBlock.isActive() &&
      m_prunedLeadingBlock.header->date.isValid()) {
    years.insert(m_prunedLeadingBlock.header->date.year());
  }
  for (const PlaylistItem &it : m_items) {
    if (it.type == ItemType::BlockMarker && it.blockDate.isValid()) {
      years.insert(it.blockDate.year());
    }
  }
  return years;
}

int PlaylistListModel::pruneFinishedHistory(int maxFinishedEntries) {
  maxFinishedEntries = qMax(0, maxFinishedEntries);
  if (m_items.isEmpty()) {
    return 0;
  }

  int boundaryRow = m_items.size();
  for (int i = 0; i < m_items.size(); ++i) {
    const PlaylistItem &it = m_items.at(i);
    if (!it.isEntry()) {
      continue;
    }
    const bool isPendingOverlay =
        (!m_pendingOverlayUuid.isNull() && it.uuid == m_pendingOverlayUuid);
    if (it.status != PlaylistItemStatus::Finished || isPendingOverlay) {
      boundaryRow = i;
      break;
    }
  }

  QVector<int> finishedRows;
  finishedRows.reserve(boundaryRow);
  for (int i = 0; i < boundaryRow; ++i) {
    const PlaylistItem &it = m_items.at(i);
    if (it.isEntry() && it.status == PlaylistItemStatus::Finished) {
      finishedRows.append(i);
    }
  }

  // Phase 1 (read-only): determine the entire contiguous removable prefix [0..removeEnd]
  int cursor = 0;
  if (finishedRows.size() > maxFinishedEntries) {
    const int excess = finishedRows.size() - maxFinishedEntries;
    const int lastRemoveRow =
        qBound(0, finishedRows.at(excess - 1), m_items.size() - 1);
    cursor = lastRemoveRow + 1;
  }

  // Strip orphan markers immediately following removed entries
  while (cursor < m_items.size()) {
    const PlaylistItem &cur = m_items.at(cursor);
    if (cur.type == ItemType::EndMarker) {
      ++cursor;
    } else if (cur.type == ItemType::StartMarker) {
      if (cursor + 1 < m_items.size() &&
          m_items.at(cursor + 1).type == ItemType::EndMarker) {
        cursor += 2;
      } else if (cur.blockType == BlockType::Music) {
        ++cursor;
      } else {
        break;
      }
    } else {
      break;
    }
  }

  // Strip completely empty leading blocks once playback activity has moved past them
  while (cursor < m_items.size() &&
         m_items.at(cursor).type == ItemType::BlockMarker) {
    int blockEnd = m_items.size() - 1;
    bool hasEntries = false;
    for (int i = cursor + 1; i < m_items.size(); ++i) {
      if (m_items.at(i).type == ItemType::BlockMarker) {
        blockEnd = i - 1;
        break;
      }
      if (m_items.at(i).isEntry()) {
        hasEntries = true;
        break;
      }
    }

    if (hasEntries || blockEnd + 1 >= m_items.size()) {
      break;
    }

    bool hasActivityAfter = false;
    for (int i = blockEnd + 1; i < m_items.size(); ++i) {
      const PlaylistItem &it = m_items.at(i);
      if (it.isEntry() && (it.status == PlaylistItemStatus::Playing ||
                           it.status == PlaylistItemStatus::Mixing ||
                           it.status == PlaylistItemStatus::Finished)) {
        hasActivityAfter = true;
        break;
      }
    }

    if (!hasActivityAfter) {
      break;
    }
    cursor = blockEnd + 1;
  }

  const int removeEnd = cursor - 1;
  if (removeEnd < 0) {
    return 0;
  }

  // Phase 2: capture pruned leading block history and cancel probes for removed rows
  QSet<QUuid> removedEntryUuids;
  for (int i = 0; i <= removeEnd; ++i) {
    const PlaylistItem &item = m_items.at(i);
    if (item.type == ItemType::BlockMarker) {
      ScheduleBlock nextHeader;
      nextHeader.id = item.uuid;
      nextHeader.date = item.blockDate;
      nextHeader.time = item.title;
      nextHeader.title = item.blockTitle;
      nextHeader.origin = item.origin;
      nextHeader.serverBlockId = item.serverId;
      nextHeader.isLocallyModified = item.isLocallyModified;
      m_prunedLeadingBlock.resetToBlock(nextHeader);
    } else if (item.isEntry()) {
      if (m_prunedLeadingBlock.isActive()) {
        BlockInsertionRecord rec =
            BlockInsertionRecord::fromPlaylistItem(item, item.blockType, 0);
        if (item.blockType == BlockType::Commercial) {
          m_prunedLeadingBlock.commercialItems.append(std::move(rec));
        } else {
          m_prunedLeadingBlock.musicItems.append(std::move(rec));
        }
      }
      removedEntryUuids.insert(item.uuid);
    }
  }

  if (removeEnd + 1 >= m_items.size() ||
      m_items.at(removeEnd + 1).type == ItemType::BlockMarker) {
    m_prunedLeadingBlock.clear();
  }

  if (m_durationProber && !removedEntryUuids.isEmpty()) {
    m_durationProber->cancelItems(removedEntryUuids);
  }

  // Phase 3: single atomic removal keeping UUID map and playing/locked row consistent
  // before endRemoveRows() notifies views and PlaylistManager.
  const bool prevSuppress = m_suppressBlockModifiedSignals;
  m_suppressBlockModifiedSignals = true;

  beginRemoveRows(QModelIndex(), 0, removeEnd);
  m_items.remove(0, removeEnd + 1);
  rebuildUuidMap();
  recalculateBlockMetadataInternal(-2, -1, false);
  endRemoveRows();

  if (!m_items.isEmpty()) {
    int leadingEnd = m_items.size() - 1;
    for (int i = 0; i < m_items.size(); ++i) {
      if (m_items.at(i).type == ItemType::BlockMarker) {
        leadingEnd = i - 1;
        break;
      }
    }
    if (leadingEnd >= 0) {
      emit dataChanged(index(0, 0), index(leadingEnd, 0),
                       {ItemsCountRole, TotalDurationRole, EstimatedTimeRole});
    }
  }

  m_suppressBlockModifiedSignals = prevSuppress;
  return removeEnd + 1;
}