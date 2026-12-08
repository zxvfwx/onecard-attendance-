#include "report_service.h"
#include "core/database.h"
#include "core/utils.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

namespace {

/** CSV 单元格转义：包含逗号/引号/换行时用双引号包裹 */
QString csvCell(const QString &raw)
{
    QString s = raw;
    s.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    if (s.contains(QLatin1Char(',')) || s.contains(QLatin1Char('"'))
        || s.contains(QLatin1Char('\n')) || s.contains(QLatin1Char('\r')))
        s = QLatin1Char('"') + s + QLatin1Char('"');
    return s;
}

QString csvLine(const QStringList &cells)
{
    QStringList out;
    for (const QString &c : cells)
        out.append(csvCell(c));
    return out.join(QLatin1Char(',')) + QStringLiteral("\r\n");
}

bool writeCsv(const QString &filePath, const QList<QStringList> &rows)
{
    QFileInfo fi(filePath);
    Utils::ensureDir(fi.absolutePath());

    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    // UTF-8 BOM：保证 Excel 打开不乱码
    f.write("\xEF\xBB\xBF");
    QTextStream ts(&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    ts.setCodec("UTF-8");
#endif
    for (const QStringList &row : rows)
        ts << csvLine(row);
    ts.flush();
    f.close();
    return true;
}

} // namespace

QString ReportService::exportDir()
{
    const QString dbDir = QFileInfo(Database::instance().databasePath()).absolutePath();
    const QString dir = dbDir + QStringLiteral("/exports");
    Utils::ensureDir(dir);
    return dir;
}

bool ReportService::exportAttendanceDaily(const QString &filePath, const QString &date,
                                          const QString &keyword)
{
    const QVector<DailySummary> list = Database::instance().dailySummary(date, keyword);

    QList<QStringList> rows;
    rows.append(QStringList() << QStringLiteral("日期") << QStringLiteral("工号")
                              << QStringLiteral("姓名") << QStringLiteral("部门")
                              << QStringLiteral("签到时间") << QStringLiteral("签退时间")
                              << QStringLiteral("在岗时长") << QStringLiteral("状态")
                              << QStringLiteral("迟到分钟"));

    for (const DailySummary &d : list) {
        rows.append(QStringList()
                    << d.workDate << d.empNo << d.name << d.department
                    << (d.clockIn.isEmpty() ? QStringLiteral("--:--") : d.clockIn)
                    << (d.clockOut.isEmpty() ? QStringLiteral("--:--") : d.clockOut)
                    << d.workHours
                    << d.stateText()
                    << (d.minutesLate > 0 ? QString::number(d.minutesLate) : QStringLiteral("0")));
    }
    return writeCsv(filePath, rows);
}

bool ReportService::exportAttendanceRecords(const QString &filePath,
                                            const QVector<AttendanceRecord> &records)
{
    QList<QStringList> rows;
    rows.append(QStringList() << QStringLiteral("工号") << QStringLiteral("姓名")
                              << QStringLiteral("部门") << QStringLiteral("打卡类型")
                              << QStringLiteral("打卡时间") << QStringLiteral("状态")
                              << QStringLiteral("迟到分钟") << QStringLiteral("方式"));
    for (const AttendanceRecord &r : records) {
        rows.append(QStringList()
                    << r.empNo << r.name << r.department << r.typeText() << r.punchTime
                    << r.stateText()
                    << (r.minutesLate > 0 ? QString::number(r.minutesLate) : QStringLiteral("0"))
                    << r.sourceText());
    }
    return writeCsv(filePath, rows);
}

bool ReportService::exportTransactions(const QString &filePath,
                                       const QVector<CardTransaction> &records)
{
    QList<QStringList> rows;
    rows.append(QStringList() << QStringLiteral("工号") << QStringLiteral("姓名")
                              << QStringLiteral("类型") << QStringLiteral("金额")
                              << QStringLiteral("余额") << QStringLiteral("项目")
                              << QStringLiteral("备注") << QStringLiteral("时间"));
    for (const CardTransaction &t : records) {
        rows.append(QStringList()
                    << t.empNo << t.name << t.typeText() << t.amountText()
                    << t.balanceText() << t.mealName << t.remark << t.txTime);
    }
    return writeCsv(filePath, rows);
}
