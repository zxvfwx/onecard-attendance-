#ifndef MAINWINDOW_H
#define MAINWINDOW_H

// ============================================================================
//  mainwindow.h - 主窗口（顶部导航布局）
//
//  +--------------------------------------------------------------+
//  | 智慧考勤 · 食堂一卡通  | 打卡台 员工 一卡通 记录 报表 设置 | 用户 退出 |
//  +--------------------------------------------------------------+
//  |  页面标题                                                   |
//  |  页面内容（QStackedWidget）                                  |
//  +--------------------------------------------------------------+
//
//  顶栏使用主题主色（深青绿），导航按钮为抽屉式高亮。
// ============================================================================

#include "icons.h"

#include <QMainWindow>

class QStackedWidget;
class QButtonGroup;
class QLabel;
class QTimer;
class QPushButton;
class QHBoxLayout;
class PageKiosk;
class PageProfile;
class PageEmployees;
class PageCards;
class PageRecords;
class PageMeals;
class PageSettings;
class PageSerial;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    enum Page {
        KioskPage = 0,
        ProfilePage,
        EmployeesPage,
        CardsPage,
        RecordsPage,
        MealsPage,
        SerialPage,
        SettingsPage,
        PageCount
    };

    void navigateTo(int index);
    void refreshAll();
    void applyTheme();
    /** 从卡片刷卡等外部事件跳转到指定页 */
    void showPageForCard(const QString &cardNo);

public slots:
    void logout();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onTick();
    void onNavChanged(int index);

private:
    void buildUi();
    QWidget *buildTopBar();
    void addNavTab(int index, Icons::Glyph glyph, const QString &text);

    QWidget        *m_navBar = nullptr;
    QHBoxLayout    *m_navLayout = nullptr;
    QStackedWidget *m_stack = nullptr;
    QButtonGroup   *m_navGroup = nullptr;
    QLabel         *m_pageTitle = nullptr;
    QLabel         *m_pageSubtitle = nullptr;
    QLabel         *m_clockLabel = nullptr;
    QLabel         *m_dateLabel = nullptr;
    QLabel         *m_userLabel = nullptr;
    QPushButton    *m_logoutBtn = nullptr;
    QTimer         *m_timer = nullptr;

    PageKiosk     *m_pageKiosk = nullptr;
    PageProfile   *m_pageProfile = nullptr;
    PageEmployees *m_pageEmployees = nullptr;
    PageCards     *m_pageCards = nullptr;
    PageRecords   *m_pageRecords = nullptr;
    PageMeals     *m_pageMeals = nullptr;
    PageSerial    *m_pageSerial = nullptr;
    PageSettings  *m_pageSettings = nullptr;
};

#endif // MAINWINDOW_H
