#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QCloseEvent>
#include <QDialog>
#include <QString>

#include "core/config/AppConfig.h"

class AudioSettingsPage;
class CatalogSettingsPage;
class GeneralSettingsPage;
class PlaylistSettingsPage;
class QListWidget;
class QPushButton;
class QStackedWidget;

class SettingsDialog : public QDialog {
  Q_OBJECT

public:
  enum Section {
    SectionGeneral = 0,
    SectionAudio = 1,
    SectionCatalog = 2,
    SectionPlaylist = 3,
    SectionServer = 4,
    SectionShortcuts = 5,
    SectionIntegrations = 6,
  };

  explicit SettingsDialog(const QString &dataDir, const AppConfig &initialConfig,
                          const QString &activeLocale,
                          const QString &displayDataDir = QString(),
                          QWidget *parent = nullptr);
  ~SettingsDialog() override = default;

  void reloadFromDisk(const AppConfig &config, const QString &activeLocale);
  void selectSection(int index);
  int currentSectionIndex() const;
  int sectionCount() const;

  AppConfig currentConfig() const;
  bool isDirty() const { return m_dirty; }

  GeneralSettingsPage *generalPage() const { return m_generalPage; }
  AudioSettingsPage *audioPage() const { return m_audioPage; }
  CatalogSettingsPage *catalogPage() const { return m_catalogPage; }
  PlaylistSettingsPage *playlistPage() const { return m_playlistPage; }

signals:
  void settingsApplied(const AppConfig &config, bool catalogChanged);

protected:
  void closeEvent(QCloseEvent *event) override;
  void reject() override;

private slots:
  void onSectionChanged(int row);
  void onPageModified();
  void onRestoreDefaultsClicked();
  void onApplyClicked();
  void onSaveClicked();
  void onCancelClicked();

private:
  void setupUi();
  void applyStyleSheet();
  QWidget *wrapInScrollArea(QWidget *page);
  bool persistChanges();
  void updateFooterButtons();

  QString m_dataDir;
  QString m_displayDataDir;
  QString m_activeLocale;
  AppConfig m_savedConfig;
  bool m_dirty = false;
  bool m_closingConfirmed = false;

  QListWidget *m_sidebarList = nullptr;
  QStackedWidget *m_pageStack = nullptr;

  GeneralSettingsPage *m_generalPage = nullptr;
  AudioSettingsPage *m_audioPage = nullptr;
  CatalogSettingsPage *m_catalogPage = nullptr;
  PlaylistSettingsPage *m_playlistPage = nullptr;

  QPushButton *m_btnRestoreDefaults = nullptr;
  QPushButton *m_btnCancel = nullptr;
  QPushButton *m_btnApply = nullptr;
  QPushButton *m_btnSave = nullptr;
};

#endif // SETTINGSDIALOG_H
