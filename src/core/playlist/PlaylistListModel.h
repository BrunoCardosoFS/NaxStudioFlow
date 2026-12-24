#ifndef PLAYLISTLISTMODEL_H
#define PLAYLISTLISTMODEL_H

#include <QAbstractListModel>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTime>
#include <QUuid>
#include <QVector>

#include <functional>
#include <optional>

#include "core/models.h"
#include "core/playlist/MediaDurationProber.h"
#include "core/storage/BlockModels.h"

class PlaylistListModel : public QAbstractListModel {
  Q_OBJECT
public:
  using DurationResolver = MediaDurationProber::DurationResolver;
  using MediaPathResolverFn = MediaDurationProber::MediaPathResolverFn;
  using ClockProvider = std::function<QTime()>;

  explicit PlaylistListModel(QObject *parent = nullptr);
  ~PlaylistListModel() override;

  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &index,
                int role = Qt::DisplayRole) const override;
  Qt::ItemFlags flags(const QModelIndex &index) const override;
  Qt::DropActions supportedDropActions() const override;
  Qt::DropActions supportedDragActions() const override;

  const QVector<PlaylistItem> &items() const { return m_items; }
  const PlaylistItem *itemAt(int row) const;

  int rowForUuid(const QUuid &uuid) const;
  int findNextMediaRow(int afterRow) const;
  int findNextEntryRow(int afterRow) const;
  int findNextPlayableRow() const;
  int blockMarkerRowForRow(int row) const;

  int currentPlayingRow() const;
  int lastLockedRow() const;
  bool isDropRowBetweenMarkers(int row) const;
  bool canRemoveRow(int row) const;

  void addItem(const PlaylistItem &item);
  void insertItem(int row, const PlaylistItem &item);
  bool insertCatalogItem(int row, const QString &title, const QString &path,
                         MediaType mediaType, qint64 durationMs = 0);
  bool insertCommandItem(int row, const QString &title, CommandType commandType,
                         const QString &commandId = QString());
  bool removeItem(int row);
  void clear();
  void cancelDurationProbes();

  void setDurationResolver(DurationResolver resolver);
  void setMediaPathResolver(MediaPathResolverFn resolver);
  void setClockProvider(ClockProvider provider);
  void refreshEstimatedTimes();
  void cacheDuration(const QString &path, qint64 durationMs);

  void setPlayingRow(int row, int mixingOutgoingRow = -1);
  void stopPlayingRow(bool markAsFinished);
  void finishThroughRow(int row);
  void markRowMixing(int row);
  void markRowFinished(int row);
  void setPendingOverlayUuid(const QUuid &uuid);
  void setItemPosition(int row, qint64 positionMs);
  void setItemPlayerId(int row, int playerId);
  void updateItemAudioMetadata(int row, qint64 durationMs, qint64 startPoint,
                               qint64 endPoint, qint64 mixStart, qint64 mixEnd,
                               qint64 fadeInEndPoint, qint64 fadeOutStartPoint);
  void updateItemMixMetadata(int row, qint64 durationMs, qint64 startPoint,
                             qint64 endPoint, qint64 mixStart, qint64 mixEnd,
                             qint64 fadeInEndPoint, qint64 fadeOutStartPoint,
                             float startVolume, float endVolume,
                             qint64 volumeUpStartPoint, qint64 volumeUpEndPoint,
                             qint64 volumeDownStartPoint,
                             qint64 volumeDownEndPoint,
                             bool markCustomMix = false);

  bool moveItem(int fromRow, int toRow);
  void recalculateBlockMetadata();

  int blockCountFromMarkerRow(int blockMarkerRow) const;
  int blockCountFromRow(int row) const;
  int blockIndexForMarkerRow(int blockMarkerRow) const;
  std::optional<ScheduleBlock> blockHeaderForRow(int row) const;
  std::optional<ScheduleBlock> lastBlockHeader() const;
  QSet<int> activeBlockYears() const;
  int pruneFinishedHistory(int maxFinishedEntries);

  void loadBlocks(const QVector<ScheduleBlock> &blocks);
  void appendBlocks(const QVector<ScheduleBlock> &blocks);
  std::optional<ScheduleBlock>
  extractBlockAtMarkerRow(int blockMarkerRow) const;
  std::optional<ScheduleBlock> extractBlockById(const QUuid &blockId) const;
  QVector<ScheduleBlock> extractAllBlocks() const;

signals:
  void itemDurationLoaded(int row, const QUuid &uuid, qint64 durationMs);
  void blocksModified(const QVector<QUuid> &blockIds);

private:
  struct PrunedLeadingBlockState {
    std::optional<ScheduleBlock> header;
    QVector<BlockInsertionRecord> commercialItems;
    QVector<BlockInsertionRecord> musicItems;

    bool isActive() const { return header.has_value(); }
    bool matches(const QUuid &blockId) const {
      return header.has_value() && header->id == blockId;
    }
    void clear() {
      header.reset();
      commercialItems.clear();
      musicItems.clear();
    }
    void resetToBlock(const ScheduleBlock &newHeader) {
      header = newHeader;
      commercialItems.clear();
      musicItems.clear();
    }
  };

  QVector<PlaylistItem> m_items;
  QHash<QUuid, int> m_uuidRowMap;
  int m_playingRow = -1;
  int m_lastLockedRow = -1;

  MediaDurationProber *m_durationProber = nullptr;
  QUuid m_pendingOverlayUuid;
  ClockProvider m_clockProvider;
  QTime m_playingStartTime;
  QUuid m_playingStartUuid;
  bool m_suppressBlockModifiedSignals = false;
  PrunedLeadingBlockState m_prunedLeadingBlock;

  QTime currentClockTime() const;

  QString resolveMediaPath(const QString &path) const;
  QUuid blockUuidForRow(int row) const;
  void markBlockLocallyModified(int row);
  void emitBlocksModified(const QVector<QUuid> &blockIds);
  void appendScheduleBlockInternal(const ScheduleBlock &block,
                                   QVector<QUuid> &mediaToProbe);
  ScheduleBlock extractBlockWithHeader(const ScheduleBlock &header,
                                       int firstRowAfterHeader,
                                       bool isHeadless) const;
  void rebuildUuidMap();
  void updateUuidMapFrom(int startRow);
  void recalculateBlockMetadataInternal(int overridePlayingRow,
                                        int mixingOutgoingRow = -1,
                                        bool emitDataChanged = true);
  void enqueueDurationProbe(const QUuid &uuid);
  void applyProbedDuration(const QUuid &uuid, qint64 durationMs,
                           const QString &resolvedPath = QString());
};

#endif // PLAYLISTLISTMODEL_H
