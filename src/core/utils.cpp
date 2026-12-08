#include "utils.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QtMath>

#include <cmath>
#include <cstring>

namespace Utils {

// ---- 时间 ------------------------------------------------------------------

QString nowDateTime()
{
    return QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

QString todayDate()
{
    return QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"));
}

QString timeText(const QTime &t)
{
    return t.isValid() ? t.toString(QStringLiteral("HH:mm:ss")) : QString();
}

QString prettyDateTime(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (!dt.isValid())
        return iso;

    const QDate today = QDate::currentDate();
    if (dt.date() == today)
        return QStringLiteral("今天 ") + dt.time().toString(QStringLiteral("HH:mm:ss"));
    if (dt.date() == today.addDays(-1))
        return QStringLiteral("昨天 ") + dt.time().toString(QStringLiteral("HH:mm:ss"));
    return dt.toString(QStringLiteral("MM-dd HH:mm"));
}

bool parseClock(const QString &text, QTime *out)
{
    const QStringList parts = text.trimmed().split(QLatin1Char(':'));
    if (parts.size() < 2 || parts.size() > 3)
        return false;
    bool okH = false, okM = false, okS = true;
    const int h = parts.at(0).toInt(&okH);
    const int m = parts.at(1).toInt(&okM);
    int s = 0;
    if (parts.size() == 3)
        s = parts.at(2).toInt(&okS);
    if (!okH || !okM || !okS || h < 0 || h > 23 || m < 0 || m > 59 || s < 0 || s > 59)
        return false;
    if (out)
        *out = QTime(h, m, s);
    return true;
}

QString secondsToClock(int seconds)
{
    if (seconds < 0)
        seconds = 0;
    return QTime(0, 0).addSecs(seconds).toString(QStringLiteral("HH:mm:ss"));
}

QString minutesToText(int minutes)
{
    if (minutes <= 0)
        return QStringLiteral("0 分钟");
    const int h = minutes / 60;
    const int m = minutes % 60;
    if (h == 0)
        return QStringLiteral("%1 分钟").arg(m);
    if (m == 0)
        return QStringLiteral("%1 小时").arg(h);
    return QStringLiteral("%1 小时 %2 分").arg(h).arg(m);
}

// ---- 金额 ------------------------------------------------------------------

int yuanToCent(double yuan)
{
    return int(qRound(yuan * 100.0));
}

double centToYuan(int cent)
{
    return cent / 100.0;
}

QString centToText(int cent)
{
    return QString::number(cent / 100.0, 'f', 2);
}

QString centToMoney(int cent)
{
    return QStringLiteral("￥") + centToText(cent);
}

bool parseMoney(const QString &text, int *centOut)
{
    QString s = text.trimmed();
    s.remove(QLatin1Char(' '));
    s.remove(QStringLiteral("￥"));
    s.remove(QLatin1Char(','));
    if (s.isEmpty())
        return false;
    bool ok = false;
    const double v = s.toDouble(&ok);
    if (!ok || v < 0.0)
        return false;
    // 只允许两位小数
    const int cent = yuanToCent(v);
    if (qAbs(cent / 100.0 - v) > 1e-6)
        return false;
    if (centOut)
        *centOut = cent;
    return true;
}

// ---- 字符串 ----------------------------------------------------------------

QString maskPhone(const QString &phone)
{
    if (phone.size() < 7)
        return phone;
    return phone.left(3) + QStringLiteral("****") + phone.right(4);
}

QString randomHex(int bytes)
{
    QString out;
    for (int i = 0; i < bytes; ++i) {
        const quint32 v = QRandomGenerator::global()->bounded(256u);
        out += QStringLiteral("%1").arg(v, 2, 16, QLatin1Char('0'));
    }
    return out;
}

QString normalizeCardNo(const QString &raw)
{
    QString s = raw.trimmed().toUpper();
    s.remove(QLatin1Char(' '));
    s.remove(QLatin1Char('-'));
    // 常见读卡器会把卡号写成 0x 前缀/十进制，这里只保留十六进制字符
    if (s.startsWith(QStringLiteral("0X")))
        s = s.mid(2);
    s.remove(QLatin1Char(':'));
    if (s.isEmpty())
        return s;
    // 统一成 8 位大写十六进制（不足补 0）
    while (s.size() < 8)
        s.prepend(QLatin1Char('0'));
    return s;
}

QString initialsOf(const QString &name)
{
    const QString s = name.trimmed();
    if (s.isEmpty())
        return QStringLiteral("?");
    const QChar c = s.at(0);
    // 中文取第一个字，英文取首字母大写
    if (c.unicode() < 0x80)
        return QString(c).toUpper();
    return QString(c);
}

// ---- 哈希 ------------------------------------------------------------------

QString sha256Hex(const QString &text)
{
    const QByteArray digest =
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256);
    return QString::fromLatin1(digest.toHex());
}

// ---- 人脸特征 --------------------------------------------------------------

QByteArray featureToBlob(const std::vector<float> &feature)
{
    QByteArray blob(int(feature.size() * sizeof(float)), Qt::Uninitialized);
    if (!feature.empty())
        std::memcpy(blob.data(), feature.data(), size_t(blob.size()));
    return blob;
}

std::vector<float> blobToFeature(const QByteArray &blob)
{
    std::vector<float> feature;
    const int n = blob.size() / int(sizeof(float));
    if (n <= 0)
        return feature;
    feature.resize(size_t(n));
    std::memcpy(feature.data(), blob.constData(), size_t(n) * sizeof(float));
    return feature;
}

float cosineSimilarity(const std::vector<float> &a, const std::vector<float> &b)
{
    // SeetaFace 的 CalculateSimilarity 内部就是余弦相似度。
    // 这里提供一份纯 C++ 实现，用于「特征没有经过引擎」时的降级比较
    // （例如离线导入的特征或测试数据）。
    if (a.empty() || a.size() != b.size())
        return 0.0f;
    double dot = 0.0, na = 0.0, nb = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        dot += double(a[i]) * double(b[i]);
        na  += double(a[i]) * double(a[i]);
        nb  += double(b[i]) * double(b[i]);
    }
    if (na <= 1e-12 || nb <= 1e-12)
        return 0.0f;
    return float(dot / (std::sqrt(na) * std::sqrt(nb)));
}

// ---- 文件 ------------------------------------------------------------------

bool ensureDir(const QString &path)
{
    if (path.isEmpty())
        return false;
    QDir dir(path);
    if (dir.exists())
        return true;
    return QDir().mkpath(path);
}

// ---- 样式 ------------------------------------------------------------------

QColor shade(const QColor &c, double factor)
{
    if (factor >= 1.0) {
        // 变亮：向白色混合
        const double t = (factor - 1.0) > 1.0 ? 1.0 : (factor - 1.0);
        return blend(c, Qt::white, t);
    }
    return blend(c, Qt::black, 1.0 - factor);
}

QColor blend(const QColor &a, const QColor &b, double t)
{
    const double k = qBound(0.0, t, 1.0);
    return QColor(int(a.red()   + (b.red()   - a.red())   * k),
                  int(a.green() + (b.green() - a.green()) * k),
                  int(a.blue()  + (b.blue()  - a.blue())  * k),
                  int(a.alpha() + (b.alpha() - a.alpha()) * k));
}

} // namespace Utils
