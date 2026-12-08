#ifndef PAGE_RECORDS_H
#define PAGE_RECORDS_H

// ============================================================================
//  page_records.h - 记录查询
//
//  两个标签页：
//   * 考勤记录：按日期区间 + 关键字查询，统计迟到/早退/正常
//   * 日汇总表：某一天所有员工的签到签退情况
//  支持导出 CSV。
// ============================================================================

#include "core/models.h"

#include <QWidget>

class QTableWidget;
class QLineEdit;
class QDateEdit;
class QLabel;
class QTabWidget;
class QComboBox;

class PageRecords : public QWidget
{
    Q_OBJECT
public:
    explicit PageRecords(QWidget *parent = nullptr);

    void refresh();

private slots:
    void onQuery();
    void onExportAttendance();
    void onExportDaily();

private:
    void buildUi();
    void fillAttendance();
    void fillDaily();

    QDateEdit    *m_from = nullptr;
    QDateEdit    *m_to = nullptr;
    QLineEdit    *m_keyword = nullptr;
    QComboBox    *m_kind = nullptr;
    QComboBox    *m_state = nullptr;

    QTabWidget   *m_tabs = nullptr;
    QTableWidget *m_recordTable = nullptr;
    QTableWidget *m_dailyTable = nullptr;
    QLabel       *m_recordSummary = nullptr;
    QLabel       *m_dailySummary = nullptr;

    QVector<AttendanceRecord> m_records;
    QVector<DailySummary>     m_daily;
};

#endif // PAGE_RECORDS_H
