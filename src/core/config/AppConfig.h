#ifndef APPCONFIG_H
#define APPCONFIG_H

#include <QString>
#include <QtGlobal>

enum class StartupWindowMode { Maximized, FullScreen, Normal };

inline QString startupWindowModeToString(StartupWindowMode mode) {
  switch (mode) {
  case StartupWindowMode::FullScreen:
    return QStringLiteral("fullscreen");
  case StartupWindowMode::Normal:
    return QStringLiteral("normal");
  case StartupWindowMode::Maximized:
  default:
    return QStringLiteral("maximized");
  }
}

inline StartupWindowMode startupWindowModeFromString(
    const QString &value,
    StartupWindowMode fallback = StartupWindowMode::Maximized) {
  const QString norm = value.trimmed().toLower();
  if (norm == QLatin1String("fullscreen")) {
    return StartupWindowMode::FullScreen;
  }
  if (norm == QLatin1String("normal")) {
    return StartupWindowMode::Normal;
  }
  if (norm == QLatin1String("maximized")) {
    return StartupWindowMode::Maximized;
  }
  return fallback;
}

struct AudioDeviceConfig {
  QString id;          // Base64 of QAudioDevice::id(); empty = system default
  QString description; // Human-readable fallback if device ID changes or offline

  bool isDefault() const { return id.isEmpty() && description.isEmpty(); }

  bool operator==(const AudioDeviceConfig &other) const {
    return id == other.id && description == other.description;
  }
  bool operator!=(const AudioDeviceConfig &other) const {
    return !(*this == other);
  }
};

struct GeneralConfig {
  QString language; // "" = auto (system), "pt_BR", "en_US"
  StartupWindowMode startupMode = StartupWindowMode::Maximized;
  bool confirmOnCloseWhilePlaying = true;

  bool operator==(const GeneralConfig &other) const {
    return language == other.language && startupMode == other.startupMode &&
           confirmOnCloseWhilePlaying == other.confirmOnCloseWhilePlaying;
  }
  bool operator!=(const GeneralConfig &other) const {
    return !(*this == other);
  }
};

struct AudioConfig {
  static constexpr qint64 kDefaultManualNextFadeMs = 500;
  static constexpr qint64 kDefaultStopFadeMs = 1500;
  static constexpr qint64 kMaxManualNextFadeMs = 10000;
  static constexpr qint64 kMaxStopFadeMs = 15000;

  AudioDeviceConfig playlistDevice;
  AudioDeviceConfig cartWallDevice;
  AudioDeviceConfig cueDevice;
  qint64 manualNextFadeMs = kDefaultManualNextFadeMs;
  qint64 stopFadeMs = kDefaultStopFadeMs;

  bool operator==(const AudioConfig &other) const {
    return playlistDevice == other.playlistDevice &&
           cartWallDevice == other.cartWallDevice &&
           cueDevice == other.cueDevice &&
           manualNextFadeMs == other.manualNextFadeMs &&
           stopFadeMs == other.stopFadeMs;
  }
  bool operator!=(const AudioConfig &other) const { return !(*this == other); }
};

struct PlaylistConfig {
  static constexpr int kDefaultFutureBlocksCount = 4;
  static constexpr int kDefaultFinishedHistoryCount = 10;
  static constexpr int kMinFutureBlocksCount = 4;
  static constexpr int kMaxFutureBlocksCount = 24;
  static constexpr int kMinFinishedHistoryCount = 0;
  static constexpr int kMaxFinishedHistoryCount = 200;

  int futureBlocksCount = kDefaultFutureBlocksCount;
  int finishedHistoryCount = kDefaultFinishedHistoryCount;

  bool operator==(const PlaylistConfig &other) const {
    return futureBlocksCount == other.futureBlocksCount &&
           finishedHistoryCount == other.finishedHistoryCount;
  }
  bool operator!=(const PlaylistConfig &other) const {
    return !(*this == other);
  }
};

struct ServerConfig {
  static constexpr int kDefaultSyncIntervalSeconds = 60;
  static constexpr int kMinSyncIntervalSeconds = 5;
  static constexpr int kMaxSyncIntervalSeconds = 3600;

  bool enabled = false;
  QString baseUrl;
  QString stationId;
  int syncIntervalSeconds = kDefaultSyncIntervalSeconds;

  bool operator==(const ServerConfig &other) const {
    return enabled == other.enabled && baseUrl == other.baseUrl &&
           stationId == other.stationId &&
           syncIntervalSeconds == other.syncIntervalSeconds;
  }
  bool operator!=(const ServerConfig &other) const { return !(*this == other); }
};

struct AppConfig {
  static constexpr int kCurrentSchemaVersion = 1;

  int version = kCurrentSchemaVersion;
  GeneralConfig general;
  AudioConfig audio;
  PlaylistConfig playlist;
  ServerConfig server;

  bool operator==(const AppConfig &other) const {
    return version == other.version && general == other.general &&
           audio == other.audio && playlist == other.playlist &&
           server == other.server;
  }
  bool operator!=(const AppConfig &other) const { return !(*this == other); }
};

#endif // APPCONFIG_H
