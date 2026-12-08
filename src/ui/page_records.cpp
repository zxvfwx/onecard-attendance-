#include "page_records.h"
#include "theme.h"
#include "icons.h"
#include "core/database.h"
#include "core/utils.h"
#include "service/report_service.h"

#include <QComboBox>
#include <QDateEdit>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

QTableWidgetItem *cell(const QString &text, Qt::Alignment a = Qt::AlignLeft | Qt::AlignVCenter)
{
    QTableWidgetItem *it = new QTableWidgetItem(text);
    it->setTextAlignment(int(a));
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return it;
}

QColor stateColor(int state, bool hasIn)
{
    const Theme::Palette &p = Theme::palette();
    switch (AttendanceState(state)) {
    case AttendanceState::Normal:     return p.success;
    case AttendanceState::Late:       return p.warning;
    case AttendanceState::EarlyLeave: return p.warning;
    case AttendanceState::Overtime:   return p.accent;
    case AttendanceState::Absent:     return hasIn ? p.warning : p.danger;
    }
    return p.text;
}

void setupTable(QTableWidget *t, const QStringList &headers)
{
    t->setColumnCount(headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->verticalHeader()->setVisible(false);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setShowGrid(false);
    t->setAlternatingRowColors(true);
    t->horizontalHeader()->setStretchLastSection(true);
    t->horizontalHeader()->setHighlightSections(false);
    t->verticalHeader()->setDefaultSectionSize(40);
}

} // namespace

PageRecords::PageRecords(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
    refresh();
}

void PageRecords::buildUi()
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 20);
    root->setSpacing(14);

    // ---- 查询条件 ----
    QFrame *bar = new QFrame;
    bar->setObjectName(QStringLiteral("Card"));
    QHBoxLayout *bh = new QHBoxLayout(bar);
    bh->setContentsMargins(16, 12, 16, 12);
    bh->setSpacing(10);

    bh->addWidget(new QLabel(QStringLiteral("日期")));
    m_from = new QDateEdit(QDate::currentDate().addDays(-7));
    m_from->setCalendarPopup(true);
    m_from->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    bh->addWidget(m_from);

    bh->addWidget(new QLabel(QStringLiteral("至")));
    m_to = new QDateEdit(QDate::currentDate());
    m_to->setCalendarPopup(true);
    m_to->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    bh->addWidget(m_to);

    m_keyword = new QLineEdit;
    m_keyword->setPlaceholderText(QStringLiteral("工号 / 姓名 / 部门"));
    m_keyword->setClearButtonEnabled(true);
    m_keyword->setFixedWidth(180);
    bh->addWidget(m_keyword);

    m_kind = new QComboBox;
    m_kind->addItems(QStringList() << QStringLiteral("全部类型") << QStringLiteral("上班签到")
                                   << QStringLiteral("下班签退"));
    bh->addWidget(m_kind);

    m_state = new QComboBox;
    m_state->addItems(QStringList() << QStringLiteral("全部状态") << QStringLiteral("正常")
                                    << QStringLiteral("迟到") << QStringLiteral("早退"));
    bh->addWidget(m_state);

    QPushButton *queryBtn = new QPushButton(QStringLiteral("查询"));
    queryBtn->setObjectName(QStringLiteral("Primary"));
    queryBtn->setIcon(Icons::icon(Icons::Glyph::Search, Qt::white));
    queryBtn->setCursor(Qt::PointingHandCursor);
    connect(queryBtn, &QPushButton::clicked, this, &PageRecords::onQuery);
    bh->addWidget(queryBtn);

    QPushButton *todayBtn = new QPushButton(QStringLiteral("今天"));
    todayBtn->setObjectName(QStringLiteral("Ghost"));
    todayBtn->setCursor(Qt::PointingHandCursor);
    connect(todayBtn, &QPushButton::clicked, this, [this]() {
        m_from->setDate(QDate::currentDate());
        m_to->setDate(QDate::currentDate());
        onQuery();
    });
    bh->addWidget(todayBtn);

    bh->addStretch(1);

    QPushButton *exportBtn = new QPushButton(QStringLiteral("导出当前表"));
    exportBtn->setObjectName(QStringLiteral("Ghost"));
    exportBtn->setIcon(Icons::icon(Icons::Glyph::Export, Theme::palette().textDim));
    exportBtn->setCursor(Qt::PointingHandCursor);
    connect(exportBtn, &QPushButton::clicked, this, &PageRecords::onExportAttendance);
    bh->addWidget(exportBtn);

    root->addWidget(bar);

    // ---- 标签页 ----
    m_tabs = new QTabWidget;
    m_tabs->setDocumentMode(true);

    // 考勤明细
    QWidget *w1 = new QWidget;
    QVBoxLayout *v1 = new QVBoxLayout(w1);
    v1->setContentsMargins(0, 10, 0, 0);
    v1->setSpacing(8);
    m_recordSummary = new QLabel;
    m_recordSummary->setObjectName(QStringLiteral("DimSmall"));
    v1->addWidget(m_recordSummary);

    m_recordTable = new QTableWidget;
    setupTable(m_recordTable, QStringList()
               << QStringLiteral("工号") << QStringLiteral("姓名") << QStringLiteral("部门")
               << QStringLiteral("类型") << QStringLiteral("打卡时间") << QStringLiteral("状态")
               << QStringLiteral("迟到分钟") << QStringLiteral("方式") << QStringLiteral("相似度"));
    m_recordTable->setColumnWidth(0, 90);
    m_recordTable->setColumnWidth(1, 90);
    m_recordTable->setColumnWidth(2, 100);
    m_recordTable->setColumnWidth(3, 100);
    m_recordTable->setColumnWidth(4, 170);
    m_recordTable->setColumnWidth(5, 80);
    m_recordTable->setColumnWidth(6, 90);
    m_recordTable->setColumnWidth(7, 80);
    v1->addWidget(m_recordTable, 1);
    m_tabs->addTab(w1, QStringLiteral("考勤明细"));

    // 日汇总
    QWidget *w2 = new QWidget;
    QVBoxLayout *v2 = new QVBoxLayout(w2);
    v2->setContentsMargins(0, 10, 0, 0);
    v2->setSpacing(8);
    m_dailySummary = new QLabel;
    m_dailySummary->setObjectName(QStringLiteral("DimSmall"));
    v2->addWidget(m_dailySummary);

    m_dailyTable = new QTableWidget;
    setupTable(m_dailyTable, QStringList()
               << QStringLiteral("日期") << QStringLiteral("工号") << QStringLiteral("姓名")
               << QStringLiteral("部门") << QStringLiteral("签到") << QStringLiteral("签退")
               << QStringLiteral("在岗时长") << QStringLiteral("状态"));
    m_dailyTable->setColumnWidth(0, 110);
    m_dailyTable->setColumnWidth(1, 90);
    m_dailyTable->setColumnWidth(2, 90);
    m_dailyTable->setColumnWidth(3, 110);
    m_dailyTable->setColumnWidth(4, 100);
    m_dailyTable->setColumnWidth(5, 100);
    m_dailyTable->setColumnWidth(6, 110);
    v2->addWidget(m_dailyTable, 1);
    m_tabs->addTab(w2, QStringLiteral("日汇总（截止日期当天）"));

    root->addWidget(m_tabs, 1);
}

void PageRecords::refresh()
{
    fillAttendance();
    fillDaily();
}

void PageRecords::onQuery()
{
    if (m_from->date() > m_to->date()) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("开始日期不能晚于结束日期"));
        return;
    }
    fillAttendance();
    fillDaily();
}

void PageRecords::fillAttendance()
{
    const QString from = m_from->date().toString(QStringLiteral("yyyy-MM-dd"));
    const QString to = m_to->date().toString(QStringLiteral("yyyy-MM-dd"));
    const QVector<AttendanceRecord> raw =
        Database::instance().attendanceRecords(from, to, 0, m_keyword->text());

    const int kindSel = m_kind->currentIndex();      // 0 全部, 1 签到, 2 签退
    const int stateSel = m_state->currentIndex();    // 0 全部, 1 正常, 2 迟到, 3 早退

    m_records.clear();
    for (const AttendanceRecord &r : raw) {
        if (kindSel == 1 && r.type != int(PunchType::ClockIn))
            continue;
        if (kindSel == 2 && r.type != int(PunchType::ClockOut))
            continue;
        if (stateSel == 1 && r.state != int(AttendanceState::Normal))
            continue;
        if (stateSel == 2 && r.state != int(AttendanceState::Late))
            continue;
        if (stateSel == 3 && r.state != int(AttendanceState::EarlyLeave))
            continue;
        m_records.append(r);
    }

    const Theme::Palette &p = Theme::palette();
    m_recordTable->setRowCount(0);
    int late = 0, normal = 0, early = 0;
    for (int i = 0; i < m_records.size(); ++i) {
        const AttendanceRecord &r = m_records.at(i);
        m_recordTable->insertRow(i);
        m_recordTable->setItem(i, 0, cell(r.empNo));
        m_recordTable->setItem(i, 1, cell(r.name));
        m_recordTable->setItem(i, 2, cell(r.department));

        QTableWidgetItem *ty = cell(r.typeText(), Qt::AlignCenter);
        ty->setForeground(r.type == int(PunchType::ClockIn) ? p.primary : p.accent);
        m_recordTable->setItem(i, 3, ty);

        m_recordTable->setItem(i, 4, cell(r.punchTime));
        QTableWidgetItem *st = cell(r.stateText(), Qt::AlignCenter);
        st->setForeground(stateColor(r.state, true));
        m_recordTable->setItem(i, 5, st);
        m_recordTable->setItem(i, 6, cell(r.minutesLate > 0 ? QString::number(r.minutesLate)
                                                            : QStringLiteral("-"),
                                          Qt::AlignCenter));
        m_recordTable->setItem(i, 7, cell(r.sourceText(), Qt::AlignCenter));
        m_recordTable->setItem(i, 8, cell(r.similarity > 0
                                              ? QStringLiteral("%1%").arg(int(r.similarity * 100))
                                              : QStringLiteral("-"),
                                          Qt::AlignCenter));
        if (r.state == int(AttendanceState::Late)) ++late;
        else if (r.state == int(AttendanceState::EarlyLeave)) ++early;
        else ++normal;
    }
    m_recordSummary->setText(QStringLiteral("共 %1 条记录 · 正常 %2 · 迟到 %3 · 早退 %4")
                                 .arg(m_records.size()).arg(normal).arg(late).arg(early));
}

void PageRecords::fillDaily()
{
    const QString date = m_to->date().toString(QStringLiteral("yyyy-MM-dd"));
    m_daily = Database::instance().dailySummary(date, m_keyword->text());

    m_dailyTable->setRowCount(0);
    int in = 0, late = 0, absent = 0;
    for (int i = 0; i < m_daily.size(); ++i) {
        const DailySummary &d = m_daily.at(i);
        m_dailyTable->insertRow(i);
        m_dailyTable->setItem(i, 0, cell(d.workDate));
        m_dailyTable->setItem(i, 1, cell(d.empNo));
        m_dailyTable->setItem(i, 2, cell(d.name));
        m_dailyTable->setItem(i, 3, cell(d.department));
        m_dailyTable->setItem(i, 4, cell(d.hasIn() ? d.clockIn : QStringLiteral("--:--"),
                                         Qt::AlignCenter));
        m_dailyTable->setItem(i, 5, cell(d.hasOut() ? d.clockOut : QStringLiteral("--:--"),
                                         Qt::AlignCenter));
        m_dailyTable->setItem(i, 6, cell(d.workHours.isEmpty() ? QStringLiteral("-") : d.workHours,
                                         Qt::AlignCenter));
        QTableWidgetItem *st = cell(d.stateText(), Qt::AlignCenter);
        st->setForeground(stateColor(d.state, d.hasIn()));
        m_dailyTable->setItem(i, 7, st);

        if (d.hasIn()) ++in;
        if (d.state == int(AttendanceState::Late)) ++late;
        if (!d.hasIn()) ++absent;
    }
    m_dailySummary->setText(QStringLiteral("%1 · 应到 %2 人 · 实到 %3 人 · 迟到 %4 人 · 未签到 %5 人")
                                .arg(date).arg(m_daily.size()).arg(in).arg(late).arg(absent));
}

void PageRecords::onExportAttendance()
{
    const bool dailyTab = (m_tabs->currentIndex() == 1);
    const QString base = dailyTab
        ? QStringLiteral("日汇总_") + m_to->date().toString(QStringLiteral("yyyy-MM-dd"))
        : QStringLiteral("考勤明细_") + m_from->date().toString(QStringLiteral("yyyyMMdd"))
              + QStringLiteral("_") + m_to->date().toString(QStringLiteral("yyyyMMdd"));
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出"),
        ReportService::exportDir() + QLatin1Char('/') + base + QStringLiteral(".csv"),
        QStringLiteral("CSV 文件 (*.csv)"));
    if (path.isEmpty())
        return;

    bool ok = false;
    if (dailyTab) {
        ok = ReportService::exportAttendanceDaily(
            path, m_to->date().toString(QStringLiteral("yyyy-MM-dd")), m_keyword->text());
    } else {
        ok = ReportService::exportAttendanceRecords(path, m_records);
    }
    if (ok)
        QMessageBox::information(this, QStringLiteral("导出成功"), path);
    else
        QMessageBox::warning(this, QStringLiteral("导出失败"), QStringLiteral("无法写入文件"));
}

void PageRecords::onExportDaily()
{
    onExportAttendance();
}
