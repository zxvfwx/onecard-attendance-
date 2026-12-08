#include "attendance_service.h"
#include "core/database.h"
#include "core/utils.h"

#include <QSqlQuery>
#include <QTime>

namespace {

// 读取某员工今天所有记录，得到首次签到 / 最后一次签退
void loadTodayPunches(int employeeId, bool *hasIn, bool *hasOut,
                      QString *firstIn, QString *lastOut)
{
    *hasIn = *hasOut = false;
    firstIn->clear();
    lastOut->clear();

    QVector<AttendanceRecord> recs = Database::instance().attendanceRecords(
        Utils::todayDate(), Utils::todayDate(), employeeId, QString());
    for (int i = recs.size() - 1; i >= 0; --i) {   // 记录是倒序，反向遍历即可得到时间顺序
        const AttendanceRecord &r = recs.at(i);
        const QString t = r.punchTime.mid(11, 8);
        if (r.type == int(PunchType::ClockIn)) {
            if (!*hasIn)
                *firstIn = t;
            *hasIn = true;
        } else {
            *hasOut = true;
            *lastOut = t;
        }
    }
}

} // namespace

PunchType AttendanceService::predictNextPunch(const Employee &emp)
{
    bool hasIn = false, hasOut = false;
    QString firstIn, lastOut;
    loadTodayPunches(emp.id, &hasIn, &hasOut, &firstIn, &lastOut);
    if (!hasIn)
        return PunchType::ClockIn;
    return PunchType::ClockOut;
}

void AttendanceService::todayStatus(int employeeId, QString *clockIn, QString *clockOut,
                                    bool *doneIn, bool *doneOut)
{
    bool hasIn = false, hasOut = false;
    QString firstIn, lastOut;
    loadTodayPunches(employeeId, &hasIn, &hasOut, &firstIn, &lastOut);
    if (clockIn)  *clockIn  = firstIn;
    if (clockOut) *clockOut = lastOut;
    if (doneIn)   *doneIn   = hasIn;
    if (doneOut)  *doneOut  = hasOut;
}

PunchResult AttendanceService::punch(const Employee &emp,
                                     VerifySource source,
                                     double similarity)
{
    PunchResult res;
    res.employee = emp;

    if (!emp.isActive()) {
        res.title = QStringLiteral("账号已停用");
        res.message = QStringLiteral("%1（%2）当前为停用状态，无法打卡").arg(emp.name, emp.empNo);
        return res;
    }

    const AppConfig cfg = Database::instance().config();

    bool hasIn = false, hasOut = false;
    QString firstIn, lastOut;
    loadTodayPunches(emp.id, &hasIn, &hasOut, &firstIn, &lastOut);
    res.clockIn = firstIn;
    res.clockOut = lastOut;

    const QDateTime now = QDateTime::currentDateTime();
    const QTime nowTime = now.time();

    PunchType type = PunchType::ClockIn;
    AttendanceState state = AttendanceState::Normal;
    int minutesLate = 0;

    if (!hasIn) {
        type = PunchType::ClockIn;
        QTime startTime;
        if (Utils::parseClock(cfg.workStart, &startTime)) {
            const int diff = startTime.secsTo(nowTime) / 60;   // 晚于上班时间的分钟数
            if (diff > cfg.lateGraceMin) {
                state = AttendanceState::Late;
                minutesLate = diff;
            }
        }
    } else if (!hasOut) {
        type = PunchType::ClockOut;
        QTime endTime;
        if (Utils::parseClock(cfg.workEnd, &endTime)) {
            if (nowTime < endTime) {
                state = AttendanceState::EarlyLeave;
                // 注意方向：是「现在」到「下班时间」还有多少分钟，
                // 写成 endTime.secsTo(nowTime) 会得到负数（如 -470）。
                minutesLate = qMax(0, nowTime.secsTo(endTime) / 60);
            }
        }
    } else {
        res.duplicate = true;
        res.title = QStringLiteral("今日已打卡完成");
        res.message = QStringLiteral("%1 今天 %2 签到、%3 签退，无需重复打卡")
                          .arg(emp.name, firstIn, lastOut);
        return res;
    }

    AttendanceRecord rec;
    rec.employeeId = emp.id;
    rec.empNo      = emp.empNo;
    rec.name       = emp.name;
    rec.department = emp.department;
    rec.type       = int(type);
    rec.state      = int(state);
    rec.minutesLate = minutesLate;
    rec.punchTime  = now.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    rec.workDate   = now.toString(QStringLiteral("yyyy-MM-dd"));
    rec.source     = int(source);
    rec.similarity = similarity;
    rec.cardNo     = emp.cardNo;

    if (!Database::instance().insertAttendance(&rec)) {
        res.title = QStringLiteral("打卡失败");
        res.message = Database::instance().lastError();
        return res;
    }

    res.ok = true;
    res.record = rec;
    res.late = (state == AttendanceState::Late);
    res.earlyLeave = (state == AttendanceState::EarlyLeave);

    if (type == PunchType::ClockIn) {
        res.clockIn = rec.punchTime.mid(11, 8);
        res.clockOut = lastOut;
        res.title = res.late ? QStringLiteral("签到成功（迟到）") : QStringLiteral("签到成功");
        res.message = res.late
                          ? QStringLiteral("上班时间 %1，本次迟到 %2")
                                .arg(cfg.workStart, Utils::minutesToText(minutesLate))
                          : QStringLiteral("上班时间 %1，准时报到").arg(cfg.workStart);
    } else {
        res.clockOut = rec.punchTime.mid(11, 8);
        res.title = res.earlyLeave ? QStringLiteral("签退成功（早退）") : QStringLiteral("签退成功");
        res.message = res.earlyLeave
                          ? QStringLiteral("下班时间 %1，本次提前 %2")
                                .arg(cfg.workEnd, Utils::minutesToText(minutesLate))
                          : QStringLiteral("下班时间 %1，辛苦了").arg(cfg.workEnd);
    }

    res.message += QStringLiteral("\n今日签到 %1 · 签退 %2")
                       .arg(res.clockIn.isEmpty() ? QStringLiteral("--:--") : res.clockIn,
                            res.clockOut.isEmpty() ? QStringLiteral("--:--") : res.clockOut);
    return res;
}
