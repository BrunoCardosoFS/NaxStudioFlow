#include "AudioSettingsPage.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMediaDevices>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "core/config/ConfigRepository.h"
#include "ui/widgets/settings/SettingsUiHelpers.h"

namespace {
constexpr int kDeviceIdRole = Qt::UserRole;
constexpr int kDeviceDescRole = Qt::UserRole + 1;
} // namespace

AudioSettingsPage::AudioSettingsPage(QWidget *parent) : QWidget(parent) {
  m_mediaDevices = new QMediaDevices(this);

  auto *rootLayout = new QVBoxLayout(this);
  rootLayout->setContentsMargins(20, 20, 20, 20);
  rootLayout->setSpacing(14);

  auto *headerLabel = new QLabel(tr("Áudio"), this);
  headerLabel->setProperty("pageTitle", true);
  rootLayout->addWidget(headerLabel);

  auto *subtitleLabel = new QLabel(
      tr("Seleção das placas de som e tempos de fade da Playlist."), this);
  subtitleLabel->setProperty("mutedText", true);
  subtitleLabel->setWordWrap(true);
  rootLayout->addWidget(subtitleLabel);

  // Card 1: Roteamento de Placas de Som
  QVBoxLayout *routingLayout = nullptr;
  QHBoxLayout *routingHeader = nullptr;
  QWidget *routingCard = SettingsUiHelpers::createCard(
      tr("Roteamento de Saídas de Áudio"), this, &routingLayout,
      &routingHeader);

  m_btnRefreshDevices =
      new QPushButton(tr("Atualizar dispositivos"), routingCard);
  m_btnRefreshDevices->setObjectName(QStringLiteral("btnRefreshAudioDevices"));
  m_btnRefreshDevices->setCursor(Qt::PointingHandCursor);
  m_btnRefreshDevices->setMinimumHeight(30);
  routingHeader->addWidget(m_btnRefreshDevices);

  auto *routingForm = new QFormLayout();
  routingForm->setContentsMargins(0, 4, 0, 0);
  routingForm->setSpacing(10);
  routingForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

  m_playlistCombo = new QComboBox(routingCard);
  m_playlistCombo->setObjectName(QStringLiteral("comboPlaylistDevice"));
  m_playlistCombo->setMinimumHeight(34);

  m_cartWallCombo = new QComboBox(routingCard);
  m_cartWallCombo->setObjectName(QStringLiteral("comboCartWallDevice"));
  m_cartWallCombo->setMinimumHeight(34);

  m_cueCombo = new QComboBox(routingCard);
  m_cueCombo->setObjectName(QStringLiteral("comboCueDevice"));
  m_cueCombo->setMinimumHeight(34);

  routingForm->addRow(tr("Playlist (Principal)"), m_playlistCombo);
  routingForm->addRow(tr("Cartucheira"), m_cartWallCombo);
  routingForm->addRow(tr("Pré-escuta (CUE)"), m_cueCombo);
  routingLayout->addLayout(routingForm);

  rootLayout->addWidget(routingCard);

  // Card 2: Tempos de Fade da Playlist
  QVBoxLayout *fadeLayout = nullptr;
  QWidget *fadeCard = SettingsUiHelpers::createCard(
      tr("Transições e Fades da Playlist"), this, &fadeLayout);

  auto *fadeForm = new QFormLayout();
  fadeForm->setContentsMargins(0, 4, 0, 0);
  fadeForm->setSpacing(10);

  m_manualNextFadeSpin = new QSpinBox(fadeCard);
  m_manualNextFadeSpin->setObjectName(QStringLiteral("spinManualNextFade"));
  m_manualNextFadeSpin->setRange(
      0, static_cast<int>(AudioConfig::kMaxManualNextFadeMs));
  m_manualNextFadeSpin->setSingleStep(50);
  m_manualNextFadeSpin->setSuffix(QStringLiteral(" ms"));
  m_manualNextFadeSpin->setMinimumHeight(34);
  m_manualNextFadeSpin->setMinimumWidth(140);

  m_stopFadeSpin = new QSpinBox(fadeCard);
  m_stopFadeSpin->setObjectName(QStringLiteral("spinStopFade"));
  m_stopFadeSpin->setRange(0, static_cast<int>(AudioConfig::kMaxStopFadeMs));
  m_stopFadeSpin->setSingleStep(100);
  m_stopFadeSpin->setSuffix(QStringLiteral(" ms"));
  m_stopFadeSpin->setMinimumHeight(34);
  m_stopFadeSpin->setMinimumWidth(140);

  fadeForm->addRow(tr("Fade ao avançar manualmente (Next)"),
                   m_manualNextFadeSpin);
  fadeForm->addRow(tr("Fade ao parar reprodução (Stop)"), m_stopFadeSpin);
  fadeLayout->addLayout(fadeForm);

  rootLayout->addWidget(fadeCard);
  rootLayout->addStretch(1);

  connect(m_mediaDevices, &QMediaDevices::audioOutputsChanged, this,
          &AudioSettingsPage::refreshAudioDevices);
  connect(m_btnRefreshDevices, &QPushButton::clicked, this,
          &AudioSettingsPage::refreshAudioDevices);

  auto emitChangedIfReady = [this]() {
    if (!m_syncing) {
      emit changed();
    }
  };
  connect(m_playlistCombo, &QComboBox::currentIndexChanged, this,
          emitChangedIfReady);
  connect(m_cartWallCombo, &QComboBox::currentIndexChanged, this,
          emitChangedIfReady);
  connect(m_cueCombo, &QComboBox::currentIndexChanged, this,
          emitChangedIfReady);
  connect(m_manualNextFadeSpin, &QSpinBox::valueChanged, this,
          emitChangedIfReady);
  connect(m_stopFadeSpin, &QSpinBox::valueChanged, this, emitChangedIfReady);
}

void AudioSettingsPage::setConfig(const AudioConfig &config) {
  m_syncing = true;
  const QList<QAudioDevice> devices = QMediaDevices::audioOutputs();
  populateDeviceCombo(m_playlistCombo, config.playlistDevice, devices);
  populateDeviceCombo(m_cartWallCombo, config.cartWallDevice, devices);
  populateDeviceCombo(m_cueCombo, config.cueDevice, devices);
  m_manualNextFadeSpin->setValue(static_cast<int>(config.manualNextFadeMs));
  m_stopFadeSpin->setValue(static_cast<int>(config.stopFadeMs));
  m_syncing = false;
}

AudioConfig AudioSettingsPage::config() const {
  AudioConfig cfg;
  cfg.playlistDevice = readDeviceCombo(m_playlistCombo);
  cfg.cartWallDevice = readDeviceCombo(m_cartWallCombo);
  cfg.cueDevice = readDeviceCombo(m_cueCombo);
  cfg.manualNextFadeMs = m_manualNextFadeSpin->value();
  cfg.stopFadeMs = m_stopFadeSpin->value();
  return cfg;
}

void AudioSettingsPage::resetToDefaults() {
  const AudioConfig defaults = ConfigRepository::defaultConfig().audio;
  setConfig(defaults);
  emit changed();
}

void AudioSettingsPage::refreshAudioDevices() {
  const AudioDeviceConfig curPlaylist = readDeviceCombo(m_playlistCombo);
  const AudioDeviceConfig curCartWall = readDeviceCombo(m_cartWallCombo);
  const AudioDeviceConfig curCue = readDeviceCombo(m_cueCombo);

  m_syncing = true;
  const QList<QAudioDevice> devices = QMediaDevices::audioOutputs();
  populateDeviceCombo(m_playlistCombo, curPlaylist, devices);
  populateDeviceCombo(m_cartWallCombo, curCartWall, devices);
  populateDeviceCombo(m_cueCombo, curCue, devices);
  m_syncing = false;
}

void AudioSettingsPage::populateDeviceCombo(
    QComboBox *combo, const AudioDeviceConfig &target,
    const QList<QAudioDevice> &devices) {
  combo->clear();
  combo->addItem(tr("Padrão do sistema"));
  combo->setItemData(0, QString(), kDeviceIdRole);
  combo->setItemData(0, QString(), kDeviceDescRole);

  int selectedIndex = 0;

  for (const QAudioDevice &dev : devices) {
    const QString encodedId = ConfigRepository::encodeDeviceId(dev.id());
    const QString desc = dev.description();
    const int idx = combo->count();
    combo->addItem(desc);
    combo->setItemData(idx, encodedId, kDeviceIdRole);
    combo->setItemData(idx, desc, kDeviceDescRole);

    if (!target.id.isEmpty() && encodedId == target.id) {
      selectedIndex = idx;
    } else if (selectedIndex == 0 && target.id.isEmpty() &&
               !target.description.isEmpty() &&
               desc.compare(target.description, Qt::CaseInsensitive) == 0) {
      selectedIndex = idx;
    }
  }

  if (selectedIndex == 0 && !target.isDefault()) {
    // Try description fallback if ID changed
    for (int i = 1; i < combo->count(); ++i) {
      const QString desc = combo->itemData(i, kDeviceDescRole).toString();
      if (!target.description.isEmpty() &&
          desc.compare(target.description, Qt::CaseInsensitive) == 0) {
        selectedIndex = i;
        break;
      }
    }
  }

  // Preserve disconnected device so saving other tabs doesn't lose its ID
  if (selectedIndex == 0 && !target.isDefault()) {
    const QString fallbackLabel =
        target.description.isEmpty() ? target.id : target.description;
    const int idx = combo->count();
    combo->addItem(tr("%1 (Indisponível)").arg(fallbackLabel));
    combo->setItemData(idx, target.id, kDeviceIdRole);
    combo->setItemData(idx, target.description, kDeviceDescRole);
    selectedIndex = idx;
  }

  combo->setCurrentIndex(selectedIndex);
}

AudioDeviceConfig AudioSettingsPage::readDeviceCombo(const QComboBox *combo) {
  AudioDeviceConfig dev;
  const int idx = combo ? combo->currentIndex() : -1;
  if (idx <= 0) {
    return dev;
  }
  dev.id = combo->itemData(idx, kDeviceIdRole).toString();
  dev.description = combo->itemData(idx, kDeviceDescRole).toString();
  return dev;
}
