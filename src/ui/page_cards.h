#ifndef PAGE_CARDS_H
#define PAGE_CARDS_H

// ============================================================================
//  page_cards.h - 充值管理与一卡通流水
//
//  左侧：员工列表（含余额、低余额预警）
//  右侧：快捷充值面板（50/100/200/500 + 自定义）、充值记录、流水表格
// ============================================================================

#include "core/models.h"

#include <QWidget>

class QTableWidget;
class QLineEdit;
class QLabel;
class QPushButton;
class QDoubleSpinBox;

class PageCards : public QWidget
{
    Q_OBJECT
public:
    explicit PageCards(QWidget *parent = nullptr);

    void refresh();
    void selectEmployee(int employeeId);

private slots:
    void onEmployeeSelected();
    void onQuickAmount(double yuan);
    void onRecharge();
    void onRefund();
    void onSearchChanged(const QString &text);
    void onExport();

private:
    void buildUi();
    void fillEmployees();
    void fillTransactions();
    void updateDetail();
    Employee currentEmployee() const;

    QTableWidget *m_empTable = nullptr;
    QLineEdit    *m_search = nullptr;
    QLabel       *m_detailName = nullptr;
    QLabel       *m_detailBalance = nullptr;
    QLabel       *m_detailCard = nullptr;
    QLabel       *m_detailLow = nullptr;
    QDoubleSpinBox *m_amount = nullptr;
    QTableWidget *m_txTable = nullptr;
    QLabel       *m_txSummary = nullptr;

    QVector<Employee> m_employees;
    QVector<CardTransaction> m_transactions;
};

#endif // PAGE_CARDS_H
