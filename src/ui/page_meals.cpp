#include "page_meals.h"
#include "theme.h"
#include "icons.h"
#include "core/database.h"
#include "core/utils.h"

#include <QDate>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QTableWidget>
#include <QVBoxLayout>

// ============================================================================
//  MiniChart - 纯 QPainter 图表（柱状图 / 折线图）
// ============================================================================

MiniChart::MiniChart(Kind kind, QWidget *parent)
    : QWidget(parent)
    , m_kind(kind)
{
    setMinimumHeight(180);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void MiniChart::setBars(const QVector<QPair<QString, double>> &data)
{
    m_data = data;
    update();
}

void MiniChart::setLine(const QVector<QPair<QString, double>> &data)
{
    m_data = data;
    update();
}

void MiniChart::setValueFormat(const QString &prefix, const QString &suffix)
{
    m_prefix = prefix;
    m_suffix = suffix;
    update();
}

void MiniChart::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const Theme::Palette &pal = Theme::palette();
    const QRectF r = rect().adjusted(6, 10, -10, -8);

    if (m_data.isEmpty()) {
        p.setPen(pal.textDim);
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("暂无数据"));
        return;
    }

    double maxV = 0.0;
    for (const auto &d : m_data)
        maxV = qMax(maxV, d.second);
    if (maxV <= 0.0)
        maxV = 1.0;
    maxV *= 1.15;

    const int labelW = 62;
    const QRectF plot(r.left() + labelW, r.top() + 12,
                      r.width() - labelW, r.height() - 36);

    QFont f = font();
    f.setPixelSize(11);
    p.setFont(f);

    // 网格 + Y 轴刻度
    const int gridLines = 4;
    for (int i = 0; i <= gridLines; ++i) {
        const double t = double(i) / gridLines;
        const double y = plot.bottom() - t * plot.height();
        p.setPen(QPen(QColor(pal.border.red(), pal.border.green(), pal.border.blue(), 150), 1));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));

        p.setPen(pal.textDim);
        const double v = maxV * t;
        const int digits = (v >= 10.0) ? 0 : 1;
        p.drawText(QRectF(r.left(), y - 8, labelW - 8, 16),
                   Qt::AlignRight | Qt::AlignVCenter,
                   m_prefix + QString::number(v, 'f', digits) + m_suffix);
    }

    const int n = int(m_data.size());
    const double slot = plot.width() / n;

    if (m_kind == Bars) {
        for (int i = 0; i < n; ++i) {
            const double v = m_data.at(i).second;
            const double h = maxV > 0 ? (v / maxV) * plot.height() : 0.0;
            const double barW = qMin(slot * 0.5, 46.0);
            const QRectF bar(plot.left() + i * slot + (slot - barW) / 2,
                             plot.bottom() - h, barW, h);

            QLinearGradient g(bar.topLeft(), bar.bottomLeft());
            g.setColorAt(0.0, pal.primary);
            g.setColorAt(1.0, QColor(pal.primary.red(), pal.primary.green(),
                                     pal.primary.blue(), 90));
            p.setPen(Qt::NoPen);
            p.setBrush(h > 2 ? QBrush(g) : QBrush(pal.surfaceAlt));
            if (h > 2)
                p.drawRoundedRect(bar, 5, 5);

            p.setPen(pal.text);
            p.drawText(QRectF(bar.left() - 16, bar.top() - 19, bar.width() + 32, 16),
                       Qt::AlignCenter,
                       QString::number(v, 'f', (v == int(v)) ? 0 : 1) + m_suffix);

            p.setPen(pal.textDim);
            p.drawText(QRectF(plot.left() + i * slot, plot.bottom() + 4, slot, 20),
                       Qt::AlignCenter, m_data.at(i).first);
        }
    } else {
        // 只把大于 0 的点连成折线：休息日/无数据的天不参与连线，
        // 避免出现“掉到 0 再回升”的误导性折线
        QPolygonF pts;
        for (int i = 0; i < n; ++i) {
            const double v = m_data.at(i).second;
            if (v <= 0.0)
                continue;
            const double x = plot.left() + slot * (i + 0.5);
            const double y = plot.bottom() - (v / maxV) * plot.height();
            pts << QPointF(x, y);
        }

        if (pts.isEmpty()) {
            p.setPen(pal.textDim);
            p.drawText(plot, Qt::AlignCenter, QStringLiteral("所选区间暂无消费数据"));
        } else {

        QPainterPath area;
        area.moveTo(pts.first().x(), plot.bottom());
        for (const QPointF &pt : pts)
            area.lineTo(pt);
        area.lineTo(pts.last().x(), plot.bottom());
        area.closeSubpath();

        QLinearGradient ag(0, plot.top(), 0, plot.bottom());
        ag.setColorAt(0.0, QColor(pal.accent.red(), pal.accent.green(), pal.accent.blue(), 120));
        ag.setColorAt(1.0, QColor(pal.accent.red(), pal.accent.green(), pal.accent.blue(), 0));
        p.setPen(Qt::NoPen);
        p.setBrush(ag);
        p.drawPath(area);

        QPen linePen(pal.accent, 2.4);
        linePen.setJoinStyle(Qt::RoundJoin);
        p.setPen(linePen);
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(pts);

        const int markerCount = int(pts.size());
        for (int i = 0; i < markerCount; ++i) {
            p.setPen(QPen(pal.surface, 2));
            p.setBrush(pal.accent);
            p.drawEllipse(pts.at(i), 4.2, 4.2);
        }
        for (int i = 0; i < n; ++i) {
            p.setPen(pal.textDim);
            p.drawText(QRectF(plot.left() + i * slot, plot.bottom() + 4, slot, 20),
                       Qt::AlignCenter, m_data.at(i).first);
        }
        {
            const double v = m_data.last().second;
            p.setPen(pal.text);
            p.drawText(QRectF(pts.last().x() - 44, pts.last().y() - 26, 88, 16),
                       Qt::AlignCenter, m_prefix + QString::number(v, 'f', 1) + m_suffix);
        }
        }   // end of non-empty guard
    }
}

// ============================================================================
//  PageMeals
// ============================================================================

namespace {

QWidget *kpiCard(Icons::Glyph glyph, const QColor &color, const QString &title, QLabel **out)
{
    QFrame *card = new QFrame;
    card->setObjectName(QStringLiteral("StatCard"));
    QVBoxLayout *v = new QVBoxLayout(card);
    v->setContentsMargins(16, 14, 16, 14);
    v->setSpacing(6);

    QHBoxLayout *h = new QHBoxLayout;
    h->setSpacing(8);
    QLabel *ic = new QLabel;
    ic->setPixmap(Icons::pixmap(glyph, 18, color));
    ic->setFixedSize(18, 18);
    h->addWidget(ic);
    QLabel *t = new QLabel(title);
    t->setObjectName(QStringLiteral("DimSmall"));
    h->addWidget(t);
    h->addStretch(1);
    v->addLayout(h);

    QLabel *val = new QLabel(QStringLiteral("0"));
    val->setStyleSheet(QStringLiteral("font-size:26px; font-weight:700; color:%1;")
                           .arg(color.name()));
    v->addWidget(val);
    if (out)
        *out = val;
    return card;
}

QWidget *chartCard(const QString &title, MiniChart **chart, MiniChart::Kind kind)
{
    QFrame *card = new QFrame;
    card->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *v = new QVBoxLayout(card);
    v->setContentsMargins(16, 14, 16, 12);
    v->setSpacing(8);
    QLabel *t = new QLabel(title);
    t->setObjectName(QStringLiteral("H3"));
    v->addWidget(t);
    *chart = new MiniChart(kind);
    v->addWidget(*chart, 1);
    return card;
}

} // namespace

PageMeals::PageMeals(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
    refresh();
}

void PageMeals::buildUi()
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 20);
    root->setSpacing(16);

    const Theme::Palette &p = Theme::palette();

    // ---- KPI ----
    QHBoxLayout *kpiRow = new QHBoxLayout;
    kpiRow->setSpacing(14);
    kpiRow->addWidget(kpiCard(Icons::Glyph::Card, p.primary, QStringLiteral("今日消费笔数"), &m_todayMeal));
    kpiRow->addWidget(kpiCard(Icons::Glyph::Money, p.success, QStringLiteral("今日营业额"), &m_todayAmount));
    kpiRow->addWidget(kpiCard(Icons::Glyph::Users, p.accent, QStringLiteral("人均消费"), &m_avgPerPerson));
    kpiRow->addWidget(kpiCard(Icons::Glyph::Warning, p.warning, QStringLiteral("低余额人数"), &m_lowBalance));
    root->addLayout(kpiRow);

    // ---- 图表 ----
    QHBoxLayout *charts = new QHBoxLayout;
    charts->setSpacing(16);
    QWidget *lc = chartCard(QStringLiteral("近 7 天食堂营业额"), &m_line, MiniChart::Line);
    m_line->setValueFormat(QStringLiteral("￥"), QString());
    QWidget *bc = chartCard(QStringLiteral("今日各部门签到人数"), &m_bars, MiniChart::Bars);
    m_bars->setValueFormat(QString(), QStringLiteral(" 人"));
    charts->addWidget(lc, 1);
    charts->addWidget(bc, 1);
    root->addLayout(charts, 3);

    // ---- 明细 ----
    QFrame *tableCard = new QFrame;
    tableCard->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *tv = new QVBoxLayout(tableCard);
    tv->setContentsMargins(14, 14, 14, 14);
    tv->setSpacing(8);
    QLabel *tt = new QLabel(QStringLiteral("今日消费明细"));
    tt->setObjectName(QStringLiteral("H3"));
    tv->addWidget(tt);

    m_table = new QTableWidget;
    m_table->setColumnCount(5);
    m_table->setHorizontalHeaderLabels(QStringList()
        << QStringLiteral("员工") << QStringLiteral("餐次") << QStringLiteral("金额")
        << QStringLiteral("余额") << QStringLiteral("时间"));
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setShowGrid(false);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->verticalHeader()->setDefaultSectionSize(38);
    m_table->setColumnWidth(0, 200);
    m_table->setColumnWidth(1, 90);
    m_table->setColumnWidth(2, 100);
    m_table->setColumnWidth(3, 100);
    tv->addWidget(m_table, 1);
    root->addWidget(tableCard, 2);
}

void PageMeals::refresh()
{
    const QString today = Utils::todayDate();
    const DashboardStats s = Database::instance().dashboardStats(today);

    if (m_todayMeal)
        m_todayMeal->setText(QString::number(s.mealCount));
    if (m_todayAmount)
        m_todayAmount->setText(QStringLiteral("￥") + QString::number(s.mealAmount, 'f', 2));
    if (m_avgPerPerson) {
        const double avg = s.clockedIn > 0 ? s.mealAmount / s.clockedIn : 0.0;
        m_avgPerPerson->setText(QStringLiteral("￥") + QString::number(avg, 'f', 2));
    }

    const double warn = Database::instance().config().lowBalanceWarn;
    int low = 0;
    for (const Employee &e : Database::instance().employees(QString(), true)) {
        if (!e.cardNo.isEmpty() && e.balanceCent / 100.0 < warn)
            ++low;
    }
    if (m_lowBalance)
        m_lowBalance->setText(QString::number(low));

    if (m_line) {
        QVector<QPair<QString, double>> line;
        for (const auto &pr : Database::instance().recentMealAmounts(7))
            line.append(pr);
        m_line->setLine(line);
    }

    if (m_bars) {
        QVector<QPair<QString, double>> bars;
        for (const auto &pr : Database::instance().departmentAttendance(today))
            bars.append(qMakePair(pr.first, double(pr.second)));
        m_bars->setBars(bars);
    }

    if (m_table) {
        const QVector<CardTransaction> list =
            Database::instance().transactions(today, today, 0, int(CardTxType::Meal));
        m_table->setRowCount(0);
        for (int i = 0; i < list.size(); ++i) {
            const CardTransaction &t = list.at(i);
            m_table->insertRow(i);
            QTableWidgetItem *it0 = new QTableWidgetItem(
                QStringLiteral("%1  %2").arg(t.name, t.empNo));
            it0->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            m_table->setItem(i, 0, it0);

            QTableWidgetItem *it1 = new QTableWidgetItem(t.mealName);
            it1->setTextAlignment(int(Qt::AlignCenter));
            m_table->setItem(i, 1, it1);

            QTableWidgetItem *it2 = new QTableWidgetItem(QStringLiteral("￥") + Utils::centToText(t.amountCent));
            it2->setTextAlignment(int(Qt::AlignRight | Qt::AlignVCenter));
            m_table->setItem(i, 2, it2);

            QTableWidgetItem *it3 = new QTableWidgetItem(QStringLiteral("￥") + Utils::centToText(t.balanceCent));
            it3->setTextAlignment(int(Qt::AlignRight | Qt::AlignVCenter));
            m_table->setItem(i, 3, it3);

            QTableWidgetItem *it4 = new QTableWidgetItem(t.txTime.mid(11));
            it4->setTextAlignment(int(Qt::AlignCenter));
            m_table->setItem(i, 4, it4);
        }
    }
}
