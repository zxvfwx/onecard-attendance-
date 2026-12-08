#ifndef UTILS_H
#define UTILS_H

// ============================================================================
//  utils.h - 通用工具函数（时间/金额/文件/哈希/风格辅助）
// ============================================================================

#include <QColor>
#include <QDateTime>
#include <QString>
#include <QStringList>

#include <vector>

namespace Utils {

// ---- 时间 ------------------------------------------------------------------
QString nowDateTime();                                  //!< yyyy-MM-dd HH:mm:ss
QString todayDate();                                    //!< yyyy-MM-dd
QString timeText(const QTime &t);                       //!< HH:mm:ss
QString prettyDateTime(const QString &iso);             //!< 把 yyyy-MM-dd HH:mm:ss 转成“今天 09:12”

/** 把 "HH:mm" 解析成 QTime，失败返回 false */
bool parseClock(const QString &text, QTime *out);
/** 秒数 -> "HH:mm:ss" */
QString secondsToClock(int seconds);
/** 分钟数 -> "8小时30分" */
QString minutesToText(int minutes);

// ---- 金额（一律用“分”作整数运算，避免浮点误差） -----------------------------
int    yuanToCent(double yuan);
double centToYuan(int cent);
QString centToText(int cent);                           //!< 保留两位小数，不带单位
QString centToMoney(int cent);                          //!< 带 ￥ 符号
bool   parseMoney(const QString &text, int *centOut);     //!< 解析 "12.5" / "￥12.50"

// ---- 字符串 ----------------------------------------------------------------
QString maskPhone(const QString &phone);                //!< 中间四位打码
QString randomHex(int bytes);                           //!< 随机十六进制串
QString normalizeCardNo(const QString &raw);            //!< 去空格、转大写、补齐 8 位
QString initialsOf(const QString &name);                //!< 取姓名首字/首字母用于头像

// ---- 哈希 / 安全 -----------------------------------------------------------
/** SHA-256 十六进制摘要（加盐字符串一起参与运算） */
QString sha256Hex(const QString &text);

// ---- 人脸特征序列化 --------------------------------------------------------
QByteArray   featureToBlob(const std::vector<float> &feature);
std::vector<float> blobToFeature(const QByteArray &blob);
float        cosineSimilarity(const std::vector<float> &a, const std::vector<float> &b);

// ---- 文件 / 路径 -----------------------------------------------------------
/** 确保目录存在 */
bool ensureDir(const QString &path);

// ---- 样式 ------------------------------------------------------------------
/** 把颜色调亮/调暗，factor > 1 变亮 */
QColor shade(const QColor &c, double factor);
QColor blend(const QColor &a, const QColor &b, double t);

} // namespace Utils

#endif // UTILS_H
