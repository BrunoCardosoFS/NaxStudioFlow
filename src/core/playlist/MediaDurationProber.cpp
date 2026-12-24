#include "core/playlist/MediaDurationProber.h"

#include <QMediaPlayer>
#include <QMetaObject>
#include <QTimer>
#include <QUrl>

MediaDurationProber::MediaDurationProber(LookupCallback lookupItemPath,
                                         QObject *parent)
    : QObject(parent), m_lookupItemPath(std::move(lookupItemPath)) {
  m_durationCache.setMaxCost(kMaxDurationCacheEntries);
}

MediaDurationProber::~MediaDurationProber() {
  cancelAll();
  if (m_probePlayer) {
    m_probePlayer->disconnect(this);
  }
}

void MediaDurationProber::setDurationResolver(DurationResolver resolver) {
  m_durationResolver = std::move(resolver);
}

void MediaDurationProber::setMediaPathResolver(MediaPathResolverFn resolver) {
  m_mediaPathResolver = std::move(resolver);
}

QString MediaDurationProber::resolveMediaPath(const QString &path) const {
  if (m_mediaPathResolver && !path.isEmpty()) {
    const QString resolved = m_mediaPathResolver(path);
    if (!resolved.isEmpty()) {
      return resolved;
    }
  }
  return path;
}

void MediaDurationProber::cacheDuration(const QString &path,
                                        qint64 durationMs) {
  if (!path.isEmpty() && durationMs > 0) {
    m_durationCache.insert(path, new qint64(durationMs));
  }
}

qint64 MediaDurationProber::cachedDuration(const QString &path) const {
  if (path.isEmpty()) {
    return 0;
  }
  if (const qint64 *entry = m_durationCache.object(path)) {
    return *entry;
  }
  return 0;
}

void MediaDurationProber::enqueue(const QUuid &uuid, const QString &rawPath) {
  if (uuid.isNull() || rawPath.isEmpty()) {
    return;
  }

  if (m_durationResolver) {
    const QString resolvedPath = resolveMediaPath(rawPath);
    const qint64 resolved = m_durationResolver(resolvedPath);
    if (resolved > 0) {
      emit durationProbed(uuid, resolved, resolvedPath);
    }
    return;
  }

  const qint64 cached = cachedDuration(rawPath);
  if (cached > 0) {
    emit durationProbed(uuid, cached, QString());
    return;
  }

  if (!m_pendingProbes.contains(uuid) && m_activeProbeUuid != uuid) {
    m_pendingProbes.append(uuid);
  }
  processNext();
}

void MediaDurationProber::cancelItem(const QUuid &uuid) {
  if (uuid.isNull()) {
    return;
  }
  m_pendingProbes.removeAll(uuid);
  if (m_activeProbeUuid == uuid) {
    m_activeProbeUuid = QUuid();
    m_activeProbeResolvedPath.clear();
    if (m_probeTimeoutTimer) {
      m_probeTimeoutTimer->stop();
    }
    if (m_probePlayer) {
      m_probePlayer->setSource(QUrl());
    }
    QMetaObject::invokeMethod(this, &MediaDurationProber::processNext,
                              Qt::QueuedConnection);
  }
}

void MediaDurationProber::cancelItems(const QSet<QUuid> &uuids) {
  if (uuids.isEmpty()) {
    return;
  }
  m_pendingProbes.removeIf(
      [&uuids](const QUuid &id) { return uuids.contains(id); });
  if (!m_activeProbeUuid.isNull() && uuids.contains(m_activeProbeUuid)) {
    m_activeProbeUuid = QUuid();
    m_activeProbeResolvedPath.clear();
    if (m_probeTimeoutTimer) {
      m_probeTimeoutTimer->stop();
    }
    if (m_probePlayer) {
      m_probePlayer->setSource(QUrl());
    }
    QMetaObject::invokeMethod(this, &MediaDurationProber::processNext,
                              Qt::QueuedConnection);
  }
}

void MediaDurationProber::cancelAll() {
  m_pendingProbes.clear();
  m_activeProbeUuid = QUuid();
  m_activeProbeResolvedPath.clear();
  if (m_probeTimeoutTimer) {
    m_probeTimeoutTimer->stop();
  }
  if (m_probePlayer) {
    m_probePlayer->setSource(QUrl());
  }
}

void MediaDurationProber::processNext() {
  if (!m_activeProbeUuid.isNull()) {
    return;
  }

  while (!m_pendingProbes.isEmpty()) {
    const QUuid uuid = m_pendingProbes.takeFirst();
    const std::optional<QString> optPath =
        m_lookupItemPath ? m_lookupItemPath(uuid) : std::nullopt;
    if (!optPath || optPath->isEmpty()) {
      continue;
    }

    const QString &rawPath = *optPath;
    qint64 cached = cachedDuration(rawPath);
    if (cached > 0) {
      emit durationProbed(uuid, cached, QString());
      continue;
    }

    const QString resolvedPath = resolveMediaPath(rawPath);
    if (resolvedPath != rawPath) {
      cached = cachedDuration(resolvedPath);
      if (cached > 0) {
        emit durationProbed(uuid, cached, resolvedPath);
        continue;
      }
    }

    if (!m_probePlayer) {
      m_probePlayer = new QMediaPlayer(this);
      m_probeTimeoutTimer = new QTimer(this);
      m_probeTimeoutTimer->setSingleShot(true);

      connect(m_probePlayer, &QMediaPlayer::durationChanged, this,
              [this](qint64 duration) {
                if (!m_activeProbeUuid.isNull() && duration > 0) {
                  finalizeActive(duration);
                }
              });

      connect(m_probePlayer, &QMediaPlayer::mediaStatusChanged, this,
              [this](QMediaPlayer::MediaStatus status) {
                if (m_activeProbeUuid.isNull()) {
                  return;
                }
                if (status == QMediaPlayer::LoadedMedia ||
                    status == QMediaPlayer::BufferedMedia) {
                  const qint64 dur = m_probePlayer->duration();
                  if (dur > 0) {
                    finalizeActive(dur);
                  }
                } else if (status == QMediaPlayer::InvalidMedia) {
                  finalizeActive(0);
                }
              });

      connect(m_probePlayer, &QMediaPlayer::errorOccurred, this,
              [this](QMediaPlayer::Error error, const QString &errorString) {
                Q_UNUSED(error);
                Q_UNUSED(errorString);
                if (!m_activeProbeUuid.isNull()) {
                  finalizeActive(0);
                }
              });

      connect(m_probeTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (!m_activeProbeUuid.isNull()) {
          finalizeActive(0);
        }
      });
    }

    const QUrl targetUrl = QUrl::fromLocalFile(resolvedPath);
    if (m_probePlayer->source() == targetUrl) {
      // Qt6 QMediaPlayer::setSource(sameUrl) is a no-op; reset source first.
      m_probePlayer->setSource(QUrl());
    }

    m_activeProbeUuid = uuid;
    m_activeProbeResolvedPath = resolvedPath;
    m_probeTimeoutTimer->start(5000);
    m_probePlayer->setSource(targetUrl);
    return;
  }

  if (m_probePlayer && !m_probePlayer->source().isEmpty()) {
    m_probePlayer->setSource(QUrl());
  }
}

void MediaDurationProber::finalizeActive(qint64 durationMs) {
  if (m_activeProbeUuid.isNull()) {
    return;
  }

  const QUuid finishedUuid = m_activeProbeUuid;
  const QString resolvedPath = m_activeProbeResolvedPath;
  m_activeProbeUuid = QUuid();
  m_activeProbeResolvedPath.clear();
  if (m_probeTimeoutTimer) {
    m_probeTimeoutTimer->stop();
  }

  if (durationMs > 0) {
    emit durationProbed(finishedUuid, durationMs, resolvedPath);
  }

  QMetaObject::invokeMethod(this, &MediaDurationProber::processNext,
                            Qt::QueuedConnection);
}
