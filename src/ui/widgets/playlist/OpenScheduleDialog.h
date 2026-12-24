#ifndef OPENSCHEDULEDIALOG_H
#define OPENSCHEDULEDIALOG_H

#include <QDate>
#include <QDialog>
#include <QTime>

#include "core/config/AppConfig.h"

class QDateEdit;
class QPushButton;
class QSpinBox;
class QTimeEdit;

class OpenScheduleDialog : public QDialog {
  Q_OBJECT

public:
  static constexpr int kMinBlocks = PlaylistConfig::kMinFutureBlocksCount;
  static constexpr int kMaxBlocks = 48;

  explicit OpenScheduleDialog(
      const QDate &initialDate, const QTime &initialTime, int initialBlockCount,
      int minBlockCount = PlaylistConfig::kMinFutureBlocksCount,
      QWidget *parent = nullptr);
  ~OpenScheduleDialog() override = default;

  QDate selectedDate() const;
  QTime selectedTime() const;
  int blockCount() const;

private:
  void setupUi(const QDate &initialDate, const QTime &initialTime,
               int initialBlockCount, int minBlockCount);
  void applyStyleSheet();

  QDateEdit *m_dateEdit = nullptr;
  QTimeEdit *m_timeEdit = nullptr;
  QSpinBox *m_blocksSpin = nullptr;
  QPushButton *m_btnCancel = nullptr;
  QPushButton *m_btnConfirm = nullptr;
};

#endif // OPENSCHEDULEDIALOG_H
