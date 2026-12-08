#ifndef LOGINDIALOG_H
#define LOGINDIALOG_H

// ============================================================================
//  logindialog.h - 系统登录
//
//  界面（对齐课程参考图的简洁风格）：
//          人脸刷卡考勤系统
//        [ 账户                ]
//        [ 密码                ]
//                      忘记密码？
//        [        登录         ]
//              立即注册
//
//  角色区分：
//    * 管理员   —— 进入后台（员工管理 / 一卡通 / 串口调试 / 系统设置）
//    * 普通用户 —— 只显示打卡台 / 考勤记录 / 报表统计
// ============================================================================

#include "core/models.h"

#include <QDialog>

class QLineEdit;
class QLabel;
class QCheckBox;

class LoginDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LoginDialog(QWidget *parent = nullptr);

    Employee loggedInUser() const { return m_user; }

private slots:
    void onLogin();
    void onRegister();
    void onForgotPassword();

private:
    void buildUi();
    bool verify(const QString &empNo, const QString &password, Employee *out, QString *err);
    void showError(const QString &msg, QWidget *focus = nullptr);

    QLineEdit *m_empNo = nullptr;
    QLineEdit *m_password = nullptr;
    QLabel    *m_error = nullptr;
    QCheckBox *m_showPwd = nullptr;
    Employee   m_user;
};

#endif // LOGINDIALOG_H
