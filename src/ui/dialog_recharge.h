#ifndef DIALOG_RECHARGE_H
#define DIALOG_RECHARGE_H

// ============================================================================
//  dialog_recharge.h - 充值对话框（快捷金额 + 自定义 + 备注）
// ============================================================================

#include "core/models.h"

#include <QDialog>

class QDoubleSpinBox;
class QLineEdit;
class QLabel;

class DialogRecharge : public QDialog
{
    Q_OBJECT
public:
    explicit DialogRecharge(const Employee &emp, QWidget *parent = nullptr);

    int amountCent() const;
    QString remark() const;

private:
    Employee m_emp;
    QDoubleSpinBox *m_amount = nullptr;
    QLineEdit *m_remark = nullptr;
    QLabel *m_after = nullptr;
};

#endif // DIALOG_RECHARGE_H
