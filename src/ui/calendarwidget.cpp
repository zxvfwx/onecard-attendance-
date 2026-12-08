#include "calendarwidget.h"
#include "theme.h"
#include "core/models.h"

#include <QFont>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

namespace {

const int kCellH = 52;      // 每格高度
const int kHeaderH = 26;    // 星期标题高度

QString weekdayName(int dayOfWeek)
{
    static const char *names[] = { "一", "二", "三", "四", "五", "六", "日" };
    return QString::fromUtf8(names[qBound(1, dayOfWeek, 7) - 1]);
}

} // namespace

CalendarWidget::CalendarWidget(QWidget *parent)
    : QWidget(parent)
{
    const QDate today = QDate::currentDate();
    m_year = today.year();
    m_month = today.month();
    setMouseTracking(true);
    setMinimumHeight(kHeaderH + kCellH * 6 + 8);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void CalendarWidget::setMonth(int year, int month)
{
    if (year < 1970 || year > 2200 || month < 1 || month > 12)
        return;
    m_year = year;
    m_month = month;
    m_hover = QDate();
    update();
    emit monthChanged(m_year, m_month);
}

void CalendarWidget::setData(const QMap<QDate, DayStatus> &data)
{
    m_data = data;
    update();
}

QRect CalendarWidget::cellRect(int row, int col) const
{
    const int w = width() / 7;
    const int x = col * w;
    const int y = kHeaderH + row * kCellH;
    return QRect(x, y, w - 1, kCellH - 1);
}

void CalendarWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const Theme::Palette &pal = Theme::palette();
    const QDate first(m_year, m_month, 1);
    const int daysInMonth = first.daysInMonth();
    // Qt: 周一=1 ... 周日=7，我们把周一作为第一列
    const int firstCol = first.dayOfWeek() - 1;
    const QDate today = QDate::currentDate();

    // ---- 星期标题 ----
    QFont f = font();
    f.setPixelSize(12);
    p.setFont(f);
    for (int c = 0; c < 7; ++c) {
        const QRect r = cellRect(-1, c);
        QRect rh(0, 0, width() / 7, kHeaderH);
        rh.moveLeft(c * (width() / 7));
        const bool weekend = (c >= 5);
        p.setPen(weekend ? pal.warning : pal.textDim);
        p.drawText(rh, Qt::AlignCenter, weekdayName(c + 1));
    }

    // ---- 日期格 ----
    for (int d = 1; d <= daysInMonth; ++d) {
        const QDate date(m_year, m_month, d);
        const int idx = firstCol + d - 1;
        const int row = idx / 7;
        const int col = idx % 7;
        const QRect r = cellRect(row, col);

        const bool isWeekend = (date.dayOfWeek() >= 6);
        const bool isFuture = (date > today);
        const bool isToday = (date == today);
        const bool hasData = m_data.contains(date);

        // 背景
        QColor bg = pal.surface;
        if (hasData) {
            const DayStatus st = m_data.value(date);
            QColor tint = pal.success;
            if (st.state == int(AttendanceState::Late)
                || st.state == int(AttendanceState::EarlyLeave))
                tint = pal.warning;
            else if (st.state == int(AttendanceState::Absent))
                tint = pal.danger;
            else if (!st.hasIn)
                tint = pal.textDim;
            bg = QColor(tint.red(), tint.green(), tint.blue(), Theme::isDark() ? 60 : 38);
        } else if (isWeekend) {
            bg = pal.surfaceAlt;
        } else if (isFuture) {
            bg = pal.surfaceAlt;
        }

        if (date == m_hover)
            bg = QColor(pal.primary.red(), pal.primary.green(), pal.primary.blue(), 60);

        QPainterPath box;
        box.addRoundedRect(QRectF(r).adjusted(2, 2, -2, -2), 7, 7);
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawPath(box);

        // 今天的描边
        if (isToday) {
            p.setPen(QPen(pal.primary, 1.6));
            p.setBrush(Qt::NoBrush);
            p.drawPath(box);
        }

        // 日期数字
        f.setPixelSize(13);
        f.setBold(hasData || isToday);
        p.setFont(f);
        p.setPen(isFuture ? pal.textDim : pal.text);
        p.drawText(QRect(r.left(), r.top() + 4, r.width(), 18),
                   Qt::AlignCenter, QString::number(d));

        // 状态文字
        if (hasData) {
            const DayStatus st = m_data.value(date);
            QString label;
            if (!st.hasIn)
                label = QStringLiteral("未到");
            else if (st.state == int(AttendanceState::Late))
                label = QStringLiteral("迟到%1分").arg(st.minutesLate);
            else if (st.state == int(AttendanceState::EarlyLeave))
                label = QStringLiteral("早退");
            else if (st.hasOut)
                label = st.clockIn.left(5) + QStringLiteral("-") + st.clockOut.left(5);
            else
                label = st.clockIn.left(5) + QStringLiteral("-未签退");

            f.setPixelSize(10);
            f.setBold(false);
            p.setFont(f);
            QColor c = pal.textDim;
            if (st.state == int(AttendanceState::Late)
                || st.state == int(AttendanceState::EarlyLeave))
                c = pal.warning;
            else if (!st.hasIn)
                c = pal.danger;
            else if (st.hasOut)
                c = pal.success;
            p.setPen(c);
            p.drawText(QRect(r.left() + 2, r.top() + 24, r.width() - 4, 22),
                       Qt::AlignCenter, label);
        }
    }
}

QDate CalendarWidget::dateAt(const QPoint &pos) const
{
    if (pos.y() < kHeaderH)
        return QDate();
    const int col = pos.x() / qMax(1, width() / 7);
    const int row = (pos.y() - kHeaderH) / kCellH;
    if (col < 0 || col > 6 || row < 0 || row > 5)
        return QDate();

    const QDate first(m_year, m_month, 1);
    const int firstCol = first.dayOfWeek() - 1;
    const int day = row * 7 + col - firstCol + 1;
    if (day < 1 || day > first.daysInMonth())
        return QDate();
    return QDate(m_year, m_month, day);
}

void CalendarWidget::mouseMoveEvent(QMouseEvent *event)
{
    const QDate d = dateAt(event->pos());
    if (d != m_hover) {
        m_hover = d;
        if (d.isValid() && m_data.contains(d)) {
            const DayStatus st = m_data.value(d);
            QString tip = QStringLiteral("%1\n签到：%2\n签退：%3")
                              .arg(d.toString(QStringLiteral("yyyy-MM-dd")),
                                   st.hasIn ? st.clockIn : QStringLiteral("--:--"),
                                   st.hasOut ? st.clockOut : QStringLiteral("--:--"));
            QToolTip::showText(event->globalPos(), tip, this);
        } else {
            QToolTip::hideText();
        }
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void CalendarWidget::leaveEvent(QEvent *event)
{
    m_hover = QDate();
    update();
    QWidget::leaveEvent(event);
}

void CalendarWidget::mousePressEvent(QMouseEvent *event)
{
    const QDate d = dateAt(event->pos());
    if (d.isValid())
        emit dayClicked(d);
    QWidget::mousePressEvent(event);
}
