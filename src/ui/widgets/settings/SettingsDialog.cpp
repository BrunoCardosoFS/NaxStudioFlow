#include "SettingsDialog.h"

#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include "core/catalog/CatalogRepository.h"
#include "core/config/ConfigRepository.h"
#include "ui/widgets/settings/AudioSettingsPage.h"
#include "ui/widgets/settings/CatalogSettingsPage.h"
#include "ui/widgets/settings/GeneralSettingsPage.h"
#include "ui/widgets/settings/PlaylistSettingsPage.h"
#include "ui/widgets/settings/TodoSettingsPages.h"

namespace {
class SettingsNavDelegate : public QStyledItemDelegate {
public:
  explicit SettingsNavDelegate(QObject *parent = nullptr)
      : QStyledItemDelegate(parent) {}

  QSize sizeHint(const QStyleOptionViewItem &option,
                 const QModelIndex &index) const override {
    Q_UNUSED(index);
    return QSize(option.rect.width(), 34);
  }

  void paint(QPainter *painter, const QStyleOptionViewItem &option,
             const QModelIndex &index) const override {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRect rect = option.rect.adjusted(2, 2, -2, -2);

    QColor bgColor(QStringLiteral("#2D3340"));
    if (option.state & QStyle::State_Selected) {
      bgColor = QColor(QStringLiteral("#3E4A5E"));
    } else if (option.state & QStyle::State_MouseOver) {
      bgColor = QColor(QStringLiteral("#333A48"));
    }

    painter->setBrush(bgColor);
    painter->setPen(Qt::NoPen);
    painter->drawRoundedRect(rect, 6, 6);

    const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
    const QRect iconRect(rect.left() + 6, rect.top() + (rect.height() - 16) / 2,
                         16, 16);
    if (!icon.isNull()) {
      icon.paint(painter, iconRect);
    }

    QFont font = option.font;
    font.setPixelSize(11);
    font.setBold(false);
    painter->setFont(font);
    painter->setPen(QColor(QStringLiteral("#FFFFFF")));

    const int textLeft = iconRect.right() + 6;
    const int textWidth = qMax(0, rect.right() - textLeft - 6);
    const QRect textRect(textLeft, rect.top(), textWidth, rect.height());

    const QFontMetrics fm(font);
    const QString title = index.data(Qt::DisplayRole).toString();
    const QString elided = fm.elidedText(title, Qt::ElideRight, textWidth);
    painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, elided);

    painter->restore();
  }
};
} // namespace

SettingsDialog::SettingsDialog(const QString &dataDir,
                               const AppConfig &initialConfig,
                               const QString &activeLocale,
                               const QString &displayDataDir, QWidget *parent)
    : QDialog(parent), m_dataDir(dataDir),
      m_displayDataDir(displayDataDir.trimmed().isEmpty()
                           ? dataDir
                           : displayDataDir.trimmed()),
      m_activeLocale(activeLocale), m_savedConfig(initialConfig) {
  setWindowFlags(
      (windowFlags() & ~Qt::WindowType_Mask & ~Qt::WindowContextHelpButtonHint) |
      Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
      Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint |
      Qt::WindowCloseButtonHint);
  setModal(false);
  setObjectName(QStringLiteral("SettingsDialog"));
  setWindowTitle(tr("NaxStudio Flow - Configurações"));
  setWindowIcon(QIcon(QStringLiteral(":/images/icons/config.svg")));
  resize(980, 660);
  setMinimumSize(820, 540);

  setupUi();
  applyStyleSheet();
  reloadFromDisk(initialConfig, activeLocale);
}

void SettingsDialog::setupUi() {
  auto *outerLayout = new QVBoxLayout(this);
  outerLayout->setContentsMargins(0, 0, 0, 0);
  outerLayout->setSpacing(0);

  // Main body: left vertical catalog-style sidebar + right stacked content
  auto *bodyWidget = new QWidget(this);
  bodyWidget->setObjectName(QStringLiteral("settingsBody"));
  auto *bodyLayout = new QHBoxLayout(bodyWidget);
  bodyLayout->setContentsMargins(10, 10, 0, 10);
  bodyLayout->setSpacing(4);

  auto *sidebar = new QWidget(bodyWidget);
  sidebar->setObjectName(QStringLiteral("settingsSidebar"));
  sidebar->setFixedWidth(180);

  auto *sidebarLayout = new QVBoxLayout(sidebar);
  sidebarLayout->setContentsMargins(6, 10, 6, 6);
  sidebarLayout->setSpacing(6);

  auto *sidebarTitle = new QLabel(tr("CONFIGURAÇÕES"), sidebar);
  sidebarTitle->setObjectName(QStringLiteral("sidebarTitle"));
  sidebarLayout->addWidget(sidebarTitle);

  m_sidebarList = new QListWidget(sidebar);
  m_sidebarList->setObjectName(QStringLiteral("settingsSidebarList"));
  m_sidebarList->setFocusPolicy(Qt::NoFocus);
  m_sidebarList->setSelectionMode(QAbstractItemView::SingleSelection);
  m_sidebarList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  m_sidebarList->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  m_sidebarList->setMouseTracking(true);
  m_sidebarList->viewport()->setMouseTracking(true);
  m_sidebarList->viewport()->setCursor(Qt::PointingHandCursor);
  m_sidebarList->setItemDelegate(new SettingsNavDelegate(m_sidebarList));

  struct NavItemDef {
    QString icon;
    QString label;
  };
  const QList<NavItemDef> navItems = {
      {QStringLiteral(":/images/icons/config.svg"), tr("Geral")},
      {QStringLiteral(":/images/icons/audio.svg"), tr("Áudio")},
      {QStringLiteral(":/images/icons/open.svg"), tr("Catálogo")},
      {QStringLiteral(":/images/icons/media-music.svg"), tr("Playlist")},
      {QStringLiteral(":/images/icons/save.svg"), tr("Servidor")},
      {QStringLiteral(":/images/icons/play.svg"), tr("Atalhos")},
      {QStringLiteral(":/images/icons/clock.svg"), tr("Integrações")},
  };

  for (const NavItemDef &def : navItems) {
    auto *item = new QListWidgetItem(QIcon(def.icon), def.label);
    m_sidebarList->addItem(item);
  }
  sidebarLayout->addWidget(m_sidebarList, 1);

  bodyLayout->addWidget(sidebar);

  // Stacked pages
  m_pageStack = new QStackedWidget(bodyWidget);
  m_pageStack->setObjectName(QStringLiteral("settingsPageStack"));

  m_generalPage = new GeneralSettingsPage(this);
  m_audioPage = new AudioSettingsPage(this);
  m_catalogPage = new CatalogSettingsPage(this);
  m_playlistPage = new PlaylistSettingsPage(this);

  m_pageStack->addWidget(wrapInScrollArea(m_generalPage));
  m_pageStack->addWidget(wrapInScrollArea(m_audioPage));
  m_pageStack->addWidget(m_catalogPage);
  m_pageStack->addWidget(wrapInScrollArea(m_playlistPage));
  m_pageStack->addWidget(wrapInScrollArea(
      TodoSettingsPages::createServerPage(m_savedConfig.server, this)));
  m_pageStack->addWidget(
      wrapInScrollArea(TodoSettingsPages::createShortcutsPage(this)));
  m_pageStack->addWidget(
      wrapInScrollArea(TodoSettingsPages::createIntegrationsPage(this)));

  bodyLayout->addWidget(m_pageStack, 1);
  outerLayout->addWidget(bodyWidget, 1);

  // Bottom horizontal divider
  auto *hDivider = new QFrame(this);
  hDivider->setObjectName(QStringLiteral("settingsDivider"));
  hDivider->setFixedHeight(1);
  outerLayout->addWidget(hDivider);

  // Footer action bar
  auto *footer = new QWidget(this);
  footer->setObjectName(QStringLiteral("settingsFooter"));
  auto *footerLayout = new QHBoxLayout(footer);
  footerLayout->setContentsMargins(16, 12, 16, 12);
  footerLayout->setSpacing(10);

  m_btnRestoreDefaults = new QPushButton(tr("Restaurar padrões"), footer);
  m_btnRestoreDefaults->setObjectName(QStringLiteral("btnRestoreDefaults"));
  m_btnRestoreDefaults->setCursor(Qt::PointingHandCursor);
  m_btnRestoreDefaults->setMinimumHeight(34);

  m_btnCancel = new QPushButton(tr("Cancelar"), footer);
  m_btnCancel->setObjectName(QStringLiteral("btnCancelSettings"));
  m_btnCancel->setCursor(Qt::PointingHandCursor);
  m_btnCancel->setMinimumHeight(34);

  m_btnApply = new QPushButton(tr("Aplicar"), footer);
  m_btnApply->setObjectName(QStringLiteral("btnApplySettings"));
  m_btnApply->setCursor(Qt::PointingHandCursor);
  m_btnApply->setMinimumHeight(34);

  m_btnSave = new QPushButton(tr("Salvar"), footer);
  m_btnSave->setObjectName(QStringLiteral("btnSaveSettings"));
  m_btnSave->setCursor(Qt::PointingHandCursor);
  m_btnSave->setMinimumHeight(34);
  m_btnSave->setIcon(QIcon(QStringLiteral(":/images/icons/save.svg")));

  footerLayout->addWidget(m_btnRestoreDefaults);
  footerLayout->addStretch(1);
  footerLayout->addWidget(m_btnCancel);
  footerLayout->addWidget(m_btnApply);
  footerLayout->addWidget(m_btnSave);
  outerLayout->addWidget(footer);

  connect(m_sidebarList, &QListWidget::currentRowChanged, this,
          &SettingsDialog::onSectionChanged);
  connect(m_generalPage, &GeneralSettingsPage::changed, this,
          &SettingsDialog::onPageModified);
  connect(m_audioPage, &AudioSettingsPage::changed, this,
          &SettingsDialog::onPageModified);
  connect(m_catalogPage, &CatalogSettingsPage::changed, this,
          &SettingsDialog::onPageModified);
  connect(m_playlistPage, &PlaylistSettingsPage::changed, this,
          &SettingsDialog::onPageModified);

  connect(m_btnRestoreDefaults, &QPushButton::clicked, this,
          &SettingsDialog::onRestoreDefaultsClicked);
  connect(m_btnCancel, &QPushButton::clicked, this,
          &SettingsDialog::onCancelClicked);
  connect(m_btnApply, &QPushButton::clicked, this,
          &SettingsDialog::onApplyClicked);
  connect(m_btnSave, &QPushButton::clicked, this,
          &SettingsDialog::onSaveClicked);

  m_sidebarList->setCurrentRow(SectionGeneral);
}

QWidget *SettingsDialog::wrapInScrollArea(QWidget *page) {
  auto *scroll = new QScrollArea(this);
  scroll->setObjectName(QStringLiteral("settingsScrollArea"));
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidget(page);
  return scroll;
}

void SettingsDialog::applyStyleSheet() {
  setStyleSheet(QStringLiteral(R"(
    #SettingsDialog, #settingsBody, #settingsPageStack,
    #settingsScrollArea, #settingsScrollArea > QWidget > QWidget,
    #catalogDetailScrollArea, #catalogDetailScrollHost {
      background-color: #191D24;
      color: #FFFFFF;
    }

    #settingsSidebar {
      background-color: #1F232C;
      border-radius: 10px;
    }

    #settingsFooter {
      background-color: #1F232C;
    }

    #settingsDivider {
      background-color: #2D3340;
      border: none;
    }

    #sidebarTitle {
      color: #7E91A8;
      font-size: 10px;
      font-weight: bold;
      padding-left: 6px;
    }

    #settingsSidebarList, #listCatalogFolders {
      background-color: #1F232C;
      border: none;
      border-radius: 10px;
      padding: 4px;
      outline: none;
    }

    #settingsSidebarList::item, #listCatalogFolders::item {
      border: none;
      padding: 0px;
    }

    QWidget[settingsCard="true"] {
      background-color: #1F232C;
      border: 1px solid #2D3340;
      border-radius: 10px;
    }

    QLabel {
      color: #FFFFFF;
      background-color: transparent;
    }

    QLabel[pageTitle="true"] {
      font-size: 15pt;
      font-weight: bold;
      color: #FFFFFF;
    }

    QLabel[cardTitle="true"] {
      font-size: 10.5pt;
      font-weight: bold;
      color: #FFFFFF;
    }

    QLabel[mutedText="true"] {
      color: #8E9EB5;
    }

    QLabel[accentHint="true"] {
      color: #FFA60A;
      font-weight: 500;
    }

    QLabel[todoTag="true"] {
      color: #FFA60A;
      font-size: 10pt;
      font-weight: bold;
    }

    QLineEdit, QComboBox, QSpinBox {
      background-color: #2D3340;
      color: #FFFFFF;
      border: 1px solid #3E4A5E;
      border-radius: 7px;
      padding: 4px 10px;
    }

    QLineEdit:focus, QComboBox:focus, QSpinBox:focus {
      border: 1px solid #FFA60A;
    }

    QLineEdit:read-only {
      color: #CBD5E1;
      background-color: #242934;
    }

    QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled {
      background-color: #242934;
      color: #6B788E;
      border-color: #2D3340;
    }

    QComboBox::drop-down {
      subcontrol-origin: padding;
      subcontrol-position: top right;
      width: 28px;
      border-left: 1px solid #1F232C;
    }

    QComboBox::down-arrow {
      image: url(":/images/icons/arrow-down.svg");
      width: 10px;
      height: 10px;
    }

    QComboBox QAbstractItemView {
      background-color: #1F232C;
      color: #FFFFFF;
      border: 1px solid #3E4A5E;
      selection-background-color: #3E4A5E;
      selection-color: #FFFFFF;
      outline: none;
    }

    QSpinBox::up-button, QSpinBox::down-button {
      subcontrol-origin: border;
      width: 22px;
      border: none;
      background-color: transparent;
    }

    QSpinBox::up-button {
      subcontrol-position: top right;
      border-top-right-radius: 7px;
    }

    QSpinBox::down-button {
      subcontrol-position: bottom right;
      border-bottom-right-radius: 7px;
    }

    QSpinBox::up-button:hover, QSpinBox::down-button:hover {
      background-color: #1F232C;
    }

    QSpinBox::up-arrow {
      image: url(":/images/icons/arrow-up.svg");
      width: 8px;
      height: 8px;
    }

    QSpinBox::down-arrow {
      image: url(":/images/icons/arrow-down.svg");
      width: 8px;
      height: 8px;
    }

    QCheckBox {
      color: #FFFFFF;
      spacing: 8px;
      background-color: transparent;
    }

    QCheckBox:disabled {
      color: #6B788E;
    }

    QCheckBox::indicator {
      width: 18px;
      height: 18px;
      border-radius: 5px;
      border: 1px solid #3E4A5E;
      background-color: #2D3340;
    }

    QCheckBox::indicator:checked {
      background-color: #FFA60A;
      border-color: #FFA60A;
    }

    QCheckBox::indicator:disabled {
      background-color: #242934;
      border-color: #2D3340;
    }

    QListWidget, QTableWidget {
      background-color: #191D24;
      color: #FFFFFF;
      border: 1px solid #2D3340;
      border-radius: 8px;
      padding: 4px;
      outline: none;
    }

    QListWidget::item {
      padding: 6px 8px;
      border-radius: 6px;
    }

    QListWidget::item:hover {
      background-color: #333A48;
    }

    QListWidget::item:selected {
      background-color: #3E4A5E;
      color: #FFFFFF;
    }

    QTableWidget:disabled {
      color: #6B788E;
      background-color: #1A1E26;
    }

    QHeaderView::section {
      background-color: #2D3340;
      color: #CBD5E1;
      border: none;
      padding: 6px 10px;
      font-weight: bold;
    }

    QPushButton {
      background-color: #2D3340;
      color: #FFFFFF;
      border: none;
      border-radius: 7px;
      padding: 6px 14px;
      font-weight: bold;
    }

    QPushButton:hover {
      background-color: #3E4A5E;
    }

    QPushButton:disabled {
      background-color: #242934;
      color: #6B788E;
    }

    #btnSaveSettings {
      background-color: #FFA60A;
      color: #000000;
    }

    #btnSaveSettings:hover {
      background-color: #CA8102;
    }

    #btnSaveSettings:disabled {
      background-color: #3B3222;
      color: #8E9EB5;
    }

    QScrollBar:vertical {
      background: #191D24;
      width: 10px;
      border-radius: 5px;
    }

    QScrollBar::handle:vertical {
      background: #3E4A5E;
      min-height: 24px;
      border-radius: 5px;
    }

    QScrollBar::handle:vertical:hover {
      background: #4F5D75;
    }

    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
      height: 0px;
    }
  )"));
}

void SettingsDialog::reloadFromDisk(const AppConfig &config,
                                    const QString &activeLocale) {
  m_savedConfig = config;
  m_activeLocale = activeLocale;

  m_generalPage->setConfig(config.general, activeLocale, m_dataDir,
                           m_displayDataDir);
  m_audioPage->setConfig(config.audio);
  m_catalogPage->setFolders(CatalogRepository::loadFolders(m_dataDir));
  m_playlistPage->setConfig(config.playlist);

  m_dirty = false;
  updateFooterButtons();
}

void SettingsDialog::selectSection(int index) {
  if (index >= 0 && index < m_sidebarList->count()) {
    m_sidebarList->setCurrentRow(index);
  }
}

int SettingsDialog::currentSectionIndex() const {
  return m_sidebarList ? m_sidebarList->currentRow() : -1;
}

int SettingsDialog::sectionCount() const {
  return m_sidebarList ? m_sidebarList->count() : 0;
}

AppConfig SettingsDialog::currentConfig() const {
  AppConfig cfg = m_savedConfig;
  cfg.general = m_generalPage->config();
  cfg.audio = m_audioPage->config();
  cfg.playlist = m_playlistPage->config();
  return cfg;
}

void SettingsDialog::onSectionChanged(int row) {
  if (row >= 0 && row < m_pageStack->count()) {
    m_pageStack->setCurrentIndex(row);
  }
  updateFooterButtons();
}

void SettingsDialog::onPageModified() {
  m_dirty = true;
  updateFooterButtons();
}

void SettingsDialog::onRestoreDefaultsClicked() {
  const int sec = currentSectionIndex();
  if (sec != SectionGeneral && sec != SectionAudio && sec != SectionPlaylist) {
    return;
  }

  const QString sectionName = (sec == SectionGeneral) ? tr("Geral")
                              : (sec == SectionAudio) ? tr("Áudio")
                                                      : tr("Playlist");
  const auto reply = QMessageBox::question(
      this, tr("Restaurar padrões"),
      tr("Deseja restaurar as configurações padrão da seção \"%1\"?")
          .arg(sectionName),
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
  if (reply != QMessageBox::Yes) {
    return;
  }

  if (sec == SectionGeneral) {
    m_generalPage->resetToDefaults();
  } else if (sec == SectionAudio) {
    m_audioPage->resetToDefaults();
  } else if (sec == SectionPlaylist) {
    m_playlistPage->resetToDefaults();
  }
}

void SettingsDialog::onApplyClicked() { persistChanges(); }

void SettingsDialog::onSaveClicked() {
  if (persistChanges()) {
    m_closingConfirmed = true;
    close();
  }
}

void SettingsDialog::onCancelClicked() { close(); }

bool SettingsDialog::persistChanges() {
  const bool catalogDirty = m_catalogPage->isModified();
  if (catalogDirty) {
    QString validationError;
    if (!m_catalogPage->validate(&validationError)) {
      selectSection(SectionCatalog);
      QMessageBox::warning(this, tr("Catálogo inválido"), validationError);
      return false;
    }
  }

  const AppConfig nextCfg = currentConfig();
  QString saveError;
  if (!ConfigRepository::save(m_dataDir, nextCfg, &saveError)) {
    QMessageBox::critical(
        this, tr("Erro ao salvar configurações"),
        tr("Não foi possível gravar data/config/settings.json.\n%1")
            .arg(saveError));
    return false;
  }

  if (catalogDirty) {
    QString catalogError;
    if (!CatalogRepository::saveFolders(
            m_dataDir, m_catalogPage->mediaFolders(), &catalogError)) {
      QMessageBox::critical(
          this, tr("Erro ao salvar catálogo"),
          tr("Não foi possível gravar data/catalog.json.\n%1")
              .arg(catalogError));
      return false;
    }
    m_catalogPage->markSaved();
  }

  m_savedConfig = nextCfg;
  m_dirty = false;
  updateFooterButtons();

  emit settingsApplied(m_savedConfig, catalogDirty);
  return true;
}

void SettingsDialog::updateFooterButtons() {
  const int sec = currentSectionIndex();
  const bool canRestore =
      (sec == SectionGeneral || sec == SectionAudio || sec == SectionPlaylist);
  m_btnRestoreDefaults->setEnabled(canRestore);
  m_btnApply->setEnabled(m_dirty);
}

void SettingsDialog::closeEvent(QCloseEvent *event) {
  if (!m_closingConfirmed && m_dirty) {
    const auto reply = QMessageBox::question(
        this, tr("Alterações não salvas"),
        tr("Existem alterações não salvas nas configurações. Deseja descartá-las e fechar?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
      event->ignore();
      return;
    }
  }
  m_closingConfirmed = false;
  QWidget::closeEvent(event);
}

void SettingsDialog::reject() { close(); }
