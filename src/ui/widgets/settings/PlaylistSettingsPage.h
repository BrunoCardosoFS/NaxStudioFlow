#ifndef PLAYLISTSETTINGSPAGE_H
#define PLAYLISTSETTINGSPAGE_H

#include <QWidget>

#include "core/config/AppConfig.h"

class QSpinBox;

class PlaylistSettingsPage : public QWidget {
  Q_OBJECT

public:
  explicit PlaylistSettingsPage(QWidget *parent = nullptr);

  void setConfig(const PlaylistConfig &config);
  PlaylistConfig config() const;
  void resetToDefaults();

signals:
  void changed();

private:
  QSpinBox *m_futureBlocksSpin = nullptr;
  QSpinBox *m_finishedHistorySpin = nullptr;
  bool m_syncing = false;
};

#endif // PLAYLISTSETTINGSPAGE_H
