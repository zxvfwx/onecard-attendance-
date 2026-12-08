#include "logindialog.h"
#include "dialog_register.h"
#include "dialog_resetpwd.h"
#include "theme.h"
#include "icons.h"
#include "core/database.h"
#include "core/utils.h"

#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

LoginDialog::LoginDialog(QWidget *parent)
    : QDialog(parent)
{
    buildUi();
}

void LoginDialog::buildUi()
{
    setWindowTitle(QStringLiteral("登录 - 人脸刷卡考勤系统"));
    setWindowIcon(Icons::appIcon());
    setFixedSize(720, 620);
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    const Theme::Palette &p = Theme::palette();

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---------------- 顶部品牌横幅（主色） ----------------
    QWidget *banner = new QWidget;
    banner->setFixedHeight(200);
    banner->setStyleSheet(QStringLiteral(
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:1,"
        " stop:0 %1, stop:1 %2);")
        .arg(p.primaryDark.name(), p.primary.name()));

    QVBoxLayout *bv = new QVBoxLayout(banner);
    bv->setContentsMargins(0, 34, 0, 26);
    bv->setSpacing(6);

    QLabel *logo = new QLabel;
    logo->setPixmap(Icons::pixmap(Icons::Glyph::Shield, 46, p.navText));
    logo->setFixedSize(46, 46);
    logo->setAlignment(Qt::AlignCenter);
    logo->setStyleSheet(QStringLiteral("background:transparent;"));
    bv->addWidget(logo, 0, Qt::AlignHCenter);

    QLabel *brand = new QLabel(QStringLiteral("人脸刷卡考勤系统"));
    brand->setAlignment(Qt::AlignCenter);
    brand->setStyleSheet(QStringLiteral(
        "color:%1; font-size:26px; font-weight:800;").arg(p.navText.name()));
    bv->addWidget(brand);

    QLabel *brandSub = new QLabel(QStringLiteral("人脸识别 · IC 卡 · 食堂一卡通"));
    brandSub->setAlignment(Qt::AlignCenter);
    brandSub->setStyleSheet(QStringLiteral("color:rgba(255,255,255,0.82); font-size:13px;"));
    bv->addWidget(brandSub);

    root->addWidget(banner);

    // ---------------- 登录卡片 ----------------
    QWidget *body = new QWidget;
    body->setObjectName(QStringLiteral("PageRoot"));
    QVBoxLayout *bl = new QVBoxLayout(body);
    bl->setContentsMargins(70, 28, 70, 24);
    bl->setSpacing(12);

    m_empNo = new QLineEdit;
    m_empNo->setPlaceholderText(QStringLiteral("账户（工号）"));
    m_empNo->setMinimumHeight(44);
    m_empNo->addAction(Icons::icon(Icons::Glyph::Users, p.textDim), QLineEdit::LeadingPosition);
    bl->addWidget(m_empNo);

    m_password = new QLineEdit;
    m_password->setPlaceholderText(QStringLiteral("密码"));
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setMinimumHeight(44);
    m_password->addAction(Icons::icon(Icons::Glyph::Shield, p.textDim), QLineEdit::LeadingPosition);
    bl->addWidget(m_password);

    // 显示密码 + 忘记密码
    QHBoxLayout *optRow = new QHBoxLayout;
    optRow->setContentsMargins(0, 0, 0, 0);
    m_showPwd = new QCheckBox(QStringLiteral("显示密码"));
    connect(m_showPwd, &QCheckBox::toggled, this, [this](bool on) {
        m_password->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    optRow->addWidget(m_showPwd);
    optRow->addStretch(1);

    QPushButton *forgotBtn = new QPushButton(QStringLiteral("忘记密码？"));
    forgotBtn->setObjectName(QStringLiteral("Link"));
    forgotBtn->setCursor(Qt::PointingHandCursor);
    connect(forgotBtn, &QPushButton::clicked, this, &LoginDialog::onForgotPassword);
    optRow->addWidget(forgotBtn);
    bl->addLayout(optRow);

    m_error = new QLabel;
    m_error->setStyleSheet(Theme::textStyle(p.danger, 12));
    m_error->setMinimumHeight(18);
    m_error->setWordWrap(true);
    bl->addWidget(m_error);

    QPushButton *loginBtn = new QPushButton(QStringLiteral("登 录"));
    loginBtn->setObjectName(QStringLiteral("Primary"));
    loginBtn->setMinimumHeight(44);
    loginBtn->setCursor(Qt::PointingHandCursor);
    loginBtn->setDefault(true);
    connect(loginBtn, &QPushButton::clicked, this, &LoginDialog::onLogin);
    bl->addWidget(loginBtn);

    QPushButton *regBtn = new QPushButton(QStringLiteral("立即注册"));
    regBtn->setObjectName(QStringLiteral("Link"));
    regBtn->setCursor(Qt::PointingHandCursor);
    connect(regBtn, &QPushButton::clicked, this, &LoginDialog::onRegister);
    bl->addWidget(regBtn, 0, Qt::AlignHCenter);

    bl->addSpacing(4);

    // 演示账号提示
    QFrame *tipBox = new QFrame;
    tipBox->setStyleSheet(QStringLiteral("background:%1; border-radius:8px;")
                              .arg(p.surfaceAlt.name()));
    QVBoxLayout *tv = new QVBoxLayout(tipBox);
    tv->setContentsMargins(14, 10, 14, 10);
    tv->setSpacing(3);

    const Employee admin = [] {
        Employee e;
        Database::instance().employeeByNo(QStringLiteral("A0001"), &e);
        return e;
    }();
    QLabel *tip1 = new QLabel(QStringLiteral("管理员演示账号：A0001 / admin123"));
    tip1->setObjectName(QStringLiteral("DimSmall"));
    QLabel *tip2 = new QLabel(QStringLiteral("普通用户：注册时选择「普通用户」即可（仅打卡与查看）"));
    tip2->setObjectName(QStringLiteral("DimSmall"));
    QLabel *tip3 = new QLabel(QStringLiteral("当前管理员数量：%1").arg(Database::instance().countAdmins()));
    tip3->setObjectName(QStringLiteral("DimSmall"));
    tv->addWidget(tip1);
    tv->addWidget(tip2);
    tv->addWidget(tip3);
    bl->addWidget(tipBox);

    bl->addStretch(1);
    root->addWidget(body, 1);

    connect(m_empNo, &QLineEdit::returnPressed, this, &LoginDialog::onLogin);
    connect(m_password, &QLineEdit::returnPressed, this, &LoginDialog::onLogin);

    m_empNo->setFocus();
}

void LoginDialog::showError(const QString &msg, QWidget *focus)
{
    m_error->setText(msg);
    if (focus)
        focus->setFocus();
}

bool LoginDialog::verify(const QString &empNo, const QString &password,
                         Employee *out, QString *err)
{
    Employee e;
    if (!Database::instance().employeeByNo(empNo, &e)) {
        if (err) *err = QStringLiteral("账户不存在");
        return false;
    }
    if (!e.isActive()) {
        if (err) *err = QStringLiteral("该账号已停用，请联系管理员");
        return false;
    }
    if (e.pinHash.isEmpty()) {
        if (err) *err = QStringLiteral("该账号尚未设置密码，请先注册或联系管理员重置");
        return false;
    }
    if (!Database::instance().verifyPassword(e.id, password)) {
        if (err) *err = QStringLiteral("密码错误");
        return false;
    }
    if (out)
        *out = e;
    return true;
}

void LoginDialog::onLogin()
{
    m_error->clear();

    const QString empNo = m_empNo->text().trimmed().toUpper();
    const QString pwd = m_password->text();

    if (empNo.isEmpty()) {
        showError(QStringLiteral("请输入账户"), m_empNo);
        return;
    }
    if (pwd.isEmpty()) {
        showError(QStringLiteral("请输入密码"), m_password);
        return;
    }

    Employee e;
    QString err;
    if (!verify(empNo, pwd, &e, &err)) {
        showError(err, m_password);
        m_password->selectAll();
        return;
    }

    m_user = e;
    accept();
}

void LoginDialog::onRegister()
{
    DialogRegister dlg(this);
    if (dlg.exec() == QDialog::Accepted && dlg.succeeded()) {
        // 注册成功后自动把账户填到登录框，省得再敲一遍
        m_empNo->setText(dlg.createdEmployee().empNo);
        m_password->clear();
        m_password->setFocus();
        m_error->clear();
    }
}

void LoginDialog::onForgotPassword()
{
    DialogResetPwd dlg(m_empNo->text().trimmed().toUpper(), this);
    if (dlg.exec() == QDialog::Accepted) {
        m_password->clear();
        m_password->setFocus();
        m_error->clear();
    }
}
