#include "dialog_register.h"
#include "theme.h"
#include "icons.h"
#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"
#include "device/cardreader.h"

#include <QButtonGroup>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

namespace {
//! 管理员注册码的默认值（可在 settings 表 admin_code 中覆盖）
const char *kDefaultAdminCode = "admin888";
}

DialogRegister::DialogRegister(QWidget *parent)
    : QDialog(parent)
{
    buildUi();
}

DialogRegister::~DialogRegister()
{
    stopReader();
}

void DialogRegister::buildUi()
{
    setWindowTitle(QStringLiteral("注册账号"));
    setWindowIcon(Icons::appIcon());
    setMinimumWidth(520);
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(34, 26, 34, 22);
    root->setSpacing(12);

    // ---- 标题 ----
    QLabel *title = new QLabel(QStringLiteral("注册账号"));
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(Theme::textStyle(Theme::palette().text, 24, true));
    root->addWidget(title);

    QLabel *sub = new QLabel(QStringLiteral("填好信息即可用来登录系统"));
    sub->setAlignment(Qt::AlignCenter);
    sub->setObjectName(QStringLiteral("DimSmall"));
    root->addWidget(sub);
    root->addSpacing(6);

    // ---- 表单 ----
    QFormLayout *form = new QFormLayout;
    form->setSpacing(10);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    m_account = new QLineEdit;
    m_account->setPlaceholderText(QStringLiteral("登录用的工号，例如 A0011"));
    form->addRow(QStringLiteral("账户 *"), m_account);

    m_name = new QLineEdit;
    m_name->setPlaceholderText(QStringLiteral("真实姓名"));
    form->addRow(QStringLiteral("姓名 *"), m_name);

    m_password = new QLineEdit;
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setPlaceholderText(QStringLiteral("至少 6 位"));
    form->addRow(QStringLiteral("密码 *"), m_password);

    m_password2 = new QLineEdit;
    m_password2->setEchoMode(QLineEdit::Password);
    m_password2->setPlaceholderText(QStringLiteral("再输入一次密码"));
    form->addRow(QStringLiteral("确认密码 *"), m_password2);

    m_phone = new QLineEdit;
    m_phone->setPlaceholderText(QStringLiteral("11 位手机号，找回密码要用"));
    m_phone->setMaxLength(11);
    form->addRow(QStringLiteral("电话 *"), m_phone);

    m_email = new QLineEdit;
    m_email->setPlaceholderText(QStringLiteral("邮箱（选填）"));
    form->addRow(QStringLiteral("邮箱"), m_email);

    // ---- 身份 ----
    QWidget *roleWrap = new QWidget;
    QHBoxLayout *roleLayout = new QHBoxLayout(roleWrap);
    roleLayout->setContentsMargins(0, 0, 0, 0);
    roleLayout->setSpacing(22);

    QButtonGroup *roleGroup = new QButtonGroup(this);
    m_roleStaff = new QRadioButton(QStringLiteral("普通用户"));
    m_roleAdmin = new QRadioButton(QStringLiteral("管理员"));
    m_roleStaff->setChecked(true);
    roleGroup->addButton(m_roleStaff);
    roleGroup->addButton(m_roleAdmin);
    roleLayout->addWidget(m_roleStaff);
    roleLayout->addWidget(m_roleAdmin);
    roleLayout->addStretch(1);
    form->addRow(QStringLiteral("身份"), roleWrap);

    m_adminCode = new QLineEdit;
    m_adminCode->setEchoMode(QLineEdit::Password);
    m_adminCode->setPlaceholderText(QStringLiteral("管理员注册码"));
    m_adminCode->setVisible(false);
    m_adminCodeLabel = new QLabel(QStringLiteral("注册码 *"));
    m_adminCodeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_adminCodeLabel->setVisible(false);
    form->addRow(m_adminCodeLabel, m_adminCode);


    m_adminCodeHint = new QLabel(QStringLiteral(
        "普通用户只能打卡与查看记录；管理员可管理员工、充值、改设置。"
        "默认注册码 admin888（可在系统设置里修改）。"));
    m_adminCodeHint->setObjectName(QStringLiteral("DimSmall"));
    m_adminCodeHint->setWordWrap(true);
    m_adminCodeHint->setVisible(false);
    form->addRow(QString(), m_adminCodeHint);

    // ---- RFID ----
    QWidget *rfidWrap = new QWidget;
    QHBoxLayout *rfidLayout = new QHBoxLayout(rfidWrap);
    rfidLayout->setContentsMargins(0, 0, 0, 0);
    rfidLayout->setSpacing(10);

    m_cardLabel = new QLabel(QStringLiteral("未绑定"));
    m_cardLabel->setObjectName(QStringLiteral("PillDim"));
    m_cardLabel->setMinimumWidth(120);
    m_cardLabel->setAlignment(Qt::AlignCenter);
    rfidLayout->addWidget(m_cardLabel);

    m_bindBtn = new QPushButton(QStringLiteral("刷卡绑定"));
    m_bindBtn->setObjectName(QStringLiteral("Primary"));
    m_bindBtn->setCursor(Qt::PointingHandCursor);
    m_bindBtn->setFixedWidth(110);
    connect(m_bindBtn, &QPushButton::clicked, this, &DialogRegister::onBindCard);
    rfidLayout->addWidget(m_bindBtn);
    rfidLayout->addStretch(1);
    form->addRow(QStringLiteral("RFID"), rfidWrap);

    root->addLayout(form);

    // ---- 错误提示 ----
    m_error = new QLabel;
    m_error->setStyleSheet(Theme::textStyle(Theme::palette().danger, 12));
    m_error->setMinimumHeight(18);
    m_error->setWordWrap(true);
    root->addWidget(m_error);

    // ---- 按钮 ----
    QPushButton *regBtn = new QPushButton(QStringLiteral("立即注册"));
    regBtn->setObjectName(QStringLiteral("Primary"));
    regBtn->setMinimumHeight(42);
    regBtn->setCursor(Qt::PointingHandCursor);
    regBtn->setDefault(true);
    connect(regBtn, &QPushButton::clicked, this, &DialogRegister::onRegister);
    root->addWidget(regBtn);

    QPushButton *backBtn = new QPushButton(QStringLiteral("已有账号？立即登录"));
    backBtn->setObjectName(QStringLiteral("Link"));
    backBtn->setCursor(Qt::PointingHandCursor);
    connect(backBtn, &QPushButton::clicked, this, &DialogRegister::backToLogin);
    root->addWidget(backBtn);

    connect(m_roleAdmin, &QRadioButton::toggled, this, &DialogRegister::onRoleChanged);
    connect(m_password2, &QLineEdit::returnPressed, this, &DialogRegister::onRegister);

    m_account->setFocus();
}

void DialogRegister::onRoleChanged()
{
    const bool admin = m_roleAdmin->isChecked();
    m_adminCode->setVisible(admin);
    if (m_adminCodeLabel)
        m_adminCodeLabel->setVisible(admin);
    m_adminCodeHint->setVisible(admin);
    if (admin)
        m_adminCode->setFocus();
    adjustSize();
}

// ============================================================================
//  刷卡绑定
// ============================================================================

void DialogRegister::onBindCard()
{
    if (m_reader && m_reader->isOpen()) {
        stopReader();
        m_bindBtn->setText(QStringLiteral("刷卡绑定"));
        return;
    }

    if (!m_reader) {
        m_reader = new CardReader(this);
        connect(m_reader, &CardReader::swipe, this, [this](const CardSwipe &s) {
            onCardSwipe(s.cardNo);
        });
        connect(m_reader, &CardReader::errorOccurred, this, [this](const QString &msg) {
            showError(msg);
        });
    }

    const AppConfig cfg = m_reader ? Database::instance().config() : AppConfig();
    m_reader->open(cfg.serialPort, cfg.baudRate);
    m_bindBtn->setText(QStringLiteral("取消绑定"));
    m_cardLabel->setText(QStringLiteral("请刷卡…"));
}

void DialogRegister::onCardSwipe(const QString &cardNo)
{
    m_cardNo = cardNo;
    m_cardLabel->setText(cardNo);
    m_cardLabel->setStyleSheet(QStringLiteral(
        "background:%1; color:#FFFFFF; border-radius:9px; padding:3px 10px;"
        " font-weight:600;").arg(Theme::palette().success.name()));
    clearError();
    stopReader();
    m_bindBtn->setText(QStringLiteral("重新绑定"));
}

void DialogRegister::stopReader()
{
    if (m_reader && m_reader->isOpen())
        m_reader->close();
}

// ============================================================================
//  提交
// ============================================================================

void DialogRegister::showError(const QString &msg, QWidget *focus)
{
    m_error->setText(msg);
    if (focus)
        focus->setFocus();
}

void DialogRegister::clearError()
{
    m_error->clear();
}

void DialogRegister::onRegister()
{
    clearError();

    const QString account = m_account->text().trimmed().toUpper();
    const QString name = m_name->text().trimmed();
    const QString pwd = m_password->text();
    const QString pwd2 = m_password2->text();
    const QString phone = m_phone->text().trimmed();
    const QString email = m_email->text().trimmed();

    // ---- 校验 ----
    if (account.isEmpty()) {
        showError(QStringLiteral("请填写账户（工号）"), m_account);
        return;
    }
    if (account.size() < 3) {
        showError(QStringLiteral("账户至少 3 位"), m_account);
        return;
    }
    if (name.isEmpty()) {
        showError(QStringLiteral("请填写姓名"), m_name);
        return;
    }
    if (pwd.size() < 6) {
        showError(QStringLiteral("密码至少 6 位"), m_password);
        return;
    }
    if (pwd != pwd2) {
        showError(QStringLiteral("两次输入的密码不一致"), m_password2);
        return;
    }
    if (phone.size() != 11 || !phone.at(0).isDigit()) {
        showError(QStringLiteral("电话需为 11 位数字（找回密码时要用）"), m_phone);
        return;
    }
    if (!email.isEmpty() && !email.contains(QLatin1Char('@'))) {
        showError(QStringLiteral("邮箱格式不正确"), m_email);
        return;
    }

    // 账户不能重复
    Employee exists;
    if (Database::instance().employeeByNo(account, &exists)) {
        showError(QStringLiteral("账户 %1 已被注册").arg(account), m_account);
        return;
    }
    // 手机号不能重复（否则找回密码会找错人）
    Employee byPhone;
    if (Database::instance().employeeByPhone(phone, &byPhone)) {
        showError(QStringLiteral("该手机号已被 %1 使用").arg(byPhone.name), m_phone);
        return;
    }

    // 管理员需要注册码
    const bool wantAdmin = m_roleAdmin->isChecked();
    if (wantAdmin) {
        const QString expect = Database::instance().setting(
            QStringLiteral("admin_code"), QString::fromLatin1(kDefaultAdminCode));
        if (m_adminCode->text().trimmed() != expect) {
            showError(QStringLiteral("管理员注册码不正确"), m_adminCode);
            return;
        }
    }

    // 卡号若已绑定别人则拒绝
    if (!m_cardNo.isEmpty()) {
        Employee cardOwner;
        if (Database::instance().employeeByCard(m_cardNo, &cardOwner)) {
            showError(QStringLiteral("卡号 %1 已绑定给 %2，请换一张卡")
                          .arg(m_cardNo, cardOwner.name));
            return;
        }
    }

    // ---- 写库 ----
    Employee e;
    e.empNo      = account;
    e.name       = name;
    e.phone      = phone;
    e.department = QStringLiteral("未分配");
    e.role       = wantAdmin ? QStringLiteral("管理员") : QStringLiteral("员工");
    e.roleType   = wantAdmin ? int(UserRole::Admin) : int(UserRole::Staff);
    e.status     = int(EmployeeStatus::Active);
    e.cardNo     = m_cardNo;
    e.balanceCent = 0;
    e.hiredate   = Utils::todayDate();
    e.createdAt  = Utils::nowDateTime();
    e.updatedAt  = e.createdAt;

    if (!Database::instance().insertEmployee(&e)) {
        showError(Database::instance().lastError(), m_account);
        return;
    }
    // 密码单独写入（insertEmployee 不处理明文密码）
    if (!Database::instance().updatePassword(e.id, pwd)) {
        showError(Database::instance().lastError(), m_password);
        return;
    }

    // 开户送 0 元充值流水，保证一卡通流水有起点
    Employee saved;
    if (Database::instance().employeeById(e.id, &saved)) {
        e = saved;
    }

    m_created = e;
    m_succeeded = true;

    QMessageBox::information(
        this, QStringLiteral("注册成功"),
        QStringLiteral("账号 %1 注册成功！\n\n身份：%2\n%3\n\n现在可以用该账号登录了。")
            .arg(account,
                 wantAdmin ? QStringLiteral("管理员（可管理员工与设置）")
                           : QStringLiteral("普通用户（打卡 / 查看记录）"),
                 m_cardNo.isEmpty() ? QStringLiteral("（未绑定 RFID 卡）")
                                    : QStringLiteral("已绑定卡号 %1").arg(m_cardNo)));
    accept();
}

void DialogRegister::backToLogin()
{
    stopReader();
    reject();
}
