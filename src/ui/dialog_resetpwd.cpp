#include "dialog_resetpwd.h"
#include "theme.h"
#include "icons.h"
#include "core/database.h"
#include "core/utils.h"

#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

DialogResetPwd::DialogResetPwd(QWidget *parent)
    : QDialog(parent)
{
    buildUi();
}

DialogResetPwd::DialogResetPwd(const QString &account, QWidget *parent)
    : QDialog(parent)
{
    buildUi();
    if (m_account)
        m_account->setText(account);
    if (m_phone)
        m_phone->setFocus();
}

void DialogResetPwd::buildUi()
{
    setWindowTitle(QStringLiteral("重置密码"));
    setWindowIcon(Icons::appIcon());
    setMinimumWidth(470);
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(34, 26, 34, 22);
    root->setSpacing(12);

    QLabel *title = new QLabel(QStringLiteral("重置密码"));
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(Theme::textStyle(Theme::palette().text, 24, true));
    root->addWidget(title);

    QLabel *sub = new QLabel(QStringLiteral("验证注册手机号后即可设置新密码"));
    sub->setAlignment(Qt::AlignCenter);
    sub->setObjectName(QStringLiteral("DimSmall"));
    root->addWidget(sub);
    root->addSpacing(6);

    QFormLayout *form = new QFormLayout;
    form->setSpacing(10);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    m_account = new QLineEdit;
    m_account->setPlaceholderText(QStringLiteral("要重置的账户（工号）"));
    form->addRow(QStringLiteral("账户 *"), m_account);

    m_phone = new QLineEdit;
    m_phone->setPlaceholderText(QStringLiteral("注册时填写的 11 位手机号"));
    m_phone->setMaxLength(11);
    form->addRow(QStringLiteral("注册电话 *"), m_phone);

    m_password = new QLineEdit;
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setPlaceholderText(QStringLiteral("新密码，至少 6 位"));
    form->addRow(QStringLiteral("新密码 *"), m_password);

    m_password2 = new QLineEdit;
    m_password2->setEchoMode(QLineEdit::Password);
    m_password2->setPlaceholderText(QStringLiteral("再输入一次新密码"));
    form->addRow(QStringLiteral("确认新密码 *"), m_password2);

    root->addLayout(form);

    m_error = new QLabel;
    m_error->setStyleSheet(Theme::textStyle(Theme::palette().danger, 12));
    m_error->setMinimumHeight(18);
    m_error->setWordWrap(true);
    root->addWidget(m_error);

    QPushButton *resetBtn = new QPushButton(QStringLiteral("确认重置"));
    resetBtn->setObjectName(QStringLiteral("Primary"));
    resetBtn->setMinimumHeight(42);
    resetBtn->setCursor(Qt::PointingHandCursor);
    resetBtn->setDefault(true);
    connect(resetBtn, &QPushButton::clicked, this, &DialogResetPwd::onReset);
    root->addWidget(resetBtn);

    QPushButton *backBtn = new QPushButton(QStringLiteral("返回登录"));
    backBtn->setObjectName(QStringLiteral("Link"));
    backBtn->setCursor(Qt::PointingHandCursor);
    connect(backBtn, &QPushButton::clicked, this, &DialogResetPwd::backToLogin);
    root->addWidget(backBtn);

    connect(m_password2, &QLineEdit::returnPressed, this, &DialogResetPwd::onReset);

    if (m_account && m_account->text().isEmpty())
        m_account->setFocus();
}

void DialogResetPwd::showError(const QString &msg, QWidget *focus)
{
    m_error->setText(msg);
    if (focus)
        focus->setFocus();
}

void DialogResetPwd::onReset()
{
    m_error->clear();

    const QString account = m_account->text().trimmed().toUpper();
    const QString phone = m_phone->text().trimmed();
    const QString pwd = m_password->text();
    const QString pwd2 = m_password2->text();

    if (account.isEmpty()) {
        showError(QStringLiteral("请填写账户"), m_account);
        return;
    }
    if (phone.isEmpty()) {
        showError(QStringLiteral("请填写注册电话"), m_phone);
        return;
    }
    if (pwd.size() < 6) {
        showError(QStringLiteral("新密码至少 6 位"), m_password);
        return;
    }
    if (pwd != pwd2) {
        showError(QStringLiteral("两次输入的新密码不一致"), m_password2);
        return;
    }

    Employee e;
    if (!Database::instance().employeeByNo(account, &e)) {
        showError(QStringLiteral("账户 %1 不存在").arg(account), m_account);
        return;
    }
    if (e.phone.trimmed() != phone) {
        // 故意不区分“账户不存在”和“电话不匹配”，避免被用来探测账号
        showError(QStringLiteral("账户与注册电话不匹配"), m_phone);
        return;
    }
    if (!e.isActive()) {
        showError(QStringLiteral("该账号已停用，请联系管理员"));
        return;
    }

    if (!Database::instance().updatePassword(e.id, pwd)) {
        showError(Database::instance().lastError());
        return;
    }

    QMessageBox::information(
        this, QStringLiteral("重置成功"),
        QStringLiteral("账户 %1 的密码已重置。\n身份：%2\n\n请用新密码登录。")
            .arg(account,
                 e.isAdmin() ? QStringLiteral("管理员") : QStringLiteral("普通用户")));
    accept();
}

void DialogResetPwd::backToLogin()
{
    reject();
}
