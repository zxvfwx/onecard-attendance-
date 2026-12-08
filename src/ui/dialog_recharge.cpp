#include "dialog_recharge.h"
#include "icons.h"
#include "theme.h"
#include "core/utils.h"

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

DialogRecharge::DialogRecharge(const Employee &emp, QWidget *parent)
    : QDialog(parent)
    , m_emp(emp)
{
    setWindowTitle(QStringLiteral("卡片充值"));
    setWindowIcon(Icons::appIcon());
    setMinimumWidth(440);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 18);
    root->setSpacing(14);

    QLabel *title = new QLabel(QStringLiteral("为 %1 充值").arg(emp.name));
    title->setObjectName(QStringLiteral("H2"));
    root->addWidget(title);

    QLabel *info = new QLabel(QStringLiteral("工号 %1 · 卡号 %2 · 当前余额 %3")
                                  .arg(emp.empNo,
                                       emp.cardNo.isEmpty() ? QStringLiteral("未发卡") : emp.cardNo,
                                       Utils::centToMoney(emp.balanceCent)));
    info->setObjectName(QStringLiteral("Dim"));
    root->addWidget(info);

    // 快捷金额
    QGridLayout *grid = new QGridLayout;
    grid->setSpacing(10);
    for (int i = 0; i < 4; ++i) {
        const double v = (i + 1) * 50.0;
        QPushButton *b = new QPushButton(QStringLiteral("￥%1").arg(int(v)));
        b->setObjectName(QStringLiteral("Ghost"));
        b->setCursor(Qt::PointingHandCursor);
        b->setFixedHeight(42);
        connect(b, &QPushButton::clicked, this, [this, v]() {
            m_amount->setValue(v);
        });
        grid->addWidget(b, i / 2, i % 2);
    }
    root->addLayout(grid);

    QHBoxLayout *amtRow = new QHBoxLayout;
    amtRow->addWidget(new QLabel(QStringLiteral("充值金额")));
    m_amount = new QDoubleSpinBox;
    m_amount->setRange(0.01, 5000.0);
    m_amount->setDecimals(2);
    m_amount->setSingleStep(10.0);
    m_amount->setValue(100.0);
    m_amount->setPrefix(QStringLiteral("￥"));
    amtRow->addWidget(m_amount, 1);
    root->addLayout(amtRow);

    QHBoxLayout *rmRow = new QHBoxLayout;
    rmRow->addWidget(new QLabel(QStringLiteral("备注")));
    m_remark = new QLineEdit(QStringLiteral("前台充值"));
    rmRow->addWidget(m_remark, 1);
    root->addLayout(rmRow);

    m_after = new QLabel;
    m_after->setObjectName(QStringLiteral("Dim"));
    root->addWidget(m_after);

    auto updateAfter = [this]() {
        const int after = m_emp.balanceCent + Utils::yuanToCent(m_amount->value());
        m_after->setText(QStringLiteral("充值后余额：%1").arg(Utils::centToMoney(after)));
    };
    connect(m_amount, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
            this, [updateAfter](double) { updateAfter(); });
    updateAfter();

    QDialogButtonBox *box = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    box->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确认充值"));
    box->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("Primary"));
    box->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    box->button(QDialogButtonBox::Cancel)->setObjectName(QStringLiteral("Ghost"));
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(box);
}

int DialogRecharge::amountCent() const
{
    return Utils::yuanToCent(m_amount->value());
}

QString DialogRecharge::remark() const
{
    return m_remark->text().trimmed();
}
