#ifndef SETTINGSUIHELPERS_H
#define SETTINGSUIHELPERS_H

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

namespace SettingsUiHelpers {

inline QWidget *createCard(const QString &title, QWidget *parent,
                           QVBoxLayout **outBodyLayout,
                           QHBoxLayout **outHeaderLayout = nullptr) {
  auto *card = new QWidget(parent);
  card->setProperty("settingsCard", true);

  auto *layout = new QVBoxLayout(card);
  layout->setContentsMargins(16, 14, 16, 16);
  layout->setSpacing(10);

  if (outHeaderLayout) {
    auto *headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(0, 0, 0, 0);
    auto *titleLabel = new QLabel(title, card);
    titleLabel->setProperty("cardTitle", true);
    headerRow->addWidget(titleLabel);
    headerRow->addStretch(1);
    layout->addLayout(headerRow);
    *outHeaderLayout = headerRow;
  } else {
    auto *titleLabel = new QLabel(title, card);
    titleLabel->setProperty("cardTitle", true);
    layout->addWidget(titleLabel);
  }

  if (outBodyLayout) {
    *outBodyLayout = layout;
  }
  return card;
}

} // namespace SettingsUiHelpers

#endif // SETTINGSUIHELPERS_H
