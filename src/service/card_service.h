#ifndef CARD_SERVICE_H
#define CARD_SERVICE_H

// ============================================================================
//  card_service.h - 一卡通（饭卡）业务
//
//  钱一律以“分”为整数存储，避免 0.1+0.2 这类浮点误差。
//  充值和消费都会写一条流水，并把余额一并记录，便于对账。
// ============================================================================

#include "core/models.h"

#include <QString>

struct CardResult
{
    bool    ok = false;
    QString title;
    QString message;
    Employee employee;     //!< 操作后的最新员工信息
    int     amountCent = 0;
    int     balanceCent = 0;
};

class CardService
{
public:
    /** 自动识别当前时段对应的餐次：早餐 / 午餐 / 晚餐 */
    static QString currentMealName();
    /** 根据餐次取默认价格（分） */
    static int mealPriceCent(const QString &mealName);
    /** 可用餐次列表 */
    static QStringList mealNames();

    /** 消费：检查余额、单次上限、同餐次重复消费 */
    static CardResult consume(const Employee &emp,
                              const QString &mealName,
                              int amountCent,
                              int operatorId = 0);

    /** 按餐次默认价格消费 */
    static CardResult consumeByMeal(const Employee &emp,
                                    const QString &mealName,
                                    int operatorId = 0);

    /** 充值 */
    static CardResult recharge(const Employee &emp, int amountCent,
                               const QString &remark = QString(), int operatorId = 0);

    /** 冲正：撤销一笔消费 */
    static CardResult refund(const Employee &emp, int amountCent,
                             const QString &remark, int operatorId = 0);

    /** 生成一个未使用的卡号（8 位十六进制） */
    static QString generateCardNo();
};

#endif // CARD_SERVICE_H
