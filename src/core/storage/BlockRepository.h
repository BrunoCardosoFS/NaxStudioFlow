#ifndef BLOCKREPOSITORY_H
#define BLOCKREPOSITORY_H

#include <QDate>
#include <QHash>
#include <QSet>
#include <QString>
#include <QTime>
#include <QVector>

#include <optional>

#include "core/storage/BlockModels.h"

class QSqlDatabase;

enum class BlockTimeMatchMode {
  OngoingOrFirst,
  Closest,
};

class BlockRepository {
public:
  explicit BlockRepository(const QString &dataDir);
  ~BlockRepository();

  BlockRepository(const BlockRepository &) = delete;
  BlockRepository &operator=(const BlockRepository &) = delete;

  QString dataDir() const { return m_dataDir; }
  QString lastError() const { return m_lastError; }

  bool ensureYearDatabase(int year);
  bool hasBlocksForDate(const QDate &date);

  QVector<ScheduleBlock> loadDay(const QDate &date,
                                 bool includeRemoved = false);
  QVector<ScheduleBlock> loadOrCreateDay(const QDate &date,
                                         bool *createdFromTemplate = nullptr);
  QVector<ScheduleBlock> loadDayFromTime(const QDate &date,
                                         const QTime &referenceTime);

  QVector<ScheduleBlock>
  loadBlocksWindow(const QDate &date, const QTime &referenceTime, int count,
                   BlockTimeMatchMode matchMode =
                       BlockTimeMatchMode::OngoingOrFirst);
  QVector<ScheduleBlock> loadNextBlocksAfter(const QDate &afterDate,
                                             const QString &afterTime,
                                             const QUuid &afterBlockId,
                                             int count);

  bool saveDay(const QDate &date, const QVector<ScheduleBlock> &blocks);
  bool saveBlocks(const QVector<ScheduleBlock> &blocks);
  bool saveBlock(const ScheduleBlock &block);

  void closeYearsExcept(const QSet<int> &activeYears);
  QSet<int> openYears() const;
  void closeAll();

private:
  struct TimelineSlot {
    ScheduleBlock block;
    bool existsInDb = false;
  };

  struct CachedTemplate {
    QString filePath;
    qint64 lastModifiedMs = -1;
    qint64 fileSize = -1;
    QVector<ScheduleBlock> blueprint;
    bool valid = false;
  };

  QString m_dataDir;
  QString m_connectionPrefix;
  QHash<int, QString> m_yearConnections;
  QHash<int, CachedTemplate> m_templateCacheByWeekday;
  QString m_lastError;

  QString connectionNameForYear(int year) const;
  bool openYearDatabase(int year, QSqlDatabase &outDb);
  void closeYearDatabase(int year);
  bool initializeSchema(QSqlDatabase &db);
  QVector<ScheduleBlock> loadTemplateBlocksCached(const QDate &date);
  QVector<TimelineSlot> resolveDayTimelineFrom(const QDate &date,
                                               const QString &minBlockTime);
  QVector<TimelineSlot> resolveDayTimeline(const QDate &date);
  QVector<ScheduleBlock> collectAndPersistWindow(
      QDate curDate, QVector<TimelineSlot> curTimeline, int startIdx,
      int count,
      std::optional<QVector<TimelineSlot>> preloadedNextDay = std::nullopt);
  QVector<ScheduleBlock> loadDayRange(const QDate &date,
                                      const QString &minBlockTime,
                                      bool includeRemoved);
  bool saveBlocksForYear(int year, const QVector<ScheduleBlock> &blocks,
                         bool skipOrphanCleanup = false);
};

#endif // BLOCKREPOSITORY_H
