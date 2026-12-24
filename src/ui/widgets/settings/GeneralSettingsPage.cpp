#include "GeneralSettingsPage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QUrl>
#include <QVBoxLayout>

#include "core/config/ConfigRepository.h"
#include "ui/widgets/settings/SettingsUiHelpers.h"

GeneralSettingsPage::GeneralSettingsPage(QWidget *parent) : QWidget(parent) {
  auto *rootLayout = new QVBoxLayout(this);
  rootLayout->setContentsMargins(20, 20, 20, 20);
  rootLayout->setSpacing(14);

  auto *headerLabel = new QLabel(tr("Geral"), this);
  headerLabel->setProperty("pageTitle", true);
  rootLayout->addWidget(headerLabel);

  auto *subtitleLabel = new QLabel(
      tr("Idioma da interface, comportamento da janela e armazenamento local."),
      this);
  subtitleLabel->setProperty("mutedText", true);
  subtitleLabel->setWordWrap(true);
  rootLayout->addWidget(subtitleLabel);

  // Card 1: Idioma e Região
  QVBoxLayout *langCardLayout = nullptr;
  QWidget *langCard = SettingsUiHelpers::createCard(tr("Idioma da Interface"),
                                                    this, &langCardLayout);

  auto *langForm = new QFormLayout();
  langForm->setContentsMargins(0, 4, 0, 0);
  langForm->setSpacing(10);
  langForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

  m_languageCombo = new QComboBox(langCard);
  m_languageCombo->setObjectName(QStringLiteral("comboLanguage"));
  m_languageCombo->setMinimumHeight(34);
  m_languageCombo->addItem(tr("Automático (Idioma do sistema)"), QString());
  m_languageCombo->addItem(QStringLiteral("Português (Brasil)"),
                           QStringLiteral("pt_BR"));
  m_languageCombo->addItem(QStringLiteral("English (US)"),
                           QStringLiteral("en_US"));
  langForm->addRow(tr("Idioma"), m_languageCombo);
  langCardLayout->addLayout(langForm);

  m_restartNoticeLabel = new QLabel(
      tr("O novo idioma será aplicado completamente ao reiniciar o NaxStudio Flow."),
      langCard);
  m_restartNoticeLabel->setObjectName(QStringLiteral("labelRestartNotice"));
  m_restartNoticeLabel->setProperty("accentHint", true);
  m_restartNoticeLabel->setWordWrap(true);
  m_restartNoticeLabel->setVisible(false);
  langCardLayout->addWidget(m_restartNoticeLabel);

  rootLayout->addWidget(langCard);

  // Card 2: Comportamento da Janela e Segurança
  QVBoxLayout *windowCardLayout = nullptr;
  QWidget *windowCard = SettingsUiHelpers::createCard(
      tr("Janela e Segurança de Estúdio"), this, &windowCardLayout);

  auto *windowForm = new QFormLayout();
  windowForm->setContentsMargins(0, 4, 0, 0);
  windowForm->setSpacing(10);

  m_startupModeCombo = new QComboBox(windowCard);
  m_startupModeCombo->setObjectName(QStringLiteral("comboStartupMode"));
  m_startupModeCombo->setMinimumHeight(34);
  m_startupModeCombo->addItem(
      tr("Maximizado (Padrão)"),
      static_cast<int>(StartupWindowMode::Maximized));
  m_startupModeCombo->addItem(tr("Tela cheia"),
                              static_cast<int>(StartupWindowMode::FullScreen));
  m_startupModeCombo->addItem(tr("Janela normal"),
                              static_cast<int>(StartupWindowMode::Normal));
  windowForm->addRow(tr("Modo de inicialização"), m_startupModeCombo);
  windowCardLayout->addLayout(windowForm);

  m_confirmCloseCheck = new QCheckBox(
      tr("Confirmar antes de fechar enquanto a Playlist estiver no ar"),
      windowCard);
  m_confirmCloseCheck->setObjectName(QStringLiteral("checkConfirmClose"));
  windowCardLayout->addWidget(m_confirmCloseCheck);

  rootLayout->addWidget(windowCard);

  // Card 3: Diretório de Dados
  QVBoxLayout *storageCardLayout = nullptr;
  QWidget *storageCard = SettingsUiHelpers::createCard(
      tr("Armazenamento Local (data/)"), this, &storageCardLayout);

  auto *storageHint = new QLabel(
      tr("Diretório onde as configurações são armazenadas."),
      storageCard);
  storageHint->setProperty("mutedText", true);
  storageHint->setWordWrap(true);
  storageCardLayout->addWidget(storageHint);

  auto *dirRow = new QHBoxLayout();
  dirRow->setSpacing(8);

  m_dataDirEdit = new QLineEdit(storageCard);
  m_dataDirEdit->setObjectName(QStringLiteral("editDataDir"));
  m_dataDirEdit->setReadOnly(true);
  m_dataDirEdit->setMinimumHeight(34);

  m_btnOpenDataDir = new QPushButton(tr("Abrir pasta"), storageCard);
  m_btnOpenDataDir->setObjectName(QStringLiteral("btnOpenDataDir"));
  m_btnOpenDataDir->setCursor(Qt::PointingHandCursor);
  m_btnOpenDataDir->setMinimumHeight(34);

  dirRow->addWidget(m_dataDirEdit, 1);
  dirRow->addWidget(m_btnOpenDataDir);
  storageCardLayout->addLayout(dirRow);

  rootLayout->addWidget(storageCard);
  rootLayout->addStretch(1);

  connect(m_languageCombo, &QComboBox::currentIndexChanged, this,
          &GeneralSettingsPage::onLanguageChanged);
  connect(m_startupModeCombo, &QComboBox::currentIndexChanged, this, [this]() {
    if (!m_syncing) {
      emit changed();
    }
  });
  connect(m_confirmCloseCheck, &QCheckBox::toggled, this, [this]() {
    if (!m_syncing) {
      emit changed();
    }
  });
  connect(m_btnOpenDataDir, &QPushButton::clicked, this,
          &GeneralSettingsPage::onOpenDataDirClicked);
}

void GeneralSettingsPage::setConfig(const GeneralConfig &config,
                                    const QString &activeLocale,
                                    const QString &resolvedDataDir,
                                    const QString &displayDataDir) {
  m_syncing = true;
  m_activeLocale = activeLocale;
  m_dataDir = resolvedDataDir;
  m_displayDataDir = displayDataDir.trimmed().isEmpty()
                         ? resolvedDataDir
                         : displayDataDir.trimmed();

  const QString normLang =
      ConfigRepository::normalizeLanguageCode(config.language);
  const int langIdx = m_languageCombo->findData(normLang);
  m_languageCombo->setCurrentIndex(langIdx >= 0 ? langIdx : 0);

  const int modeIdx =
      m_startupModeCombo->findData(static_cast<int>(config.startupMode));
  m_startupModeCombo->setCurrentIndex(modeIdx >= 0 ? modeIdx : 0);

  m_confirmCloseCheck->setChecked(config.confirmOnCloseWhilePlaying);
  m_dataDirEdit->setText(m_displayDataDir);
  m_dataDirEdit->setToolTip(m_dataDir);
  m_btnOpenDataDir->setEnabled(!m_dataDir.trimmed().isEmpty());

  updateRestartNotice();
  m_syncing = false;
}

GeneralConfig GeneralSettingsPage::config() const {
  GeneralConfig cfg;
  cfg.language = m_languageCombo->currentData().toString();
  cfg.startupMode =
      static_cast<StartupWindowMode>(m_startupModeCombo->currentData().toInt());
  cfg.confirmOnCloseWhilePlaying = m_confirmCloseCheck->isChecked();
  return cfg;
}

void GeneralSettingsPage::resetToDefaults() {
  const GeneralConfig defaults = ConfigRepository::defaultConfig().general;
  setConfig(defaults, m_activeLocale, m_dataDir, m_displayDataDir);
  emit changed();
}

void GeneralSettingsPage::onLanguageChanged() {
  updateRestartNotice();
  if (!m_syncing) {
    emit changed();
  }
}

void GeneralSettingsPage::onOpenDataDirClicked() {
  if (!m_dataDir.isEmpty()) {
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_dataDir));
  }
}

void GeneralSettingsPage::updateRestartNotice() {
  AppConfig preview;
  preview.general.language = m_languageCombo->currentData().toString();
  const QString effective = ConfigRepository::resolveStartupLocale(preview, true);
  const bool differs = !m_activeLocale.isEmpty() &&
                       effective.compare(m_activeLocale, Qt::CaseInsensitive) != 0;
  m_restartNoticeLabel->setVisible(differs);
}
