#ifndef DIALOG_REGISTER_H
#define DIALOG_REGISTER_H

// ============================================================================
//  dialog_register.h - 注册账号
//
//  对应界面（与课程参考截图一致）：
//      注册账号
//      [账户      ]
//      [密码      ]
//      [确认密码  ]
//      [电话      ]
//      [邮箱（选填）]
//      身份： (o)普通用户  ( )管理员
//      RFID：[未绑定] [刷卡绑定]
//              [ 立即注册 ]
//          已有账号？立即登录
//
//  角色区分：
//    * 普通用户：只能打卡、查看自己的考勤/消费
//    * 管理员  ：可进入员工管理、一卡通充值、串口调试、系统设置
//      为防止随便注册管理员，选择「管理员」时必须填写管理员注册码
//      （默认 admin888，可在系统设置里改）
//
//  RFID 绑定：点「刷卡绑定」后点击读卡器上的卡，自动填入卡号。
// ============================================================================

#include "core/models.h"

#include <QDialog>
#include <QString>

class QLineEdit;
class QLabel;
class QRadioButton;
class QPushButton;
class CardReader;

class DialogRegister : public QDialog
{
    Q_OBJECT
public:
    explicit DialogRegister(QWidget *parent = nullptr);
    ~DialogRegister() override;

    /** 注册成功后返回新建的员工（含 id） */
    Employee createdEmployee() const { return m_created; }
    bool     succeeded() const { return m_succeeded; }

private slots:
    void onRoleChanged();
    void onBindCard();
    void onCardSwipe(const QString &cardNo);
    void onRegister();
    void backToLogin();

private:
    void buildUi();
    void showError(const QString &msg, QWidget *focus = nullptr);
    void clearError();
    void stopReader();

    QLineEdit    *m_account = nullptr;
    QLineEdit    *m_name = nullptr;
    QLineEdit    *m_password = nullptr;
    QLineEdit    *m_password2 = nullptr;
    QLineEdit    *m_phone = nullptr;
    QLineEdit    *m_email = nullptr;
    QRadioButton *m_roleStaff = nullptr;
    QRadioButton *m_roleAdmin = nullptr;
    QLineEdit    *m_adminCode = nullptr;
    QLabel       *m_adminCodeLabel = nullptr;
    QLabel       *m_adminCodeHint = nullptr;
    QLabel       *m_cardLabel = nullptr;
    QPushButton  *m_bindBtn = nullptr;
    QLabel       *m_error = nullptr;

    CardReader   *m_reader = nullptr;
    QString       m_cardNo;
    Employee      m_created;
    bool          m_succeeded = false;
};

#endif // DIALOG_REGISTER_H
