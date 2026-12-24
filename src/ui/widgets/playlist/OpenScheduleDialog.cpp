#include "OpenScheduleDialog.h"

#include <QDateEdit>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTimeEdit>
#include <QVBoxLayout>

#include "ui/widgets/common/DialogStyles.h"

OpenScheduleDialog::OpenScheduleDialog(const QDate &initialDate,
                                       const QTime &initialTime,
                                       int initialBlockCount,
                                       int minBlockCount, QWidget *parent)
    : QDialog(parent) {
  setObjectName(QStringLiteral("OpenScheduleDialog"));
  setProperty("darkFormDialog", true);
  setWindowTitle(tr("Abrir Programação"));
  setWindowIcon(QIcon(QStringLiteral(":/images/icons/calendar.svg")));
  setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
  setModal(true);
  setMinimumWidth(380);

  setupUi(initialDate, initialTime, initialBlockCount, minBlockCount);
  applyStyleSheet();
}

void OpenScheduleDialog::setupUi(const QDate &initialDate,
                                 const QTime &initialTime,
                                 int initialBlockCount, int minBlockCount) {
  auto *rootLayout = new QVBoxLayout(this);
  rootLayout->setContentsMargins(18, 18, 18, 16);
  rootLayout->setSpacing(14);

  auto *titleLabel = new QLabel(tr("Abrir Programação"), this);
  titleLabel->setProperty("pageTitle", true);
  rootLayout->addWidget(titleLabel);

  auto *card = new QWidget(this);
  card->setProperty("scheduleCard", true);
  auto *cardLayout = new QVBoxLayout(card);
  cardLayout->setContentsMargins(14, 14, 14, 14);
  cardLayout->setSpacing(10);

  auto *form = new QFormLayout();
  form->setContentsMargins(0, 0, 0, 0);
  form->setSpacing(10);
  form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);

  const QDate safeInitDate =
      initialDate.isValid() ? initialDate : QDate::currentDate();
  const QDate minDate = qMin(QDate(2020, 1, 1), safeInitDate);
  const QDate maxDate = qMax(QDate::currentDate().addYears(5), safeInitDate);

  m_dateEdit = new QDateEdit(safeInitDate, card);
  m_dateEdit->setObjectName(QStringLiteral("dateSchedule"));
  m_dateEdit->setDisplayFormat(QStringLiteral("dd/MM/yyyy"));
  m_dateEdit->setDateRange(minDate, maxDate);
  m_dateEdit->setCalendarPopup(true);
  m_dateEdit->setMinimumHeight(34);

  m_timeEdit = new QTimeEdit(
      initialTime.isValid() ? initialTime : QTime::currentTime(), card);
  m_timeEdit->setObjectName(QStringLiteral("timeSchedule"));
  m_timeEdit->setDisplayFormat(QStringLiteral("HH:mm"));
  m_timeEdit->setMinimumHeight(34);

  const int effectiveMin = qBound(kMinBlocks, minBlockCount, kMaxBlocks);
  const int effectiveMax = qMax(kMaxBlocks, effectiveMin);

  m_blocksSpin = new QSpinBox(card);
  m_blocksSpin->setObjectName(QStringLiteral("spinScheduleBlocks"));
  m_blocksSpin->setRange(effectiveMin, effectiveMax);
  m_blocksSpin->setValue(
      qBound(effectiveMin, initialBlockCount, effectiveMax));
  m_blocksSpin->setMinimumHeight(34);
  m_blocksSpin->setMinimumWidth(110);

  form->addRow(tr("Data"), m_dateEdit);
  form->addRow(tr("Horário"), m_timeEdit);
  form->addRow(tr("Número de blocos"), m_blocksSpin);
  cardLayout->addLayout(form);

  rootLayout->addWidget(card);

  auto *footerLayout = new QHBoxLayout();
  footerLayout->setContentsMargins(0, 4, 0, 0);
  footerLayout->setSpacing(10);
  footerLayout->addStretch(1);

  m_btnCancel = new QPushButton(tr("Cancelar"), this);
  m_btnCancel->setObjectName(QStringLiteral("btnCancelOpenSchedule"));
  m_btnCancel->setCursor(Qt::PointingHandCursor);
  m_btnCancel->setMinimumHeight(34);

  m_btnConfirm = new QPushButton(tr("Abrir"), this);
  m_btnConfirm->setObjectName(QStringLiteral("btnConfirmOpenSchedule"));
  m_btnConfirm->setProperty("primaryAction", true);
  m_btnConfirm->setCursor(Qt::PointingHandCursor);
  m_btnConfirm->setMinimumHeight(34);
  m_btnConfirm->setDefault(true);

  footerLayout->addWidget(m_btnCancel);
  footerLayout->addWidget(m_btnConfirm);
  rootLayout->addLayout(footerLayout);

  connect(m_btnCancel, &QPushButton::clicked, this, &QDialog::reject);
  connect(m_btnConfirm, &QPushButton::clicked, this, &QDialog::accept);
}

void OpenScheduleDialog::applyStyleSheet() {
  setStyleSheet(DialogStyles::darkFormDialogStyleSheet());
}

QDate OpenScheduleDialog::selectedDate() const {
  return m_dateEdit ? m_dateEdit->date() : QDate::currentDate();
}

QTime OpenScheduleDialog::selectedTime() const {
  return m_timeEdit ? m_timeEdit->time() : QTime::currentTime();
}

int OpenScheduleDialog::blockCount() const {
  return m_blocksSpin ? m_blocksSpin->value() : kMinBlocks;
}
