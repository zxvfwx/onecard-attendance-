#ifndef CALENDARWIDGET_H
#define CALENDARWIDGET_H

// ============================================================================
//  calendarwidget.h - 考勤月历
//
//  自己绘制的月历控件（不依赖任何第三方库）：
//    * 每格显示「日」+ 状态点
//    * 颜色：绿=正常、橙=迟到/早退、红=缺勤、灰=无记录、蓝灰=周末/未来
//    * 鼠标悬停显示当天详情（签到/签退时间）
//    * 顶部显示月份，可左右翻月
// ============================================================================

#include <QDate>
#include <QMap>
#include <QVector>
#include <QWidget>

//! 某一天的考勤状态
struct DayStatus
{
    bool hasIn = false;
    bool hasOut = false;
    QString clockIn;        //!< HH:mm:ss
    QString clockOut;       //!< HH:mm:ss
    int  state = -1;        //!< AttendanceState，-1 表示无记录
    int  minutesLate = 0;
};

class CalendarWidget : public QWidget
{
    Q_OBJECT
public:
    explicit CalendarWidget(QWidget *parent = nullptr);

    void setMonth(int year, int month);
    void setData(const QMap<QDate, DayStatus> &data);
    QDate currentMonth() const { return QDate(m_year, m_month, 1); }

signals:
    void dayClicked(const QDate &date);
    void monthChanged(int year, int month);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QRect cellRect(int row, int col) const;
    QDate dateAt(const QPoint &pos) const;

    int  m_year = 0;
    int  m_month = 0;
    QMap<QDate, DayStatus> m_data;
    QDate m_hover;
    QDate m_selected;
};

#endif // CALENDARWIDGET_H
