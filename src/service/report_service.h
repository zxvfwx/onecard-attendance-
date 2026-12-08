#ifndef REPORT_SERVICE_H
#define REPORT_SERVICE_H

// ============================================================================
//  report_service.h - 报表导出（CSV，Excel 可直接打开）
//  * 使用 UTF-8 BOM，中文在 Excel 中不会乱码
// ============================================================================

#include "core/models.h"

#include <QString>

class ReportService
{
public:
    static bool exportAttendanceDaily(const QString &filePath, const QString &date,
                                      const QString &keyword = QString());
    static bool exportAttendanceRecords(const QString &filePath,
                                        const QVector<AttendanceRecord> &records);
    static bool exportTransactions(const QString &filePath,
                                   const QVector<CardTransaction> &records);

    /** 导出目录（应用数据目录/exports），不存在会自动创建 */
    static QString exportDir();
};

#endif // REPORT_SERVICE_H
