#include <QDate>
#include <QDateEdit>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSpinBox>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTime>
#include <QTimeEdit>
#include <QtTest>

#include <array>
#include <memory>

#include "core/models.h"
#include "core/playlist/PlaylistBlockSync.h"
#include "core/playlist/PlaylistListModel.h"
#include "core/playlist/PlaylistManager.h"
#include "core/playlist/player/PlayerManager.h"
#include "core/storage/AppPaths.h"
#include "core/storage/BlockModels.h"
#include "core/storage/BlockRepository.h"
#include "core/storage/BlockStorageWorker.h"
#include "core/storage/DataBootstrap.h"
#include "ui/widgets/playlist/OpenScheduleDialog.h"

namespace {
class FakePlayer : public PlayerManager {
public:
  explicit FakePlayer(QObject *parent = nullptr) : PlayerManager(false, parent) {}

  void load(const QUrl &source, const PlayerMetadata &newMetadata,
            bool autoPlay = false) override {
    if (source.isEmpty()) {
      m_source.clear();
      metadata = PlayerMetadata{};
      m_pos = 0;
      setStatus(PlayerStatus::Error);
      return;
    }
    m_source = source;
    metadata = newMetadata;
    normalizeMetadata(metadata.duration);
    m_pos = metadata.startPoint;
    applyVolume(0.0f);
    setStatus(PlayerStatus::Loaded);
    if (metadata.duration > 0) {
      emit durationLoaded(metadata.duration);
    }
    if (autoPlay) {
      play();
    }
  }

  void unload() override {
    m_source.clear();
    metadata = PlayerMetadata{};
    m_pos = 0;
    setStatus(PlayerStatus::Idle);
  }

  void play() override {
    if (status() == PlayerStatus::Playing || status() == PlayerStatus::Error ||
        status() == PlayerStatus::Idle) {
      return;
    }
    if (status() == PlayerStatus::Loaded || status() == PlayerStatus::End) {
      m_pos = metadata.startPoint;
    }
    setStatus(PlayerStatus::Playing);
    volumeControl(m_pos);
  }

  void pause() override {
    if (status() == PlayerStatus::Playing) {
      setStatus(PlayerStatus::Paused);
    }
  }

  void stop() override {
    applyVolume(0.0f);
    m_pos = metadata.endPoint;
    setStatus(PlayerStatus::End);
  }

  void setMetadata(const PlayerMetadata &newMetadata) override {
    metadata = newMetadata;
    normalizeMetadata(metadata.duration);
  }

  qint64 position() const override { return m_pos; }
  qint64 duration() const override { return metadata.duration; }

  void advanceTo(qint64 posMs) {
    m_pos = posMs;
    volumeControl(posMs);
  }

private:
  qint64 m_pos = 0;
};

int countBlocksInSqlite(const QString &dbPath, const QDate &date = QDate()) {
  const QString connName =
      QStringLiteral("count_blocks_%1")
          .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
  int count = -1;
  {
    QSqlDatabase db =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connName);
    db.setDatabaseName(dbPath);
    if (db.open()) {
      QSqlQuery q(db);
      if (date.isValid()) {
        q.prepare(QStringLiteral(
            "SELECT COUNT(*) FROM blocks WHERE block_date = ?;"));
        q.addBindValue(date.toString(Qt::ISODate));
      } else {
        q.prepare(QStringLiteral("SELECT COUNT(*) FROM blocks;"));
      }
      if (q.exec() && q.next()) {
        count = q.value(0).toInt();
      }
      db.close();
    }
  }
  QSqlDatabase::removeDatabase(connName);
  return count;
}

bool writeTextFile(const QString &path, const QByteArray &data) {
  QFileInfo fi(path);
  QDir().mkpath(fi.absolutePath());
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    return false;
  }
  const qint64 written = f.write(data);
  f.close();
  return written == data.size();
}

BlockInsertionRecord makeMediaRec(const QString &title, qint64 durationMs = 10000,
                                  BlockType section = BlockType::Music) {
  BlockInsertionRecord rec;
  rec.id = QUuid::createUuid();
  rec.section = section;
  rec.type = ItemType::Media;
  rec.mediaType = (section == BlockType::Commercial) ? MediaType::Commercial
                                                     : MediaType::Music;
  rec.title = title;
  rec.path = QStringLiteral("D:/Audio/%1").arg(title);
  rec.durationMs = durationMs;
  rec.endPoint = durationMs;
  rec.mixEnd = durationMs;
  rec.fadeOutStartPoint = durationMs;
  return rec;
}

BlockInsertionRecord makePauseRec() {
  BlockInsertionRecord rec;
  rec.id = QUuid::createUuid();
  rec.section = BlockType::Music;
  rec.type = ItemType::Command;
  rec.mediaType = MediaType::Command;
  rec.commandType = CommandType::Pause;
  rec.commandId = QStringLiteral("pause");
  rec.title = QStringLiteral("Pausa");
  return rec;
}
} // namespace

class DynamicPlaylistTests : public QObject {
  Q_OBJECT

private slots:
  void onDemandCreationOnlyPersistsVisibleWindow();
  void partialDayMergesExistingAndExtraBlocksWithoutOverwriting();
  void dayAndYearRolloverAcrossBoundary();
  void closestMatchModeRulesAndMidnightRollover();
  void slidingWindowLoadsNextBlockOnTransitionAndSkipsEmptyBlocks();
  void slidingWindowResumesAfterPauseAndRespectsManualBlockCount();
  void historyPruningCountsOnlyEntriesAndPreservesSqliteBlock();
  void pruningStripsPrecedingCommercialAndSectionMarkers();
  void emptyLeadingBlocksPreservedBeforePlaybackAndCleanedAfter();
  void realtimeWindowConfigUpdatePrunesAndExpands();
  void openScheduleDialogDefaultsAndRange();
  void automaticMixTransitionAfterTailTriggeredPrune();
  void headlessBlockAllowsDropAtRowZeroWhenStopped();
  void yearDatabaseClosesAutomaticallyWhenOldYearLeavesPlaylist();
  void closestModeDoesNotOpenNextYearDatabaseAtMidday();
  void debounceEditFlushedBeforeImmediatePrunePreservesData();
  void asyncWorkerLoadsWindowAndDiscardsStaleRequests();
  void soakTest48HoursAcrossYearRolloverAndMemoryBounds();
};

void DynamicPlaylistTests::onDemandCreationOnlyPersistsVisibleWindow() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  const QVector<ScheduleBlock> win = repo.loadBlocksWindow(
      date, QTime(14, 5), 4, BlockTimeMatchMode::OngoingOrFirst);
  QCOMPARE(win.size(), 4);
  QCOMPARE(win.at(0).time, QStringLiteral("14:00"));
  QCOMPARE(win.at(1).time, QStringLiteral("14:30"));
  QCOMPARE(win.at(2).time, QStringLiteral("15:00"));
  QCOMPARE(win.at(3).time, QStringLiteral("15:30"));

  const QString db2026 = AppPaths::blocksYearDatabasePath(tmp.path(), 2026);
  QVERIFY(QFileInfo::exists(db2026));
  QCOMPARE(countBlocksInSqlite(db2026, date), 4);
}

void DynamicPlaylistTests::partialDayMergesExistingAndExtraBlocksWithoutOverwriting() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  // Seed 14:00 (matching template) and 14:15 (extra slot not in template)
  ScheduleBlock blk1400;
  blk1400.id = QUuid::createUuid();
  blk1400.date = date;
  blk1400.time = QStringLiteral("14:00");
  blk1400.title = QStringLiteral("Bloco Editado");
  blk1400.origin = ItemOrigin::Manual;
  blk1400.isLocallyModified = true;
  blk1400.musicItems = {makeMediaRec(QStringLiteral("EditedSong.mp3"))};

  ScheduleBlock blk1415;
  blk1415.id = QUuid::createUuid();
  blk1415.date = date;
  blk1415.time = QStringLiteral("14:15");
  blk1415.title = QStringLiteral("Extra 14:15");
  blk1415.origin = ItemOrigin::Manual;

  QVERIFY2(repo.saveBlocks({blk1400, blk1415}), qPrintable(repo.lastError()));
  QCOMPARE(countBlocksInSqlite(AppPaths::blocksYearDatabasePath(tmp.path(), 2026),
                               date),
           2);

  // Open 4 blocks from 14:05 -> keeps 14:00 (edited) and 14:15 (extra),
  // creates 14:30 and 15:00 on demand.
  const QVector<ScheduleBlock> win = repo.loadBlocksWindow(
      date, QTime(14, 5), 4, BlockTimeMatchMode::OngoingOrFirst);
  QCOMPARE(win.size(), 4);
  QCOMPARE(win.at(0).id, blk1400.id);
  QCOMPARE(win.at(0).title, QStringLiteral("Bloco Editado"));
  QCOMPARE(win.at(0).musicItems.size(), 1);
  QCOMPARE(win.at(1).id, blk1415.id);
  QCOMPARE(win.at(1).time, QStringLiteral("14:15"));
  QCOMPARE(win.at(2).time, QStringLiteral("14:30"));
  QCOMPARE(win.at(3).time, QStringLiteral("15:00"));

  QCOMPARE(countBlocksInSqlite(AppPaths::blocksYearDatabasePath(tmp.path(), 2026),
                               date),
           4);

  // Opening earlier in the same day (12:00, 2 blocks) adds only 12:00 and 12:30
  const QVector<ScheduleBlock> earlier = repo.loadBlocksWindow(
      date, QTime(12, 0), 2, BlockTimeMatchMode::OngoingOrFirst);
  QCOMPARE(earlier.size(), 2);
  QCOMPARE(earlier.at(0).time, QStringLiteral("12:00"));
  QCOMPARE(earlier.at(1).time, QStringLiteral("12:30"));
  QCOMPARE(countBlocksInSqlite(AppPaths::blocksYearDatabasePath(tmp.path(), 2026),
                               date),
           6);
}

void DynamicPlaylistTests::dayAndYearRolloverAcrossBoundary() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  BlockRepository repo(tmp.path());
  const QDate dec31(2026, 12, 31);
  const QDate jan01(2027, 1, 1);

  const QVector<ScheduleBlock> win = repo.loadBlocksWindow(
      dec31, QTime(23, 5), 4, BlockTimeMatchMode::OngoingOrFirst);
  QCOMPARE(win.size(), 4);
  QCOMPARE(win.at(0).date, dec31);
  QCOMPARE(win.at(0).time, QStringLiteral("23:00"));
  QCOMPARE(win.at(1).date, dec31);
  QCOMPARE(win.at(1).time, QStringLiteral("23:30"));
  QCOMPARE(win.at(2).date, jan01);
  QCOMPARE(win.at(2).time, QStringLiteral("00:00"));
  QCOMPARE(win.at(3).date, jan01);
  QCOMPARE(win.at(3).time, QStringLiteral("00:30"));

  QCOMPARE(countBlocksInSqlite(AppPaths::blocksYearDatabasePath(tmp.path(), 2026),
                               dec31),
           2);
  QCOMPARE(countBlocksInSqlite(AppPaths::blocksYearDatabasePath(tmp.path(), 2027),
                               jan01),
           2);
}

void DynamicPlaylistTests::closestMatchModeRulesAndMidnightRollover() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  BlockRepository repo(tmp.path());
  const QDate date(2026, 11, 7);

  auto checkFirst = [&](const QTime &t, const QDate &expectedDate,
                        const QString &expectedTime) {
    const QVector<ScheduleBlock> res =
        repo.loadBlocksWindow(date, t, 1, BlockTimeMatchMode::Closest);
    QCOMPARE(res.size(), 1);
    QCOMPARE(res.first().date, expectedDate);
    QCOMPARE(res.first().time, expectedTime);
  };

  checkFirst(QTime(21, 5), date, QStringLiteral("21:00"));
  checkFirst(QTime(21, 20), date, QStringLiteral("21:30"));
  checkFirst(QTime(21, 55), date, QStringLiteral("22:00"));
  // Exact tie (15 min from 21:00 and 21:30) favors >= referenceTime
  checkFirst(QTime(21, 15), date, QStringLiteral("21:30"));
  // Near midnight rolls over to 00:00 of next day (10 min away vs 20 min from 23:30)
  checkFirst(QTime(23, 50), date.addDays(1), QStringLiteral("00:00"));
}

void DynamicPlaylistTests::
    slidingWindowLoadsNextBlockOnTransitionAndSkipsEmptyBlocks() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  // Seed 14:00 (1 track), 14:30 (1 track), 15:00 (empty), 15:30 (1 track)
  auto seed = [&](const QString &time, const QString &trackTitle) {
    ScheduleBlock b;
    b.id = QUuid::createUuid();
    b.date = date;
    b.time = time;
    b.origin = ItemOrigin::Template;
    if (!trackTitle.isEmpty()) {
      b.musicItems = {makeMediaRec(trackTitle, 10000)};
    }
    return b;
  };
  QVERIFY(repo.saveBlocks({
      seed(QStringLiteral("14:00"), QStringLiteral("T1400.mp3")),
      seed(QStringLiteral("14:30"), QStringLiteral("T1430.mp3")),
      seed(QStringLiteral("15:00"), QString()),
      seed(QStringLiteral("15:30"), QStringLiteral("T1530.mp3")),
  }));

  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &repo);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 10);

  QVERIFY(sync.loadWindowFromTime(date, QTime(14, 0), 4,
                                  BlockTimeMatchMode::OngoingOrFirst));
  QCOMPARE(manager.model()->extractAllBlocks().size(), 4);

  // Start playback in 14:00 -> stays at 4 blocks (14:00..15:30)
  manager.play();
  QCOMPARE(manager.model()->extractAllBlocks().size(), 4);

  // Next into 14:30 -> loads 16:00 on demand so 4 blocks remain from current (14:30..16:00)
  manager.next();
  QVector<ScheduleBlock> blocks = manager.model()->extractAllBlocks();
  QCOMPARE(manager.model()->blockCountFromMarkerRow(
               manager.model()->blockMarkerRowForRow(
                   manager.model()->currentPlayingRow())),
           4);
  QCOMPARE(blocks.last().time, QStringLiteral("16:00"));

  // Next skips empty 15:00 and jumps to 15:30 -> completes to 4 blocks (15:30..17:00)
  manager.next();
  blocks = manager.model()->extractAllBlocks();
  QCOMPARE(manager.model()->blockCountFromMarkerRow(
               manager.model()->blockMarkerRowForRow(
                   manager.model()->currentPlayingRow())),
           4);
  QCOMPARE(blocks.last().time, QStringLiteral("17:00"));
  QCOMPARE(countBlocksInSqlite(AppPaths::blocksYearDatabasePath(tmp.path(), 2026),
                               date),
           7);

  manager.stopImmediate();
}

void DynamicPlaylistTests::
    slidingWindowResumesAfterPauseAndRespectsManualBlockCount() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  auto makeBlock = [&](const QString &time,
                       const QVector<BlockInsertionRecord> &items) {
    ScheduleBlock b;
    b.id = QUuid::createUuid();
    b.date = date;
    b.time = time;
    b.origin = ItemOrigin::Template;
    b.musicItems = items;
    return b;
  };
  QVERIFY(repo.saveBlocks({
      makeBlock(QStringLiteral("10:00"),
                {makeMediaRec(QStringLiteral("A.mp3")), makePauseRec()}),
      makeBlock(QStringLiteral("10:30"), {makeMediaRec(QStringLiteral("B.mp3"))}),
      makeBlock(QStringLiteral("11:00"), {makeMediaRec(QStringLiteral("C.mp3"))}),
      makeBlock(QStringLiteral("11:30"), {makeMediaRec(QStringLiteral("D.mp3"))}),
      makeBlock(QStringLiteral("12:00"), {makeMediaRec(QStringLiteral("E.mp3"))}),
      makeBlock(QStringLiteral("12:30"), {makeMediaRec(QStringLiteral("F.mp3"))}),
  }));

  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &repo);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 10);

  // Case A: Opened with 6 blocks while config is 4 -> does not load extra until < 4 remain
  QVERIFY(sync.loadWindowFromTime(date, QTime(10, 0), 6,
                                  BlockTimeMatchMode::Closest));
  QCOMPARE(manager.model()->extractAllBlocks().size(), 6);

  manager.play(); // A.mp3 in 10:00
  QCOMPARE(manager.model()->extractAllBlocks().size(), 6);

  // Next hits Pause command at end of 10:00 -> stops playback
  manager.next();
  QCOMPARE(manager.status(), PlaylistStatus::Stopped);

  // Resume play entering 10:30 -> still 5 blocks remaining (>= 4), no extra load yet
  manager.play();
  QCOMPARE(manager.status(), PlaylistStatus::Playing);
  QCOMPARE(manager.model()->extractAllBlocks().size(), 6);
  QCOMPARE(manager.model()->extractAllBlocks().last().time,
           QStringLiteral("12:30"));

  // Advance to 11:00 (4 remain), then 11:30 (3 remain -> loads 13:00!)
  manager.next(); // 11:00
  QCOMPARE(manager.model()->extractAllBlocks().last().time,
           QStringLiteral("12:30"));
  manager.next(); // 11:30
  QCOMPARE(manager.model()->extractAllBlocks().last().time,
           QStringLiteral("13:00"));

  manager.stopImmediate();

  // Case B: Opened with 2 blocks while config is 4 -> expands to 4 upon entering 10:30
  QVERIFY(sync.loadWindowFromTime(date, QTime(10, 0), 2,
                                  BlockTimeMatchMode::Closest));
  QCOMPARE(manager.model()->extractAllBlocks().size(), 2);

  manager.play(); // A.mp3 in 10:00
  manager.next(); // Pause command
  manager.play(); // B.mp3 in 10:30 -> remaining 1 < 4 -> loads 11:00, 11:30, 12:00
  const QVector<ScheduleBlock> expanded = manager.model()->extractAllBlocks();
  QCOMPARE(expanded.size(), 5); // 10:00 (history) + 10:30..12:00 (4 active/future)
  QCOMPARE(manager.model()->blockCountFromMarkerRow(
               manager.model()->blockMarkerRowForRow(
                   manager.model()->currentPlayingRow())),
           4);
  QCOMPARE(expanded.first().time, QStringLiteral("10:00"));
  QCOMPARE(expanded.last().time, QStringLiteral("12:00"));

  manager.stopImmediate();
}

void DynamicPlaylistTests::
    historyPruningCountsOnlyEntriesAndPreservesSqliteBlock() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  QVector<BlockInsertionRecord> blk0Items;
  for (int i = 0; i < 6; ++i) {
    blk0Items.append(makeMediaRec(QStringLiteral("B0_%1.mp3").arg(i)));
  }
  QVector<BlockInsertionRecord> blk1Items;
  for (int i = 0; i < 12; ++i) {
    blk1Items.append(makeMediaRec(QStringLiteral("B1_%1.mp3").arg(i)));
  }
  blk1Items.append(makePauseRec());

  ScheduleBlock b0;
  b0.id = QUuid::createUuid();
  b0.date = date;
  b0.time = QStringLiteral("14:00");
  b0.origin = ItemOrigin::Template;
  b0.musicItems = blk0Items;

  ScheduleBlock b1;
  b1.id = QUuid::createUuid();
  b1.date = date;
  b1.time = QStringLiteral("14:30");
  b1.origin = ItemOrigin::Template;
  b1.musicItems = blk1Items;

  QVERIFY(repo.saveBlocks({b0, b1}));

  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &repo);
  sync.setDebounceMs(0);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 10);

  QVERIFY(sync.loadWindowFromTime(date, QTime(14, 0), 4,
                                  BlockTimeMatchMode::OngoingOrFirst));

  // Advance through all 6 items of b0 + first 10 items of b1 (16 finished entries)
  manager.play();
  for (int step = 0; step < 16; ++step) {
    manager.next();
    // Finish any tail mixing player immediately so items count as Finished
    for (int s = 0; s < PlaylistManager::kPlayerCount; ++s) {
      if (manager.slotRole(s) == PlaylistManager::SlotRole::Tail) {
        static_cast<FakePlayer *>(manager.playerAt(s))->stop();
      }
    }
  }

  // Count remaining Finished entries in model -> must be exactly 10
  int finishedCount = 0;
  int blockMarkerCount = 0;
  for (int i = 0; i < manager.model()->rowCount(); ++i) {
    const PlaylistItem *it = manager.model()->itemAt(i);
    if (!it) {
      continue;
    }
    if (it->type == ItemType::BlockMarker) {
      ++blockMarkerCount;
    } else if (it->isEntry() && it->status == PlaylistItemStatus::Finished) {
      ++finishedCount;
    }
  }
  QCOMPARE(finishedCount, 10);
  // b0 had 6 entries all pruned -> b0 markers completely removed, so b1 is first!
  QCOMPARE(manager.model()->itemAt(0)->uuid, b1.id);
  QCOMPARE(blockMarkerCount, 4); // b1 + 15:00 + 15:30 + 16:00

  // Edit a future item in b1 (while b1 has 10 finished entries in history,
  // test pruning down to 5 -> strips b1's BlockMarker/StartMarker so B1_5.mp3 is at row 0,
  // and verify SQLite STILL preserves all 14 entries of b1!)
  sync.setWindowConfig(4, 5);
  QVERIFY(manager.model()->itemAt(0) != nullptr);
  QCOMPARE(manager.model()->itemAt(0)->type, ItemType::Media);
  QCOMPARE(manager.model()->itemAt(0)->title, QStringLiteral("B1_5.mp3"));
  const int endMarkerRow = [&]() {
    for (int i = 0; i < manager.model()->rowCount(); ++i) {
      const PlaylistItem *it = manager.model()->itemAt(i);
      if (it && it->type == ItemType::EndMarker &&
          it->blockType == BlockType::Music) {
        return i;
      }
    }
    return -1;
  }();
  QVERIFY(endMarkerRow > 0);
  QVERIFY(manager.model()->insertCatalogItem(
      endMarkerRow, QStringLiteral("AddedLater.mp3"),
      QStringLiteral("D:/Audio/AddedLater.mp3"), MediaType::Music, 15000));
  sync.flush();

  const QVector<ScheduleBlock> reloaded = repo.loadDay(date);
  bool foundB1 = false;
  for (const ScheduleBlock &blk : reloaded) {
    if (blk.id == b1.id) {
      foundB1 = true;
      QCOMPARE(blk.musicItems.size(), 14); // original 13 + AddedLater.mp3
      QCOMPARE(blk.musicItems.first().title, QStringLiteral("B1_0.mp3"));
      QCOMPARE(blk.musicItems.last().title, QStringLiteral("AddedLater.mp3"));
    }
  }
  QVERIFY(foundB1);

  manager.stopImmediate();
}

void DynamicPlaylistTests::
    pruningStripsPrecedingCommercialAndSectionMarkers() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  ScheduleBlock blk;
  blk.id = QUuid::createUuid();
  blk.date = date;
  blk.time = QStringLiteral("14:00");
  blk.origin = ItemOrigin::Template;
  blk.commercialItems = {
      makeMediaRec(QStringLiteral("Spot1.mp3"), 10000, BlockType::Commercial),
      makeMediaRec(QStringLiteral("Spot2.mp3"), 10000, BlockType::Commercial)};
  blk.musicItems = {makeMediaRec(QStringLiteral("Music1.mp3"), 10000),
                    makeMediaRec(QStringLiteral("Music2.mp3"), 10000),
                    makeMediaRec(QStringLiteral("Music3.mp3"), 10000)};
  QVERIFY(repo.saveBlock(blk));

  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &repo);
  sync.setDebounceMs(0);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 1);

  QVERIFY(sync.loadWindowFromTime(date, QTime(14, 0), 4,
                                  BlockTimeMatchMode::OngoingOrFirst));

  // Play Spot1 -> Next Spot2 -> Next Music1 -> Next Music2 (Spot1, Spot2, Music1 finished)
  manager.play();
  for (int i = 0; i < 3; ++i) {
    manager.next();
    for (int s = 0; s < PlaylistManager::kPlayerCount; ++s) {
      if (manager.slotRole(s) == PlaylistManager::SlotRole::Tail) {
        static_cast<FakePlayer *>(manager.playerAt(s))->stop();
      }
    }
  }

  // With history = 1, Spot1 & Spot2 are removed along with BlockMarker,
  // StartMarker(Commercial), EndMarker(Commercial), and StartMarker(Music),
  // leaving Music1 (Finished) directly at row 0 and Music2 (Playing) at row 1!
  QVERIFY(manager.model()->itemAt(0) != nullptr);
  QCOMPARE(manager.model()->itemAt(0)->type, ItemType::Media);
  QCOMPARE(manager.model()->itemAt(0)->title, QStringLiteral("Music1.mp3"));
  QCOMPARE(manager.model()->itemAt(0)->status, PlaylistItemStatus::Finished);
  QCOMPARE(manager.model()->itemAt(1)->type, ItemType::Media);
  QCOMPARE(manager.model()->itemAt(1)->title, QStringLiteral("Music2.mp3"));
  QCOMPARE(manager.model()->itemAt(1)->status, PlaylistItemStatus::Playing);

  // Adding a track to Music section of headless blk still persists all items to SQLite
  const int endMusicRow = 3; // Music1(0), Music2(1), Music3(2), EndMarker(3)
  QCOMPARE(manager.model()->itemAt(endMusicRow)->type, ItemType::EndMarker);
  QVERIFY(manager.model()->insertCatalogItem(
      endMusicRow, QStringLiteral("Music4.mp3"),
      QStringLiteral("D:/Audio/Music4.mp3"), MediaType::Music, 10000));
  sync.flush();

  const QVector<ScheduleBlock> reloaded = repo.loadDay(date);
  QCOMPARE(reloaded.first().commercialItems.size(), 2);
  QCOMPARE(reloaded.first().musicItems.size(), 4);

  manager.stopImmediate();
}

void DynamicPlaylistTests::
    emptyLeadingBlocksPreservedBeforePlaybackAndCleanedAfter() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  ScheduleBlock b0;
  b0.id = QUuid::createUuid();
  b0.date = date;
  b0.time = QStringLiteral("14:00");
  b0.origin = ItemOrigin::Template;

  ScheduleBlock b1;
  b1.id = QUuid::createUuid();
  b1.date = date;
  b1.time = QStringLiteral("14:30");
  b1.origin = ItemOrigin::Template;
  b1.musicItems = {makeMediaRec(QStringLiteral("FirstPlayable.mp3"))};

  QVERIFY(repo.saveBlocks({b0, b1}));

  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &repo);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 10);

  QVERIFY(sync.loadWindowFromTime(date, QTime(14, 0), 4,
                                  BlockTimeMatchMode::OngoingOrFirst));

  // Before playback starts, pruning must NOT strip empty leading block b0
  sync.enforceHistoryLimit();
  QCOMPARE(manager.model()->itemAt(0)->uuid, b0.id);

  // Starting playback jumps into b1 -> empty b0 is cleaned and window expands to 4
  manager.play();
  QCOMPARE(manager.model()->itemAt(0)->uuid, b1.id);
  QCOMPARE(manager.model()->extractAllBlocks().size(), 4);

  manager.stopImmediate();
}

void DynamicPlaylistTests::realtimeWindowConfigUpdatePrunesAndExpands() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  ScheduleBlock b0;
  b0.id = QUuid::createUuid();
  b0.date = date;
  b0.time = QStringLiteral("14:00");
  b0.origin = ItemOrigin::Template;
  b0.musicItems = {makeMediaRec(QStringLiteral("S1.mp3")),
                   makeMediaRec(QStringLiteral("S2.mp3")),
                   makeMediaRec(QStringLiteral("S3.mp3")),
                   makeMediaRec(QStringLiteral("S4.mp3")),
                   makeMediaRec(QStringLiteral("S5.mp3"))};
  QVERIFY(repo.saveBlock(b0));

  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &repo);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 10);

  QVERIFY(sync.loadWindowFromTime(date, QTime(14, 0), 4,
                                  BlockTimeMatchMode::OngoingOrFirst));
  manager.play();
  for (int i = 0; i < 3; ++i) {
    manager.next();
    for (int s = 0; s < PlaylistManager::kPlayerCount; ++s) {
      if (manager.slotRole(s) == PlaylistManager::SlotRole::Tail) {
        static_cast<FakePlayer *>(manager.playerAt(s))->stop();
      }
    }
  }

  // Update settings live: futureBlocksCount = 6, finishedHistoryCount = 1
  sync.setWindowConfig(6, 1);

  int finishedCount = 0;
  for (int i = 0; i < manager.model()->rowCount(); ++i) {
    const PlaylistItem *it = manager.model()->itemAt(i);
    if (it && it->isEntry() && it->status == PlaylistItemStatus::Finished) {
      ++finishedCount;
    }
  }
  QCOMPARE(finishedCount, 1);
  QCOMPARE(manager.model()->extractAllBlocks().size(), 6);

  manager.stopImmediate();
}

void DynamicPlaylistTests::openScheduleDialogDefaultsAndRange() {
  const QDate initDate(2026, 11, 7);
  const QTime initTime(21, 55);
  OpenScheduleDialog dlg(initDate, initTime, 6, 6);

  QCOMPARE(dlg.selectedDate(), initDate);
  QCOMPARE(dlg.selectedTime(), QTime(21, 55));
  QCOMPARE(dlg.blockCount(), 6);

  auto *spin =
      dlg.findChild<QSpinBox *>(QStringLiteral("spinScheduleBlocks"));
  QVERIFY(spin != nullptr);
  QCOMPARE(spin->minimum(), 6);
  QCOMPARE(spin->maximum(), OpenScheduleDialog::kMaxBlocks);
  spin->setValue(2);
  QCOMPARE(dlg.blockCount(), 6);
  spin->setValue(10);
  QCOMPARE(dlg.blockCount(), 10);

  auto *dateEdit = dlg.findChild<QDateEdit *>(QStringLiteral("dateSchedule"));
  auto *timeEdit = dlg.findChild<QTimeEdit *>(QStringLiteral("timeSchedule"));
  QVERIFY(dateEdit && timeEdit);
  QVERIFY(dateEdit->minimumDate() <= QDate(2020, 1, 1));
  QVERIFY(dateEdit->maximumDate() >= QDate::currentDate().addYears(5));
  dateEdit->setDate(QDate(2027, 1, 1));
  timeEdit->setTime(QTime(8, 30));
  QCOMPARE(dlg.selectedDate(), QDate(2027, 1, 1));
  QCOMPARE(dlg.selectedTime(), QTime(8, 30));
}

void DynamicPlaylistTests::automaticMixTransitionAfterTailTriggeredPrune() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  QVector<BlockInsertionRecord> items;
  items.reserve(13);
  for (int i = 0; i < 13; ++i) {
    BlockInsertionRecord rec =
        makeMediaRec(QStringLiteral("MixTrack_%1.mp3").arg(i), 10000);
    rec.mixStart = 0;
    rec.mixEnd = 8000;
    items.append(rec);
  }

  ScheduleBlock blk;
  blk.id = QUuid::createUuid();
  blk.date = date;
  blk.time = QStringLiteral("14:00");
  blk.origin = ItemOrigin::Template;
  blk.musicItems = items;
  QVERIFY(repo.saveBlock(blk));

  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &repo);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 10);

  QVERIFY(sync.loadWindowFromTime(date, QTime(14, 0), 4,
                                  BlockTimeMatchMode::OngoingOrFirst));

  manager.play();
  for (int step = 0; step < 11; ++step) {
    const int activeSlot = manager.activePlayerIndex();
    QVERIFY(activeSlot >= 0);
    static_cast<FakePlayer *>(manager.playerAt(activeSlot))->advanceTo(8000);
    // Finish the outgoing Tail player outside m_inAdvance so tailItemFinished
    // triggers pruneFinishedHistory() while the new track is playing.
    for (int s = 0; s < PlaylistManager::kPlayerCount; ++s) {
      if (manager.slotRole(s) == PlaylistManager::SlotRole::Tail) {
        static_cast<FakePlayer *>(manager.playerAt(s))->stop();
      }
    }
  }

  // Track 11 must now be active and playing; Track 0 must have been pruned.
  const int playingRow = manager.model()->currentPlayingRow();
  QVERIFY(playingRow >= 0);
  QCOMPARE(manager.model()->itemAt(playingRow)->uuid, items.at(11).id);
  QCOMPARE(manager.model()->rowForUuid(items.at(0).id), -1);

  // Position updates after tail-triggered prune must hit the active row (not a shifted row).
  const int activeSlot = manager.activePlayerIndex();
  QVERIFY(activeSlot >= 0);
  auto *activeFake = static_cast<FakePlayer *>(manager.playerAt(activeSlot));
  activeFake->advanceTo(4000);
  QCOMPARE(manager.model()->itemAt(playingRow)->positionMs, qint64(4000));

  // Automatic mix trigger at 8000 ms must transition cleanly to Track 12 (no skip).
  activeFake->advanceTo(8000);
  const int nextPlayingRow = manager.model()->currentPlayingRow();
  QVERIFY(nextPlayingRow >= 0);
  QCOMPARE(manager.model()->itemAt(nextPlayingRow)->uuid, items.at(12).id);

  manager.stopImmediate();
}

void DynamicPlaylistTests::headlessBlockAllowsDropAtRowZeroWhenStopped() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  BlockRepository repo(tmp.path());

  ScheduleBlock blk;
  blk.id = QUuid::createUuid();
  blk.date = date;
  blk.time = QStringLiteral("14:00");
  blk.origin = ItemOrigin::Template;
  blk.musicItems = {makeMediaRec(QStringLiteral("First.mp3")), makePauseRec(),
                    makeMediaRec(QStringLiteral("Second.mp3"))};
  QVERIFY(repo.saveBlock(blk));

  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &repo);
  sync.setDebounceMs(0);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 0);

  QVERIFY(sync.loadWindowFromTime(date, QTime(14, 0), 4,
                                  BlockTimeMatchMode::OngoingOrFirst));

  manager.play();
  manager.next(); // Hits Pause command -> stops playback; 0 history prunes First + Pause
  QCOMPARE(manager.status(), PlaylistStatus::Stopped);

  QVERIFY(manager.model()->itemAt(0) != nullptr);
  QCOMPARE(manager.model()->itemAt(0)->title, QStringLiteral("Second.mp3"));
  QCOMPARE(manager.model()->lastLockedRow(), -1);
  QVERIFY(manager.model()->isDropRowBetweenMarkers(0));

  QVERIFY(manager.model()->insertCatalogItem(
      0, QStringLiteral("InsertedBeforeSecond.mp3"),
      QStringLiteral("D:/Audio/InsertedBeforeSecond.mp3"), MediaType::Music,
      12000));
  QCOMPARE(manager.model()->itemAt(0)->title,
           QStringLiteral("InsertedBeforeSecond.mp3"));
  QCOMPARE(manager.model()->itemAt(1)->title, QStringLiteral("Second.mp3"));

  sync.flush();
  const QVector<ScheduleBlock> reloaded = repo.loadDay(date);
  QVERIFY(!reloaded.isEmpty());
  QCOMPARE(reloaded.first().id, blk.id);
  QCOMPARE(reloaded.first().musicItems.size(), 4);
  QCOMPARE(reloaded.first().musicItems.at(0).title, QStringLiteral("First.mp3"));
  QCOMPARE(reloaded.first().musicItems.at(1).commandType, CommandType::Pause);
  QCOMPARE(reloaded.first().musicItems.at(2).title,
           QStringLiteral("InsertedBeforeSecond.mp3"));
  QCOMPARE(reloaded.first().musicItems.at(3).title, QStringLiteral("Second.mp3"));

  manager.stopImmediate();
}

void DynamicPlaylistTests::
    yearDatabaseClosesAutomaticallyWhenOldYearLeavesPlaylist() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate dec31(2026, 12, 31);
  const QDate jan01(2027, 1, 1);
  {
    BlockRepository seedRepo(tmp.path());
    auto makeBlk = [](const QDate &d, const QString &time,
                      const QString &title) {
      ScheduleBlock b;
      b.id = QUuid::createUuid();
      b.date = d;
      b.time = time;
      b.origin = ItemOrigin::Template;
      b.musicItems = {makeMediaRec(title, 10000)};
      return b;
    };
    QVERIFY(seedRepo.saveBlocks({
        makeBlk(dec31, QStringLiteral("23:30"), QStringLiteral("OldYear.mp3")),
        makeBlk(jan01, QStringLiteral("00:00"), QStringLiteral("Y2027_1.mp3")),
        makeBlk(jan01, QStringLiteral("00:30"), QStringLiteral("Y2027_2.mp3")),
        makeBlk(jan01, QStringLiteral("01:00"), QStringLiteral("Y2027_3.mp3")),
        makeBlk(jan01, QStringLiteral("01:30"), QStringLiteral("Y2027_4.mp3")),
        makeBlk(jan01, QStringLiteral("02:00"), QStringLiteral("Y2027_5.mp3")),
    }));
  }

  BlockStorageWorker worker(tmp.path());
  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &worker);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 0);

  QSignalSpy readySpy(&sync, &PlaylistBlockSync::windowLoadReady);
  const quint64 reqId = sync.requestLoadWindowFromTime(
      dec31, QTime(23, 30), 4, BlockTimeMatchMode::OngoingOrFirst);
  QVERIFY(reqId != 0);
  QTRY_COMPARE(readySpy.count(), 1);
  sync.applyLoadedBlocks(
      readySpy.at(0).at(1).value<QVector<ScheduleBlock>>());

  QTRY_COMPARE(worker.openYearsSync(), (QSet<int>{2026, 2027}));

  manager.play(); // Plays 23:30 (2026)
  manager.next(); // Enters 00:00 (2027); 23:30 (2026) pruned from playlist
  for (int s = 0; s < PlaylistManager::kPlayerCount; ++s) {
    if (manager.slotRole(s) == PlaylistManager::SlotRole::Tail) {
      static_cast<FakePlayer *>(manager.playerAt(s))->stop();
    }
  }

  QTRY_COMPARE(worker.openYearsSync(), (QSet<int>{2027}));
  QVERIFY(!QFileInfo::exists(
      AppPaths::blocksYearDatabasePath(tmp.path(), 2026) +
      QStringLiteral("-wal")));

  manager.stopImmediate();
  QVERIFY(sync.flushAndShutdown());
}

void DynamicPlaylistTests::closestModeDoesNotOpenNextYearDatabaseAtMidday() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  BlockRepository repo(tmp.path());
  const QVector<ScheduleBlock> win = repo.loadBlocksWindow(
      QDate(2026, 12, 31), QTime(10, 0), 4, BlockTimeMatchMode::Closest);
  QCOMPARE(win.size(), 4);
  QCOMPARE(win.first().time, QStringLiteral("10:00"));
  QCOMPARE(repo.openYears(), QSet<int>{2026});
  QVERIFY(
      !QFileInfo::exists(AppPaths::blocksYearDatabasePath(tmp.path(), 2027)));
}

void DynamicPlaylistTests::
    debounceEditFlushedBeforeImmediatePrunePreservesData() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  const QDate date(2026, 12, 24);
  {
    BlockRepository seedRepo(tmp.path());
    auto makeBlk = [&](const QString &time, const QString &title) {
      ScheduleBlock b;
      b.id = QUuid::createUuid();
      b.date = date;
      b.time = time;
      b.origin = ItemOrigin::Template;
      b.musicItems = {makeMediaRec(title, 10000)};
      return b;
    };
    QVERIFY(seedRepo.saveBlocks({
        makeBlk(QStringLiteral("14:00"), QStringLiteral("A.mp3")),
        makeBlk(QStringLiteral("14:30"), QStringLiteral("B.mp3")),
        makeBlk(QStringLiteral("15:00"), QStringLiteral("C.mp3")),
        makeBlk(QStringLiteral("15:30"), QStringLiteral("D.mp3")),
    }));
  }

  BlockStorageWorker worker(tmp.path());
  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &worker);
  sync.setDebounceMs(500);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 0);

  QSignalSpy readySpy(&sync, &PlaylistBlockSync::windowLoadReady);
  QVERIFY(sync.requestLoadWindowFromTime(date, QTime(14, 0), 4,
                                         BlockTimeMatchMode::OngoingOrFirst) !=
          0);
  QTRY_COMPARE(readySpy.count(), 1);
  sync.applyLoadedBlocks(
      readySpy.at(0).at(1).value<QVector<ScheduleBlock>>());

  int firstMusicEndRow = -1;
  for (int i = 0; i < manager.model()->rowCount(); ++i) {
    const PlaylistItem *it = manager.model()->itemAt(i);
    if (it && it->type == ItemType::EndMarker &&
        it->blockType == BlockType::Music) {
      firstMusicEndRow = i;
      break;
    }
  }
  QVERIFY(firstMusicEndRow > 0);
  QVERIFY(manager.model()->insertCatalogItem(
      firstMusicEndRow, QStringLiteral("EditedBeforePrune.mp3"),
      QStringLiteral("D:/Audio/EditedBeforePrune.mp3"), MediaType::Music,
      12000));
  QVERIFY(sync.hasPendingDirtyBlocks());

  // Advance past 14:00 immediately while the 500ms debounce timer is still active
  manager.play(); // A.mp3
  manager.next(); // EditedBeforePrune.mp3
  manager.next(); // B.mp3 in 14:30 -> prunes 14:00 completely
  for (int s = 0; s < PlaylistManager::kPlayerCount; ++s) {
    if (manager.slotRole(s) == PlaylistManager::SlotRole::Tail) {
      static_cast<FakePlayer *>(manager.playerAt(s))->stop();
    }
  }

  QTRY_VERIFY(!sync.hasPendingDirtyBlocks());
  worker.waitForIdle();
  manager.stopImmediate();
  QVERIFY(sync.flushAndShutdown());

  BlockRepository verifyRepo(tmp.path());
  const QVector<ScheduleBlock> reloaded = verifyRepo.loadDay(date);
  QVERIFY(!reloaded.isEmpty());
  QCOMPARE(reloaded.first().time, QStringLiteral("14:00"));
  QCOMPARE(reloaded.first().musicItems.size(), 2);
  QCOMPARE(reloaded.first().musicItems.at(1).title,
           QStringLiteral("EditedBeforePrune.mp3"));
}

void DynamicPlaylistTests::asyncWorkerLoadsWindowAndDiscardsStaleRequests() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  BlockStorageWorker worker(tmp.path());
  PlaylistListModel model;
  PlaylistBlockSync sync(&model, &worker);

  QSignalSpy readySpy(&sync, &PlaylistBlockSync::windowLoadReady);
  const quint64 req1 = sync.requestLoadWindowFromTime(
      QDate(2026, 12, 24), QTime(8, 0), 4, BlockTimeMatchMode::Closest);
  const quint64 req2 = sync.requestLoadWindowFromTime(
      QDate(2026, 12, 24), QTime(16, 0), 4, BlockTimeMatchMode::Closest);
  QVERIFY(req1 != 0 && req2 != 0 && req1 != req2);

  QTRY_COMPARE(readySpy.count(), 1);
  QCOMPARE(readySpy.at(0).at(0).value<quint64>(), req2);
  const QVector<ScheduleBlock> blocks =
      readySpy.at(0).at(1).value<QVector<ScheduleBlock>>();
  QCOMPARE(blocks.size(), 4);
  QCOMPARE(blocks.first().time, QStringLiteral("16:00"));

  sync.applyLoadedBlocks(blocks);
  QCOMPARE(model.extractAllBlocks().size(), 4);
  QCOMPARE(model.extractAllBlocks().first().time, QStringLiteral("16:00"));
  QVERIFY(sync.flushAndShutdown());
}

void DynamicPlaylistTests::soakTest48HoursAcrossYearRolloverAndMemoryBounds() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QVERIFY(DataBootstrap::initialize(tmp.path()).ok);

  // Build a default template with 1 playable track per 30-minute block.
  QJsonArray blocksArr;
  for (int slot = 0; slot < 48; ++slot) {
    const QString timeStr =
        QString::asprintf("%02d:%02d", slot / 2, (slot % 2) * 30);
    QJsonObject trackObj;
    trackObj.insert(QStringLiteral("type"), QStringLiteral("media"));
    trackObj.insert(QStringLiteral("mediaType"), QStringLiteral("music"));
    trackObj.insert(QStringLiteral("title"),
                    QStringLiteral("Block_%1.mp3").arg(timeStr));
    trackObj.insert(QStringLiteral("path"),
                    QStringLiteral("D:/Audio/Block_%1.mp3").arg(timeStr));
    trackObj.insert(QStringLiteral("durationMs"), 10000);

    QJsonObject blkObj;
    blkObj.insert(QStringLiteral("time"), timeStr);
    blkObj.insert(QStringLiteral("title"), QString());
    blkObj.insert(QStringLiteral("commercial"), QJsonArray());
    blkObj.insert(QStringLiteral("music"), QJsonArray{trackObj});
    blocksArr.append(blkObj);
  }
  QJsonObject rootObj;
  rootObj.insert(QStringLiteral("blocks"), blocksArr);
  QVERIFY(writeTextFile(AppPaths::defaultBlockTemplatePath(tmp.path()),
                        QJsonDocument(rootObj).toJson(QJsonDocument::Compact)));

  BlockStorageWorker worker(tmp.path());
  std::array<PlayerManager *, PlaylistManager::kPlayerCount> players = {
      new FakePlayer(), new FakePlayer(), new FakePlayer()};
  PlaylistManager manager(players);
  PlaylistBlockSync sync(manager.model(), &worker);
  sync.setDebounceMs(50);
  sync.attachPlaylistManager(&manager);
  sync.setWindowConfig(4, 10);

  QSignalSpy readySpy(&sync, &PlaylistBlockSync::windowLoadReady);
  QVERIFY(sync.requestLoadWindowFromTime(QDate(2026, 12, 31), QTime(22, 0), 4,
                                         BlockTimeMatchMode::OngoingOrFirst) !=
          0);
  QTRY_COMPARE(readySpy.count(), 1);
  sync.applyLoadedBlocks(
      readySpy.at(0).at(1).value<QVector<ScheduleBlock>>());

  manager.play();

  // Simulate 96 consecutive half-hour block transitions (48 hours across 2026 -> 2027)
  for (int step = 0; step < 96; ++step) {
    QTRY_VERIFY(manager.model()->blockCountFromRow(
                    manager.model()->currentPlayingRow()) >= 4);

    manager.next();
    for (int s = 0; s < PlaylistManager::kPlayerCount; ++s) {
      if (manager.slotRole(s) == PlaylistManager::SlotRole::Tail) {
        static_cast<FakePlayer *>(manager.playerAt(s))->stop();
      }
    }
    QCoreApplication::processEvents();

    const int playingRow = manager.model()->currentPlayingRow();
    QVERIFY(playingRow >= 0);
    const PlaylistItem *activeItem = manager.model()->itemAt(playingRow);
    QVERIFY(activeItem != nullptr);
    QCOMPARE(manager.model()->rowForUuid(activeItem->uuid), playingRow);
    QVERIFY(manager.model()->rowCount() <= 80);
  }

  // Once well into 2027, 2026.db must have been closed automatically
  QTRY_COMPARE(worker.openYearsSync(), (QSet<int>{2027}));

  manager.stopImmediate();
  QVERIFY(sync.flushAndShutdown());
}

QTEST_MAIN(DynamicPlaylistTests)
#include "test_dynamic_playlist.moc"
