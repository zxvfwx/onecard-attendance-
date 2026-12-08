#ifndef ATTENDANCE_SERVICE_H
#define ATTENDANCE_SERVICE_H

// ============================================================================
//  attendance_service.h - 考勤业务规则
//
//  规则说明（可在“系统设置”里调整）：
//    * 上班时间 workStart，迟到宽限 lateGraceMin 分钟以内算正常
//    * 下班时间 workEnd，早于下班时间签退记“早退”（仅提示，不影响签到）
//    * 同一天重复签到 / 重复签退会被拒绝（防重复刷脸）
// ============================================================================

#include "core/models.h"

#include <QString>

struct PunchResult
{
    bool     ok        = false;   //!< 是否成功写入考勤
    bool     duplicate = false;   //!< 是否属于重复打卡
    QString  title;               //!< 界面大标题，例如“签到成功”
    QString  message;             //!< 详情文字
    Employee employee;            //!< 打卡人
    AttendanceRecord record;      //!< 写入的记录
    bool     late      = false;
    bool     earlyLeave = false;
    QString  clockIn;             //!< 当天首次签到时间 HH:mm:ss
    QString  clockOut;            //!< 当天最后一次签退时间 HH:mm:ss
};

class AttendanceService
{
public:
    /** 执行一次打卡（会自动判断签到还是签退） */
    static PunchResult punch(const Employee &emp,
                             VerifySource source,
                             double similarity = 0.0);

    /** 只做判定不写库：预测如果现在打卡会是什么类型 */
    static PunchType predictNextPunch(const Employee &emp);

    /** 查询某员工今天已有的打卡情况 */
    static void todayStatus(int employeeId, QString *clockIn, QString *clockOut,
                            bool *doneIn, bool *doneOut);
};

#endif // ATTENDANCE_SERVICE_H
