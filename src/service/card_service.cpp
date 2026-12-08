#include "card_service.h"
#include "core/database.h"
#include "core/utils.h"

#include <QSet>
#include <QTime>

QStringList CardService::mealNames()
{
    return QStringList() << QStringLiteral("早餐") << QStringLiteral("午餐")
                         << QStringLiteral("晚餐") << QStringLiteral("加餐");
}

QString CardService::currentMealName()
{
    const QTime t = QTime::currentTime();
    if (t < QTime(10, 0))
        return QStringLiteral("早餐");
    if (t < QTime(14, 0))
        return QStringLiteral("午餐");
    if (t < QTime(16, 30))
        return QStringLiteral("加餐");
    return QStringLiteral("晚餐");
}

int CardService::mealPriceCent(const QString &mealName)
{
    const AppConfig cfg = Database::instance().config();
    if (mealName == QStringLiteral("早餐"))
        return Utils::yuanToCent(cfg.breakfastPrice);
    if (mealName == QStringLiteral("午餐"))
        return Utils::yuanToCent(cfg.lunchPrice);
    if (mealName == QStringLiteral("晚餐"))
        return Utils::yuanToCent(cfg.dinnerPrice);
    // 加餐：取三餐平均价，四舍五入到角
    const int avg = (Utils::yuanToCent(cfg.breakfastPrice) + Utils::yuanToCent(cfg.lunchPrice)
                     + Utils::yuanToCent(cfg.dinnerPrice)) / 3;
    return (avg / 10) * 10;
}

CardResult CardService::consume(const Employee &emp, const QString &mealName,
                                int amountCent, int operatorId)
{
    CardResult res;
    res.employee = emp;
    res.amountCent = amountCent;

    if (!emp.isActive()) {
        res.title = QStringLiteral("卡片已停用");
        res.message = QStringLiteral("%1 当前离职/停用，无法消费").arg(emp.name);
        return res;
    }
    if (amountCent <= 0) {
        res.title = QStringLiteral("金额无效");
        res.message = QStringLiteral("消费金额必须大于 0");
        return res;
    }

    const AppConfig cfg = Database::instance().config();
    const int limitCent = Utils::yuanToCent(cfg.mealLimit);
    if (amountCent > limitCent) {
        res.title = QStringLiteral("超过单次限额");
        res.message = QStringLiteral("单次消费上限为 %1，本次 %2")
                          .arg(Utils::centToMoney(limitCent), Utils::centToMoney(amountCent));
        return res;
    }

    if (emp.balanceCent < amountCent) {
        res.title = QStringLiteral("余额不足");
        res.message = QStringLiteral("卡内余额 %1，本次需要 %2，请先充值")
                          .arg(Utils::centToMoney(emp.balanceCent), Utils::centToMoney(amountCent));
        res.balanceCent = emp.balanceCent;
        return res;
    }

    if (Database::instance().hasMealToday(emp.id, mealName)) {
        res.title = QStringLiteral("重复消费");
        res.message = QStringLiteral("%1 今天已经刷过「%2」，请勿重复刷卡").arg(emp.name, mealName);
        return res;
    }

    int newBal = 0;
    if (!Database::instance().updateBalance(emp.id, -amountCent, &newBal)) {
        res.title = QStringLiteral("扣款失败");
        res.message = Database::instance().lastError();
        return res;
    }

    CardTransaction tx;
    tx.employeeId = emp.id;
    tx.type       = int(CardTxType::Meal);
    tx.amountCent = amountCent;
    tx.balanceCent = newBal;
    tx.mealName   = mealName;
    tx.remark     = QStringLiteral("食堂刷卡消费");
    tx.txTime     = Utils::nowDateTime();
    tx.operatorId = operatorId;
    Database::instance().insertTransaction(&tx);

    res.ok = true;
    res.balanceCent = newBal;
    res.employee.balanceCent = newBal;
    res.title = QStringLiteral("消费成功");
    res.message = QStringLiteral("%1 余额 %2").arg(mealName, Utils::centToMoney(newBal));

    const int warnCent = Utils::yuanToCent(cfg.lowBalanceWarn);
    if (newBal < warnCent)
        res.message += QStringLiteral("\n⚠ 余额偏低，建议及时充值");
    return res;
}

CardResult CardService::consumeByMeal(const Employee &emp, const QString &mealName, int operatorId)
{
    return consume(emp, mealName, mealPriceCent(mealName), operatorId);
}

CardResult CardService::recharge(const Employee &emp, int amountCent,
                                 const QString &remark, int operatorId)
{
    CardResult res;
    res.employee = emp;
    res.amountCent = amountCent;

    if (amountCent <= 0) {
        res.title = QStringLiteral("金额无效");
        res.message = QStringLiteral("充值金额必须大于 0");
        return res;
    }
    if (emp.cardNo.trimmed().isEmpty()) {
        res.title = QStringLiteral("未绑定卡片");
        res.message = QStringLiteral("%1 还没有绑定饭卡，请先在员工管理中发卡").arg(emp.name);
        return res;
    }

    int newBal = 0;
    if (!Database::instance().updateBalance(emp.id, amountCent, &newBal)) {
        res.title = QStringLiteral("充值失败");
        res.message = Database::instance().lastError();
        return res;
    }

    CardTransaction tx;
    tx.employeeId = emp.id;
    tx.type       = int(CardTxType::Recharge);
    tx.amountCent = amountCent;
    tx.balanceCent = newBal;
    tx.mealName   = QString();
    tx.remark     = remark.isEmpty() ? QStringLiteral("前台充值") : remark;
    tx.txTime     = Utils::nowDateTime();
    tx.operatorId = operatorId;
    Database::instance().insertTransaction(&tx);

    res.ok = true;
    res.balanceCent = newBal;
    res.employee.balanceCent = newBal;
    res.title = QStringLiteral("充值成功");
    res.message = QStringLiteral("本次充值 %1，当前余额 %2")
                      .arg(Utils::centToMoney(amountCent), Utils::centToMoney(newBal));
    return res;
}

CardResult CardService::refund(const Employee &emp, int amountCent,
                               const QString &remark, int operatorId)
{
    CardResult res;
    res.employee = emp;
    res.amountCent = amountCent;

    if (amountCent <= 0) {
        res.title = QStringLiteral("金额无效");
        res.message = QStringLiteral("退款金额必须大于 0");
        return res;
    }

    int newBal = 0;
    if (!Database::instance().updateBalance(emp.id, amountCent, &newBal)) {
        res.title = QStringLiteral("退款失败");
        res.message = Database::instance().lastError();
        return res;
    }

    CardTransaction tx;
    tx.employeeId = emp.id;
    tx.type       = int(CardTxType::Refund);
    tx.amountCent = amountCent;
    tx.balanceCent = newBal;
    tx.remark     = remark.isEmpty() ? QStringLiteral("消费冲正") : remark;
    tx.txTime     = Utils::nowDateTime();
    tx.operatorId = operatorId;
    Database::instance().insertTransaction(&tx);

    res.ok = true;
    res.balanceCent = newBal;
    res.employee.balanceCent = newBal;
    res.title = QStringLiteral("冲正成功");
    res.message = QStringLiteral("已退回 %1，当前余额 %2")
                      .arg(Utils::centToMoney(amountCent), Utils::centToMoney(newBal));
    return res;
}

QString CardService::generateCardNo()
{
    QSet<QString> used;
    for (const Employee &e : Database::instance().employees()) {
        if (!e.cardNo.isEmpty())
            used.insert(Utils::normalizeCardNo(e.cardNo));
    }
    for (int i = 0; i < 50; ++i) {
        const QString no = QStringLiteral("0A1B") + Utils::randomHex(2).toUpper();
        if (!used.contains(no))
            return no;
    }
    return Utils::randomHex(4).toUpper();
}
