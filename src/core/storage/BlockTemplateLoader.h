#ifndef BLOCKTEMPLATELOADER_H
#define BLOCKTEMPLATELOADER_H

#include <QDate>
#include <QString>
#include <QVector>

#include "core/storage/BlockModels.h"

class BlockTemplateLoader {
public:
  static QVector<ScheduleBlock> generateDefaultHalfHourBlocks(const QDate &date);

  // Resolves template in cascade:
  // 1. <dataDir>/blocks/templates/<1-7>.json (1 = Sunday .. 7 = Saturday)
  // 2. <dataDir>/blocks/templates/default.json
  // 3. Programmatic 48 half-hour empty blocks (00:00 .. 23:30)
  static QVector<ScheduleBlock>
  loadTemplateForDate(const QString &dataDir, const QDate &date,
                      QString *usedTemplatePath = nullptr);

  static QString resolveTemplatePathForDate(const QString &dataDir,
                                            const QDate &date);
  static QVector<ScheduleBlock>
  instantiateTemplateForDate(const QVector<ScheduleBlock> &blueprint,
                             const QDate &date);

  static bool loadTemplateFile(const QString &filePath, const QDate &date,
                               QVector<ScheduleBlock> &outBlocks,
                               QString *errorMessage = nullptr);
};

#endif // BLOCKTEMPLATELOADER_H
