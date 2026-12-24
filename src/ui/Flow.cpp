#include "Flow.h"
#include "ui_Flow.h"

#include <QJsonArray>
#include <QJsonObject>

#include "core/cartwall/CartWallTableModel.h"
#include "core/config/ConfigRepository.h"
#include "core/playlist/PlaylistBlockSync.h"
#include "core/playlist/PlaylistManager.h"
#include "core/storage/AppPaths.h"
#include "core/storage/BlockStorageWorker.h"
#include "core/storage/DataBootstrap.h"
#include "core/storage/MediaPathResolver.h"
#include "ui/widgets/cartwall/CartWallItemDelegate.h"
#include "ui/widgets/cartwall/CartWallView.h"
#include "ui/widgets/editor/MixEditor.h"
#include "ui/widgets/playlist/OpenScheduleDialog.h"
#include "ui/widgets/playlist/PlaylistItemDelegate.h"
#include "ui/widgets/playlist/PlaylistView.h"
#include "ui/widgets/settings/SettingsDialog.h"

#include <QGridLayout>

#include <QDateTime>
#include <QFileInfo>
#include <QMessageBox>
#include <QMouseEvent>
#include <QTimer>
#include <QTranslator>

#include <QDebug>

#include <QLocale>

Flow::Flow(QWidget *parent) : QMainWindow(parent), ui(new Ui::Flow) {
  ui->setupUi(this);
  QString version = QStringLiteral(APP_VERSION);
  this->setWindowTitle("NaxStudio Flow " + version);

  this->setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::TabPosition::North);
  this->ui->DockTop->setTitleBarWidget(new QWidget());
  // this->ui->DockTop->setTitleBarWidget(nullptr);

  m_dataDir = AppPaths::resolveDataDir(this->settings);
  const DataBootstrapResult bootstrapRes = DataBootstrap::initialize(m_dataDir);
  if (!bootstrapRes.ok) {
    qWarning() << "DataBootstrap failed:" << bootstrapRes.errorMessage;
  }

  bool configLoadedFromDisk = false;
  QString configLoadError;
  m_appConfig = ConfigRepository::load(m_dataDir, &configLoadError,
                                       &configLoadedFromDisk);
  if (!configLoadError.isEmpty()) {
    qWarning() << "Config load warning:" << configLoadError;
  }
  m_activeLocale = ConfigRepository::resolveStartupLocale(
      m_appConfig, configLoadedFromDisk, this->settings);

  m_resolvedMediaPathCache.setMaxCost(4096);
  m_mediaCacheClock.start();

  this->catalogWidget = new CatalogWidget(this);
  connect(this->catalogWidget, &CatalogWidget::foldersRefreshed, this,
          [this]() { m_resolvedMediaPathCache.clear(); });
  this->catalogWidget->setDatabasePath(m_dataDir);
  this->ui->DocCatalogWidget->layout()->addWidget(this->catalogWidget);

  // this->showFullScreen();
  // this->showMaximized();

  this->updateClock();
  QTimer *clockTimer = new QTimer(this);
  connect(clockTimer, &QTimer::timeout, this, &Flow::updateClock);
  clockTimer->start(1000);

  this->ui->selectProfile->hide();

  this->playlistManager = new PlaylistManager(this);
  this->playlistManager->setMediaPathResolver(
      [this](const QString &path) { return resolveMediaPath(path); });
  connect(this->playlistManager, &PlaylistManager::playbackError, this,
          [this](int, const QString &) { m_resolvedMediaPathCache.clear(); });

  m_blockStorageWorker = std::make_unique<BlockStorageWorker>(m_dataDir);
  m_playlistBlockSync = new PlaylistBlockSync(
      this->playlistManager->model(), m_blockStorageWorker.get(), this);
  connect(m_playlistBlockSync, &PlaylistBlockSync::persistenceError, this,
          [](const QString &message) {
            qWarning() << "Block persistence error:" << message;
          });
  connect(m_playlistBlockSync, &PlaylistBlockSync::windowLoadReady, this,
          &Flow::onScheduleWindowReady);
  connect(m_playlistBlockSync, &PlaylistBlockSync::windowLoadFailed, this,
          &Flow::onScheduleWindowFailed);
  m_playlistBlockSync->attachPlaylistManager(this->playlistManager);

  this->playlistDelegate = new PlaylistItemDelegate(this);
  this->ui->playlistView->setModel(this->playlistManager->model());
  this->ui->playlistView->setItemDelegate(this->playlistDelegate);

  connect(this->ui->btnPlay, &QPushButton::clicked, this->playlistManager,
          &PlaylistManager::play);
  connect(this->ui->btnPause, &QPushButton::clicked, this->playlistManager,
          &PlaylistManager::pause);
  connect(this->ui->btnStop, &QPushButton::clicked, this->playlistManager,
          &PlaylistManager::stop);
  connect(this->ui->btnNext, &QPushButton::clicked, this->playlistManager,
          &PlaylistManager::next);

  connect(this->playlistManager, &PlaylistManager::statusChanged, this,
          &Flow::updateTransportButtons);
  connect(this->playlistManager, &PlaylistManager::currentItemChanged, this,
          [this](int row, const QUuid &) {
            const QModelIndex idx =
                this->playlistManager->model()->index(row, 0);
            if (idx.isValid()) {
              this->ui->playlistView->scrollTo(
                  idx, QAbstractItemView::EnsureVisible);
            }
          });
  connect(this->ui->playlistView, &PlaylistView::mixEditorRequested, this,
          &Flow::openMixEditorForPlaylistItem);

  connect(this->ui->btnSettings, &QPushButton::clicked, this,
          &Flow::openSettingsDialog);
  connect(this->ui->btnOpenSchedule, &QPushButton::clicked, this,
          &Flow::openScheduleDialog);

  this->applyAppConfig(m_appConfig);
  this->updateTransportButtons(this->playlistManager->status());

  const QDateTime startupNow = QDateTime::currentDateTime();
  m_pendingScheduleStopPlayback = false;
  m_pendingScheduleLoadReqId = m_playlistBlockSync->requestLoadWindowFromTime(
      startupNow.date(), startupNow.time(),
      m_appConfig.playlist.futureBlocksCount,
      BlockTimeMatchMode::OngoingOrFirst);

  auto *cartWallModel = new CartWallTableModel(this);
  cartWallModel->setColumnCount(this->ui->cartWallColumns->value());
  cartWallModel->loadMockData();

  auto *cartWallView = new CartWallView(this->ui->DocCartWallWidget);
  cartWallView->setObjectName("cartWallView");
  cartWallView->setModel(cartWallModel);
  cartWallView->setItemDelegate(new CartWallItemDelegate(cartWallView));
  this->ui->DocCartWallWidget->layout()->addWidget(cartWallView);

  connect(this->ui->cartWallColumns, &QSpinBox::valueChanged, cartWallView,
          &CartWallView::setColumnCount);
  connect(cartWallView, &CartWallView::slotTriggered, this,
          [](int index) { qInfo() << "Cart slot triggered:" << index; });

  restoreLayout();
}

Flow::~Flow() {
  if (this->m_settingsDialog) {
    delete this->m_settingsDialog;
  }
  if (m_playlistBlockSync) {
    m_playlistBlockSync->disconnect(this);
    m_playlistBlockSync->flushAndShutdown();
    delete m_playlistBlockSync;
    m_playlistBlockSync = nullptr;
  }
  m_blockStorageWorker.reset();
  saveLayout();
  delete ui;
}

void Flow::saveLayout() { this->settings->setValue("layout", saveState()); }

void Flow::restoreLayout() {
  QByteArray layoutData = this->settings->value("layout").toByteArray();
  if (!layoutData.isEmpty()) {
    restoreState(layoutData);
  }
}

void Flow::updateClock() {
  const QDateTime currentTime = QDateTime::currentDateTime();

  this->ui->clock->setText(currentTime.toString(QStringLiteral("hh:mm:ss")));
  if (currentTime.date() != m_lastDisplayedDate) {
    m_lastDisplayedDate = currentTime.date();
    const QLocale locale;
    if (locale.language() == QLocale::Portuguese) {
      this->ui->date->setText(locale.toString(
          currentTime, QStringLiteral("dddd, dd 'de' MMMM 'de' yyyy")));
    } else {
      this->ui->date->setText(
          locale.toString(currentTime.date(), QLocale::LongFormat));
    }
  }

  if (this->playlistManager && this->playlistManager->model() &&
      this->playlistManager->status() != PlaylistStatus::Playing) {
    this->playlistManager->model()->refreshEstimatedTimes();
  }
}

void Flow::on_btnFull_clicked() {
  if (this->isFullScreen()) {
    // this->showNormal();
    this->showMaximized();
  } else {
    this->showFullScreen();
  }
}

void Flow::changeEvent(QEvent *event) {
  if (event->type() == QEvent::WindowStateChange) {
    if (isFullScreen()) {
      this->ui->btnFull->setIcon(QIcon(":/images/icons/full-screen-exit.svg"));
    } else {
      this->ui->btnFull->setIcon(QIcon(":/images/icons/full-screen.svg"));
    }
  }
}

void Flow::closeEvent(QCloseEvent *event) {
  if (m_appConfig.general.confirmOnCloseWhilePlaying && this->playlistManager &&
      this->playlistManager->status() == PlaylistStatus::Playing) {
    const auto reply = QMessageBox::question(
        this, tr("Playlist no ar"),
        tr("A Playlist está em reprodução no momento. Tem certeza de que deseja fechar o NaxStudio Flow?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
      event->ignore();
      return;
    }
  }
  if (this->m_settingsDialog && !this->m_settingsDialog->close()) {
    event->ignore();
    return;
  }
  if (this->m_mixEditor) {
    this->m_mixEditor->close();
  }
  if (this->playlistManager) {
    this->playlistManager->stopImmediate();
    if (this->playlistManager->model()) {
      this->playlistManager->model()->cancelDurationProbes();
    }
  }
  if (m_playlistBlockSync) {
    m_playlistBlockSync->flushAndShutdown();
  }
  saveLayout();
  QMainWindow::closeEvent(event);
}

void Flow::openScheduleDialog() {
  OpenScheduleDialog dlg(QDate::currentDate(), QTime::currentTime(),
                         m_appConfig.playlist.futureBlocksCount,
                         m_appConfig.playlist.futureBlocksCount, this);
  if (dlg.exec() != QDialog::Accepted) {
    return;
  }

  if (this->playlistManager &&
      this->playlistManager->status() != PlaylistStatus::Stopped) {
    const auto reply = QMessageBox::question(
        this, tr("Abrir programação"),
        tr("A Playlist está ativa no momento. Abrir uma nova programação irá interromper a reprodução atual. Deseja continuar?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
      return;
    }
  }

  if (!m_playlistBlockSync) {
    return;
  }

  this->ui->btnOpenSchedule->setEnabled(false);
  m_pendingScheduleStopPlayback = true;
  m_pendingScheduleLoadReqId = m_playlistBlockSync->requestLoadWindowFromTime(
      dlg.selectedDate(), dlg.selectedTime(), dlg.blockCount(),
      BlockTimeMatchMode::Closest);
  if (m_pendingScheduleLoadReqId == 0) {
    m_pendingScheduleStopPlayback = false;
    this->ui->btnOpenSchedule->setEnabled(true);
  }
}

void Flow::onScheduleWindowReady(quint64 requestId,
                                 const QVector<ScheduleBlock> &blocks) {
  if (requestId != m_pendingScheduleLoadReqId) {
    return;
  }
  m_pendingScheduleLoadReqId = 0;
  const bool stopPlayback = m_pendingScheduleStopPlayback;
  m_pendingScheduleStopPlayback = false;
  this->ui->btnOpenSchedule->setEnabled(true);

  if (stopPlayback) {
    if (this->m_mixEditor) {
      this->m_mixEditor->close();
    }
    if (this->playlistManager) {
      this->playlistManager->stopImmediate();
    }
  }

  if (m_playlistBlockSync) {
    m_playlistBlockSync->applyLoadedBlocks(blocks);
    this->ui->playlistView->scrollToTop();
  }
}

void Flow::onScheduleWindowFailed(quint64 requestId, const QString &error) {
  if (requestId != m_pendingScheduleLoadReqId) {
    return;
  }
  m_pendingScheduleLoadReqId = 0;
  const bool wasManualOpen = m_pendingScheduleStopPlayback;
  m_pendingScheduleStopPlayback = false;
  this->ui->btnOpenSchedule->setEnabled(true);

  qWarning() << "Schedule load failed:" << error;
  if (wasManualOpen) {
    QMessageBox::warning(
        this, tr("Abrir programação"),
        tr("Não foi possível carregar a programação solicitada.\n%1")
            .arg(error));
  }
}

void Flow::openSettingsDialog() {
  if (!this->m_settingsDialog) {
    this->m_settingsDialog = new SettingsDialog(
        m_dataDir, m_appConfig, m_activeLocale,
        AppPaths::displayDataDir(this->settings), nullptr);
    this->m_settingsDialog->setAttribute(Qt::WA_DeleteOnClose, true);
    connect(this->m_settingsDialog, &SettingsDialog::settingsApplied, this,
            &Flow::onSettingsApplied);
  }
  if (this->m_settingsDialog->isMinimized()) {
    this->m_settingsDialog->showNormal();
  } else {
    this->m_settingsDialog->show();
  }
  this->m_settingsDialog->raise();
  this->m_settingsDialog->activateWindow();
}

void Flow::onSettingsApplied(const AppConfig &config, bool catalogChanged) {
  m_appConfig = config;
  applyAppConfig(m_appConfig);

  if (catalogChanged) {
    m_resolvedMediaPathCache.clear();
    if (this->catalogWidget) {
      this->catalogWidget->refreshFolders();
    }
  }
}

void Flow::applyAppConfig(const AppConfig &config) {
  if (this->playlistManager) {
    const QAudioDevice playlistDev =
        ConfigRepository::resolveAudioDevice(config.audio.playlistDevice);
    this->playlistManager->setAudioOutputDevice(playlistDev);
    this->playlistManager->setManualNextFadeMs(config.audio.manualNextFadeMs);
    this->playlistManager->setStopFadeMs(config.audio.stopFadeMs);
  }

  if (this->m_mixEditor) {
    const QAudioDevice cueDev =
        ConfigRepository::resolveAudioDevice(config.audio.cueDevice);
    this->m_mixEditor->setAudioOutputDevice(cueDev);
  }

  if (m_playlistBlockSync) {
    m_playlistBlockSync->setWindowConfig(config.playlist.futureBlocksCount,
                                         config.playlist.finishedHistoryCount);
  }
}

void Flow::openMixEditorForPlaylistItem(const QUuid &itemUuid) {
  if (!this->playlistManager || !this->playlistManager->model() ||
      itemUuid.isNull()) {
    return;
  }

  if (!this->m_mixEditor) {
    this->m_mixEditor = new MixEditor(this);
    this->m_mixEditor->setAttribute(Qt::WA_DeleteOnClose, true);
    this->m_mixEditor->setMediaPathResolver(
        [this](const QString &path) { return resolveMediaPath(path); });
    this->m_mixEditor->setAudioOutputDevice(
        ConfigRepository::resolveAudioDevice(m_appConfig.audio.cueDevice));
  }

  if (!this->m_mixEditor->loadPlaylistItem(this->playlistManager->model(),
                                           itemUuid)) {
    return;
  }

  this->m_mixEditor->show();
  this->m_mixEditor->raise();
  this->m_mixEditor->activateWindow();
}

void Flow::updateTransportButtons(PlaylistStatus status) {
  switch (status) {
  case PlaylistStatus::Stopped:
    this->ui->btnPlay->setEnabled(true);
    this->ui->btnPause->setEnabled(false);
    this->ui->btnStop->setEnabled(false);
    this->ui->btnNext->setEnabled(true);
    break;
  case PlaylistStatus::Playing:
    this->ui->btnPlay->setEnabled(false);
    this->ui->btnPause->setEnabled(true);
    this->ui->btnStop->setEnabled(true);
    this->ui->btnNext->setEnabled(true);
    break;
  case PlaylistStatus::Paused:
    this->ui->btnPlay->setEnabled(true);
    this->ui->btnPause->setEnabled(false);
    this->ui->btnStop->setEnabled(true);
    this->ui->btnNext->setEnabled(true);
    break;
  }
}

bool Flow::eventFilter(QObject *watched, QEvent *event) {
  return QMainWindow::eventFilter(watched, event);
}

QString Flow::resolveMediaPath(const QString &path) const {
  if (path.isEmpty() || !this->catalogWidget ||
      !this->catalogWidget->folderModel()) {
    return path;
  }

  constexpr qint64 kPositiveCacheTtlMs = 4000;
  constexpr qint64 kNegativeCacheTtlMs = 5000;
  const qint64 nowMs =
      m_mediaCacheClock.isValid() ? m_mediaCacheClock.elapsed() : 0;

  if (CachedMediaPath *cached = m_resolvedMediaPathCache.object(path)) {
    const qint64 ttlMs =
        cached->found ? kPositiveCacheTtlMs : kNegativeCacheTtlMs;
    if ((nowMs - cached->timestampMs) < ttlMs) {
      return cached->found ? cached->resolvedPath : path;
    }
    if (cached->found && QFileInfo::exists(cached->resolvedPath)) {
      cached->timestampMs = nowMs;
      return cached->resolvedPath;
    }
    m_resolvedMediaPathCache.remove(path);
  }

  const FolderListModel *folderModel = this->catalogWidget->folderModel();
  MediaFileResolution res;

  QString folderId;
  QString relativePath;
  if (MediaPathResolver::parseCatalogUri(path, folderId, relativePath)) {
    const FolderItem *folder = folderModel->mediaFolderById(folderId);
    if (folder) {
      res = MediaPathResolver::resolveCatalogUriInFolder(*folder, relativePath);
    }
  } else {
    res = MediaPathResolver::resolveMediaFile(path, folderModel->mediaFolders());
  }

  auto *entry = new CachedMediaPath{res.found ? res.resolvedPath : QString(),
                                    res.found, nowMs};
  m_resolvedMediaPathCache.insert(path, entry);
  return res.found ? res.resolvedPath : path;
}
