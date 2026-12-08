#include "page_cards.h"
#include "theme.h"
#include "icons.h"
#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"
#include "service/card_service.h"
#include "service/report_service.h"

#include <QDate>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

QTableWidgetItem *cell(const QString &text, Qt::Alignment a = Qt::AlignLeft | Qt::AlignVCenter)
{
    QTableWidgetItem *it = new QTableWidgetItem(text);
    it->setTextAlignment(int(a));
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return it;
}

/** 生成 “标签 + 大号数值” 的两行标签 */
QString kvHtml(const QString &tag, const QString &value)
{
    const Theme::Palette &p = Theme::palette();
    return QStringLiteral("<span style='color:%1; font-size:12px;'>%2</span><br/>"
                          "<span style='font-size:19px; font-weight:700; color:%3;'>%4</span>")
        .arg(p.textDim.name(), tag, p.text.name(), value);
}

} // namespace

PageCards::PageCards(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
    refresh();
}

void PageCards::buildUi()
{
    QHBoxLayout *root = new QHBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 20);
    root->setSpacing(16);

    // ---------------- 左：员工列表 ----------------
    QFrame *left = new QFrame;
    left->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *lv = new QVBoxLayout(left);
    lv->setContentsMargins(14, 14, 14, 14);
    lv->setSpacing(10);

    QLabel *lt = new QLabel(QStringLiteral("选择员工"));
    lt->setObjectName(QStringLiteral("H3"));
    lv->addWidget(lt);

    m_search = new QLineEdit;
    m_search->setPlaceholderText(QStringLiteral("搜索员工…"));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textChanged, this, &PageCards::onSearchChanged);
    lv->addWidget(m_search);

    m_empTable = new QTableWidget;
    m_empTable->setColumnCount(3);
    m_empTable->setHorizontalHeaderLabels(QStringList()
        << QStringLiteral("员工") << QStringLiteral("卡号") << QStringLiteral("余额"));
    m_empTable->verticalHeader()->setVisible(false);
    m_empTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_empTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_empTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_empTable->setShowGrid(false);
    m_empTable->setAlternatingRowColors(true);
    m_empTable->horizontalHeader()->setStretchLastSection(true);
    m_empTable->horizontalHeader()->setHighlightSections(false);
    m_empTable->verticalHeader()->setDefaultSectionSize(42);
    m_empTable->setColumnWidth(0, 150);
    m_empTable->setColumnWidth(1, 110);
    connect(m_empTable, &QTableWidget::itemSelectionChanged, this, &PageCards::onEmployeeSelected);
    lv->addWidget(m_empTable, 1);
    left->setMinimumWidth(400);
    left->setMaximumWidth(470);

    // ---------------- 右：充值 + 流水 ----------------
    QWidget *right = new QWidget;
    right->setObjectName(QStringLiteral("PageRoot"));
    QVBoxLayout *rv = new QVBoxLayout(right);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->setSpacing(16);

    QFrame *top = new QFrame;
    top->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *tv = new QVBoxLayout(top);
    tv->setContentsMargins(20, 18, 20, 18);
    tv->setSpacing(14);

    QHBoxLayout *infoRow = new QHBoxLayout;
    infoRow->setSpacing(24);
    m_detailName = new QLabel(QStringLiteral("未选择员工"));
    m_detailName->setObjectName(QStringLiteral("H2"));
    infoRow->addWidget(m_detailName);

    QWidget *sep = new QWidget;
    sep->setFixedWidth(1);
    sep->setFixedHeight(36);
    sep->setStyleSheet(QStringLiteral("background:%1;").arg(Theme::palette().border.name()));
    infoRow->addWidget(sep);

    m_detailCard = new QLabel;
    m_detailBalance = new QLabel;
    m_detailLow = new QLabel;
    for (QLabel *l : {m_detailCard, m_detailBalance, m_detailLow}) {
        l->setTextFormat(Qt::RichText);
        infoRow->addWidget(l);
    }
    infoRow->addStretch(1);

    QPushButton *exportBtn = new QPushButton(QStringLiteral("导出流水"));
    exportBtn->setObjectName(QStringLiteral("Ghost"));
    exportBtn->setIcon(Icons::icon(Icons::Glyph::Export, Theme::palette().textDim));
    exportBtn->setCursor(Qt::PointingHandCursor);
    connect(exportBtn, &QPushButton::clicked, this, &PageCards::onExport);
    infoRow->addWidget(exportBtn, 0, Qt::AlignTop);
    tv->addLayout(infoRow);

    // 快捷金额行（第一行：快捷金额；第二行：自定义金额 + 操作按钮）
    QHBoxLayout *quickRow = new QHBoxLayout;
    quickRow->setSpacing(8);
    QLabel *ql = new QLabel(QStringLiteral("快捷充值"));
    ql->setObjectName(QStringLiteral("Dim"));
    ql->setFixedWidth(60);
    quickRow->addWidget(ql);
    for (double v : {50.0, 100.0, 200.0, 500.0}) {
        QPushButton *b = new QPushButton(QStringLiteral("+%1").arg(int(v)));
        b->setObjectName(QStringLiteral("Ghost"));
        b->setCursor(Qt::PointingHandCursor);
        b->setMinimumWidth(70);
        connect(b, &QPushButton::clicked, this, [this, v]() { onQuickAmount(v); });
        quickRow->addWidget(b);
    }
    quickRow->addStretch(1);

    QLabel *customLabel = new QLabel(QStringLiteral("自定义"));
    customLabel->setObjectName(QStringLiteral("Dim"));
    quickRow->addWidget(customLabel);
    m_amount = new QDoubleSpinBox;
    m_amount->setRange(0.01, 5000.0);
    m_amount->setDecimals(2);
    m_amount->setSingleStep(10.0);
    m_amount->setValue(100.0);
    m_amount->setPrefix(QStringLiteral("￥"));
    m_amount->setFixedWidth(120);
    quickRow->addWidget(m_amount);

    QPushButton *rcBtn = new QPushButton(QStringLiteral("确认充值"));
    rcBtn->setObjectName(QStringLiteral("Primary"));
    rcBtn->setIcon(Icons::icon(Icons::Glyph::Money, Qt::white));
    rcBtn->setCursor(Qt::PointingHandCursor);
    rcBtn->setMinimumWidth(110);
    connect(rcBtn, &QPushButton::clicked, this, &PageCards::onRecharge);
    quickRow->addWidget(rcBtn);

    QPushButton *refundBtn = new QPushButton(QStringLiteral("冲正"));
    refundBtn->setObjectName(QStringLiteral("Ghost"));
    refundBtn->setCursor(Qt::PointingHandCursor);
    refundBtn->setFixedWidth(76);
    connect(refundBtn, &QPushButton::clicked, this, &PageCards::onRefund);
    quickRow->addWidget(refundBtn);

    tv->addLayout(quickRow);
    rv->addWidget(top);

    // 流水表格
    QFrame *txCard = new QFrame;
    txCard->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *xv = new QVBoxLayout(txCard);
    xv->setContentsMargins(14, 14, 14, 14);
    xv->setSpacing(10);

    QHBoxLayout *xh = new QHBoxLayout;
    QLabel *xt = new QLabel(QStringLiteral("交易流水（最近 30 天）"));
    xt->setObjectName(QStringLiteral("H3"));
    xh->addWidget(xt);
    xh->addStretch(1);
    m_txSummary = new QLabel;
    m_txSummary->setObjectName(QStringLiteral("DimSmall"));
    xh->addWidget(m_txSummary);
    xv->addLayout(xh);

    m_txTable = new QTableWidget;
    m_txTable->setColumnCount(6);
    m_txTable->setHorizontalHeaderLabels(QStringList()
        << QStringLiteral("时间") << QStringLiteral("员工") << QStringLiteral("类型")
        << QStringLiteral("金额") << QStringLiteral("余额") << QStringLiteral("项目 / 备注"));
    m_txTable->verticalHeader()->setVisible(false);
    m_txTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_txTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_txTable->setShowGrid(false);
    m_txTable->setAlternatingRowColors(true);
    m_txTable->horizontalHeader()->setStretchLastSection(true);
    m_txTable->horizontalHeader()->setHighlightSections(false);
    m_txTable->verticalHeader()->setDefaultSectionSize(40);
    m_txTable->setColumnWidth(0, 150);
    m_txTable->setColumnWidth(1, 140);
    m_txTable->setColumnWidth(2, 76);
    m_txTable->setColumnWidth(3, 96);
    m_txTable->setColumnWidth(4, 96);
    xv->addWidget(m_txTable, 1);
    rv->addWidget(txCard, 1);

    root->addWidget(left);
    root->addWidget(right, 1);
}

void PageCards::refresh()
{
    fillEmployees();
    fillTransactions();
    updateDetail();
}

void PageCards::onSearchChanged(const QString &text)
{
    Q_UNUSED(text)
    fillEmployees();
}

void PageCards::fillEmployees()
{
    const QString kw = m_search ? m_search->text() : QString();
    m_employees = Database::instance().employees(kw, true);

    const Employee keep = currentEmployee();
    const int keepId = keep.id;

    const bool blocked = m_empTable->blockSignals(true);
    m_empTable->setRowCount(0);

    const Theme::Palette &p = Theme::palette();
    const double warn = AppContext::instance().config().lowBalanceWarn;

    int r = 0;
    for (const Employee &e : m_employees) {
        if (e.cardNo.trimmed().isEmpty())
            continue;   // 只显示已发卡员工
        m_empTable->insertRow(r);
        QTableWidgetItem *n = cell(QStringLiteral("%1  %2").arg(e.name, e.department));
        n->setData(Qt::UserRole, e.id);
        m_empTable->setItem(r, 0, n);
        m_empTable->setItem(r, 1, cell(e.cardNo));
        QTableWidgetItem *b = cell(QStringLiteral("￥") + e.balanceText(),
                                   Qt::AlignRight | Qt::AlignVCenter);
        b->setForeground(e.balanceCent / 100.0 < warn ? p.danger : p.success);
        m_empTable->setItem(r, 2, b);
        if (e.id == keepId)
            m_empTable->selectRow(r);
        ++r;
    }
    m_empTable->blockSignals(blocked);

    if (keepId == 0 && m_empTable->rowCount() > 0)
        m_empTable->selectRow(0);
}

void PageCards::fillTransactions()
{
    const QString from = QDate::currentDate().addDays(-30).toString(QStringLiteral("yyyy-MM-dd"));
    const QString to = Utils::todayDate();
    m_transactions = Database::instance().transactions(from, to, 0, -1, QString());

    m_txTable->setRowCount(0);
    const Theme::Palette &p = Theme::palette();
    int r = 0;
    double in = 0.0, out = 0.0;
    for (const CardTransaction &t : m_transactions) {
        m_txTable->insertRow(r);
        m_txTable->setItem(r, 0, cell(Utils::prettyDateTime(t.txTime)));
        m_txTable->setItem(r, 1, cell(QStringLiteral("%1 %2").arg(t.name, t.empNo)));

        QTableWidgetItem *ty = cell(t.typeText(), Qt::AlignCenter);
        ty->setForeground(t.type == int(CardTxType::Meal) ? p.warning : p.success);
        m_txTable->setItem(r, 2, ty);

        QTableWidgetItem *am = cell(t.amountText(), Qt::AlignRight | Qt::AlignVCenter);
        am->setForeground(t.type == int(CardTxType::Meal) ? p.danger : p.success);
        m_txTable->setItem(r, 3, am);
        m_txTable->setItem(r, 4, cell(t.balanceText(), Qt::AlignRight | Qt::AlignVCenter));
        m_txTable->setItem(r, 5, cell(t.mealName.isEmpty()
                                          ? t.remark
                                          : t.mealName + QStringLiteral(" · ") + t.remark));

        if (t.type == int(CardTxType::Meal))
            out += t.amountCent / 100.0;
        else
            in += t.amountCent / 100.0;
        ++r;
    }
    if (m_txSummary) {
        m_txSummary->setText(QStringLiteral("共 %1 笔 · 收入 ￥%2 · 消费 ￥%3")
                                 .arg(m_transactions.size())
                                 .arg(in, 0, 'f', 2)
                                 .arg(out, 0, 'f', 2));
    }
}

Employee PageCards::currentEmployee() const
{
    Employee empty;
    if (!m_empTable || !m_empTable->selectionModel() || !m_empTable->selectionModel()->hasSelection())
        return empty;
    const QTableWidgetItem *it = m_empTable->item(m_empTable->currentRow(), 0);
    if (!it)
        return empty;
    const int id = it->data(Qt::UserRole).toInt();
    Employee e;
    if (!Database::instance().employeeById(id, &e))
        return empty;
    return e;
}

void PageCards::updateDetail()
{
    const Employee e = currentEmployee();
    const Theme::Palette &p = Theme::palette();

    if (e.id == 0) {
        m_detailName->setText(QStringLiteral("未选择员工"));
        m_detailCard->setText(kvHtml(QStringLiteral("卡号"), QStringLiteral("--")));
        m_detailBalance->setText(kvHtml(QStringLiteral("当前余额"), QStringLiteral("￥0.00")));
        m_detailLow->setText(kvHtml(QStringLiteral("状态"), QStringLiteral("--")));
        return;
    }

    m_detailName->setText(QStringLiteral("%1 · %2").arg(e.name, e.empNo));
    m_detailCard->setText(kvHtml(QStringLiteral("卡号"), e.cardNo));
    m_detailBalance->setText(kvHtml(QStringLiteral("当前余额"),
                                    QStringLiteral("￥") + e.balanceText()));
    const double warn = AppContext::instance().config().lowBalanceWarn;
    if (e.balanceCent / 100.0 < warn) {
        m_detailLow->setText(kvHtml(QStringLiteral("状态"),
                                    QStringLiteral("<span style='color:%1;'>余额偏低</span>")
                                        .arg(p.danger.name())));
    } else {
        m_detailLow->setText(kvHtml(QStringLiteral("状态"),
                                    QStringLiteral("<span style='color:%1;'>正常</span>")
                                        .arg(p.success.name())));
    }
}

void PageCards::selectEmployee(int employeeId)
{
    for (int r = 0; r < m_empTable->rowCount(); ++r) {
        const QTableWidgetItem *it = m_empTable->item(r, 0);
        if (it && it->data(Qt::UserRole).toInt() == employeeId) {
            m_empTable->selectRow(r);
            return;
        }
    }
}

void PageCards::onEmployeeSelected()
{
    updateDetail();
}

void PageCards::onQuickAmount(double yuan)
{
    if (m_amount)
        m_amount->setValue(yuan);
}

void PageCards::onRecharge()
{
    const Employee e = currentEmployee();
    if (e.id == 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先在左侧选择员工"));
        return;
    }
    const int cent = Utils::yuanToCent(m_amount->value());
    const CardResult r = CardService::recharge(e, cent, QStringLiteral("前台充值"),
                                               AppContext::instance().currentUser().id);
    if (!r.ok) {
        QMessageBox::warning(this, r.title, r.message);
        return;
    }
    refresh();
    selectEmployee(e.id);
    AppContext::instance().notifyDataChanged();
    QMessageBox::information(this, r.title,
                             QStringLiteral("%1\n\n员工：%2（%3）").arg(r.message, e.name, e.empNo));
}

void PageCards::onRefund()
{
    const Employee e = currentEmployee();
    if (e.id == 0) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先在左侧选择员工"));
        return;
    }
    const int cent = Utils::yuanToCent(m_amount->value());
    const auto ret = QMessageBox::question(
        this, QStringLiteral("冲正"),
        QStringLiteral("确认向 %1 退回 ￥%2 吗？\n（用于撤销误扣费用）")
            .arg(e.name, Utils::centToText(cent)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;

    const CardResult r = CardService::refund(e, cent, QStringLiteral("管理员冲正"),
                                             AppContext::instance().currentUser().id);
    if (!r.ok) {
        QMessageBox::warning(this, r.title, r.message);
        return;
    }
    refresh();
    selectEmployee(e.id);
    AppContext::instance().notifyDataChanged();
    QMessageBox::information(this, r.title, r.message);
}

void PageCards::onExport()
{
    const QString defaultName = ReportService::exportDir()
        + QStringLiteral("/交易流水_") + Utils::todayDate() + QStringLiteral(".csv");
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出交易流水"), defaultName,
        QStringLiteral("CSV 文件 (*.csv)"));
    if (path.isEmpty())
        return;
    if (ReportService::exportTransactions(path, m_transactions))
        QMessageBox::information(this, QStringLiteral("导出成功"), path);
    else
        QMessageBox::warning(this, QStringLiteral("导出失败"), QStringLiteral("无法写入文件"));
}
