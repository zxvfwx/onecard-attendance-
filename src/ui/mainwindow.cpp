#include "mainwindow.h"
#include "page_kiosk.h"
#include "page_employees.h"
#include "page_profile.h"
#include "page_cards.h"
#include "page_records.h"
#include "page_meals.h"
#include "page_serial.h"
#include "page_settings.h"
#include "theme.h"
#include "icons.h"
#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QLabel *makeLabel(const QString &text, const QString &objectName = QString())
{
    QLabel *l = new QLabel(text);
    if (!objectName.isEmpty())
        l->setObjectName(objectName);
    return l;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowIcon(Icons::appIcon());
    setWindowTitle(QStringLiteral("智慧考勤 · 食堂一卡通系统"));
    buildUi();

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &MainWindow::onTick);
    m_timer->start();
    onTick();

    // 数据变化时自动刷新当前页
    connect(&AppContext::instance(), &AppContext::dataChanged, this, [this]() {
        const int idx = m_stack ? m_stack->currentIndex() : -1;
        if (idx == EmployeesPage && m_pageEmployees) m_pageEmployees->refresh();
        if (idx == CardsPage && m_pageCards)         m_pageCards->refresh();
        if (idx == RecordsPage && m_pageRecords)     m_pageRecords->refresh();
        if (idx == MealsPage && m_pageMeals)         m_pageMeals->refresh();
        if (idx == KioskPage && m_pageKiosk)         m_pageKiosk->refresh();
        if (idx == ProfilePage && m_pageProfile)     m_pageProfile->refresh();
    });
}

MainWindow::~MainWindow()
{
}

// ============================================================================
//  界面
// ============================================================================

QWidget *MainWindow::buildTopBar()
{
    QWidget *bar = new QWidget;
    bar->setObjectName(QStringLiteral("NavBar"));
    bar->setFixedHeight(64);
    bar->setAutoFillBackground(true);

    QHBoxLayout *h = new QHBoxLayout(bar);
    h->setContentsMargins(16, 0, 14, 0);
    h->setSpacing(8);
    m_navLayout = h;

    // ---- 品牌 ----
    QLabel *logo = new QLabel;
    logo->setPixmap(Icons::pixmap(Icons::Glyph::Shield, 30, Theme::palette().navText));
    logo->setFixedSize(30, 30);
    h->addWidget(logo);

    QVBoxLayout *brandBox = new QVBoxLayout;
    brandBox->setContentsMargins(0, 0, 0, 0);
    brandBox->setSpacing(0);
    QLabel *brand = makeLabel(QStringLiteral("智慧考勤"), QStringLiteral("NavBrand"));
    QLabel *brandSub = makeLabel(QStringLiteral("食堂一卡通"), QStringLiteral("NavBrandSub"));
    brandBox->addWidget(brand);
    brandBox->addWidget(brandSub);
    h->addLayout(brandBox);
    h->addSpacing(16);

    // ---- 导航 ----
    m_navGroup = new QButtonGroup(this);
    m_navGroup->setExclusive(true);
    connect(m_navGroup, static_cast<void (QButtonGroup::*)(int)>(&QButtonGroup::buttonClicked),
            this, &MainWindow::onNavChanged);

    addNavTab(KioskPage, Icons::Glyph::Face, QStringLiteral("打卡台"));
    addNavTab(ProfilePage, Icons::Glyph::Fingerprint, QStringLiteral("我的"));
    addNavTab(EmployeesPage, Icons::Glyph::Users, QStringLiteral("员工"));
    addNavTab(CardsPage, Icons::Glyph::Money, QStringLiteral("一卡通"));
    addNavTab(RecordsPage, Icons::Glyph::Records, QStringLiteral("考勤"));
    addNavTab(MealsPage, Icons::Glyph::Chart, QStringLiteral("报表"));
    addNavTab(SerialPage, Icons::Glyph::Chip, QStringLiteral("串口"));
    addNavTab(SettingsPage, Icons::Glyph::Settings, QStringLiteral("设置"));

    h->addStretch(1);

    // ---- 时钟 ----
    QVBoxLayout *clockBox = new QVBoxLayout;
    clockBox->setContentsMargins(0, 0, 0, 0);
    clockBox->setSpacing(0);
    m_clockLabel = makeLabel(QStringLiteral("--:--:--"), QStringLiteral("NavUser"));
    m_clockLabel->setObjectName(QStringLiteral("Mono"));
    m_clockLabel->setStyleSheet(Theme::textStyle(Theme::palette().navText, 16, true));
    m_clockLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_clockLabel->setMinimumWidth(110);
    m_dateLabel = makeLabel(QStringLiteral("----"), QStringLiteral("NavBrandSub"));
    m_dateLabel->setStyleSheet(Theme::textStyle(Theme::palette().navText, 11));
    m_dateLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_dateLabel->setMinimumWidth(110);
    clockBox->addWidget(m_clockLabel);
    clockBox->addWidget(m_dateLabel);
    h->addLayout(clockBox);
    h->addSpacing(16);

    // ---- 用户 ----
    const Employee user = AppContext::instance().currentUser();
    QLabel *avatar = new QLabel(Utils::initialsOf(user.name));
    avatar->setFixedSize(32, 32);
    avatar->setAlignment(Qt::AlignCenter);
    avatar->setStyleSheet(QStringLiteral(
        "background:rgba(255,255,255,0.22); color:%1; border-radius:16px;"
        " font-size:14px; font-weight:700;").arg(Theme::palette().navText.name()));
    h->addWidget(avatar);

    m_userLabel = makeLabel(QStringLiteral("%1（%2）")
                                .arg(user.name, user.isAdmin() ? QStringLiteral("管理员")
                                                               : QStringLiteral("员工")),
                            QStringLiteral("NavUser"));
    h->addWidget(m_userLabel);

    m_logoutBtn = new QPushButton(QStringLiteral("退出"));
    m_logoutBtn->setObjectName(QStringLiteral("NavAction"));
    m_logoutBtn->setCursor(Qt::PointingHandCursor);
    connect(m_logoutBtn, &QPushButton::clicked, this, &MainWindow::logout);
    h->addWidget(m_logoutBtn);

    return bar;
}

void MainWindow::addNavTab(int index, Icons::Glyph glyph, const QString &text)
{
    QPushButton *btn = new QPushButton(text);
    btn->setObjectName(QStringLiteral("NavTab"));
    btn->setCheckable(true);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setIcon(Icons::icon(glyph, Theme::palette().navText));
    btn->setIconSize(QSize(16, 16));
    m_navGroup->addButton(btn, index);

    // 插入到“导航区”末尾（stretch 之前）
    if (m_navLayout)
        m_navLayout->insertWidget(m_navLayout->count(), btn);
    else if (m_navBar) {
        QHBoxLayout *h = qobject_cast<QHBoxLayout *>(m_navBar->layout());
        if (h)
            h->insertWidget(h->count() - 1, btn);
    }
    Q_UNUSED(index)
}

void MainWindow::buildUi()
{
    setMinimumSize(1180, 720);

    QWidget *central = new QWidget;
    central->setObjectName(QStringLiteral("PageRoot"));
    QVBoxLayout *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 顶栏
    m_navBar = buildTopBar();
    root->addWidget(m_navBar);

    // 页面标题条
    QFrame *header = new QFrame;
    header->setObjectName(QStringLiteral("PageHeader"));
    header->setFixedHeight(70);
    QHBoxLayout *hh = new QHBoxLayout(header);
    hh->setContentsMargins(24, 0, 24, 0);
    hh->setSpacing(12);

    m_pageTitle = makeLabel(QStringLiteral("打卡台"), QStringLiteral("PageTitle"));
    m_pageTitle->setMinimumWidth(140);
    hh->addWidget(m_pageTitle);
    m_pageSubtitle = makeLabel(QString(), QStringLiteral("DimSmall"));
    hh->addWidget(m_pageSubtitle);
    hh->addStretch(1);
    root->addWidget(header);

    // 内容
    m_stack = new QStackedWidget;
    m_pageKiosk     = new PageKiosk;
    m_pageProfile   = new PageProfile;
    m_pageEmployees = new PageEmployees;
    m_pageCards     = new PageCards;
    m_pageRecords   = new PageRecords;
    m_pageMeals     = new PageMeals;
    m_pageSerial    = new PageSerial;
    m_pageSettings  = new PageSettings();
    m_stack->insertWidget(KioskPage, m_pageKiosk);
    m_stack->insertWidget(ProfilePage, m_pageProfile);
    m_stack->insertWidget(EmployeesPage, m_pageEmployees);
    m_stack->insertWidget(CardsPage, m_pageCards);
    m_stack->insertWidget(RecordsPage, m_pageRecords);
    m_stack->insertWidget(MealsPage, m_pageMeals);
    m_stack->insertWidget(SerialPage, m_pageSerial);
    m_stack->insertWidget(SettingsPage, m_pageSettings);
    root->addWidget(m_stack, 1);

    setCentralWidget(central);

    // 隐藏管理员专属页
    const Employee user = AppContext::instance().currentUser();
    if (!user.isAdmin()) {
        const int adminOnly[] = { EmployeesPage, CardsPage, SerialPage, SettingsPage };
        for (int p : adminOnly) {
            QAbstractButton *b = m_navGroup->button(p);
            if (b)
                b->setVisible(false);
        }
    }

    if (QAbstractButton *first = m_navGroup->button(KioskPage)) {
        first->setChecked(true);
        onNavChanged(KioskPage);
    }
}

// ============================================================================
//  交互
// ============================================================================

void MainWindow::onNavChanged(int index)
{
    if (!m_stack)
        return;
    m_stack->setCurrentIndex(index);

    static const char *titles[] = {
        "打卡台", "我的", "员工信息管理", "一卡通充值", "考勤记录查询",
        "报表统计", "串口调试", "系统设置"
    };
    static const char *subtitles[] = {
        "人脸识别 / 刷卡打卡与食堂消费",
        "我的考勤日历、本月统计与饭卡余额",
        "员工档案、发卡与人脸录入",
        "饭卡充值、冲正与交易流水",
        "考勤明细与日汇总，可导出 CSV",
        "营业额、签到率与消费统计",
        "读卡器串口收发包调试",
        "考勤规则、饭卡价格与人脸参数"
    };
    if (index >= 0 && index < PageCount) {
        if (m_pageTitle)
            m_pageTitle->setText(QString::fromUtf8(titles[index]));
        if (m_pageSubtitle)
            m_pageSubtitle->setText(QString::fromUtf8(subtitles[index]));
    }

    // 摄像头只在打卡台页面运行，切走时暂停以节省 CPU
    if (m_pageKiosk && m_pageKiosk->cameraRunning())
        m_pageKiosk->setCameraActive(index == KioskPage);

    switch (index) {
    case KioskPage:     if (m_pageKiosk) m_pageKiosk->refresh(); break;
    case ProfilePage:   if (m_pageProfile) m_pageProfile->refresh(); break;
    case EmployeesPage: if (m_pageEmployees) m_pageEmployees->refresh(); break;
    case CardsPage:     if (m_pageCards) m_pageCards->refresh(); break;
    case RecordsPage:   if (m_pageRecords) m_pageRecords->refresh(); break;
    case MealsPage:     if (m_pageMeals) m_pageMeals->refresh(); break;
    case SerialPage:    if (m_pageSerial) m_pageSerial->refresh(); break;
    case SettingsPage:  if (m_pageSettings) m_pageSettings->refresh(); break;
    default: break;
    }
}

void MainWindow::navigateTo(int index)
{
    if (QAbstractButton *b = m_navGroup->button(index)) {
        if (b->isHidden())
            return;
        b->setChecked(true);
    }
    onNavChanged(index);
}

void MainWindow::showPageForCard(const QString &cardNo)
{
    Employee e;
    if (Database::instance().employeeByCard(cardNo, &e))
        navigateTo(EmployeesPage);
}

void MainWindow::refreshAll()
{
    if (m_pageKiosk)     m_pageKiosk->refresh();
    if (m_pageProfile)   m_pageProfile->refresh();
    if (m_pageEmployees) m_pageEmployees->refresh();
    if (m_pageCards)     m_pageCards->refresh();
    if (m_pageRecords)   m_pageRecords->refresh();
    if (m_pageMeals)     m_pageMeals->refresh();
    if (m_pageSerial)    m_pageSerial->refresh();
    if (m_pageSettings)  m_pageSettings->refresh();
}

void MainWindow::applyTheme()
{
    refreshAll();
}

void MainWindow::onTick()
{
    const QDateTime now = QDateTime::currentDateTime();
    if (m_clockLabel)
        m_clockLabel->setText(now.time().toString(QStringLiteral("HH:mm:ss")));

    if (m_dateLabel) {
        static const char *weekdays[] = { "星期一", "星期二", "星期三", "星期四",
                                          "星期五", "星期六", "星期日" };
        const QString wd = QString::fromUtf8(weekdays[now.date().dayOfWeek() - 1]);
        m_dateLabel->setText(now.date().toString(QStringLiteral("yyyy年M月d日  "))
                             + wd);
    }
}

void MainWindow::logout()
{
    const auto ret = QMessageBox::question(this, QStringLiteral("退出登录"),
                                           QStringLiteral("确定要退出当前账号吗？"),
                                           QMessageBox::Yes | QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;

    if (m_pageKiosk)
        m_pageKiosk->stopCamera();
    AppContext::instance().setCurrentUser(Employee());
    if (m_timer)
        m_timer->stop();
    close();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_pageKiosk)
        m_pageKiosk->stopCamera();
    QMainWindow::closeEvent(event);
}
