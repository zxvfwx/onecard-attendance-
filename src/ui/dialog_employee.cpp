#include "dialog_employee.h"
#include "theme.h"
#include "icons.h"
#include "core/database.h"
#include "core/utils.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

/** 从数据库里收集已存在的部门，方便下拉选择 */
QStringList collectDepartments()
{
    QStringList list;
    for (const Employee &e : Database::instance().employees()) {
        const QString d = e.department.trimmed();
        if (!d.isEmpty() && !list.contains(d))
            list.append(d);
    }
    // 常用部门兜底
    for (const QString &d : {QStringLiteral("研发部"), QStringLiteral("市场部"),
                             QStringLiteral("人事部"), QStringLiteral("财务部"),
                             QStringLiteral("生产部"), QStringLiteral("行政部")}) {
        if (!list.contains(d))
            list.append(d);
    }
    return list;
}

} // namespace

DialogEmployee::DialogEmployee(const Employee &emp, bool isNew, QWidget *parent)
    : QDialog(parent)
    , m_emp(emp)
    , m_isNew(isNew)
{
    buildUi();
}

void DialogEmployee::buildUi()
{
    setWindowTitle(m_isNew ? QStringLiteral("新增员工") : QStringLiteral("编辑员工"));
    setWindowIcon(Icons::appIcon());
    setMinimumWidth(460);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 18);
    root->setSpacing(16);

    QLabel *title = new QLabel(m_isNew ? QStringLiteral("新增员工") : QStringLiteral("编辑员工资料"));
    title->setObjectName(QStringLiteral("H2"));
    root->addWidget(title);

    QFormLayout *form = new QFormLayout;
    form->setSpacing(12);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_empNo = new QLineEdit(m_emp.empNo);
    m_empNo->setPlaceholderText(QStringLiteral("例如 A0011"));
    form->addRow(QStringLiteral("工号 *"), m_empNo);

    m_name = new QLineEdit(m_emp.name);
    m_name->setPlaceholderText(QStringLiteral("员工姓名"));
    form->addRow(QStringLiteral("姓名 *"), m_name);

    m_department = new QComboBox;
    m_department->setEditable(true);
    m_department->addItems(collectDepartments());
    if (!m_emp.department.isEmpty())
        m_department->setCurrentText(m_emp.department);
    form->addRow(QStringLiteral("部门"), m_department);

    m_role = new QLineEdit(m_emp.role);
    m_role->setPlaceholderText(QStringLiteral("例如 软件工程师"));
    form->addRow(QStringLiteral("职位"), m_role);

    m_phone = new QLineEdit(m_emp.phone);
    m_phone->setPlaceholderText(QStringLiteral("11 位手机号（可选）"));
    m_phone->setMaxLength(11);
    form->addRow(QStringLiteral("手机号"), m_phone);

    m_status = new QComboBox;
    m_status->addItem(QStringLiteral("在职"), int(EmployeeStatus::Active));
    m_status->addItem(QStringLiteral("停用（离职）"), int(EmployeeStatus::Disabled));
    m_status->setCurrentIndex(qMax(0, m_status->findData(m_emp.status)));
    form->addRow(QStringLiteral("状态"), m_status);

    m_roleType = new QComboBox;
    m_roleType->addItem(QStringLiteral("普通员工"), int(UserRole::Staff));
    m_roleType->addItem(QStringLiteral("管理员"), int(UserRole::Admin));
    m_roleType->setCurrentIndex(qMax(0, m_roleType->findData(m_emp.roleType)));
    form->addRow(QStringLiteral("账号角色"), m_roleType);

    m_hiredate = new QDateEdit(
        QDate::fromString(m_emp.hiredate, QStringLiteral("yyyy-MM-dd")).isValid()
            ? QDate::fromString(m_emp.hiredate, QStringLiteral("yyyy-MM-dd"))
            : QDate::currentDate());
    m_hiredate->setCalendarPopup(true);
    m_hiredate->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    form->addRow(QStringLiteral("入职日期"), m_hiredate);

    root->addLayout(form);

    m_tip = new QLabel(QStringLiteral("提示：员工的饭卡与人脸需要在“员工与发卡”页面单独操作。"));
    m_tip->setObjectName(QStringLiteral("DimSmall"));
    m_tip->setWordWrap(true);
    root->addWidget(m_tip);

    QDialogButtonBox *box = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    box->button(QDialogButtonBox::Ok)->setText(QStringLiteral("保存"));
    box->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("Primary"));
    box->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    box->button(QDialogButtonBox::Cancel)->setObjectName(QStringLiteral("Ghost"));
    connect(box, &QDialogButtonBox::accepted, this, &DialogEmployee::onAccept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(box);
}

void DialogEmployee::onAccept()
{
    const QString empNo = m_empNo->text().trimmed().toUpper();
    const QString name = m_name->text().trimmed();

    if (empNo.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("请填写工号"));
        m_empNo->setFocus();
        return;
    }
    if (name.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("请填写姓名"));
        m_name->setFocus();
        return;
    }
    const QString phone = m_phone->text().trimmed();
    if (!phone.isEmpty() && (phone.size() != 11 || !phone.at(0).isDigit())) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("手机号应为 11 位数字"));
        m_phone->setFocus();
        return;
    }

    // 工号唯一性
    Employee existing;
    if (Database::instance().employeeByNo(empNo, &existing) && existing.id != m_emp.id) {
        QMessageBox::warning(this, QStringLiteral("工号重复"),
                             QStringLiteral("工号 %1 已被 %2 使用").arg(empNo, existing.name));
        m_empNo->setFocus();
        return;
    }

    m_emp.empNo      = empNo;
    m_emp.name       = name;
    m_emp.department = m_department->currentText().trimmed();
    m_emp.role       = m_role->text().trimmed();
    m_emp.phone      = phone;
    m_emp.status     = m_status->currentData().toInt();
    m_emp.roleType   = m_roleType->currentData().toInt();
    m_emp.hiredate   = m_hiredate->date().toString(QStringLiteral("yyyy-MM-dd"));

    accept();
}
