#ifndef DIALOG_EMPLOYEE_H
#define DIALOG_EMPLOYEE_H

// ============================================================================
//  dialog_employee.h - 新增 / 编辑员工
// ============================================================================

#include "core/models.h"

#include <QDialog>

class QLineEdit;
class QComboBox;
class QDateEdit;
class QLabel;

class DialogEmployee : public QDialog
{
    Q_OBJECT
public:
    explicit DialogEmployee(const Employee &emp, bool isNew, QWidget *parent = nullptr);

    Employee employee() const { return m_emp; }

private slots:
    void onAccept();

private:
    void buildUi();

    Employee    m_emp;
    bool        m_isNew = true;

    QLineEdit  *m_empNo = nullptr;
    QLineEdit  *m_name = nullptr;
    QLineEdit  *m_phone = nullptr;
    QComboBox  *m_department = nullptr;
    QLineEdit  *m_role = nullptr;
    QComboBox  *m_status = nullptr;
    QComboBox  *m_roleType = nullptr;
    QDateEdit  *m_hiredate = nullptr;
    QLabel     *m_tip = nullptr;
};

#endif // DIALOG_EMPLOYEE_H
