#ifndef BLOCKSTORAGEWORKER_H
#define BLOCKSTORAGEWORKER_H

#include <QDate>
#include <QMetaType>
#include <QObject>
#include <QSet>
#include <QString>
#include <QThread>
#include <QTime>
#include <QUuid>
#include <QVector>

#include "core/storage/BlockModels.h"
#include "core/storage/BlockRepository.h"

Q_DECLARE_METATYPE(BlockTimeMatchMode)

class BlockStorageWorker : public QObject {
  Q_OBJECT

public:
  explicit BlockStorageWorker(const QString &dataDir,
                              QObject *parent = nullptr);
  ~BlockStorageWorker() override;

  BlockStorageWorker(const BlockStorageWorker &) = delete;
  BlockStorageWorker &operator=(const BlockStorageWorker &) = delete;

  QString dataDir() const { return m_dataDir; }

  void requestSaveBlocks(quint64 requestId,
                         const QVector<ScheduleBlock> &blocks);
  void requestLoadWindow(quint64 requestId, const QDate &date,
                         const QTime &referenceTime, int count,
                         BlockTimeMatchMode matchMode =
                             BlockTimeMatchMode::OngoingOrFirst);
  void requestLoadNextBlocks(quint64 requestId, const QDate &afterDate,
                             const QString &afterTime,
                             const QUuid &afterBlockId, int count);
  void requestSyncOpenYears(const QSet<int> &activeYears);

  bool flushAndShutdown(const QVector<ScheduleBlock> &finalBlocks = {},
                        int timeoutMs = 5000);
  void waitForIdle();
  QSet<int> openYearsSync() const;

signals:
  void saveBlocksFinished(quint64 requestId, bool ok, const QString &error);
  void loadWindowFinished(quint64 requestId,
                          const QVector<ScheduleBlock> &blocks,
                          const QString &error);
  void loadNextBlocksFinished(quint64 requestId,
                              const QVector<ScheduleBlock> &blocks,
                              const QString &error);
  void openYearsUpdated(const QSet<int> &openYears);

private:
  class Impl;

  QString m_dataDir;
  QThread m_thread;
  Impl *m_impl = nullptr;
  bool m_shuttingDown = false;
};

#endif // BLOCKSTORAGEWORKER_H
