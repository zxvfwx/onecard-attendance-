#ifndef CAMERACHECK_H
#define CAMERACHECK_H

// ============================================================================
//  cameracheck.h - 摄像头可用性诊断
//
//  为什么需要它：
//    Windows 上「摄像头打不开」有几种完全不同的原因，用户看到的报错却一样
//    （Qt 一律报 "No capture device found" / "Camera not ready for capture"）：
//
//      1. Windows 隐私设置里「相机访问权限」被关闭
//         —— 最常见，且 Qt 的报错会误导人以为摄像头坏了
//      2. 摄像头被其它程序占用（QQ / 微信 / 会议软件）
//      3. 笔记本有物理挡板 / 键盘快捷键把摄像头关了
//      4. 确实没装摄像头或驱动异常
//
//  本类负责把这些情况区分开，给出「用户能照着做」的提示。
// ============================================================================

#include <QString>

namespace CameraCheck {

//! 诊断结果
struct Result
{
    bool    cameraExists = false;   //!< 系统里有没有摄像头设备
    bool    blockedByPrivacy = false; //!< 被 Windows 相机隐私开关挡住
    bool    blockedByPolicy = false;  //!< 被机器级策略挡住（需管理员）
    QString reason;                 //!< 给用户看的一句话原因
    QString advice;                 //!< 怎么解决
};

/** 执行诊断（只在 Windows 上做注册表检查，其它平台只判断设备是否存在） */
Result diagnose();

/** 一句话原因（用于状态栏） */
QString shortReason();

/** 完整说明（多行，用于提示框 / 预览区占位文字） */
QString detailedHint();

} // namespace CameraCheck

#endif // CAMERACHECK_H
