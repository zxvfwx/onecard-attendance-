#ifndef DIALOG_RESETPWD_H
#define DIALOG_RESETPWD_H

// ============================================================================
//  dialog_resetpwd.h - 重置（找回）密码
//
//  对应界面：
//      重置密码
//      [账户      ]
//      [注册电话  ]
//      [新密码    ]
//      [确认新密码]
//          [ 确认重置 ]
//          返回登录
//
//  安全策略：必须同时知道「账户」和「注册时填写的手机号」才能改密码，
//  避免只凭工号就能重置别人的账号。
//  重置后保留原有角色（普通用户仍是普通用户，管理员仍是管理员）。
// ============================================================================

#include <QDialog>

class QLineEdit;
class QLabel;

class DialogResetPwd : public QDialog
{
    Q_OBJECT
public:
    explicit DialogResetPwd(QWidget *parent = nullptr);
    explicit DialogResetPwd(const QString &account, QWidget *parent = nullptr);

private slots:
    void onReset();
    void backToLogin();

private:
    void buildUi();
    void showError(const QString &msg, QWidget *focus = nullptr);

    QLineEdit *m_account = nullptr;
    QLineEdit *m_phone = nullptr;
    QLineEdit *m_password = nullptr;
    QLineEdit *m_password2 = nullptr;
    QLabel    *m_error = nullptr;
};

#endif // DIALOG_RESETPWD_H
