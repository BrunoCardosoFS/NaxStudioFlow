#include "core/storage/BlockStorageWorker.h"

#include <QMetaObject>

#include <memory>

class BlockStorageWorker::Impl : public QObject {
public:
  Impl(QString dataDir, BlockStorageWorker *owner)
      : m_dataDir(std::move(dataDir)), m_owner(owner) {}

  ~Impl() override { shutdownRepo(); }

  void init() { ensureRepo(); }

  void saveBlocks(quint64 requestId, const QVector<ScheduleBlock> &blocks) {
    ensureRepo();
    const bool ok = m_repo->saveBlocks(blocks);
    const QString err = ok ? QString() : m_repo->lastError();
    QMetaObject::invokeMethod(
        m_owner,
        [owner = m_owner, requestId, ok, err]() {
          emit owner->saveBlocksFinished(requestId, ok, err);
        },
        Qt::QueuedConnection);
  }

  void loadWindow(quint64 requestId, const QDate &date,
                  const QTime &referenceTime, int count,
                  BlockTimeMatchMode matchMode) {
    ensureRepo();
    const QVector<ScheduleBlock> blocks =
        m_repo->loadBlocksWindow(date, referenceTime, count, matchMode);
    const QString err = m_repo->lastError();
    const QSet<int> open = m_repo->openYears();
    QMetaObject::invokeMethod(
        m_owner,
        [owner = m_owner, requestId, blocks, err, open]() {
          emit owner->openYearsUpdated(open);
          emit owner->loadWindowFinished(requestId, blocks, err);
        },
        Qt::QueuedConnection);
  }

  void loadNextBlocks(quint64 requestId, const QDate &afterDate,
                      const QString &afterTime, const QUuid &afterBlockId,
                      int count) {
    ensureRepo();
    const QVector<ScheduleBlock> blocks = m_repo->loadNextBlocksAfter(
        afterDate, afterTime, afterBlockId, count);
    const QString err = m_repo->lastError();
    const QSet<int> open = m_repo->openYears();
    QMetaObject::invokeMethod(
        m_owner,
        [owner = m_owner, requestId, blocks, err, open]() {
          emit owner->openYearsUpdated(open);
          emit owner->loadNextBlocksFinished(requestId, blocks, err);
        },
        Qt::QueuedConnection);
  }

  void syncOpenYears(const QSet<int> &activeYears) {
    if (!m_repo) {
      return;
    }
    m_repo->closeYearsExcept(activeYears);
    const QSet<int> open = m_repo->openYears();
    QMetaObject::invokeMethod(
        m_owner,
        [owner = m_owner, open]() { emit owner->openYearsUpdated(open); },
        Qt::QueuedConnection);
  }

  QSet<int> openYears() const {
    return m_repo ? m_repo->openYears() : QSet<int>();
  }

  bool shutdown(const QVector<ScheduleBlock> &finalBlocks) {
    bool ok = true;
    if (!finalBlocks.isEmpty()) {
      ensureRepo();
      ok = m_repo->saveBlocks(finalBlocks);
    }
    shutdownRepo();
    return ok;
  }

private:
  void ensureRepo() {
    if (!m_repo) {
      m_repo = std::make_unique<BlockRepository>(m_dataDir);
    }
  }

  void shutdownRepo() {
    if (m_repo) {
      m_repo->closeAll();
      m_repo.reset();
    }
  }

  QString m_dataDir;
  BlockStorageWorker *m_owner = nullptr;
  std::unique_ptr<BlockRepository> m_repo;
};

BlockStorageWorker::BlockStorageWorker(const QString &dataDir, QObject *parent)
    : QObject(parent), m_dataDir(dataDir), m_impl(new Impl(dataDir, this)) {
  qRegisterMetaType<BlockTimeMatchMode>("BlockTimeMatchMode");
  qRegisterMetaType<QVector<ScheduleBlock>>("QVector<ScheduleBlock>");
  qRegisterMetaType<QSet<int>>("QSet<int>");

  m_impl->moveToThread(&m_thread);
  connect(&m_thread, &QThread::started, m_impl, &Impl::init);
  m_thread.setObjectName(QStringLiteral("NaxFlowBlockStorage"));
  m_thread.start();
}

BlockStorageWorker::~BlockStorageWorker() { flushAndShutdown({}, 5000); }

void BlockStorageWorker::requestSaveBlocks(
    quint64 requestId, const QVector<ScheduleBlock> &blocks) {
  if (m_shuttingDown || !m_impl || !m_thread.isRunning()) {
    return;
  }
  QMetaObject::invokeMethod(
      m_impl,
      [impl = m_impl, requestId, blocks]() {
        impl->saveBlocks(requestId, blocks);
      },
      Qt::QueuedConnection);
}

void BlockStorageWorker::requestLoadWindow(quint64 requestId, const QDate &date,
                                           const QTime &referenceTime,
                                           int count,
                                           BlockTimeMatchMode matchMode) {
  if (m_shuttingDown || !m_impl || !m_thread.isRunning()) {
    return;
  }
  QMetaObject::invokeMethod(
      m_impl,
      [impl = m_impl, requestId, date, referenceTime, count, matchMode]() {
        impl->loadWindow(requestId, date, referenceTime, count, matchMode);
      },
      Qt::QueuedConnection);
}

void BlockStorageWorker::requestLoadNextBlocks(quint64 requestId,
                                               const QDate &afterDate,
                                               const QString &afterTime,
                                               const QUuid &afterBlockId,
                                               int count) {
  if (m_shuttingDown || !m_impl || !m_thread.isRunning()) {
    return;
  }
  QMetaObject::invokeMethod(
      m_impl,
      [impl = m_impl, requestId, afterDate, afterTime, afterBlockId, count]() {
        impl->loadNextBlocks(requestId, afterDate, afterTime, afterBlockId,
                             count);
      },
      Qt::QueuedConnection);
}

void BlockStorageWorker::requestSyncOpenYears(const QSet<int> &activeYears) {
  if (m_shuttingDown || !m_impl || !m_thread.isRunning()) {
    return;
  }
  QMetaObject::invokeMethod(
      m_impl,
      [impl = m_impl, activeYears]() { impl->syncOpenYears(activeYears); },
      Qt::QueuedConnection);
}

bool BlockStorageWorker::flushAndShutdown(
    const QVector<ScheduleBlock> &finalBlocks, int timeoutMs) {
  if (!m_impl) {
    return true;
  }
  m_shuttingDown = true;

  bool saveOk = true;
  if (m_thread.isRunning()) {
    QMetaObject::invokeMethod(
        m_impl,
        [impl = m_impl, finalBlocks, &saveOk]() {
          saveOk = impl->shutdown(finalBlocks);
        },
        Qt::BlockingQueuedConnection);
    m_thread.quit();
    if (!m_thread.wait(qMax(100, timeoutMs))) {
      m_thread.terminate();
      m_thread.wait(1000);
    }
  }

  delete m_impl;
  m_impl = nullptr;
  return saveOk;
}

void BlockStorageWorker::waitForIdle() {
  if (m_shuttingDown || !m_impl || !m_thread.isRunning()) {
    return;
  }
  QMetaObject::invokeMethod(m_impl, []() {}, Qt::BlockingQueuedConnection);
}

QSet<int> BlockStorageWorker::openYearsSync() const {
  if (m_shuttingDown || !m_impl || !m_thread.isRunning()) {
    return {};
  }
  QSet<int> years;
  QMetaObject::invokeMethod(
      m_impl, [impl = m_impl, &years]() { years = impl->openYears(); },
      Qt::BlockingQueuedConnection);
  return years;
}
