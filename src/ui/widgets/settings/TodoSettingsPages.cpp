#include "TodoSettingsPages.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
QHBoxLayout *createTodoTitleRow(const QString &title, QWidget *parent) {
  auto *row = new QHBoxLayout();
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(10);

  auto *titleLabel = new QLabel(title, parent);
  titleLabel->setProperty("pageTitle", true);
  row->addWidget(titleLabel);

  auto *todoLabel = new QLabel(QStringLiteral("ToDo"), parent);
  todoLabel->setProperty("todoTag", true);
  row->addWidget(todoLabel, 0, Qt::AlignVCenter);

  row->addStretch(1);
  return row;
}

QWidget *createDisabledCard(const QString &title, QWidget *parent,
                            QVBoxLayout **outLayout) {
  auto *card = new QWidget(parent);
  card->setProperty("settingsCard", true);

  auto *layout = new QVBoxLayout(card);
  layout->setContentsMargins(16, 14, 16, 16);
  layout->setSpacing(10);

  auto *titleLabel = new QLabel(title, card);
  titleLabel->setProperty("cardTitle", true);
  layout->addWidget(titleLabel);

  if (outLayout) {
    *outLayout = layout;
  }
  return card;
}
} // namespace

QWidget *TodoSettingsPages::createServerPage(const ServerConfig &config,
                                             QWidget *parent) {
  auto *page = new QWidget(parent);
  page->setObjectName(QStringLiteral("pageServerTodo"));

  auto *root = new QVBoxLayout(page);
  root->setContentsMargins(20, 20, 20, 20);
  root->setSpacing(14);

  root->addLayout(createTodoTitleRow(tr("Servidor"), page));

  auto *subtitle = new QLabel(
      tr("Conexão com o NaxServer via API REST mantendo operação Offline-First."),
      page);
  subtitle->setProperty("mutedText", true);
  subtitle->setWordWrap(true);
  root->addWidget(subtitle);

  QVBoxLayout *cardLayout = nullptr;
  QWidget *card =
      createDisabledCard(tr("Conexão com NaxServer"), page, &cardLayout);

  auto *checkEnable = new QCheckBox(
      tr("Ativar sincronização com NaxServer"), card);
  checkEnable->setObjectName(QStringLiteral("checkTodoServerEnabled"));
  checkEnable->setChecked(config.enabled);
  checkEnable->setEnabled(false);
  cardLayout->addWidget(checkEnable);

  auto *form = new QFormLayout();
  form->setContentsMargins(0, 4, 0, 0);
  form->setSpacing(10);

  auto *editUrl = new QLineEdit(card);
  editUrl->setObjectName(QStringLiteral("editTodoServerUrl"));
  editUrl->setPlaceholderText(QStringLiteral("http://192.168.1.10:8080/api"));
  editUrl->setText(config.baseUrl);
  editUrl->setMinimumHeight(34);
  editUrl->setEnabled(false);

  auto *editStation = new QLineEdit(card);
  editStation->setObjectName(QStringLiteral("editTodoStationId"));
  editStation->setPlaceholderText(tr("Ex.: estudio-principal"));
  editStation->setText(config.stationId);
  editStation->setMinimumHeight(34);
  editStation->setEnabled(false);

  auto *editToken = new QLineEdit(card);
  editToken->setObjectName(QStringLiteral("editTodoServerToken"));
  editToken->setEchoMode(QLineEdit::Password);
  editToken->setPlaceholderText(tr("Token de autenticação da estação"));
  editToken->setMinimumHeight(34);
  editToken->setEnabled(false);

  auto *spinInterval = new QSpinBox(card);
  spinInterval->setObjectName(QStringLiteral("spinTodoSyncInterval"));
  spinInterval->setRange(ServerConfig::kMinSyncIntervalSeconds,
                         ServerConfig::kMaxSyncIntervalSeconds);
  spinInterval->setValue(config.syncIntervalSeconds);
  spinInterval->setSuffix(QStringLiteral(" s"));
  spinInterval->setMinimumHeight(34);
  spinInterval->setMinimumWidth(120);
  spinInterval->setEnabled(false);

  form->addRow(tr("URL da API REST"), editUrl);
  form->addRow(tr("ID / Nome da Estação"), editStation);
  form->addRow(tr("Token de Autenticação"), editToken);
  form->addRow(tr("Intervalo de sincronização"), spinInterval);
  cardLayout->addLayout(form);

  auto *actionRow = new QHBoxLayout();
  auto *btnTest = new QPushButton(tr("Testar conexão"), card);
  btnTest->setObjectName(QStringLiteral("btnTodoTestServer"));
  btnTest->setMinimumHeight(32);
  btnTest->setEnabled(false);

  auto *statusLabel = new QLabel(tr("Status: Modo Offline-First"), card);
  statusLabel->setProperty("mutedText", true);

  actionRow->addWidget(btnTest);
  actionRow->addSpacing(10);
  actionRow->addWidget(statusLabel);
  actionRow->addStretch(1);
  cardLayout->addLayout(actionRow);

  root->addWidget(card);
  root->addStretch(1);
  return page;
}

QWidget *TodoSettingsPages::createShortcutsPage(QWidget *parent) {
  auto *page = new QWidget(parent);
  page->setObjectName(QStringLiteral("pageShortcutsTodo"));

  auto *root = new QVBoxLayout(page);
  root->setContentsMargins(20, 20, 20, 20);
  root->setSpacing(14);

  root->addLayout(createTodoTitleRow(tr("Atalhos"), page));

  auto *subtitle = new QLabel(
      tr("Atalhos de teclado globais para transporte da Playlist, Hora Certa e disparo rápido da Cartucheira."),
      page);
  subtitle->setProperty("mutedText", true);
  subtitle->setWordWrap(true);
  root->addWidget(subtitle);

  QVBoxLayout *cardLayout = nullptr;
  QWidget *card =
      createDisabledCard(tr("Mapeamento de Teclas Rápidas"), page, &cardLayout);

  struct ShortcutPreview {
    QString action;
    QString key;
  };
  const QList<ShortcutPreview> entries = {
      {tr("Reproduzir / Pausar Playlist"), QStringLiteral("Space")},
      {tr("Parar Playlist (Stop)"), QStringLiteral("Ctrl+S")},
      {tr("Próxima faixa (Next)"), QStringLiteral("Ctrl+Right")},
      {tr("Anunciar Hora Certa"), QStringLiteral("Ctrl+T")},
      {tr("Cartucheira — Slot 1"), QStringLiteral("F1")},
      {tr("Cartucheira — Slot 2"), QStringLiteral("F2")},
      {tr("Cartucheira — Slot 3"), QStringLiteral("F3")},
      {tr("Cartucheira — Slot 4"), QStringLiteral("F4")},
  };

  auto *table = new QTableWidget(entries.size(), 2, card);
  table->setObjectName(QStringLiteral("tableTodoShortcuts"));
  table->setHorizontalHeaderLabels({tr("Ação"), tr("Atalho")});
  table->verticalHeader()->setVisible(false);
  table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->setSelectionMode(QAbstractItemView::NoSelection);
  table->setMinimumHeight(260);
  table->setEnabled(false);

  for (int i = 0; i < entries.size(); ++i) {
    table->setItem(i, 0, new QTableWidgetItem(entries[i].action));
    table->setItem(i, 1, new QTableWidgetItem(entries[i].key));
  }

  cardLayout->addWidget(table);
  root->addWidget(card);
  root->addStretch(1);
  return page;
}

QWidget *TodoSettingsPages::createIntegrationsPage(QWidget *parent) {
  auto *page = new QWidget(parent);
  page->setObjectName(QStringLiteral("pageIntegrationsTodo"));

  auto *root = new QVBoxLayout(page);
  root->setContentsMargins(20, 20, 20, 20);
  root->setSpacing(14);

  root->addLayout(createTodoTitleRow(tr("Integrações"), page));

  auto *subtitle = new QLabel(
      tr("Ferramentas auxiliares e automações externas."),
      page);
  subtitle->setProperty("mutedText", true);
  subtitle->setWordWrap(true);
  root->addWidget(subtitle);

  // Card 1: Hora Certa
  QVBoxLayout *timeCardLayout = nullptr;
  QWidget *timeCard = createDisabledCard(tr("Hora Certa"), page, &timeCardLayout);
  auto *timeForm = new QFormLayout();
  timeForm->setContentsMargins(0, 4, 0, 0);
  timeForm->setSpacing(10);

  auto *editTimeDir = new QLineEdit(timeCard);
  editTimeDir->setObjectName(QStringLiteral("editTodoTimeAnnounceDir"));
  editTimeDir->setPlaceholderText(tr("Pasta com os áudios de hora e minuto"));
  editTimeDir->setMinimumHeight(34);
  editTimeDir->setEnabled(false);
  timeForm->addRow(tr("Pasta de locuções"), editTimeDir);
  timeCardLayout->addLayout(timeForm);
  root->addWidget(timeCard);

  // Card 2: RDS / Streaming .txt
  QVBoxLayout *rdsCardLayout = nullptr;
  QWidget *rdsCard = createDisabledCard(
      tr("Exportação RDS / Streaming Online (.txt)"), page, &rdsCardLayout);

  auto *checkRds = new QCheckBox(
      tr("Exportar metadados da faixa no ar automaticamente"), rdsCard);
  checkRds->setObjectName(QStringLiteral("checkTodoRdsEnabled"));
  checkRds->setEnabled(false);
  rdsCardLayout->addWidget(checkRds);

  auto *rdsForm = new QFormLayout();
  rdsForm->setContentsMargins(0, 4, 0, 0);
  rdsForm->setSpacing(10);

  auto *editRdsFile = new QLineEdit(rdsCard);
  editRdsFile->setObjectName(QStringLiteral("editTodoRdsFilePath"));
  editRdsFile->setPlaceholderText(tr("Ex.: C:/RDS/now_playing.txt"));
  editRdsFile->setMinimumHeight(34);
  editRdsFile->setEnabled(false);

  auto *editRdsFallback = new QLineEdit(rdsCard);
  editRdsFallback->setObjectName(QStringLiteral("editTodoRdsFallback"));
  editRdsFallback->setPlaceholderText(tr("Nome ou slogan da rádio fora de músicas"));
  editRdsFallback->setMinimumHeight(34);
  editRdsFallback->setEnabled(false);

  rdsForm->addRow(tr("Arquivo de saída (.txt)"), editRdsFile);
  rdsForm->addRow(tr("Texto padrão (comerciais/vinhetas)"), editRdsFallback);
  rdsCardLayout->addLayout(rdsForm);
  root->addWidget(rdsCard);

  // Card 3: OBS Studio WebSocket
  QVBoxLayout *obsCardLayout = nullptr;
  QWidget *obsCard =
      createDisabledCard(tr("OBS Studio (WebSocket)"), page, &obsCardLayout);

  auto *checkObs = new QCheckBox(
      tr("Ativar integração automática com OBS Studio"), obsCard);
  checkObs->setObjectName(QStringLiteral("checkTodoObsEnabled"));
  checkObs->setEnabled(false);
  obsCardLayout->addWidget(checkObs);

  auto *obsForm = new QFormLayout();
  obsForm->setContentsMargins(0, 4, 0, 0);
  obsForm->setSpacing(10);

  auto *editObsUrl = new QLineEdit(obsCard);
  editObsUrl->setObjectName(QStringLiteral("editTodoObsUrl"));
  editObsUrl->setPlaceholderText(QStringLiteral("ws://127.0.0.1:4455"));
  editObsUrl->setMinimumHeight(34);
  editObsUrl->setEnabled(false);

  auto *editObsPass = new QLineEdit(obsCard);
  editObsPass->setObjectName(QStringLiteral("editTodoObsPassword"));
  editObsPass->setEchoMode(QLineEdit::Password);
  editObsPass->setPlaceholderText(tr("Senha do obs-websocket"));
  editObsPass->setMinimumHeight(34);
  editObsPass->setEnabled(false);

  auto *editObsMusicScene = new QLineEdit(obsCard);
  editObsMusicScene->setObjectName(QStringLiteral("editTodoObsMusicScene"));
  editObsMusicScene->setPlaceholderText(tr("Ex.: Câmera Estúdio"));
  editObsMusicScene->setMinimumHeight(34);
  editObsMusicScene->setEnabled(false);

  auto *editObsCommScene = new QLineEdit(obsCard);
  editObsCommScene->setObjectName(QStringLiteral("editTodoObsCommercialScene"));
  editObsCommScene->setPlaceholderText(tr("Ex.: Cena Comercial / Patrocinadores"));
  editObsCommScene->setMinimumHeight(34);
  editObsCommScene->setEnabled(false);

  obsForm->addRow(tr("Endereço WebSocket"), editObsUrl);
  obsForm->addRow(tr("Senha"), editObsPass);
  obsForm->addRow(tr("Cena para Bloco Musical"), editObsMusicScene);
  obsForm->addRow(tr("Cena para Bloco Comercial"), editObsCommScene);
  obsCardLayout->addLayout(obsForm);
  root->addWidget(obsCard);

  root->addStretch(1);
  return page;
}
