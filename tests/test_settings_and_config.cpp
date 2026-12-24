#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QtTest>

#include "core/catalog/CatalogRepository.h"
#include "core/config/AppConfig.h"
#include "core/config/ConfigRepository.h"
#include "core/storage/AppPaths.h"
#include "core/storage/DataBootstrap.h"
#include "ui/widgets/catalog/FolderItemDelegate.h"
#include "ui/widgets/settings/AudioSettingsPage.h"
#include "ui/widgets/settings/CatalogSettingsPage.h"
#include "ui/widgets/settings/GeneralSettingsPage.h"
#include "ui/widgets/settings/PlaylistSettingsPage.h"
#include "ui/widgets/settings/SettingsDialog.h"

class SettingsAndConfigTests : public QObject {
  Q_OBJECT

private slots:
  void configRepositoryDefaultsAndRoundTrip();
  void configRepositoryClampingAndCorruptJson();
  void configRepositoryStartupLocaleResolution();
  void catalogRepositorySavePreservesCommandsAndDeduplicatesMirrors();
  void settingsDialogSidebarAndTodoPages();
  void settingsDialogWindowControlsCancelAndRelativeDataDir();
  void settingsDialogSaveGeneralAudioAndCatalog();
  void settingsDialogPreservesDisconnectedAudioDevice();
};

void SettingsAndConfigTests::configRepositoryDefaultsAndRoundTrip() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  const QString dataDir = tmp.filePath(QStringLiteral("data"));
  QVERIFY(DataBootstrap::initialize(dataDir).ok);

  bool loadedFromDisk = true;
  QString err;
  const AppConfig initial =
      ConfigRepository::load(dataDir, &err, &loadedFromDisk);
  QVERIFY(err.isEmpty());
  QVERIFY(!loadedFromDisk);
  QCOMPARE(initial, ConfigRepository::defaultConfig());
  QCOMPARE(initial.playlist.futureBlocksCount, 4);
  QCOMPARE(initial.playlist.finishedHistoryCount, 10);

  AppConfig edited;
  edited.general.language = QStringLiteral("en_US");
  edited.general.startupMode = StartupWindowMode::FullScreen;
  edited.general.confirmOnCloseWhilePlaying = false;
  edited.audio.playlistDevice = {QStringLiteral("ZGV2MQ=="),
                                 QStringLiteral("Broadcast Main Out")};
  edited.audio.cartWallDevice = {QStringLiteral("ZGV2Mg=="),
                                 QStringLiteral("CartWall Out")};
  edited.audio.cueDevice = {QStringLiteral("ZGV2Mw=="),
                            QStringLiteral("Studio Headphones")};
  edited.audio.manualNextFadeMs = 750;
  edited.audio.stopFadeMs = 2200;
  edited.playlist.futureBlocksCount = 6;
  edited.playlist.finishedHistoryCount = 15;
  edited.server.enabled = true;
  edited.server.baseUrl = QStringLiteral("http://10.0.0.5:8080/api");
  edited.server.stationId = QStringLiteral("studio-a");
  edited.server.syncIntervalSeconds = 30;

  QVERIFY2(ConfigRepository::save(dataDir, edited, &err), qPrintable(err));
  QVERIFY(QFileInfo::exists(AppPaths::settingsFilePath(dataDir)));

  // Verify JSON layout in data/config/settings.json
  QFile f(AppPaths::settingsFilePath(dataDir));
  QVERIFY(f.open(QIODevice::ReadOnly));
  const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
  QVERIFY(doc.isObject());
  QCOMPARE(doc.object().value(QStringLiteral("version")).toInt(), 1);
  QCOMPARE(doc.object()
               .value(QStringLiteral("general"))
               .toObject()
               .value(QStringLiteral("language"))
               .toString(),
           QStringLiteral("en_US"));

  const AppConfig reloaded =
      ConfigRepository::load(dataDir, &err, &loadedFromDisk);
  QVERIFY(err.isEmpty());
  QVERIFY(loadedFromDisk);
  QCOMPARE(reloaded, edited);
}

void SettingsAndConfigTests::configRepositoryClampingAndCorruptJson() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  const QString dataDir = tmp.filePath(QStringLiteral("data"));
  QVERIFY(DataBootstrap::initialize(dataDir).ok);

  // Corrupt JSON returns defaults with error message
  {
    QFile f(AppPaths::settingsFilePath(dataDir));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("{ not valid json");
    f.close();
  }
  QString err;
  bool loadedFromDisk = true;
  const AppConfig corruptRes =
      ConfigRepository::load(dataDir, &err, &loadedFromDisk);
  QVERIFY(!err.isEmpty());
  QVERIFY(!loadedFromDisk);
  QCOMPARE(corruptRes, ConfigRepository::defaultConfig());

  // Out-of-range values are clamped on save/load
  AppConfig extreme;
  extreme.general.language = QStringLiteral("pt-br");
  extreme.audio.manualNextFadeMs = 999999;
  extreme.audio.stopFadeMs = -50;
  extreme.playlist.futureBlocksCount = 0;
  extreme.playlist.finishedHistoryCount = 9999;
  extreme.server.syncIntervalSeconds = 1;

  QVERIFY(ConfigRepository::save(dataDir, extreme, &err));
  const AppConfig clamped = ConfigRepository::load(dataDir, &err);
  QCOMPARE(clamped.general.language, QStringLiteral("pt_BR"));
  QCOMPARE(clamped.audio.manualNextFadeMs, AudioConfig::kMaxManualNextFadeMs);
  QCOMPARE(clamped.audio.stopFadeMs, 0);
  QCOMPARE(clamped.playlist.futureBlocksCount,
           PlaylistConfig::kMinFutureBlocksCount);
  QCOMPARE(clamped.playlist.finishedHistoryCount,
           PlaylistConfig::kMaxFinishedHistoryCount);
  QCOMPARE(clamped.server.syncIntervalSeconds,
           ServerConfig::kMinSyncIntervalSeconds);
}

void SettingsAndConfigTests::configRepositoryStartupLocaleResolution() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  QSettings legacy(tmp.filePath(QStringLiteral("legacy.ini")),
                   QSettings::IniFormat);
  legacy.setValue(QStringLiteral("lang"), QStringLiteral("en_US"));
  legacy.sync();

  // When settings.json does not exist yet, fallback to legacy QSettings("lang")
  AppConfig cfg;
  QCOMPARE(ConfigRepository::resolveStartupLocale(cfg, false, &legacy,
                                                  QStringLiteral("pt_BR")),
           QStringLiteral("en_US"));

  // Once settings.json exists with "auto" (""), honor system locale
  QCOMPARE(ConfigRepository::resolveStartupLocale(cfg, true, &legacy,
                                                  QStringLiteral("pt_BR")),
           QStringLiteral("pt_BR"));

  // Explicit language in settings.json always wins
  cfg.general.language = QStringLiteral("en_US");
  QCOMPARE(ConfigRepository::resolveStartupLocale(cfg, true, &legacy,
                                                  QStringLiteral("pt_BR")),
           QStringLiteral("en_US"));
}

void SettingsAndConfigTests::
    catalogRepositorySavePreservesCommandsAndDeduplicatesMirrors() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  const QString dataDir = tmp.filePath(QStringLiteral("data"));
  QVERIFY(DataBootstrap::initialize(dataDir, true, false).ok);

  const QString primaryDir = tmp.filePath(QStringLiteral("media/pop"));
  const QString mirrorDir1 = tmp.filePath(QStringLiteral("mirror1/pop"));
  const QString mirrorDir2 = tmp.filePath(QStringLiteral("mirror2/pop"));
  QVERIFY(QDir().mkpath(primaryDir));
  QVERIFY(QDir().mkpath(mirrorDir1));
  QVERIFY(QDir().mkpath(mirrorDir2));

  FolderItem pop;
  pop.id = QStringLiteral("pop-nacional");
  pop.title = QStringLiteral("Pop Nacional");
  pop.type = MediaType::Music;
  pop.path = primaryDir;
  pop.mirrorPaths = {primaryDir, mirrorDir1, mirrorDir1, mirrorDir2,
                     QStringLiteral("   ")};

  FolderItem noIdFolder;
  noIdFolder.title = QStringLiteral("Vinhetas Especiais!");
  noIdFolder.type = MediaType::Jingle;
  noIdFolder.path = mirrorDir2;

  QString err;
  QVERIFY2(CatalogRepository::saveFolders(dataDir, {pop, noIdFolder}, &err),
           qPrintable(err));

  const QVector<FolderItem> loaded = CatalogRepository::loadFolders(dataDir);
  QCOMPARE(loaded.size(), 3); // 2 media folders + 1 preserved command folder

  QCOMPARE(loaded[0].id, QStringLiteral("pop-nacional"));
  QCOMPARE(loaded[0].type, MediaType::Music);
  QCOMPARE(loaded[0].mirrorPaths.size(), 2);
  QCOMPARE(loaded[0].mirrorPaths[0], QDir::cleanPath(mirrorDir1));
  QCOMPARE(loaded[0].mirrorPaths[1], QDir::cleanPath(mirrorDir2));

  QCOMPARE(loaded[1].id, QStringLiteral("vinhetas-especiais"));
  QCOMPARE(loaded[1].type, MediaType::Jingle);

  // Command folder preserved from bootstrap catalog.json
  QVERIFY(loaded[2].isCommandFolder());
  QCOMPARE(loaded[2].id, QStringLiteral("comandos-playlist"));
  QCOMPARE(loaded[2].items.size(), 1);
  QCOMPARE(loaded[2].items[0].commandType, CommandType::Pause);
}

void SettingsAndConfigTests::settingsDialogSidebarAndTodoPages() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  const QString dataDir = tmp.filePath(QStringLiteral("data"));
  QVERIFY(DataBootstrap::initialize(dataDir).ok);

  AppConfig initialCfg = ConfigRepository::defaultConfig();
  initialCfg.general.language = QStringLiteral("pt_BR");
  SettingsDialog dlg(dataDir, initialCfg, QStringLiteral("pt_BR"));
  QVERIFY(!dlg.isModal());
  QCOMPARE(dlg.sectionCount(), 7);
  QCOMPARE(dlg.currentSectionIndex(), SettingsDialog::SectionGeneral);

  auto *stack = dlg.findChild<QStackedWidget *>(
      QStringLiteral("settingsPageStack"));
  QVERIFY(stack != nullptr);
  QCOMPARE(stack->count(), 7);

  // Navigate across all 7 sections
  for (int i = 0; i < 7; ++i) {
    dlg.selectSection(i);
    QCOMPARE(dlg.currentSectionIndex(), i);
    QCOMPARE(stack->currentIndex(), i);
  }

  // Verify Playlist page is active and editable
  auto *spinBlocks =
      dlg.findChild<QSpinBox *>(QStringLiteral("spinFutureBlocks"));
  auto *spinHistory =
      dlg.findChild<QSpinBox *>(QStringLiteral("spinFinishedHistory"));
  auto *editServerUrl =
      dlg.findChild<QLineEdit *>(QStringLiteral("editTodoServerUrl"));
  auto *tableShortcuts =
      dlg.findChild<QTableWidget *>(QStringLiteral("tableTodoShortcuts"));
  auto *editObsUrl =
      dlg.findChild<QLineEdit *>(QStringLiteral("editTodoObsUrl"));

  QVERIFY(spinBlocks != nullptr);
  QVERIFY(spinHistory != nullptr);
  QVERIFY(editServerUrl != nullptr);
  QVERIFY(tableShortcuts != nullptr);
  QVERIFY(editObsUrl != nullptr);

  QCOMPARE(PlaylistConfig::kMinFutureBlocksCount, 4);
  QCOMPARE(spinBlocks->minimum(), PlaylistConfig::kMinFutureBlocksCount);
  QCOMPARE(spinBlocks->value(), 4);
  QCOMPARE(spinHistory->value(), 10);
  QVERIFY(spinBlocks->isEnabled());
  QVERIFY(spinHistory->isEnabled());
  QVERIFY(!editServerUrl->isEnabled());
  QVERIFY(!tableShortcuts->isEnabled());
  QVERIFY(!editObsUrl->isEnabled());

  // Verify inline "ToDo" labels exist on the remaining 3 ToDo pages
  const QStringList todoPageNames = {
      QStringLiteral("pageServerTodo"),
      QStringLiteral("pageShortcutsTodo"),
      QStringLiteral("pageIntegrationsTodo")};
  for (const QString &pageName : todoPageNames) {
    auto *page = dlg.findChild<QWidget *>(pageName);
    QVERIFY2(page != nullptr, qPrintable(pageName));
    bool foundTodoLabel = false;
    const auto labels = page->findChildren<QLabel *>();
    for (const QLabel *lbl : labels) {
      if (lbl->text() == QLatin1String("ToDo")) {
        foundTodoLabel = true;
        break;
      }
    }
    QVERIFY2(foundTodoLabel, qPrintable(pageName));
  }
}

void SettingsAndConfigTests::
    settingsDialogWindowControlsCancelAndRelativeDataDir() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  const QString dataDir = tmp.filePath(QStringLiteral("data"));
  QVERIFY(DataBootstrap::initialize(dataDir).ok);

  // Relative display path helper
  QCOMPARE(AppPaths::displayDataDir(nullptr, QString()),
           QStringLiteral("../data"));
  QCOMPARE(AppPaths::displayDataDir(nullptr, QStringLiteral("./custom/data")),
           QStringLiteral("custom/data"));

  SettingsDialog dlg(dataDir, ConfigRepository::defaultConfig(),
                     QStringLiteral("pt_BR"), QStringLiteral("../data"));

  // Independent top-level Window with Minimize & Maximize hints enabled
  QVERIFY(dlg.parentWidget() == nullptr);
  QCOMPARE(dlg.windowFlags() & Qt::WindowType_Mask, Qt::Window);
  QVERIFY(dlg.windowFlags().testFlag(Qt::WindowMinimizeButtonHint));
  QVERIFY(dlg.windowFlags().testFlag(Qt::WindowMaximizeButtonHint));

  // Relative path shown in line edit, full path in tooltip
  auto *editDataDir = dlg.findChild<QLineEdit *>(QStringLiteral("editDataDir"));
  QVERIFY(editDataDir != nullptr);
  QCOMPARE(editDataDir->text(), QStringLiteral("../data"));
  QCOMPARE(editDataDir->toolTip(), dataDir);

  // Catalog detail panel is wrapped in a scroll area
  auto *catalogScroll = dlg.findChild<QScrollArea *>(
      QStringLiteral("catalogDetailScrollArea"));
  QVERIFY(catalogScroll != nullptr);

  // Cancel button closes the dialog cleanly
  dlg.show();
  QVERIFY(dlg.isVisible());
  auto *btnCancel =
      dlg.findChild<QPushButton *>(QStringLiteral("btnCancelSettings"));
  QVERIFY(btnCancel != nullptr);
  btnCancel->click();
  QVERIFY(!dlg.isVisible());
}

void SettingsAndConfigTests::settingsDialogSaveGeneralAudioAndCatalog() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  const QString dataDir = tmp.filePath(QStringLiteral("data"));
  QVERIFY(DataBootstrap::initialize(dataDir).ok);

  const QString dirPrimary = tmp.filePath(QStringLiteral("audio/rock"));
  const QString dirMirrorA = tmp.filePath(QStringLiteral("mirrorA/rock"));
  const QString dirMirrorB = tmp.filePath(QStringLiteral("mirrorB/rock"));
  QVERIFY(QDir().mkpath(dirPrimary));
  QVERIFY(QDir().mkpath(dirMirrorA));
  QVERIFY(QDir().mkpath(dirMirrorB));

  AppConfig initialCfg = ConfigRepository::defaultConfig();
  initialCfg.general.language = QStringLiteral("pt_BR");
  SettingsDialog dlg(dataDir, initialCfg, QStringLiteral("pt_BR"));
  QSignalSpy appliedSpy(&dlg, &SettingsDialog::settingsApplied);

  // 1. Edit General settings
  auto *langCombo = dlg.findChild<QComboBox *>(QStringLiteral("comboLanguage"));
  auto *restartNotice =
      dlg.findChild<QLabel *>(QStringLiteral("labelRestartNotice"));
  auto *modeCombo =
      dlg.findChild<QComboBox *>(QStringLiteral("comboStartupMode"));
  auto *confirmCheck =
      dlg.findChild<QCheckBox *>(QStringLiteral("checkConfirmClose"));
  QVERIFY(langCombo && restartNotice && modeCombo && confirmCheck);

  QVERIFY(restartNotice->isHidden());
  const int enIdx = langCombo->findData(QStringLiteral("en_US"));
  QVERIFY(enIdx >= 0);
  langCombo->setCurrentIndex(enIdx);
  QVERIFY(!restartNotice->isHidden());

  modeCombo->setCurrentIndex(
      modeCombo->findData(static_cast<int>(StartupWindowMode::FullScreen)));
  confirmCheck->setChecked(false);

  // 2. Edit Audio fade timings
  auto *nextFadeSpin =
      dlg.findChild<QSpinBox *>(QStringLiteral("spinManualNextFade"));
  auto *stopFadeSpin =
      dlg.findChild<QSpinBox *>(QStringLiteral("spinStopFade"));
  QVERIFY(nextFadeSpin && stopFadeSpin);
  nextFadeSpin->setValue(850);
  stopFadeSpin->setValue(2400);

  // 3. Add a catalog folder and two mirror paths, then reorder
  dlg.selectSection(SettingsDialog::SectionCatalog);
  auto *btnAddFolder =
      dlg.findChild<QPushButton *>(QStringLiteral("btnAddCatalogFolder"));
  auto *editTitle =
      dlg.findChild<QLineEdit *>(QStringLiteral("editFolderTitle"));
  auto *editPrimary =
      dlg.findChild<QLineEdit *>(QStringLiteral("editFolderPrimaryPath"));
  auto *btnMoveUp =
      dlg.findChild<QPushButton *>(QStringLiteral("btnMoveMirrorUp"));
  QVERIFY(btnAddFolder && editTitle && editPrimary && btnMoveUp);

  btnAddFolder->click();
  editTitle->setText(QStringLiteral("Rock Clássico"));
  emit editTitle->textEdited(editTitle->text());
  editPrimary->setText(dirPrimary);
  emit editPrimary->textEdited(editPrimary->text());

  dlg.catalogPage()->addMirrorPath(dirMirrorA);
  dlg.catalogPage()->addMirrorPath(dirMirrorB);
  btnMoveUp->click(); // Move mirrorB ahead of mirrorA

  // Verify listCatalogFolders uses FolderItemDelegate and groups with headers
  auto *folderList =
      dlg.findChild<QListWidget *>(QStringLiteral("listCatalogFolders"));
  QVERIFY(folderList != nullptr);
  QVERIFY(qobject_cast<FolderItemDelegate *>(folderList->itemDelegate()) !=
          nullptr);
  QCOMPARE(folderList->count(), 2); // 1 CategoryHeader ("MÚSICAS") + 1 Folder
  QCOMPARE(folderList->item(0)->data(FolderItemTypeRole).toInt(),
           static_cast<int>(FolderItemType::CategoryHeader));
  QCOMPARE(folderList->item(1)->data(FolderItemTypeRole).toInt(),
           static_cast<int>(FolderItemType::Folder));
  QCOMPARE(folderList->item(1)->text(), QStringLiteral("Rock Clássico"));

  // 4. Edit Playlist settings
  dlg.selectSection(SettingsDialog::SectionPlaylist);
  auto *spinBlocks =
      dlg.findChild<QSpinBox *>(QStringLiteral("spinFutureBlocks"));
  auto *spinHistory =
      dlg.findChild<QSpinBox *>(QStringLiteral("spinFinishedHistory"));
  QVERIFY(spinBlocks && spinHistory);
  spinBlocks->setValue(6);
  spinHistory->setValue(25);

  QVERIFY(dlg.isDirty());

  // Apply settings
  auto *btnApply =
      dlg.findChild<QPushButton *>(QStringLiteral("btnApplySettings"));
  QVERIFY(btnApply != nullptr);
  QVERIFY(btnApply->isEnabled());
  btnApply->click();

  QCOMPARE(appliedSpy.count(), 1);
  QCOMPARE(appliedSpy.at(0).at(1).toBool(), true); // catalogChanged
  QVERIFY(!dlg.isDirty());
  QVERIFY(!btnApply->isEnabled());

  // Verify settings.json on disk
  const AppConfig savedCfg = ConfigRepository::load(dataDir);
  QCOMPARE(savedCfg.general.language, QStringLiteral("en_US"));
  QCOMPARE(savedCfg.general.startupMode, StartupWindowMode::FullScreen);
  QCOMPARE(savedCfg.general.confirmOnCloseWhilePlaying, false);
  QCOMPARE(savedCfg.audio.manualNextFadeMs, 850);
  QCOMPARE(savedCfg.audio.stopFadeMs, 2400);
  QCOMPARE(savedCfg.playlist.futureBlocksCount, 6);
  QCOMPARE(savedCfg.playlist.finishedHistoryCount, 25);

  // Reset Playlist page to defaults
  dlg.playlistPage()->resetToDefaults();
  QCOMPARE(dlg.currentConfig().playlist.futureBlocksCount,
           PlaylistConfig::kDefaultFutureBlocksCount);
  QCOMPARE(dlg.currentConfig().playlist.finishedHistoryCount,
           PlaylistConfig::kDefaultFinishedHistoryCount);

  // Verify catalog.json on disk
  const QVector<FolderItem> savedFolders =
      CatalogRepository::loadFolders(dataDir);
  QCOMPARE(savedFolders.size(), 2); // Rock Clássico + preserved Command folder
  QCOMPARE(savedFolders[0].id, QStringLiteral("rock-classico"));
  QCOMPARE(savedFolders[0].title, QStringLiteral("Rock Clássico"));
  QCOMPARE(savedFolders[0].mirrorPaths.size(), 2);
  QCOMPARE(savedFolders[0].mirrorPaths[0], QDir::cleanPath(dirMirrorB));
  QCOMPARE(savedFolders[0].mirrorPaths[1], QDir::cleanPath(dirMirrorA));
  QVERIFY(savedFolders[1].isCommandFolder());
}

void SettingsAndConfigTests::settingsDialogPreservesDisconnectedAudioDevice() {
  QTemporaryDir tmp;
  QVERIFY(tmp.isValid());
  const QString dataDir = tmp.filePath(QStringLiteral("data"));
  QVERIFY(DataBootstrap::initialize(dataDir).ok);

  AppConfig cfg = ConfigRepository::defaultConfig();
  cfg.audio.cartWallDevice = {QStringLiteral("b2ZmbGluZS1kZXZpY2U="),
                              QStringLiteral("USB Studio Mixer")};

  SettingsDialog dlg(dataDir, cfg, QStringLiteral("pt_BR"));
  auto *cartCombo =
      dlg.findChild<QComboBox *>(QStringLiteral("comboCartWallDevice"));
  QVERIFY(cartCombo != nullptr);
  QVERIFY(cartCombo->currentText().contains(QStringLiteral("USB Studio Mixer")));

  const AppConfig readBack = dlg.currentConfig();
  QCOMPARE(readBack.audio.cartWallDevice.id,
           QStringLiteral("b2ZmbGluZS1kZXZpY2U="));
  QCOMPARE(readBack.audio.cartWallDevice.description,
           QStringLiteral("USB Studio Mixer"));
}

QTEST_MAIN(SettingsAndConfigTests)
#include "test_settings_and_config.moc"
