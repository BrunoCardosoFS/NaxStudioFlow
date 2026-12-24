#include "PlaylistSettingsPage.h"

#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

#include "core/config/ConfigRepository.h"
#include "ui/widgets/settings/SettingsUiHelpers.h"

PlaylistSettingsPage::PlaylistSettingsPage(QWidget *parent) : QWidget(parent) {
  setObjectName(QStringLiteral("pagePlaylist"));

  auto *rootLayout = new QVBoxLayout(this);
  rootLayout->setContentsMargins(20, 20, 20, 20);
  rootLayout->setSpacing(14);

  auto *headerLabel = new QLabel(tr("Playlist"), this);
  headerLabel->setProperty("pageTitle", true);
  rootLayout->addWidget(headerLabel);

  auto *subtitleLabel = new QLabel(
      tr("Limites de carregamento dinâmico de blocos e retenção de histórico na Playlist."),
      this);
  subtitleLabel->setProperty("mutedText", true);
  subtitleLabel->setWordWrap(true);
  rootLayout->addWidget(subtitleLabel);

  QVBoxLayout *cardLayout = nullptr;
  QWidget *card = SettingsUiHelpers::createCard(
      tr("Janela Deslizante e Histórico"), this, &cardLayout);

  auto *form = new QFormLayout();
  form->setContentsMargins(0, 4, 0, 0);
  form->setSpacing(10);
  form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

  m_futureBlocksSpin = new QSpinBox(card);
  m_futureBlocksSpin->setObjectName(QStringLiteral("spinFutureBlocks"));
  m_futureBlocksSpin->setRange(PlaylistConfig::kMinFutureBlocksCount,
                               PlaylistConfig::kMaxFutureBlocksCount);
  m_futureBlocksSpin->setValue(PlaylistConfig::kDefaultFutureBlocksCount);
  m_futureBlocksSpin->setMinimumHeight(34);
  m_futureBlocksSpin->setMinimumWidth(120);

  m_finishedHistorySpin = new QSpinBox(card);
  m_finishedHistorySpin->setObjectName(QStringLiteral("spinFinishedHistory"));
  m_finishedHistorySpin->setRange(PlaylistConfig::kMinFinishedHistoryCount,
                                  PlaylistConfig::kMaxFinishedHistoryCount);
  m_finishedHistorySpin->setValue(PlaylistConfig::kDefaultFinishedHistoryCount);
  m_finishedHistorySpin->setMinimumHeight(34);
  m_finishedHistorySpin->setMinimumWidth(120);

  form->addRow(tr("Blocos futuros carregados simultaneamente"),
               m_futureBlocksSpin);
  form->addRow(tr("Histórico de inserções finalizadas"), m_finishedHistorySpin);
  cardLayout->addLayout(form);

  auto *hintLabel = new QLabel(
      tr("O histórico contabiliza apenas mídias e comandos finalizados; marcadores de blocos antigos são removidos automaticamente quando ficam vazios."),
      card);
  hintLabel->setProperty("mutedText", true);
  hintLabel->setWordWrap(true);
  cardLayout->addWidget(hintLabel);

  rootLayout->addWidget(card);
  rootLayout->addStretch(1);

  auto emitChangedIfReady = [this]() {
    if (!m_syncing) {
      emit changed();
    }
  };
  connect(m_futureBlocksSpin, &QSpinBox::valueChanged, this,
          emitChangedIfReady);
  connect(m_finishedHistorySpin, &QSpinBox::valueChanged, this,
          emitChangedIfReady);
}

void PlaylistSettingsPage::setConfig(const PlaylistConfig &config) {
  m_syncing = true;
  m_futureBlocksSpin->setValue(config.futureBlocksCount);
  m_finishedHistorySpin->setValue(config.finishedHistoryCount);
  m_syncing = false;
}

PlaylistConfig PlaylistSettingsPage::config() const {
  PlaylistConfig cfg;
  cfg.futureBlocksCount = m_futureBlocksSpin->value();
  cfg.finishedHistoryCount = m_finishedHistorySpin->value();
  return cfg;
}

void PlaylistSettingsPage::resetToDefaults() {
  const PlaylistConfig defaults = ConfigRepository::defaultConfig().playlist;
  setConfig(defaults);
  emit changed();
}
