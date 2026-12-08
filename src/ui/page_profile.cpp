#include "page_profile.h"
#include "calendarwidget.h"
#include "theme.h"
#include "icons.h"
#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"

#include <QDate>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

QWidget *statBox(Icons::Glyph glyph, const QColor &color, const QString &title, QLabel **value)
{
    QFrame *card = new QFrame;
    card->setObjectName(QStringLiteral("StatCard"));
    QVBoxLayout *v = new QVBoxLayout(card);
    v->setContentsMargins(14, 12, 14, 12);
    v->setSpacing(4);

    QHBoxLayout *h = new QHBoxLayout;
    h->setSpacing(6);
    QLabel *ic = new QLabel;
    ic->setPixmap(Icons::pixmap(glyph, 16, color));
    ic->setFixedSize(16, 16);
    h->addWidget(ic);
    QLabel *t = new QLabel(title);
    t->setObjectName(QStringLiteral("DimSmall"));
    h->addWidget(t);
    h->addStretch(1);
    v->addLayout(h);

    QLabel *val = new QLabel(QStringLiteral("0"));
    val->setStyleSheet(Theme::textStyle(color, 24, true));
    v->addWidget(val);
    *value = val;
    return card;
}

} // namespace

PageProfile::PageProfile(QWidget *parent)
    : QWidget(parent)
{
    const QDate today = QDate::currentDate();
    m_year = today.year();
    m_month = today.month();

    buildUi();
    refresh();
}

void PageProfile::buildUi()
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 16, 24, 20);
    root->setSpacing(14);

    const Theme::Palette &p = Theme::palette();

    // ---------------- 个人信息卡 ----------------
    QFrame *head = new QFrame;
    head->setObjectName(QStringLiteral("Card"));
    QHBoxLayout *hv = new QHBoxLayout(head);
    hv->setContentsMargins(20, 16, 20, 16);
    hv->setSpacing(16);

    m_avatar = new QLabel;
    m_avatar->setFixedSize(60, 60);
    m_avatar->setAlignment(Qt::AlignCenter);
    m_avatar->setStyleSheet(QStringLiteral(
        "background:%1; color:#FFFFFF; border-radius:30px; font-size:24px; font-weight:700;")
        .arg(p.primary.name()));
    hv->addWidget(m_avatar);

    QVBoxLayout *info = new QVBoxLayout;
    info->setSpacing(4);
    m_name = new QLabel;
    m_name->setStyleSheet(Theme::textStyle(p.text, 20, true));
    info->addWidget(m_name);
    m_meta = new QLabel;
    m_meta->setObjectName(QStringLiteral("DimSmall"));
    info->addWidget(m_meta);
    hv->addLayout(info, 1);

    m_roleBadge = new QLabel;
    m_roleBadge->setAlignment(Qt::AlignCenter);
    m_roleBadge->setFixedHeight(26);
    hv->addWidget(m_roleBadge, 0, Qt::AlignVCenter);

    m_cardBadge = new QLabel;
    m_cardBadge->setAlignment(Qt::AlignCenter);
    m_cardBadge->setFixedHeight(26);
    hv->addWidget(m_cardBadge, 0, Qt::AlignVCenter);

    m_faceBadge = new QLabel;
    m_faceBadge->setAlignment(Qt::AlignCenter);
    m_faceBadge->setFixedHeight(26);
    hv->addWidget(m_faceBadge, 0, Qt::AlignVCenter);

    root->addWidget(head);

    // ---------------- 主体：左日历 / 右统计 ----------------
    QHBoxLayout *cols = new QHBoxLayout;
    cols->setSpacing(14);

    // ---- 左：月历 ----
    QFrame *calCard = new QFrame;
    calCard->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *cv = new QVBoxLayout(calCard);
    cv->setContentsMargins(16, 14, 16, 14);
    cv->setSpacing(10);

    QHBoxLayout *calHead = new QHBoxLayout;
    calHead->setSpacing(8);
    QLabel *ct = new QLabel(QStringLiteral("考勤日历"));
    ct->setObjectName(QStringLiteral("H3"));
    calHead->addWidget(ct);
    calHead->addStretch(1);

    QPushButton *prev = new QPushButton(QStringLiteral("‹"));
    prev->setObjectName(QStringLiteral("Ghost"));
    prev->setFixedSize(30, 28);
    prev->setCursor(Qt::PointingHandCursor);
    connect(prev, &QPushButton::clicked, this, &PageProfile::onPrevMonth);
    calHead->addWidget(prev);

    m_monthLabel = new QLabel;
    m_monthLabel->setMinimumWidth(96);
    m_monthLabel->setAlignment(Qt::AlignCenter);
    m_monthLabel->setStyleSheet(Theme::textStyle(p.text, 14, true));
    calHead->addWidget(m_monthLabel);

    QPushButton *next = new QPushButton(QStringLiteral("›"));
    next->setObjectName(QStringLiteral("Ghost"));
    next->setFixedSize(30, 28);
    next->setCursor(Qt::PointingHandCursor);
    connect(next, &QPushButton::clicked, this, &PageProfile::onNextMonth);
    calHead->addWidget(next);

    QPushButton *thisMonth = new QPushButton(QStringLiteral("本月"));
    thisMonth->setObjectName(QStringLiteral("Ghost"));
    thisMonth->setFixedHeight(28);
    thisMonth->setCursor(Qt::PointingHandCursor);
    connect(thisMonth, &QPushButton::clicked, this, &PageProfile::onThisMonth);
    calHead->addWidget(thisMonth);
    cv->addLayout(calHead);

    m_calendar = new CalendarWidget;
    cv->addWidget(m_calendar);

    // 图例
    QHBoxLayout *legend = new QHBoxLayout;
    legend->setSpacing(14);
    auto addLegend = [&](const QColor &c, const QString &text) {
        QLabel *dot = new QLabel;
        dot->setFixedSize(9, 9);
        dot->setStyleSheet(QStringLiteral("background:%1; border-radius:4px;").arg(c.name()));
        legend->addWidget(dot);
        QLabel *l = new QLabel(text);
        l->setObjectName(QStringLiteral("DimSmall"));
        legend->addWidget(l);
        legend->addSpacing(4);
    };
    addLegend(p.success, QStringLiteral("正常"));
    addLegend(p.warning, QStringLiteral("迟到/早退"));
    addLegend(p.danger, QStringLiteral("未签到"));
    addLegend(p.textDim, QStringLiteral("无记录"));
    legend->addStretch(1);
    cv->addLayout(legend);

    cols->addWidget(calCard, 3);

    // ---- 右：统计 + 饭卡 ----
    QWidget *rightCol = new QWidget;
    rightCol->setObjectName(QStringLiteral("PageRoot"));
    QVBoxLayout *rv = new QVBoxLayout(rightCol);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->setSpacing(14);

    // 本月统计
    QFrame *statCard = new QFrame;
    statCard->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *sv = new QVBoxLayout(statCard);
    sv->setContentsMargins(16, 14, 16, 14);
    sv->setSpacing(10);
    QLabel *st = new QLabel(QStringLiteral("本月统计"));
    st->setObjectName(QStringLiteral("H3"));
    sv->addWidget(st);

    QHBoxLayout *s1 = new QHBoxLayout;
    s1->setSpacing(10);
    s1->addWidget(statBox(Icons::Glyph::Check, p.success, QStringLiteral("出勤"), &m_daysPresent));
    s1->addWidget(statBox(Icons::Glyph::Clock, p.warning, QStringLiteral("迟到"), &m_daysLate));
    sv->addLayout(s1);
    QHBoxLayout *s2 = new QHBoxLayout;
    s2->setSpacing(10);
    s2->addWidget(statBox(Icons::Glyph::Warning, p.danger, QStringLiteral("未签到"), &m_daysAbsent));
    s2->addWidget(statBox(Icons::Glyph::ArrowRight, p.accent,
                           QStringLiteral("平均在岗"), &m_avgHours));
    sv->addLayout(s2);
    rv->addWidget(statCard);

    // 我的饭卡
    QFrame *cardBox = new QFrame;
    cardBox->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *bv = new QVBoxLayout(cardBox);
    bv->setContentsMargins(16, 14, 16, 14);
    bv->setSpacing(10);

    QHBoxLayout *bh = new QHBoxLayout;
    QLabel *bt = new QLabel(QStringLiteral("我的饭卡"));
    bt->setObjectName(QStringLiteral("H3"));
    bh->addWidget(bt);
    bh->addStretch(1);
    bv->addLayout(bh);

    m_balance = new QLabel(QStringLiteral("￥0.00"));
    m_balance->setStyleSheet(Theme::textStyle(p.accent, 26, true));
    bv->addWidget(m_balance);

    m_monthSpend = new QLabel;
    m_monthSpend->setObjectName(QStringLiteral("DimSmall"));
    bv->addWidget(m_monthSpend);

    m_txTable = new QTableWidget;
    m_txTable->setColumnCount(3);
    m_txTable->setHorizontalHeaderLabels(QStringList()
        << QStringLiteral("时间") << QStringLiteral("项目") << QStringLiteral("金额"));
    m_txTable->verticalHeader()->setVisible(false);
    m_txTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_txTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_txTable->setShowGrid(false);
    m_txTable->horizontalHeader()->setStretchLastSection(true);
    m_txTable->horizontalHeader()->setHighlightSections(false);
    m_txTable->verticalHeader()->setDefaultSectionSize(32);
    m_txTable->setColumnWidth(0, 120);
    m_txTable->setColumnWidth(1, 90);
    m_txTable->setMinimumHeight(160);
    bv->addWidget(m_txTable, 1);

    rv->addWidget(cardBox, 1);

    cols->addWidget(rightCol, 2);
    root->addLayout(cols, 1);
}

// ============================================================================
//  数据
// ============================================================================

void PageProfile::refresh()
{
    updateHeader();
    loadMonth();
    updateStats();
    updateCard();
}

void PageProfile::updateHeader()
{
    const Employee me = AppContext::instance().currentUser();
    const Theme::Palette &p = Theme::palette();

    m_avatar->setText(Utils::initialsOf(me.name));
    m_name->setText(me.name);
    m_meta->setText(QStringLiteral("工号 %1 · %2 · %3")
                        .arg(me.empNo,
                             me.department.isEmpty() ? QStringLiteral("未分配") : me.department,
                             me.role.isEmpty() ? QStringLiteral("员工") : me.role));

    // 角色
    if (me.isAdmin()) {
        m_roleBadge->setText(QStringLiteral("管理员"));
        m_roleBadge->setStyleSheet(QStringLiteral(
            "background:%1; color:#FFFFFF; border-radius:9px; padding:3px 12px;"
            " font-weight:600;").arg(p.primary.name()));
    } else {
        m_roleBadge->setText(QStringLiteral("普通用户"));
        m_roleBadge->setStyleSheet(QStringLiteral(
            "background:%1; color:%2; border-radius:9px; padding:3px 12px;"
            " font-weight:600;").arg(p.surfaceAlt.name(), p.textDim.name()));
    }

    // 卡号
    if (me.cardNo.isEmpty()) {
        m_cardBadge->setText(QStringLiteral("未发卡"));
        m_cardBadge->setStyleSheet(QStringLiteral(
            "background:%1; color:%2; border-radius:9px; padding:3px 12px;"
            " font-weight:600;").arg(p.surfaceAlt.name(), p.textDim.name()));
    } else {
        m_cardBadge->setText(QStringLiteral("卡号 %1").arg(me.cardNo));
        m_cardBadge->setStyleSheet(QStringLiteral(
            "background:%1; color:#FFFFFF; border-radius:9px; padding:3px 12px;"
            " font-weight:600;").arg(p.success.name()));
    }

    // 人脸
    if (me.hasFace) {
        m_faceBadge->setText(QStringLiteral("人脸已录入"));
        m_faceBadge->setStyleSheet(QStringLiteral(
            "background:%1; color:#FFFFFF; border-radius:9px; padding:3px 12px;"
            " font-weight:600;").arg(p.success.name()));
    } else {
        m_faceBadge->setText(QStringLiteral("人脸未录入"));
        m_faceBadge->setStyleSheet(QStringLiteral(
            "background:%1; color:#FFFFFF; border-radius:9px; padding:3px 12px;"
            " font-weight:600;").arg(p.warning.name()));
    }
}

void PageProfile::onPrevMonth()
{
    if (--m_month < 1) {
        m_month = 12;
        --m_year;
    }
    loadMonth();
    updateStats();
}

void PageProfile::onNextMonth()
{
    if (++m_month > 12) {
        m_month = 1;
        ++m_year;
    }
    loadMonth();
    updateStats();
}

void PageProfile::onThisMonth()
{
    const QDate today = QDate::currentDate();
    m_year = today.year();
    m_month = today.month();
    loadMonth();
    updateStats();
}

void PageProfile::loadMonth()
{
    const Employee me = AppContext::instance().currentUser();
    m_monthLabel->setText(QStringLiteral("%1 年 %2 月").arg(m_year).arg(m_month));

    const QDate first(m_year, m_month, 1);
    const QDate last(m_year, m_month, first.daysInMonth());

    const QVector<AttendanceRecord> recs = Database::instance().attendanceRecords(
        first.toString(QStringLiteral("yyyy-MM-dd")),
        last.toString(QStringLiteral("yyyy-MM-dd")),
        me.id, QString());

    QMap<QDate, DayStatus> map;
    for (const AttendanceRecord &r : recs) {
        const QDate d = QDate::fromString(r.punchTime.left(10), QStringLiteral("yyyy-MM-dd"));
        if (!d.isValid())
            continue;
        DayStatus st = map.value(d);
        if (r.type == int(PunchType::ClockIn)) {
            if (!st.hasIn || r.punchTime.mid(11) < st.clockIn)
                st.clockIn = r.punchTime.mid(11);
            st.hasIn = true;
            if (r.state == int(AttendanceState::Late)) {
                st.state = int(AttendanceState::Late);
                st.minutesLate = qMax(st.minutesLate, r.minutesLate);
            } else if (st.state < 0) {
                st.state = int(AttendanceState::Normal);
            }
        } else {
            st.clockOut = r.punchTime.mid(11);
            st.hasOut = true;
            if (r.state == int(AttendanceState::EarlyLeave)
                && st.state != int(AttendanceState::Late))
                st.state = int(AttendanceState::EarlyLeave);
            else if (st.state < 0)
                st.state = int(AttendanceState::Normal);
        }
        map.insert(d, st);
    }

    // 工作日但完全没有记录的，标成「未签到」，这样日历和右侧统计口径一致
    const QDate today = QDate::currentDate();
    QDate hireDate = QDate::fromString(me.hiredate, QStringLiteral("yyyy-MM-dd"));
    if (!hireDate.isValid())
        hireDate = first;                       // 没有入职日期就按本月算
    const QDate absentFrom = qMax(hireDate, first);

    for (QDate d = absentFrom; d <= last; d = d.addDays(1)) {
        if (d.dayOfWeek() >= 6)
            continue;                           // 周末不算缺勤
        if (d > today)
            continue;                           // 未来不算
        if (map.contains(d))
            continue;                           // 已有打卡记录
        DayStatus st;
        st.hasIn = false;
        st.state = int(AttendanceState::Absent);
        map.insert(d, st);
    }

    m_calendar->setMonth(m_year, m_month);
    m_calendar->setData(map);
}

void PageProfile::updateStats()
{
    const Employee me = AppContext::instance().currentUser();
    const QDate first(m_year, m_month, 1);
    const QDate last(m_year, m_month, first.daysInMonth());

    const QVector<AttendanceRecord> recs = Database::instance().attendanceRecords(
        first.toString(QStringLiteral("yyyy-MM-dd")),
        last.toString(QStringLiteral("yyyy-MM-dd")),
        me.id, QString());

    QSet<QDate> presentDays, lateDays;
    qint64 totalMinutes = 0;
    int pairs = 0;

    // 按天聚合
    QMap<QDate, QPair<QString, QString>> inOut;
    for (const AttendanceRecord &r : recs) {
        const QDate d = QDate::fromString(r.punchTime.left(10), QStringLiteral("yyyy-MM-dd"));
        if (!d.isValid())
            continue;
        presentDays.insert(d);
        if (r.state == int(AttendanceState::Late))
            lateDays.insert(d);
        QPair<QString, QString> &io = inOut[d];
        if (r.type == int(PunchType::ClockIn))
            io.first = r.punchTime;
        else if (!r.punchTime.isEmpty())
            io.second = r.punchTime;
    }
    for (auto it = inOut.constBegin(); it != inOut.constEnd(); ++it) {
        if (it.value().first.isEmpty() || it.value().second.isEmpty())
            continue;
        const QDateTime a = QDateTime::fromString(it.value().first,
                                                  QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        const QDateTime b = QDateTime::fromString(it.value().second,
                                                  QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        if (a.isValid() && b.isValid() && b > a) {
            totalMinutes += a.secsTo(b) / 60;
            ++pairs;
        }
    }

    // 应出勤工作日（本月今天之前、非周末）
    const QDate today = QDate::currentDate();
    int workdays = 0;
    for (QDate d = first; d <= last; d = d.addDays(1)) {
        if (d.dayOfWeek() >= 6)
            continue;
        if (d > today)
            continue;
        ++workdays;
    }
    // 入职日期之前的不用算
    const QDate hire = QDate::fromString(me.hiredate, QStringLiteral("yyyy-MM-dd"));
    if (hire.isValid() && hire.year() > 1970) {
        for (QDate d = first; d < hire && d <= last; d = d.addDays(1)) {
            if (d.dayOfWeek() < 6 && d <= today && workdays > 0)
                --workdays;
        }
    }

    const int absent = qMax(0, workdays - presentDays.size());
    m_daysPresent->setText(QString::number(presentDays.size()));
    m_daysLate->setText(QString::number(lateDays.size()));
    m_daysAbsent->setText(QString::number(absent));
    m_avgHours->setText(pairs > 0
                            ? QString::number(double(totalMinutes) / pairs / 60.0, 'f', 1)
                            : QStringLiteral("-"));
}

void PageProfile::updateCard()
{
    const Employee me = AppContext::instance().currentUser();
    const Theme::Palette &p = Theme::palette();

    m_balance->setText(QStringLiteral("￥") + me.balanceText());

    const QDate first(m_year, m_month, 1);
    const QDate last(m_year, m_month, first.daysInMonth());
    const QVector<CardTransaction> txs = Database::instance().transactions(
        first.toString(QStringLiteral("yyyy-MM-dd")),
        last.toString(QStringLiteral("yyyy-MM-dd")),
        me.id, -1, QString());

    int spendCent = 0;
    for (const CardTransaction &t : txs) {
        if (t.type == int(CardTxType::Meal))
            spendCent += t.amountCent;
    }

    const double warn = Database::instance().config().lowBalanceWarn;
    QString spendText = QStringLiteral("本月消费 ￥%1").arg(Utils::centToText(spendCent));
    if (me.balanceCent / 100.0 < warn)
        spendText += QStringLiteral("　·　余额偏低，请及时充值");
    m_monthSpend->setText(spendText);
    m_monthSpend->setStyleSheet(Theme::textStyle(
        me.balanceCent / 100.0 < warn ? p.danger : p.textDim, 12));

    // 最近 6 笔
    m_txTable->setRowCount(0);
    const int show = qMin(6, txs.size());
    for (int i = 0; i < show; ++i) {
        const CardTransaction &t = txs.at(i);
        m_txTable->insertRow(i);

        QTableWidgetItem *c0 = new QTableWidgetItem(Utils::prettyDateTime(t.txTime));
        c0->setFlags(Qt::ItemIsEnabled);
        m_txTable->setItem(i, 0, c0);

        QTableWidgetItem *c1 = new QTableWidgetItem(
            t.type == int(CardTxType::Meal) ? t.mealName : t.typeText());
        c1->setFlags(Qt::ItemIsEnabled);
        m_txTable->setItem(i, 1, c1);

        QTableWidgetItem *c2 = new QTableWidgetItem(t.amountText());
        c2->setTextAlignment(int(Qt::AlignRight | Qt::AlignVCenter));
        c2->setForeground(t.type == int(CardTxType::Meal) ? p.danger : p.success);
        m_txTable->setItem(i, 2, c2);
    }
}
