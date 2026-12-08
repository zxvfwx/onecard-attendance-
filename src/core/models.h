#ifndef MODELS_H
#define MODELS_H

// ============================================================================
//  models.h - 全部数据模型（纯数据结构，不含任何业务逻辑）
//  说明：Qt 5.12 使用 SQLite 作为本地数据库，所有表结构与这里的结构体一一对应。
// ============================================================================

#include <QDate>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QTime>
#include <QVector>

#include <vector>

// ---------------------------------------------------------------------------
//  角色 / 枚举
// ---------------------------------------------------------------------------

//! 系统角色
enum class UserRole {
    Admin = 0,     //!< 管理员：可进入后台管理
    Staff = 1      //!< 普通员工：只能打卡/消费
};

//! 员工状态
enum class EmployeeStatus {
    Active = 0,    //!< 在职
    Disabled = 1   //!< 离职/停用（不可打卡、不可消费）
};

//! 打卡类型
enum class PunchType {
    ClockIn = 0,   //!< 上班签到
    ClockOut = 1   //!< 下班签退
};

//! 考勤判定结果
enum class AttendanceState {
    Normal = 0,    //!< 正常
    Late = 1,      //!< 迟到
    EarlyLeave = 2,//!< 早退
    Absent = 3,    //!< 缺勤
    Overtime = 4   //!< 加班（当前版本不判定，预留）
};

//! 识别/刷卡来源
enum class VerifySource {
    Face = 0,      //!< 人脸识别
    Card = 1,      //!< IC 卡
    Manual = 2     //!< 管理员手工补录
};

//! 一卡通交易类型
enum class CardTxType {
    Recharge = 0,  //!< 充值
    Meal = 1,      //!< 消费
    Refund = 2,    //!< 退款 / 冲正
    Adjust = 3     //!< 管理员调整
};

// ---------------------------------------------------------------------------
//  员工
// ---------------------------------------------------------------------------

struct Employee
{
    int     id          = 0;        //!< 自增主键
    QString empNo;                  //!< 工号（唯一）
    QString name;                   //!< 姓名
    QString department;             //!< 部门
    QString phone;                  //!< 手机号
    QString role;                   //!< 职位（如"工程师"）
    int     roleType    = int(UserRole::Staff);        //!< 账号角色
    int     status      = int(EmployeeStatus::Active); //!< 状态
    QString cardNo;                 //!< 绑定的 IC 卡号（可空）
    int     balanceCent = 0;        //!< 饭卡余额（单位：分，避免浮点误差）
    bool    hasFace     = false;    //!< 是否已录入人脸
    QString facePath;               //!< 登记照片相对路径（可空）
    QString pinHash;                //!< 管理员登录密码哈希（可空）
    QString hiredate;               //!< 入职日期 yyyy-MM-dd
    QString createdAt;              //!< 创建时间
    QString updatedAt;              //!< 更新时间

    bool isActive() const { return status == int(EmployeeStatus::Active); }
    bool isAdmin()  const { return roleType == int(UserRole::Admin); }
    QString statusText() const { return isActive() ? QStringLiteral("在职") : QStringLiteral("停用"); }
    QString balanceText() const { return QString::number(balanceCent / 100.0, 'f', 2); }
};

// ---------------------------------------------------------------------------
//  考勤记录
// ---------------------------------------------------------------------------

struct AttendanceRecord
{
    int     id       = 0;
    int     employeeId = 0;
    QString empNo;
    QString name;
    QString department;
    int     type     = int(PunchType::ClockIn);      //!< PunchType
    int     state    = int(AttendanceState::Normal); //!< AttendanceState
    QString punchTime;                               //!< yyyy-MM-dd HH:mm:ss
    int     minutesLate = 0;                         //!< 迟到/早退分钟数
    int     source   = int(VerifySource::Face);      //!< VerifySource
    double  similarity = 0.0;                        //!< 人脸相似度（刷卡时为 0）
    QString cardNo;
    QString workDate;                                //!< yyyy-MM-dd

    QString typeText() const
    {
        return type == int(PunchType::ClockIn) ? QStringLiteral("上班签到") : QStringLiteral("下班签退");
    }
    QString stateText() const
    {
        switch (AttendanceState(state)) {
        case AttendanceState::Normal:     return QStringLiteral("正常");
        case AttendanceState::Late:       return QStringLiteral("迟到");
        case AttendanceState::EarlyLeave: return QStringLiteral("早退");
        case AttendanceState::Absent:     return QStringLiteral("缺勤");
        case AttendanceState::Overtime:   return QStringLiteral("加班");
        }
        return QStringLiteral("未知");
    }
    QString sourceText() const
    {
        switch (VerifySource(source)) {
        case VerifySource::Face:   return QStringLiteral("人脸");
        case VerifySource::Card:   return QStringLiteral("刷卡");
        case VerifySource::Manual: return QStringLiteral("补录");
        }
        return QStringLiteral("-");
    }
};

// ---------------------------------------------------------------------------
//  一卡通交易
// ---------------------------------------------------------------------------

struct CardTransaction
{
    int     id        = 0;
    int     employeeId = 0;
    QString empNo;
    QString name;
    int     type      = int(CardTxType::Meal);   //!< CardTxType
    int     amountCent = 0;                      //!< 交易金额（分，正数）
    int     balanceCent = 0;                     //!< 交易后余额（分）
    QString mealName;                            //!< 消费项目，例如"午餐"
    QString remark;
    QString txTime;                              //!< yyyy-MM-dd HH:mm:ss
    int     operatorId = 0;                      //!< 操作员（员工 id）

    QString typeText() const
    {
        switch (CardTxType(type)) {
        case CardTxType::Recharge: return QStringLiteral("充值");
        case CardTxType::Meal:     return QStringLiteral("消费");
        case CardTxType::Refund:   return QStringLiteral("退款");
        case CardTxType::Adjust:   return QStringLiteral("调整");
        }
        return QStringLiteral("未知");
    }
    /** 带符号金额，例如 +50.00 / -12.50 */
    QString amountText() const
    {
        const QString sign = (type == int(CardTxType::Recharge) || type == int(CardTxType::Refund))
                                 ? QStringLiteral("+") : QStringLiteral("-");
        return sign + QString::number(amountCent / 100.0, 'f', 2);
    }
    QString balanceText() const { return QString::number(balanceCent / 100.0, 'f', 2); }
};

// ---------------------------------------------------------------------------
//  单日考勤汇总（报表用）
// ---------------------------------------------------------------------------

struct DailySummary
{
    int     employeeId = 0;
    QString empNo;
    QString name;
    QString department;
    QString workDate;
    QString clockIn;      //!< HH:mm:ss，空表示未签到
    QString clockOut;     //!< HH:mm:ss，空表示未签退
    int     state    = int(AttendanceState::Absent);
    int     minutesLate = 0;
    QString workHours;    //!< 在岗时长，例如 "8.5 小时"

    bool hasIn()  const { return !clockIn.isEmpty(); }
    bool hasOut() const { return !clockOut.isEmpty(); }
    QString stateText() const
    {
        switch (AttendanceState(state)) {
        case AttendanceState::Normal:     return QStringLiteral("正常");
        case AttendanceState::Late:       return QStringLiteral("迟到");
        case AttendanceState::EarlyLeave: return QStringLiteral("早退");
        case AttendanceState::Absent:     return hasIn() ? QStringLiteral("未签退") : QStringLiteral("缺勤");
        case AttendanceState::Overtime:   return QStringLiteral("加班");
        }
        return QStringLiteral("未知");
    }
};

// ---------------------------------------------------------------------------
//  统计数据（首页看板）
// ---------------------------------------------------------------------------

struct DashboardStats
{
    int totalEmployees = 0;   //!< 在职员工总数
    int clockedIn      = 0;   //!< 今日已签到人数
    int lateCount      = 0;   //!< 今日迟到人数
    int absentCount    = 0;   //!< 今日未签到人数
    int mealCount      = 0;   //!< 今日消费笔数
    double mealAmount  = 0;   //!< 今日消费金额（元）
    double topUpAmount = 0;   //!< 今日充值金额（元）
    int cardHolders    = 0;   //!< 发卡数量
};

// ---------------------------------------------------------------------------
//  配置项（持久化到 settings 表）
// ---------------------------------------------------------------------------

struct AppConfig
{
    // ---- 考勤规则 ----
    QString workStart      = QStringLiteral("09:00");  //!< 上班时间
    QString workEnd        = QStringLiteral("18:00");  //!< 下班时间
    int     lateGraceMin   = 5;                        //!< 迟到宽限分钟
    int     minWorkMinutes = 480;                      //!< 每日最少在岗分钟数

    // ---- 饭卡规则 ----
    double  breakfastPrice = 4.00;    //!< 早餐单价（元）
    double  lunchPrice     = 12.00;   //!< 午餐单价
    double  dinnerPrice    = 8.00;    //!< 晚餐单价
    double  mealLimit      = 30.00;   //!< 单次消费上限
    double  lowBalanceWarn = 10.00;   //!< 低余额提醒阈值
    double  autoMargin     = 0.10;    //!< 金额相似度权重的动态余量（见 FaceEngine）

    // ---- 人脸识别 ----
    double  faceThreshold  = 0.62;    //!< 判定为同一人的相似度阈值
    //! 最小人脸像素（传给 SeetaFace6 的 PROPERTY_MIN_FACE_SIZE）
    //! 注意：这个值设太大会让检测**整张脸都检不出来**。
    //! 实测同一张 1280x720 的画面（人脸约 300px）：
    //!   设 40 -> 检出 2 张；设 80 -> 检出 0 张。
    //! 所以固定用 SeetaFace6 的官方默认值 40，不要调高。
    int     faceMinSize    = 40;
    int     recognizeIntervalMs = 260;//!< 识别间隔（毫秒）

    // ---- 相机 ----
    //! 视频来源：auto=有摄像头就用摄像头，否则退照片模式；camera=只用摄像头；photo=只用照片
    QString cameraSource   = QStringLiteral("auto");
    //! 照片模式下使用的人脸图片（空则自动找 exe 旁的 sample/demo_face.jpg；
    //! 该照片为用户自行提供，仓库不含任何真实人脸图片，见 sample/README.md）
    QString photoPath;

    // ---- 设备 ----
    QString serialPort;               //!< 读卡器串口名，空表示自动选择
    int     baudRate       = 115200;  //!< 波特率（STM32+RC522 固件用 115200）
    QString deviceMode     = QStringLiteral("auto"); //!< auto / serial / simulate

    // ---- 界面 ----
    QString theme          = QStringLiteral("light"); //!< light（默认）/ dark（大屏）
    QString companyName    = QStringLiteral("示例科技有限公司");
};

#endif // MODELS_H
