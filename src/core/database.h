#ifndef DATABASE_H
#define DATABASE_H

// ============================================================================
//  database.h - SQLite 数据访问层
//
//  设计说明：
//   * 单例 + QSqlDatabase::addDatabase("QSQLITE")
//   * 每张表对应一组 CRUD 接口，业务层（service/）只依赖本类
//   * 主线程独占访问；人脸线程只做计算，不碰数据库
//   * 首次运行自动建表并写入演示数据（见 seedIfEmpty）
// ============================================================================

#include "core/models.h"

#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVector>

class Database
{
public:
    static Database &instance();

    /** 打开数据库并建表；path 为空时使用应用数据目录下的 data/attendance.db */
    bool open(const QString &path = QString());
    void close();
    bool isOpen() const { return m_db.isOpen(); }
    QString databasePath() const { return m_path; }
    QString lastError() const { return m_lastError; }

    // ---- 初始化 ------------------------------------------------------------
    bool createTables();
    bool seedIfEmpty();
    void resetDemoData();          //!< 清空业务数据后重新生成演示数据

    // ---- 员工 --------------------------------------------------------------
    QVector<Employee> employees(const QString &keyword = QString(),
                                bool activeOnly = false) const;
    bool employeeById(int id, Employee *out) const;
    bool employeeByNo(const QString &empNo, Employee *out) const;
    bool employeeByCard(const QString &cardNo, Employee *out) const;
    bool insertEmployee(Employee *emp);        //!< 成功后回填 id
    bool updateEmployee(const Employee &emp);
    bool deleteEmployee(int id);
    bool setEmployeeFace(int id, bool hasFace, const QString &facePath);
    /** 重置密码并同时把账号升级为管理员（后台运维用） */
    bool setEmployeePassword(int id, const QString &pinPlain);
    /** 只修改密码，不改角色（注册 / 找回密码用） */
    bool updatePassword(int id, const QString &pinPlain);
    /** 校验明文密码是否正确 */
    bool verifyPassword(int id, const QString &pinPlain) const;
    /** 按手机号查找员工（找回密码用） */
    bool employeeByPhone(const QString &phone, Employee *out) const;
    /** 在职管理员数量 */
    int  countAdmins() const;
    int  countEmployees(bool activeOnly = true) const;

    // ---- 人脸特征 ----------------------------------------------------------
    bool faceFeature(int employeeId, std::vector<float> *out) const;
    bool saveFaceFeature(int employeeId, const QByteArray &blob);
    bool deleteFace(int employeeId);
    /** 读取全部已录入人脸的特征：(id, 特征) */
    QVector<QPair<int, QByteArray>> allFaceFeatures() const;

    // ---- 考勤 --------------------------------------------------------------
    bool insertAttendance(AttendanceRecord *rec);
    QVector<AttendanceRecord> attendanceRecords(const QString &fromDate,
                                                const QString &toDate,
                                                int employeeId = 0,
                                                const QString &keyword = QString()) const;
    /** 某员工某天最后一次打卡类型；返回 false 表示当天还没打卡 */
    bool lastPunchToday(int employeeId, int *type, QString *time, int *recordId) const;
    QVector<DailySummary> dailySummary(const QString &date,
                                       const QString &keyword = QString()) const;

    // ---- 一卡通 ------------------------------------------------------------
    bool insertTransaction(CardTransaction *tx);
    QVector<CardTransaction> transactions(const QString &fromDate,
                                          const QString &toDate,
                                          int employeeId = 0,
                                          int type = -1,
                                          const QString &keyword = QString()) const;
    /** 原子更新余额：成功时回填 newBalanceCent */
    bool updateBalance(int employeeId, int deltaCent, int *newBalanceCent);
    bool hasMealToday(int employeeId, const QString &mealName) const;

    // ---- 统计 --------------------------------------------------------------
    DashboardStats dashboardStats(const QString &date) const;
    /** 指定日期某部门打卡人数（用于报表柱状图） */
    QVector<QPair<QString, int>> departmentAttendance(const QString &date) const;
    /** 最近 N 天消费金额（用于折线图） */
    QVector<QPair<QString, double>> recentMealAmounts(int days) const;

    // ---- 配置 --------------------------------------------------------------
    QString setting(const QString &key, const QString &def = QString()) const;
    bool setSetting(const QString &key, const QString &value);
    bool clearSettings();

    AppConfig config() const;
    bool saveConfig(const AppConfig &cfg);

private:
    Database();
    ~Database();
    Q_DISABLE_COPY(Database)

    bool exec(const QString &sql, bool quiet = false);
    void setError(const QString &context) const;

    QSqlDatabase m_db;
    QString m_path;
    mutable QString m_lastError;
    bool    m_inTransaction = false;   //!< 手动事务标记（SQLite 不支持嵌套事务）
    QString m_connectionName;
};

#endif // DATABASE_H
