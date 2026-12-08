#include "cameracheck.h"

#include <QCameraInfo>
#include <QProcess>
#include <QStringList>

#ifdef Q_OS_WIN
#  include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN

//! 读注册表字符串值，失败返回空
QString readRegString(HKEY root, const QString &subKey, const QString &name)
{
    HKEY key = nullptr;
    const std::wstring wsub = subKey.toStdWString();
    if (RegOpenKeyExW(root, wsub.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS)
        return QString();

    wchar_t buf[512] = { 0 };
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    DWORD type = 0;
    QString out;
    const std::wstring wname = name.toStdWString();
    if (RegQueryValueExW(key, wname.c_str(), nullptr, &type,
                         reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS) {
        if (type == REG_SZ || type == REG_EXPAND_SZ)
            out = QString::fromWCharArray(buf);
    }
    RegCloseKey(key);
    return out;
}

//! 相机隐私开关：Allow / Deny（键不存在返回空）
QString webcamConsent(HKEY root)
{
    return readRegString(
        root,
        QStringLiteral("SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\"
                       "CapabilityAccessManager\\ConsentStore\\webcam"),
        QStringLiteral("Value"));
}

//! 「允许桌面应用访问相机」
QString webcamConsentDesktop(HKEY root)
{
    return readRegString(
        root,
        QStringLiteral("SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\"
                       "CapabilityAccessManager\\ConsentStore\\webcam\\NonPackaged"),
        QStringLiteral("Value"));
}

#endif // Q_OS_WIN

} // namespace

namespace CameraCheck {

Result diagnose()
{
    Result r;

    // ---- 1. 系统里有没有摄像头 ----
    r.cameraExists = !QCameraInfo::availableCameras().isEmpty();

#ifdef Q_OS_WIN
    const QString userConsent    = webcamConsent(HKEY_CURRENT_USER);
    const QString desktopConsent = webcamConsentDesktop(HKEY_CURRENT_USER);
    const QString machineConsent = webcamConsent(HKEY_LOCAL_MACHINE);

    const bool userDenied    = (userConsent.compare(QStringLiteral("Deny"), Qt::CaseInsensitive) == 0);
    const bool desktopDenied = (desktopConsent.compare(QStringLiteral("Deny"), Qt::CaseInsensitive) == 0);
    const bool machineDenied = (machineConsent.compare(QStringLiteral("Deny"), Qt::CaseInsensitive) == 0);

    r.blockedByPolicy  = machineDenied;
    r.blockedByPrivacy = userDenied || desktopDenied;

    if (machineDenied) {
        r.reason = QStringLiteral("Windows 的「相机访问权限」被系统策略关闭了");
        r.advice = QStringLiteral(
            "打开 设置 → 隐私和安全性 → 相机，把「相机访问权限」和\n"
            "「允许桌面应用访问你的相机」都打开。\n"
            "这一项通常需要管理员权限，会弹 UAC 确认框。");
        return r;
    }
    if (userDenied || desktopDenied) {
        r.reason = QStringLiteral("Windows 的「相机访问权限」是关闭状态");
        r.advice = QStringLiteral(
            "打开 设置 → 隐私和安全性 → 相机，把\n"
            "「允许应用访问你的相机」和「允许桌面应用访问你的相机」都打开。");
        return r;
    }
#endif

    // ---- 2. 隐私设置没问题，再看设备 ----
    if (!r.cameraExists) {
        r.reason = QStringLiteral("没有检测到摄像头设备");
        r.advice = QStringLiteral(
            "确认摄像头已连接。笔记本请检查键盘上的摄像头快捷键\n"
            "（通常是 Fn + 带相机图标的键），以及是否有物理遮挡挡板。");
        return r;
    }

    // ---- 3. 有设备但仍报错 ----
    //    注册表看起来都是 Allow，但桌面程序仍拿不到画面（E_ACCESSDENIED），
    //    最常见的有两种：
    //      a) Windows 11 的「让桌面应用访问摄像头」这个独立开关没打开
    //         （它和「允许应用访问你的摄像头」是两个不同的开关，
    //          后者打开后只有商店应用能用，桌面程序仍然被拒）
    //      b) 摄像头被其它程序独占
    r.reason = QStringLiteral("摄像头被系统拒绝访问（桌面应用权限未开或被占用）");
    r.advice = QStringLiteral(
        "按顺序排查：\n"
        "1) 打开 设置 → 隐私和安全性 → 摄像头，确认两个开关都打开：\n"
        "   「允许应用访问你的摄像头」和「让桌面应用访问摄像头」\n"
        "   （后者是独立的第二个开关，只开前者桌面程序仍会被拒）\n"
        "2) 关闭可能占用摄像头的程序：QQ、微信、腾讯会议、钉钉、Zoom、相机、OBS\n"
        "3) 确认笔记本摄像头物理挡板/快捷键（Fn + 相机键）已打开\n"
        "改完后重新进入本页面即可生效。");
    return r;
}

QString shortReason()
{
    return diagnose().reason;
}

QString detailedHint()
{
    const Result r = diagnose();
    if (r.reason.isEmpty())
        return QString();
    return r.reason + QStringLiteral("\n\n") + r.advice;
}

} // namespace CameraCheck
