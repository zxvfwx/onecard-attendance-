#ifndef PAGE_PROFILE_H
#define PAGE_PROFILE_H

// ============================================================================
//  page_profile.h - 我的（个人中心）
//
//  这是「普通用户」登录后最需要的页面：看自己的东西，而不是全公司的报表。
//  管理员也能用，方便查看单个员工的完整情况。
//
//  内容：
//    * 个人信息卡：头像 / 姓名 / 工号 / 部门 / 角色 / 卡号 / 人脸状态
//    * 考勤月历  ：颜色标记正常 / 迟到 / 缺勤，悬停看当天签到签退时间
//    * 本月统计  ：出勤天数、迟到次数、未签到、平均在岗时长
//    * 我的饭卡  ：余额、本月消费、最近 6 笔流水
// ============================================================================

#include "core/models.h"

#include <QWidget>

class QLabel;
class QTableWidget;
class CalendarWidget;
class QComboBox;

class PageProfile : public QWidget
{
    Q_OBJECT
public:
    explicit PageProfile(QWidget *parent = nullptr);

    void refresh();

private slots:
    void onPrevMonth();
    void onNextMonth();
    void onThisMonth();

private:
    void buildUi();
    void loadMonth();
    void updateHeader();
    void updateStats();
    void updateCard();

    QLabel         *m_avatar = nullptr;
    QLabel         *m_name = nullptr;
    QLabel         *m_meta = nullptr;
    QLabel         *m_roleBadge = nullptr;
    QLabel         *m_cardBadge = nullptr;
    QLabel         *m_faceBadge = nullptr;

    QLabel         *m_monthLabel = nullptr;
    CalendarWidget *m_calendar = nullptr;

    QLabel         *m_daysPresent = nullptr;
    QLabel         *m_daysLate = nullptr;
    QLabel         *m_daysAbsent = nullptr;
    QLabel         *m_avgHours = nullptr;

    QLabel         *m_balance = nullptr;
    QLabel         *m_monthSpend = nullptr;
    QTableWidget   *m_txTable = nullptr;

    int m_year = 0;
    int m_month = 0;
};

#endif // PAGE_PROFILE_H
