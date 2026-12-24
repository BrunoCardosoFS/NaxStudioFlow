#include "core/storage/BlockTemplateLoader.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTime>

#include <algorithm>

#include "core/storage/AppPaths.h"

namespace {
QString normalizeBlockTime(const QString &raw) {
  const QString trimmed = raw.trimmed();
  QTime t = QTime::fromString(trimmed, QStringLiteral("HH:mm"));
  if (!t.isValid()) {
    t = QTime::fromString(trimmed, QStringLiteral("H:mm"));
  }
  if (!t.isValid()) {
    return QString();
  }
  return t.toString(QStringLiteral("HH:mm"));
}

BlockInsertionRecord parseInsertionObject(const QJsonObject &obj,
                                          BlockType section, int position) {
  BlockInsertionRecord rec;
  rec.id = QUuid::createUuid();
  rec.section = section;
  rec.position = position;
  rec.origin = ItemOrigin::Template;
  rec.isLocallyModified = false;
  rec.isRemoved = false;

  const QString rawType =
      obj.value(QStringLiteral("type")).toString().trimmed().toLower();
  if (rawType == QStringLiteral("command")) {
    rec.type = ItemType::Command;
    rec.mediaType = MediaType::Command;
    const QString cmdStr =
        obj.value(QStringLiteral("command")).toString().trimmed().toLower();
    rec.commandId = cmdStr;
    rec.commandType = commandTypeFromString(cmdStr);
    rec.title = obj.value(QStringLiteral("title")).toString().trimmed();
    if (rec.title.isEmpty()) {
      rec.title = (rec.commandType == CommandType::Pause)
                      ? QStringLiteral("Pausa")
                      : cmdStr;
    }
    return rec;
  }

  rec.type = ItemType::Media;
  const BlockType defaultMediaFallback = section;
  rec.mediaType = mediaTypeFromString(
      obj.value(QStringLiteral("mediaType")).toString(),
      defaultMediaFallback == BlockType::Commercial ? MediaType::Commercial
                                                    : MediaType::Music);
  rec.path = obj.value(QStringLiteral("path")).toString().trimmed();
  rec.title = obj.value(QStringLiteral("title")).toString().trimmed();
  if (rec.title.isEmpty() && !rec.path.isEmpty()) {
    const int lastSlash = rec.path.lastIndexOf(QLatin1Char('/'));
    const int lastBackslash = rec.path.lastIndexOf(QLatin1Char('\\'));
    const int sepIdx = qMax(lastSlash, lastBackslash);
    rec.title = (sepIdx >= 0) ? rec.path.mid(sepIdx + 1) : rec.path;
  }
  rec.durationMs =
      qMax<qint64>(0, obj.value(QStringLiteral("durationMs")).toInteger(0));

  const QJsonValue mixVal = obj.value(QStringLiteral("mix"));
  if (mixVal.isObject()) {
    const QJsonObject mixObj = mixVal.toObject();
    rec.hasCustomMix = true;
    rec.startPoint =
        qMax<qint64>(0, mixObj.value(QStringLiteral("startPoint")).toInteger(0));
    rec.endPoint =
        qMax<qint64>(0, mixObj.value(QStringLiteral("endPoint")).toInteger(0));
    rec.mixStart =
        qMax<qint64>(0, mixObj.value(QStringLiteral("mixStart")).toInteger(0));
    rec.mixEnd =
        qMax<qint64>(0, mixObj.value(QStringLiteral("mixEnd")).toInteger(0));
    rec.fadeInEndPoint = qMax<qint64>(
        0, mixObj.value(QStringLiteral("fadeInEndPoint")).toInteger(0));
    rec.fadeOutStartPoint = qMax<qint64>(
        0, mixObj.value(QStringLiteral("fadeOutStartPoint")).toInteger(0));
    rec.startVolume = static_cast<float>(
        mixObj.value(QStringLiteral("startVolume")).toDouble(1.0));
    rec.endVolume = static_cast<float>(
        mixObj.value(QStringLiteral("endVolume")).toDouble(1.0));
    rec.volumeUpStartPoint = qMax<qint64>(
        0, mixObj.value(QStringLiteral("volumeUpStartPoint")).toInteger(0));
    rec.volumeUpEndPoint = qMax<qint64>(
        0, mixObj.value(QStringLiteral("volumeUpEndPoint")).toInteger(0));
    rec.volumeDownStartPoint = qMax<qint64>(
        0, mixObj.value(QStringLiteral("volumeDownStartPoint")).toInteger(0));
    rec.volumeDownEndPoint = qMax<qint64>(
        0, mixObj.value(QStringLiteral("volumeDownEndPoint")).toInteger(0));
  } else if (rec.durationMs > 0) {
    rec.endPoint = rec.durationMs;
    rec.mixEnd = rec.durationMs;
    rec.fadeOutStartPoint = rec.durationMs;
  }

  return rec;
}

void parseSectionArray(const QJsonArray &arr, BlockType section,
                       QVector<BlockInsertionRecord> &outItems) {
  outItems.reserve(arr.size());
  int pos = 0;
  for (const QJsonValue &val : arr) {
    if (!val.isObject()) {
      continue;
    }
    const QJsonObject obj = val.toObject();
    BlockInsertionRecord rec = parseInsertionObject(obj, section, pos);
    if (rec.type == ItemType::Command && rec.commandType == CommandType::None) {
      continue;
    }
    if (rec.type == ItemType::Media && rec.path.isEmpty() &&
        rec.title.isEmpty()) {
      continue;
    }
    outItems.append(std::move(rec));
    ++pos;
  }
}
} // namespace

QVector<ScheduleBlock>
BlockTemplateLoader::generateDefaultHalfHourBlocks(const QDate &date) {
  QVector<ScheduleBlock> blocks;
  blocks.reserve(48);

  for (int slot = 0; slot < 48; ++slot) {
    const int hour = slot / 2;
    const int minute = (slot % 2) * 30;

    ScheduleBlock block;
    block.id = QUuid::createUuid();
    block.date = date;
    block.time = QString::asprintf("%02d:%02d", hour, minute);
    block.origin = ItemOrigin::Template;
    block.isLocallyModified = false;
    blocks.append(std::move(block));
  }
  return blocks;
}

bool BlockTemplateLoader::loadTemplateFile(const QString &filePath,
                                           const QDate &date,
                                           QVector<ScheduleBlock> &outBlocks,
                                           QString *errorMessage) {
  outBlocks.clear();
  QFile file(filePath);
  if (!file.open(QIODevice::ReadOnly)) {
    if (errorMessage) {
      *errorMessage = file.errorString();
    }
    return false;
  }

  const QByteArray raw = file.readAll();
  file.close();

  QJsonParseError parseError;
  const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
  if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
    if (errorMessage) {
      *errorMessage = parseError.errorString();
    }
    return false;
  }

  const QJsonValue blocksVal = doc.object().value(QStringLiteral("blocks"));
  if (!blocksVal.isArray()) {
    if (errorMessage) {
      *errorMessage = QStringLiteral("Missing 'blocks' array in template.");
    }
    return false;
  }

  const QJsonArray blocksArr = blocksVal.toArray();
  outBlocks.reserve(blocksArr.size());

  for (const QJsonValue &val : blocksArr) {
    if (!val.isObject()) {
      continue;
    }
    const QJsonObject obj = val.toObject();
    const QString timeStr =
        normalizeBlockTime(obj.value(QStringLiteral("time")).toString());
    if (timeStr.isEmpty()) {
      continue;
    }

    ScheduleBlock block;
    block.id = QUuid::createUuid();
    block.date = date;
    block.time = timeStr;
    block.title = obj.value(QStringLiteral("title")).toString();
    block.origin = ItemOrigin::Template;
    block.isLocallyModified = false;

    const QJsonValue commVal = obj.value(QStringLiteral("commercial"));
    if (commVal.isArray()) {
      parseSectionArray(commVal.toArray(), BlockType::Commercial,
                        block.commercialItems);
    }

    const QJsonValue musicVal = obj.value(QStringLiteral("music"));
    if (musicVal.isArray()) {
      parseSectionArray(musicVal.toArray(), BlockType::Music, block.musicItems);
    }

    outBlocks.append(std::move(block));
  }

  if (outBlocks.isEmpty()) {
    if (errorMessage) {
      *errorMessage = QStringLiteral("Template contains no valid blocks.");
    }
    return false;
  }

  std::stable_sort(outBlocks.begin(), outBlocks.end(),
                   [](const ScheduleBlock &a, const ScheduleBlock &b) {
                     return a.time < b.time;
                   });
  return true;
}

QVector<ScheduleBlock>
BlockTemplateLoader::loadTemplateForDate(const QString &dataDir,
                                         const QDate &date,
                                         QString *usedTemplatePath) {
  if (usedTemplatePath) {
    usedTemplatePath->clear();
  }

  const int weekday = AppPaths::weekdayNumberSundayFirst(date);
  const QString weekdayPath =
      AppPaths::weekdayBlockTemplatePath(dataDir, weekday);
  const QString defaultPath = AppPaths::defaultBlockTemplatePath(dataDir);

  QVector<ScheduleBlock> blocks;
  if (loadTemplateFile(weekdayPath, date, blocks)) {
    if (usedTemplatePath) {
      *usedTemplatePath = weekdayPath;
    }
    return blocks;
  }

  if (loadTemplateFile(defaultPath, date, blocks)) {
    if (usedTemplatePath) {
      *usedTemplatePath = defaultPath;
    }
    return blocks;
  }

  return generateDefaultHalfHourBlocks(date);
}

QString BlockTemplateLoader::resolveTemplatePathForDate(const QString &dataDir,
                                                          const QDate &date) {
  const int weekday = AppPaths::weekdayNumberSundayFirst(date);
  const QString weekdayPath =
      AppPaths::weekdayBlockTemplatePath(dataDir, weekday);
  if (QFileInfo::exists(weekdayPath)) {
    return weekdayPath;
  }
  const QString defaultPath = AppPaths::defaultBlockTemplatePath(dataDir);
  if (QFileInfo::exists(defaultPath)) {
    return defaultPath;
  }
  return QString();
}

QVector<ScheduleBlock> BlockTemplateLoader::instantiateTemplateForDate(
    const QVector<ScheduleBlock> &blueprint, const QDate &date) {
  QVector<ScheduleBlock> result = blueprint;
  for (ScheduleBlock &block : result) {
    block.date = date;
    block.id = QUuid::createUuid();
    for (BlockInsertionRecord &rec : block.commercialItems) {
      rec.id = QUuid::createUuid();
    }
    for (BlockInsertionRecord &rec : block.musicItems) {
      rec.id = QUuid::createUuid();
    }
  }
  return result;
}
