#include "page_employees.h"
#include "dialog_employee.h"
#include "dialog_enroll.h"
#include "theme.h"
#include "icons.h"
#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"
#include "service/card_service.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlQuery>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

QTableWidgetItem *item(const QString &text, Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter)
{
    QTableWidgetItem *it = new QTableWidgetItem(text);
    it->setTextAlignment(int(align));
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return it;
}

QTableWidgetItem *pill(const QString &text, const QColor &bg)
{
    QTableWidgetItem *it = item(text, Qt::AlignCenter);
    it->setForeground(QColor("#FFFFFF"));
    it->setBackground(bg);
    return it;
}

} // namespace

PageEmployees::PageEmployees(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
    refresh();
}

void PageEmployees::buildUi()
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 20);
    root->setSpacing(14);

    // ---- 工具栏 ----
    QFrame *bar = new QFrame;
    bar->setObjectName(QStringLiteral("Card"));
    QHBoxLayout *bh = new QHBoxLayout(bar);
    bh->setContentsMargins(16, 12, 16, 12);
    bh->setSpacing(10);

    m_search = new QLineEdit;
    m_search->setPlaceholderText(QStringLiteral("搜索工号 / 姓名 / 部门 / 卡号…"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedWidth(280);
    m_search->addAction(Icons::icon(Icons::Glyph::Search, Theme::palette().textDim),
                        QLineEdit::LeadingPosition);
    connect(m_search, &QLineEdit::textChanged, this, &PageEmployees::onSearchChanged);
    bh->addWidget(m_search);

    m_summary = new QLabel;
    m_summary->setObjectName(QStringLiteral("DimSmall"));
    bh->addWidget(m_summary);
    bh->addStretch(1);

    QPushButton *addBtn = new QPushButton(QStringLiteral("新增员工"));
    addBtn->setObjectName(QStringLiteral("Primary"));
    addBtn->setIcon(Icons::icon(Icons::Glyph::Plus, Qt::white));
    addBtn->setCursor(Qt::PointingHandCursor);
    connect(addBtn, &QPushButton::clicked, this, &PageEmployees::onAdd);
    bh->addWidget(addBtn);

    m_editBtn = new QPushButton(QStringLiteral("编辑"));
    m_editBtn->setIcon(Icons::icon(Icons::Glyph::Edit, Theme::palette().text));
    m_editBtn->setCursor(Qt::PointingHandCursor);
    connect(m_editBtn, &QPushButton::clicked, this, &PageEmployees::onEdit);
    bh->addWidget(m_editBtn);

    m_faceBtn = new QPushButton(QStringLiteral("录入人脸"));
    m_faceBtn->setIcon(Icons::icon(Icons::Glyph::Face, Theme::palette().text));
    m_faceBtn->setCursor(Qt::PointingHandCursor);
    connect(m_faceBtn, &QPushButton::clicked, this, &PageEmployees::onEnrollFace);
    bh->addWidget(m_faceBtn);

    QPushButton *moreBtn = new QPushButton(QStringLiteral("更多操作"));
    moreBtn->setObjectName(QStringLiteral("Ghost"));
    moreBtn->setCursor(Qt::PointingHandCursor);
    QMenu *menu = new QMenu(moreBtn);
    menu->addAction(QStringLiteral("发卡 / 换卡"), this, &PageEmployees::onIssueCard);
    menu->addAction(QStringLiteral("清除人脸"), this, &PageEmployees::onClearFace);
    menu->addAction(QStringLiteral("重置管理员密码"), this, &PageEmployees::onResetPassword);
    menu->addSeparator();
    menu->addAction(QStringLiteral("删除员工"), this, &PageEmployees::onDelete);
    moreBtn->setMenu(menu);
    bh->addWidget(moreBtn);

    root->addWidget(bar);

    // ---- 表格 ----
    QFrame *tableCard = new QFrame;
    tableCard->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *tv = new QVBoxLayout(tableCard);
    tv->setContentsMargins(10, 10, 10, 10);

    m_table = new QTableWidget;
    m_table->setColumnCount(9);
    m_table->setHorizontalHeaderLabels(QStringList()
        << QStringLiteral("工号") << QStringLiteral("姓名") << QStringLiteral("部门")
        << QStringLiteral("职位") << QStringLiteral("卡号") << QStringLiteral("余额")
        << QStringLiteral("人脸") << QStringLiteral("状态") << QStringLiteral("手机号"));
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->verticalHeader()->setDefaultSectionSize(44);
    m_table->setColumnWidth(0, 92);
    m_table->setColumnWidth(1, 96);
    m_table->setColumnWidth(2, 100);
    m_table->setColumnWidth(3, 110);
    m_table->setColumnWidth(4, 110);
    m_table->setColumnWidth(5, 90);
    m_table->setColumnWidth(6, 80);
    m_table->setColumnWidth(7, 76);
    connect(m_table, &QTableWidget::doubleClicked, this, &PageEmployees::onEdit);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
        const bool has = currentEmployee() != nullptr;
        m_editBtn->setEnabled(has);
        m_faceBtn->setEnabled(has);
    });

    tv->addWidget(m_table);
    root->addWidget(tableCard, 1);
}

void PageEmployees::refresh()
{
    const QString kw = m_search ? m_search->text() : QString();
    m_cache = Database::instance().employees(kw, false);
    fillTable(m_cache);
}

void PageEmployees::onSearchChanged(const QString &text)
{
    Q_UNUSED(text)
    refresh();
}

void PageEmployees::fillTable(const QVector<Employee> &list)
{
    if (!m_table)
        return;
    const Theme::Palette &p = Theme::palette();
    const bool prevBlocked = m_table->blockSignals(true);
    m_table->setRowCount(0);

    int withFace = 0, withCard = 0;
    for (int r = 0; r < list.size(); ++r) {
        const Employee &e = list.at(r);
        if (e.hasFace)
            ++withFace;
        if (!e.cardNo.isEmpty())
            ++withCard;

        m_table->insertRow(r);
        m_table->setItem(r, 0, item(e.empNo));
        m_table->setItem(r, 1, item(e.name));
        m_table->setItem(r, 2, item(e.department));
        m_table->setItem(r, 3, item(e.role));
        m_table->setItem(r, 4, item(e.cardNo.isEmpty() ? QStringLiteral("未发卡") : e.cardNo));

        QTableWidgetItem *bal = item(QStringLiteral("￥") + e.balanceText(),
                                     Qt::AlignRight | Qt::AlignVCenter);
        const double warn = AppContext::instance().config().lowBalanceWarn;
        bal->setForeground(e.balanceCent / 100.0 < warn ? p.danger : p.text);
        m_table->setItem(r, 5, bal);

        m_table->setItem(r, 6, pill(e.hasFace ? QStringLiteral("已录入") : QStringLiteral("未录入"),
                                    e.hasFace ? p.success : p.textDim));
        m_table->setItem(r, 7, pill(e.statusText(), e.isActive() ? p.success : p.danger));
        m_table->setItem(r, 8, item(Utils::maskPhone(e.phone)));
    }
    m_table->blockSignals(prevBlocked);

    if (m_summary) {
        m_summary->setText(QStringLiteral("共 %1 人 · 已发卡 %2 · 已录入人脸 %3")
                               .arg(list.size()).arg(withCard).arg(withFace));
    }
    const bool has = currentEmployee() != nullptr;
    m_editBtn->setEnabled(has);
    m_faceBtn->setEnabled(has);
}

Employee *PageEmployees::currentEmployee() const
{
    if (!m_table || !m_table->selectionModel())
        return nullptr;
    if (!m_table->selectionModel()->hasSelection())
        return nullptr;
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_cache.size())
        return nullptr;
    return const_cast<Employee *>(&m_cache.at(row));
}

// ============================================================================
//  操作
// ============================================================================

void PageEmployees::onAdd()
{
    Employee e;
    e.empNo = QStringLiteral("A%1").arg(1000 + Database::instance().countEmployees(false) + 1);
    e.hiredate = Utils::todayDate();
    e.roleType = int(UserRole::Staff);
    e.status = int(EmployeeStatus::Active);

    DialogEmployee dlg(e, true, this);
    if (dlg.exec() != QDialog::Accepted)
        return;

    Employee out = dlg.employee();
    if (!Database::instance().insertEmployee(&out)) {
        QMessageBox::warning(this, QStringLiteral("新增失败"), Database::instance().lastError());
        return;
    }
    refresh();
    AppContext::instance().notifyDataChanged();
}

void PageEmployees::onEdit()
{
    Employee *cur = currentEmployee();
    if (!cur)
        return;

    DialogEmployee dlg(*cur, false, this);
    if (dlg.exec() != QDialog::Accepted)
        return;

    Employee out = dlg.employee();
    out.id = cur->id;
    out.balanceCent = cur->balanceCent;   // 余额只能通过充值/消费变动
    out.hasFace = cur->hasFace;
    out.facePath = cur->facePath;
    if (!Database::instance().updateEmployee(out)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), Database::instance().lastError());
        return;
    }
    refresh();
    AppContext::instance().notifyDataChanged();
}

void PageEmployees::onDelete()
{
    Employee *cur = currentEmployee();
    if (!cur)
        return;
    if (cur->id == AppContext::instance().currentUser().id) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("不能删除当前登录的账号"));
        return;
    }
    const auto ret = QMessageBox::question(
        this, QStringLiteral("删除员工"),
        QStringLiteral("确定删除 %1（%2）吗？\n该员工的考勤记录与消费流水将一并删除，且不可恢复。")
            .arg(cur->name, cur->empNo),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;

    Database::instance().deleteEmployee(cur->id);
    refresh();
    AppContext::instance().notifyDataChanged();
}

void PageEmployees::onEnrollFace()
{
    Employee *cur = currentEmployee();
    if (!cur)
        return;

    DialogEnroll dlg(*cur, this);
    if (dlg.exec() == QDialog::Accepted) {
        refresh();
        AppContext::instance().notifyDataChanged();
    }
}

void PageEmployees::onClearFace()
{
    Employee *cur = currentEmployee();
    if (!cur)
        return;
    if (!cur->hasFace) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("该员工还没有录入人脸"));
        return;
    }
    const auto ret = QMessageBox::question(this, QStringLiteral("清除人脸"),
                                           QStringLiteral("确定清除 %1 的人脸数据吗？")
                                               .arg(cur->name),
                                           QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;

    Database::instance().deleteFace(cur->id);
    Database::instance().setEmployeeFace(cur->id, false, QString());
    refresh();
    AppContext::instance().notifyDataChanged();
}

void PageEmployees::onIssueCard()
{
    Employee *cur = currentEmployee();
    if (!cur)
        return;
    if (!cur->cardNo.isEmpty()) {
        const auto ret = QMessageBox::question(
            this, QStringLiteral("换卡"),
            QStringLiteral("%1 当前卡号 %2，是否换发新卡？\n（余额会保留在新卡上）")
                .arg(cur->name, cur->cardNo),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ret != QMessageBox::Yes)
            return;
    }

    const QString suggested = CardService::generateCardNo();
    bool ok = false;
    const QString input = QInputDialog::getText(
        this, QStringLiteral("发卡"),
        QStringLiteral("请输入卡号（直接用系统推荐卡号 %1 请按确定）：").arg(suggested),
        QLineEdit::Normal, suggested, &ok);
    if (!ok)
        return;

    const QString cardNo = Utils::normalizeCardNo(input);
    if (cardNo.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("卡号不能为空"));
        return;
    }
    Employee other;
    if (Database::instance().employeeByCard(cardNo, &other) && other.id != cur->id) {
        QMessageBox::warning(this, QStringLiteral("重复卡号"),
                             QStringLiteral("卡号 %1 已绑定给 %2").arg(cardNo, other.name));
        return;
    }

    Employee e = *cur;
    e.cardNo = cardNo;
    if (!Database::instance().updateEmployee(e)) {
        QMessageBox::warning(this, QStringLiteral("失败"), Database::instance().lastError());
        return;
    }
    refresh();
    AppContext::instance().notifyDataChanged();
    QMessageBox::information(this, QStringLiteral("发卡成功"),
                             QStringLiteral("%1 的卡号已设置为 %2").arg(e.name, cardNo));
}

void PageEmployees::onResetPassword()
{
    Employee *cur = currentEmployee();
    if (!cur)
        return;
    bool ok = false;
    const QString pwd = QInputDialog::getText(this, QStringLiteral("重置密码"),
                                              QStringLiteral("为 %1 设置新的管理密码（至少 6 位）：")
                                                  .arg(cur->name),
                                              QLineEdit::Password, QString(), &ok);
    if (!ok)
        return;
    if (pwd.size() < 6) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("密码至少 6 位"));
        return;
    }
    Database::instance().setEmployeePassword(cur->id, pwd);
    QMessageBox::information(this, QStringLiteral("完成"),
                             QStringLiteral("%1 现在是管理员，可使用新密码登录后台").arg(cur->name));
    refresh();
}
