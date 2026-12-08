#ifndef PAGE_MEALS_H
#define PAGE_MEALS_H

// ============================================================================
//  page_meals.h - 食堂消费报表
//
//   * 顶部：今日关键指标
//   * 左下：近 7 天消费金额折线图
//   * 右下：今日各部门签到柱状图
//   * 底部：消费明细 Top 列表
// ============================================================================

#include <QRectF>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QLabel;
class QTableWidget;

//! 简易图表控件（柱状图 / 折线图），纯 QPainter 绘制，无需 QtCharts
class MiniChart : public QWidget
{
    Q_OBJECT
public:
    enum Kind { Bars, Line };

    explicit MiniChart(Kind kind, QWidget *parent = nullptr);
    void setBars(const QVector<QPair<QString, double>> &data);
    void setLine(const QVector<QPair<QString, double>> &data);
    void setValueFormat(const QString &prefix, const QString &suffix);

    QSize minimumSizeHint() const override { return QSize(300, 180); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Kind    m_kind;
    QVector<QPair<QString, double>> m_data;
    QString m_prefix;
    QString m_suffix;
};

class PageMeals : public QWidget
{
    Q_OBJECT
public:
    explicit PageMeals(QWidget *parent = nullptr);

    void refresh();

private:
    void buildUi();

    QLabel     *m_todayMeal = nullptr;
    QLabel     *m_todayAmount = nullptr;
    QLabel     *m_avgPerPerson = nullptr;
    QLabel     *m_lowBalance = nullptr;
    MiniChart  *m_line = nullptr;
    MiniChart  *m_bars = nullptr;
    QTableWidget *m_table = nullptr;
};

#endif // PAGE_MEALS_H
