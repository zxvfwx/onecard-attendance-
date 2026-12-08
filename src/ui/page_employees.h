#ifndef PAGE_EMPLOYEES_H
#define PAGE_EMPLOYEES_H

// ============================================================================
//  page_employees.h - 员工与发卡管理
//
//  功能：
//   * 搜索（工号/姓名/部门/卡号/手机）
//   * 新增 / 编辑 / 删除员工
//   * 发卡（自动生成卡号或手动输入）
//   * 录入 / 清除人脸
//   * 重置管理员密码
// ============================================================================

#include "core/models.h"

#include <QWidget>

class QTableWidget;
class QLineEdit;
class QLabel;
class QPushButton;

class PageEmployees : public QWidget
{
    Q_OBJECT
public:
    explicit PageEmployees(QWidget *parent = nullptr);

    void refresh();

private slots:
    void onSearchChanged(const QString &text);
    void onAdd();
    void onEdit();
    void onDelete();
    void onEnrollFace();
    void onClearFace();
    void onIssueCard();
    void onResetPassword();

private:
    void buildUi();
    void fillTable(const QVector<Employee> &list);
    Employee *currentEmployee() const;

    QTableWidget *m_table = nullptr;
    QLineEdit    *m_search = nullptr;
    QLabel       *m_summary = nullptr;
    QPushButton  *m_editBtn = nullptr;
    QPushButton  *m_faceBtn = nullptr;

    QVector<Employee> m_cache;
};

#endif // PAGE_EMPLOYEES_H
