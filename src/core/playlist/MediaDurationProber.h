#ifndef MEDIADURATIONPROBER_H
#define MEDIADURATIONPROBER_H

#include <QCache>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUuid>

#include <functional>
#include <optional>

class QMediaPlayer;
class QTimer;

class MediaDurationProber : public QObject {
  Q_OBJECT
public:
  static constexpr int kMaxDurationCacheEntries = 4096;

  using DurationResolver = std::function<qint64(const QString &path)>;
  using MediaPathResolverFn = std::function<QString(const QString &path)>;
  using LookupCallback =
      std::function<std::optional<QString>(const QUuid &uuid)>;

  explicit MediaDurationProber(LookupCallback lookupItemPath,
                               QObject *parent = nullptr);
  ~MediaDurationProber() override;

  void setDurationResolver(DurationResolver resolver);
  void setMediaPathResolver(MediaPathResolverFn resolver);
  QString resolveMediaPath(const QString &path) const;

  void cacheDuration(const QString &path, qint64 durationMs);
  qint64 cachedDuration(const QString &path) const;

  void enqueue(const QUuid &uuid, const QString &rawPath);
  void cancelItem(const QUuid &uuid);
  void cancelItems(const QSet<QUuid> &uuids);
  void cancelAll();

signals:
  void durationProbed(const QUuid &uuid, qint64 durationMs,
                      const QString &resolvedPath);

private:
  void processNext();
  void finalizeActive(qint64 durationMs);

  LookupCallback m_lookupItemPath;
  DurationResolver m_durationResolver;
  MediaPathResolverFn m_mediaPathResolver;
  mutable QCache<QString, qint64> m_durationCache;

  QMediaPlayer *m_probePlayer = nullptr;
  QTimer *m_probeTimeoutTimer = nullptr;
  QList<QUuid> m_pendingProbes;
  QUuid m_activeProbeUuid;
  QString m_activeProbeResolvedPath;
};

#endif // MEDIADURATIONPROBER_H
