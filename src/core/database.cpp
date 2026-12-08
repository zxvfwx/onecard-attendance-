#include "database.h"
#include "utils.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QVariant>

#include <cstring>

namespace {

// ---- 行 -> 结构体 ----------------------------------------------------------

Employee employeeFromQuery(const QSqlQuery &q)
{
    Employee e;
    e.id          = q.value("id").toInt();
    e.empNo       = q.value("emp_no").toString();
    e.name        = q.value("name").toString();
    e.department  = q.value("department").toString();
    e.phone       = q.value("phone").toString();
    e.role        = q.value("role").toString();
    e.roleType    = q.value("role_type").toInt();
    e.status      = q.value("status").toInt();
    e.cardNo      = q.value("card_no").toString();
    e.balanceCent = q.value("balance_cent").toInt();
    e.hasFace     = q.value("has_face").toInt() != 0;
    e.facePath    = q.value("face_path").toString();
    e.pinHash     = q.value("pin_hash").toString();
    e.hiredate    = q.value("hiredate").toString();
    e.createdAt   = q.value("created_at").toString();
    e.updatedAt   = q.value("updated_at").toString();
    return e;
}

const char *kEmployeeColumns =
    "id, emp_no, name, department, phone, role, role_type, status, card_no, "
    "balance_cent, has_face, face_path, pin_hash, hiredate, created_at, updated_at";

AttendanceRecord attendanceFromQuery(const QSqlQuery &q)
{
    AttendanceRecord r;
    r.id          = q.value("id").toInt();
    r.employeeId  = q.value("employee_id").toInt();
    r.empNo       = q.value("emp_no").toString();
    r.name        = q.value("name").toString();
    r.department  = q.value("department").toString();
    r.type        = q.value("type").toInt();
    r.state       = q.value("state").toInt();
    r.punchTime   = q.value("punch_time").toString();
    r.minutesLate = q.value("minutes_late").toInt();
    r.source      = q.value("source").toInt();
    r.similarity  = q.value("similarity").toDouble();
    r.cardNo      = q.value("card_no").toString();
    r.workDate    = q.value("work_date").toString();
    return r;
}

CardTransaction txFromQuery(const QSqlQuery &q)
{
    CardTransaction t;
    t.id          = q.value("id").toInt();
    t.employeeId  = q.value("employee_id").toInt();
    t.empNo       = q.value("emp_no").toString();
    t.name        = q.value("name").toString();
    t.type        = q.value("type").toInt();
    t.amountCent  = q.value("amount_cent").toInt();
    t.balanceCent = q.value("balance_cent").toInt();
    t.mealName    = q.value("meal_name").toString();
    t.remark      = q.value("remark").toString();
    t.txTime      = q.value("tx_time").toString();
    t.operatorId  = q.value("operator_id").toInt();
    return t;
}

QString today() { return QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")); }

} // namespace

// ============================================================================
//  生命周期
// ============================================================================

Database &Database::instance()
{
    static Database db;
    return db;
}

Database::Database()
{
    m_connectionName = QStringLiteral("main_connection");
}

Database::~Database()
{
    close();
}

void Database::setError(const QString &context) const
{
    m_lastError = context;
    qWarning() << "[Database]" << context;
}

bool Database::open(const QString &path)
{
    if (m_db.isOpen())
        close();

    QString dbPath = path;
    if (dbPath.isEmpty()) {
        QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (base.isEmpty())
            base = QCoreApplication::applicationDirPath() + QStringLiteral("/data");
        Utils::ensureDir(base + QStringLiteral("/faces"));
        Utils::ensureDir(base + QStringLiteral("/exports"));
        dbPath = base + QStringLiteral("/attendance.db");
    }
    Utils::ensureDir(QFileInfo(dbPath).absolutePath());
    m_path = dbPath;

    if (QSqlDatabase::contains(m_connectionName))
        m_db = QSqlDatabase::database(m_connectionName, false);
    else
        m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);

    m_db.setDatabaseName(dbPath);
    if (!m_db.open()) {
        setError(QStringLiteral("数据库打开失败: ") + m_db.lastError().text());
        return false;
    }

    // 性能与稳定性设置
    exec(QStringLiteral("PRAGMA journal_mode=WAL;"), true);
    exec(QStringLiteral("PRAGMA synchronous=NORMAL;"), true);
    exec(QStringLiteral("PRAGMA foreign_keys=ON;"), true);
    exec(QStringLiteral("PRAGMA busy_timeout=3000;"), true);

    if (!createTables())
        return false;
    if (!seedIfEmpty())
        qWarning() << "[Database] 写入演示数据失败:" << m_lastError;

    qInfo() << "[Database] 数据库就绪:" << dbPath;
    return true;
}

void Database::close()
{
    if (m_db.isOpen())
        m_db.close();
    m_db = QSqlDatabase();
    if (QSqlDatabase::contains(m_connectionName))
        QSqlDatabase::removeDatabase(m_connectionName);
}

bool Database::exec(const QString &sql, bool quiet)
{
    QSqlQuery q(m_db);
    if (!q.exec(sql)) {
        if (!quiet)
            setError(QStringLiteral("SQL 执行失败: ") + q.lastError().text() + QStringLiteral(" | ") + sql.left(120));
        return false;
    }
    return true;
}

// ============================================================================
//  建表
// ============================================================================

bool Database::createTables()
{
    QSqlQuery q(m_db);

    struct TableDef { const char *name; const char *sql; };
    static const TableDef tables[] = {
        { "employees",
          "CREATE TABLE IF NOT EXISTS employees ("
          "  id           INTEGER PRIMARY KEY AUTOINCREMENT,"
          "  emp_no       TEXT NOT NULL UNIQUE,"
          "  name         TEXT NOT NULL,"
          "  department   TEXT DEFAULT '',"
          "  phone        TEXT DEFAULT '',"
          "  role         TEXT DEFAULT '',"
          "  role_type    INTEGER NOT NULL DEFAULT 1,"
          "  status       INTEGER NOT NULL DEFAULT 0,"
          "  card_no      TEXT DEFAULT '',"
          "  balance_cent INTEGER NOT NULL DEFAULT 0,"
          "  has_face     INTEGER NOT NULL DEFAULT 0,"
          "  face_path    TEXT DEFAULT '',"
          "  pin_hash     TEXT DEFAULT '',"
          "  hiredate     TEXT DEFAULT '',"
          "  created_at   TEXT DEFAULT '',"
          "  updated_at   TEXT DEFAULT ''"
          ")" },
        { "face_features",
          "CREATE TABLE IF NOT EXISTS face_features ("
          "  employee_id INTEGER PRIMARY KEY,"
          "  feature     BLOB NOT NULL,"
          "  dim         INTEGER NOT NULL DEFAULT 0,"
          "  updated_at  TEXT DEFAULT '',"
          "  FOREIGN KEY(employee_id) REFERENCES employees(id) ON DELETE CASCADE"
          ")" },
        { "attendance",
          "CREATE TABLE IF NOT EXISTS attendance ("
          "  id           INTEGER PRIMARY KEY AUTOINCREMENT,"
          "  employee_id  INTEGER NOT NULL,"
          "  type         INTEGER NOT NULL,"
          "  state        INTEGER NOT NULL DEFAULT 0,"
          "  punch_time   TEXT NOT NULL,"
          "  work_date    TEXT NOT NULL,"
          "  minutes_late INTEGER NOT NULL DEFAULT 0,"
          "  source       INTEGER NOT NULL DEFAULT 0,"
          "  similarity   REAL NOT NULL DEFAULT 0,"
          "  card_no      TEXT DEFAULT '',"
          "  FOREIGN KEY(employee_id) REFERENCES employees(id) ON DELETE CASCADE"
          ")" },
        { "card_transactions",
          "CREATE TABLE IF NOT EXISTS card_transactions ("
          "  id           INTEGER PRIMARY KEY AUTOINCREMENT,"
          "  employee_id  INTEGER NOT NULL,"
          "  type         INTEGER NOT NULL,"
          "  amount_cent  INTEGER NOT NULL,"
          "  balance_cent INTEGER NOT NULL,"
          "  meal_name    TEXT DEFAULT '',"
          "  remark       TEXT DEFAULT '',"
          "  tx_time      TEXT NOT NULL,"
          "  operator_id  INTEGER NOT NULL DEFAULT 0,"
          "  FOREIGN KEY(employee_id) REFERENCES employees(id) ON DELETE CASCADE"
          ")" },
        { "settings",
          "CREATE TABLE IF NOT EXISTS settings ("
          "  key   TEXT PRIMARY KEY,"
          "  value TEXT"
          ")" },
        { nullptr, nullptr }
    };

    for (int i = 0; tables[i].name; ++i) {
        if (!q.exec(QString::fromLatin1(tables[i].sql))) {
            setError(QStringLiteral("建表失败 %1: %2")
                         .arg(QString::fromLatin1(tables[i].name), q.lastError().text()));
            return false;
        }
    }

    // 索引
    exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_att_emp   ON attendance(employee_id, work_date);"), true);
    exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_att_date  ON attendance(work_date);"), true);
    exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_tx_emp    ON card_transactions(employee_id, tx_time);"), true);
    exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_tx_time   ON card_transactions(tx_time);"), true);
    exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_emp_card  ON employees(card_no);"), true);

    return true;
}

// ============================================================================
//  演示数据
// ============================================================================

bool Database::seedIfEmpty()
{
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM employees")) && q.next()) {
        if (q.value(0).toInt() > 0)
            return true;   // 已有数据，不重复写入
    }

    m_db.transaction();
    m_inTransaction = true;

    struct Seed {
        const char *empNo;
        const char *name;
        const char *dept;
        const char *phone;
        const char *role;
        int  roleType;
        const char *card;
        int  balanceCent;
    };
    static const Seed seeds[] = {
        { "A0001", "张伟",   "研发部",   "13800000001", "项目经理",   0, "0A1B2C01", 5800  },
        { "A0002", "李娜",   "研发部",   "13800000002", "软件工程师", 1, "0A1B2C02", 3450  },
        { "A0003", "王军",   "研发部",   "13800000003", "测试工程师", 1, "0A1B2C03", 1280  },
        { "A0004", "赵敏",   "市场部",   "13800000004", "市场专员",   1, "0A1B2C04", 8200  },
        { "A0005", "陈刚",   "市场部",   "13800000005", "销售经理",   1, "0A1B2C05", 450   },
        { "A0006", "刘洋",   "人事部",   "13800000006", "HR 专员",    1, "0A1B2C06", 2600  },
        { "A0007", "杨丽",   "财务部",   "13800000007", "会计",       1, "0A1B2C07", 1930  },
        { "A0008", "黄强",   "生产部",   "13800000008", "生产线组长", 1, "0A1B2C08", 760   },
        { "A0009", "周杰",   "生产部",   "13800000009", "操作工",     1, "0A1B2C09", 210   },
        { "A0010", "吴丹",   "行政部",   "13800000010", "行政助理",   1, "0A1B2C10", 3050  },
        { nullptr, nullptr, nullptr, nullptr, nullptr, 0, nullptr, 0 }
    };

    const QString now = Utils::nowDateTime();
    for (int i = 0; seeds[i].empNo; ++i) {
        Employee e;
        e.empNo       = QString::fromUtf8(seeds[i].empNo);
        e.name        = QString::fromUtf8(seeds[i].name);
        e.department  = QString::fromUtf8(seeds[i].dept);
        e.phone       = QString::fromLatin1(seeds[i].phone);
        e.role        = QString::fromUtf8(seeds[i].role);
        e.roleType    = seeds[i].roleType;
        e.status      = int(EmployeeStatus::Active);
        e.cardNo      = QString::fromLatin1(seeds[i].card);
        e.balanceCent = seeds[i].balanceCent;
        e.hiredate    = QDate::currentDate().addDays(-180 - i * 23).toString(QStringLiteral("yyyy-MM-dd"));
        e.createdAt   = now;
        e.updatedAt   = now;
        insertEmployee(&e);
    }

    // 管理员初始密码（明文 admin123，登录界面有提示）
    QSqlQuery adminQ(m_db);
    adminQ.prepare(QStringLiteral("UPDATE employees SET pin_hash = ? WHERE emp_no = 'A0001'"));
    adminQ.addBindValue(Utils::sha256Hex(QStringLiteral("admin123") + QStringLiteral("A0001")));
    adminQ.exec();

    // 这里先提交：后面的消费流水会调用 updateBalance 做余额运算，
    // 需要以「已写入的初始余额」为基准，而不是在未提交的事务里累加。
    if (!m_db.commit())
        qWarning() << "[Database] 演示数据(员工)提交失败:" << m_db.lastError().text();
    m_inTransaction = false;

    m_db.transaction();
    m_inTransaction = true;

    // 给初始余额建立一条充值流水，便于报表演示
    QSqlQuery q2(m_db);
    q2.prepare(QStringLiteral(
        "INSERT INTO card_transactions(employee_id, type, amount_cent, balance_cent, meal_name, "
        "remark, tx_time, operator_id) "
        "SELECT id, ?, balance_cent, balance_cent, '', ?, ?, 0 FROM employees"));
    q2.addBindValue(int(CardTxType::Recharge));
    q2.addBindValue(QStringLiteral("初始开户充值"));
    q2.addBindValue(now);
    q2.exec();

    // ---- 生成最近 7 天的考勤与消费（让报表有数据可看） ----
    QSqlQuery empQ(m_db);
    empQ.exec(QStringLiteral("SELECT id, emp_no FROM employees ORDER BY id"));
    QVector<QPair<int, QString>> emps;
    while (empQ.next())
        emps.append(qMakePair(empQ.value(0).toInt(), empQ.value(1).toString()));

    AppConfig cfg = config();
    QTime startTime, endTime;
    Utils::parseClock(cfg.workStart, &startTime);
    Utils::parseClock(cfg.workEnd, &endTime);

    for (int d = 7; d >= 1; --d) {
        const QDate date = QDate::currentDate().addDays(-d);
        if (date.dayOfWeek() == 6 || date.dayOfWeek() == 7)
            continue;   // 周末跳过
        const QString ds = date.toString(QStringLiteral("yyyy-MM-dd"));

        for (int i = 0; i < emps.size(); ++i) {
            // 留出约 10% 的缺勤
            if (QRandomGenerator::global()->bounded(100) < 10)
                continue;

            const int lateMin = QRandomGenerator::global()->bounded(100) < 25
                                    ? QRandomGenerator::global()->bounded(1, 35) : 0;
            const QTime in = startTime.addSecs(lateMin * 60);
            const int outExtra = QRandomGenerator::global()->bounded(0, 50);
            const QTime out = endTime.addSecs(outExtra * 60);

            AttendanceRecord r;
            r.employeeId = emps[i].first;
            r.workDate   = ds;
            r.source     = int(VerifySource::Face);
            r.similarity = 0.70 + QRandomGenerator::global()->bounded(0, 25) / 100.0;

            r.type = int(PunchType::ClockIn);
            r.punchTime = ds + QLatin1Char(' ') + in.toString(QStringLiteral("HH:mm:ss"));
            r.minutesLate = lateMin;
            r.state = lateMin > cfg.lateGraceMin ? int(AttendanceState::Late) : int(AttendanceState::Normal);
            insertAttendance(&r);

            r.type = int(PunchType::ClockOut);
            r.punchTime = ds + QLatin1Char(' ') + out.toString(QStringLiteral("HH:mm:ss"));
            r.minutesLate = 0;
            r.state = int(AttendanceState::Normal);
            insertAttendance(&r);

            // 消费流水
            const int meals = QRandomGenerator::global()->bounded(1, 3);
            for (int m = 0; m < meals; ++m) {
                const bool lunch = (m == 0);
                const int price = lunch ? Utils::yuanToCent(cfg.lunchPrice)
                                        : QRandomGenerator::global()->bounded(4, 15) * 100;
                QSqlQuery bal(m_db);
                int newBal = 0;
                if (updateBalance(emps[i].first, price, &newBal)) {
                    CardTransaction t;
                    t.employeeId  = emps[i].first;
                    t.type        = int(CardTxType::Meal);
                    t.amountCent  = price;
                    t.balanceCent = newBal;
                    t.mealName    = lunch ? QStringLiteral("午餐") : QStringLiteral("加餐");
                    t.remark      = QStringLiteral("食堂刷卡");
                    t.txTime      = ds + QLatin1Char(' ')
                                    + QTime(lunch ? 12 : 16, QRandomGenerator::global()->bounded(0, 60))
                                          .toString(QStringLiteral("HH:mm:ss"));
                    insertTransaction(&t);
                }
            }
        }
    }

    // 今天：生成几条当天的消费流水，让首页看板有数据
    {
        const QString ds = today();
        const QTime mealTimes[] = { QTime(8, 15), QTime(12, 5), QTime(12, 20), QTime(17, 40) };
        for (int i = 0; i < emps.size(); ++i) {
            if (QRandomGenerator::global()->bounded(100) < 35)
                continue;   // 约 1/3 员工今天还没吃饭
            const bool lunch = QRandomGenerator::global()->bounded(100) < 70;
            const QString mealName = lunch ? QStringLiteral("午餐") : QStringLiteral("早餐");
            const int price = lunch ? Utils::yuanToCent(cfg.lunchPrice)
                                    : Utils::yuanToCent(cfg.breakfastPrice);
            int newBal = 0;
            if (!updateBalance(emps[i].first, price, &newBal))
                continue;
            CardTransaction t;
            t.employeeId  = emps[i].first;
            t.type        = int(CardTxType::Meal);
            t.amountCent  = price;
            t.balanceCent = newBal;
            t.mealName    = mealName;
            t.remark      = QStringLiteral("食堂刷卡");
            t.txTime      = ds + QLatin1Char(' ')
                            + mealTimes[i % 4].toString(QStringLiteral("HH:mm:ss"));
            insertTransaction(&t);
        }
    }

    // 今天：一半员工已经打卡
    if (!emps.isEmpty()) {
        const QString ds = today();
        for (int i = 0; i < emps.size(); i += 2) {
            const int lateMin = QRandomGenerator::global()->bounded(100) < 30
                                    ? QRandomGenerator::global()->bounded(1, 30) : 0;
            AttendanceRecord r;
            r.employeeId = emps[i].first;
            r.workDate   = ds;
            r.type       = int(PunchType::ClockIn);
            r.punchTime  = ds + QLatin1Char(' ') + startTime.addSecs(lateMin * 60).toString(QStringLiteral("HH:mm:ss"));
            r.minutesLate = lateMin;
            r.state      = lateMin > cfg.lateGraceMin ? int(AttendanceState::Late) : int(AttendanceState::Normal);
            r.source     = int(VerifySource::Card);
            insertAttendance(&r);
        }
    }

    if (!m_db.commit())
        qWarning() << "[Database] 演示数据提交失败:" << m_db.lastError().text();
    m_inTransaction = false;
    qInfo() << "[Database] 已生成演示数据";
    return true;
}

void Database::resetDemoData()
{
    if (!m_db.isOpen())
        return;
    m_db.transaction();
    m_inTransaction = true;
    exec(QStringLiteral("DELETE FROM face_features"), true);
    exec(QStringLiteral("DELETE FROM attendance"), true);
    exec(QStringLiteral("DELETE FROM card_transactions"), true);
    exec(QStringLiteral("DELETE FROM employees"), true);
    exec(QStringLiteral("DELETE FROM sqlite_sequence"), true);
    m_db.commit();
    m_inTransaction = false;

    // 清理旧的人脸照片
    const QString facesDir = QFileInfo(m_path).absolutePath() + QStringLiteral("/faces");
    QDir fd(facesDir);
    for (const QString &f : fd.entryList(QStringList() << QStringLiteral("*.jpg"), QDir::Files))
        fd.remove(f);

    seedIfEmpty();
}

// ============================================================================
//  员工
// ============================================================================

QVector<Employee> Database::employees(const QString &keyword, bool activeOnly) const
{
    QVector<Employee> list;
    QString sql = QStringLiteral("SELECT %1 FROM employees WHERE 1=1").arg(QString::fromLatin1(kEmployeeColumns));
    if (activeOnly)
        sql += QStringLiteral(" AND status = 0");
    if (!keyword.trimmed().isEmpty())
        sql += QStringLiteral(" AND (emp_no LIKE :kw OR name LIKE :kw OR department LIKE :kw "
                              "OR card_no LIKE :kw OR phone LIKE :kw)");
    sql += QStringLiteral(" ORDER BY id ASC");

    QSqlQuery q(m_db);
    q.prepare(sql);
    if (!keyword.trimmed().isEmpty())
        q.bindValue(QStringLiteral(":kw"), QStringLiteral("%") + keyword.trimmed() + QStringLiteral("%"));
    if (!q.exec()) {
        setError(q.lastError().text());
        return list;
    }
    while (q.next())
        list.append(employeeFromQuery(q));
    return list;
}

bool Database::employeeById(int id, Employee *out) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT %1 FROM employees WHERE id = ?").arg(QString::fromLatin1(kEmployeeColumns)));
    q.addBindValue(id);
    if (!q.exec() || !q.next())
        return false;
    if (out)
        *out = employeeFromQuery(q);
    return true;
}

bool Database::employeeByNo(const QString &empNo, Employee *out) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT %1 FROM employees WHERE emp_no = ?").arg(QString::fromLatin1(kEmployeeColumns)));
    q.addBindValue(empNo);
    if (!q.exec() || !q.next())
        return false;
    if (out)
        *out = employeeFromQuery(q);
    return true;
}

bool Database::employeeByCard(const QString &cardNo, Employee *out) const
{
    const QString norm = Utils::normalizeCardNo(cardNo);
    if (norm.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT %1 FROM employees WHERE UPPER(REPLACE(card_no,' ','')) = ?")
                  .arg(QString::fromLatin1(kEmployeeColumns)));
    q.addBindValue(norm);
    if (!q.exec() || !q.next())
        return false;
    if (out)
        *out = employeeFromQuery(q);
    return true;
}

bool Database::insertEmployee(Employee *emp)
{
    const QString now = Utils::nowDateTime();
    if (emp->createdAt.isEmpty())
        emp->createdAt = now;
    emp->updatedAt = now;

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO employees(emp_no, name, department, phone, role, role_type, status, card_no, "
        "balance_cent, has_face, face_path, pin_hash, hiredate, created_at, updated_at) "
        "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"));
    q.addBindValue(emp->empNo);
    q.addBindValue(emp->name);
    q.addBindValue(emp->department);
    q.addBindValue(emp->phone);
    q.addBindValue(emp->role);
    q.addBindValue(emp->roleType);
    q.addBindValue(emp->status);
    q.addBindValue(emp->cardNo);
    q.addBindValue(emp->balanceCent);
    q.addBindValue(emp->hasFace ? 1 : 0);
    q.addBindValue(emp->facePath);
    q.addBindValue(emp->pinHash);
    q.addBindValue(emp->hiredate.isEmpty() ? Utils::todayDate() : emp->hiredate);
    q.addBindValue(emp->createdAt);
    q.addBindValue(emp->updatedAt);

    if (!q.exec()) {
        setError(QStringLiteral("新增员工失败: ") + q.lastError().text());
        return false;
    }
    emp->id = q.lastInsertId().toInt();
    return true;
}

bool Database::updateEmployee(const Employee &emp)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "UPDATE employees SET emp_no=?, name=?, department=?, phone=?, role=?, role_type=?, "
        "status=?, card_no=?, balance_cent=?, has_face=?, face_path=?, hiredate=?, updated_at=? "
        "WHERE id=?"));
    q.addBindValue(emp.empNo);
    q.addBindValue(emp.name);
    q.addBindValue(emp.department);
    q.addBindValue(emp.phone);
    q.addBindValue(emp.role);
    q.addBindValue(emp.roleType);
    q.addBindValue(emp.status);
    q.addBindValue(emp.cardNo);
    q.addBindValue(emp.balanceCent);
    q.addBindValue(emp.hasFace ? 1 : 0);
    q.addBindValue(emp.facePath);
    q.addBindValue(emp.hiredate);
    q.addBindValue(Utils::nowDateTime());
    q.addBindValue(emp.id);
    if (!q.exec()) {
        setError(QStringLiteral("更新员工失败: ") + q.lastError().text());
        return false;
    }
    return true;
}

bool Database::deleteEmployee(int id)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM employees WHERE id = ?"));
    q.addBindValue(id);
    if (!q.exec()) {
        setError(QStringLiteral("删除员工失败: ") + q.lastError().text());
        return false;
    }
    q.prepare(QStringLiteral("DELETE FROM face_features WHERE employee_id = ?"));
    q.addBindValue(id);
    q.exec();
    return true;
}

bool Database::setEmployeeFace(int id, bool hasFace, const QString &facePath)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE employees SET has_face=?, face_path=?, updated_at=? WHERE id=?"));
    q.addBindValue(hasFace ? 1 : 0);
    q.addBindValue(facePath);
    q.addBindValue(Utils::nowDateTime());
    q.addBindValue(id);
    return q.exec();
}

bool Database::setEmployeePassword(int id, const QString &pinPlain)
{
    // 管理员重置密码时同时把账号升级为管理员（后台「重置管理员密码」用）
    Employee e;
    if (!employeeById(id, &e))
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE employees SET pin_hash=?, role_type=? WHERE id=?"));
    q.addBindValue(Utils::sha256Hex(pinPlain + e.empNo));
    q.addBindValue(int(UserRole::Admin));
    q.addBindValue(id);
    return q.exec();
}

bool Database::updatePassword(int id, const QString &pinPlain)
{
    // 只改密码，不动角色（注册/找回密码用）
    Employee e;
    if (!employeeById(id, &e))
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE employees SET pin_hash=?, updated_at=? WHERE id=?"));
    q.addBindValue(Utils::sha256Hex(pinPlain + e.empNo));
    q.addBindValue(Utils::nowDateTime());
    q.addBindValue(id);
    return q.exec();
}

bool Database::verifyPassword(int id, const QString &pinPlain) const
{
    Employee e;
    if (!employeeById(id, &e))
        return false;
    if (e.pinHash.isEmpty())
        return false;
    return Utils::sha256Hex(pinPlain + e.empNo) == e.pinHash;
}

bool Database::employeeByPhone(const QString &phone, Employee *out) const
{
    const QString p = phone.trimmed();
    if (p.isEmpty())
        return false;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT %1 FROM employees WHERE phone = ? LIMIT 1")
                  .arg(QString::fromLatin1(kEmployeeColumns)));
    q.addBindValue(p);
    if (!q.exec() || !q.next())
        return false;
    if (out)
        *out = employeeFromQuery(q);
    return true;
}

int Database::countAdmins() const
{
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("SELECT COUNT(*) FROM employees WHERE role_type=0 AND status=0"));
    if (q.next())
        return q.value(0).toInt();
    return 0;
}

int Database::countEmployees(bool activeOnly) const
{
    QSqlQuery q(m_db);
    q.exec(activeOnly ? QStringLiteral("SELECT COUNT(*) FROM employees WHERE status=0")
                      : QStringLiteral("SELECT COUNT(*) FROM employees"));
    if (q.next())
        return q.value(0).toInt();
    return 0;
}

// ============================================================================
//  人脸特征
// ============================================================================

bool Database::faceFeature(int employeeId, std::vector<float> *out) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT feature FROM face_features WHERE employee_id = ?"));
    q.addBindValue(employeeId);
    if (!q.exec() || !q.next())
        return false;
    const std::vector<float> f = Utils::blobToFeature(q.value(0).toByteArray());
    if (f.empty())
        return false;
    if (out)
        *out = f;
    return true;
}

bool Database::saveFaceFeature(int employeeId, const QByteArray &blob)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO face_features(employee_id, feature, dim, updated_at) VALUES(?,?,?,?) "
        "ON CONFLICT(employee_id) DO UPDATE SET feature=excluded.feature, dim=excluded.dim, "
        "updated_at=excluded.updated_at"));
    q.addBindValue(employeeId);
    q.addBindValue(blob);
    q.addBindValue(blob.size() / int(sizeof(float)));
    q.addBindValue(Utils::nowDateTime());
    if (!q.exec()) {
        setError(QStringLiteral("保存人脸特征失败: ") + q.lastError().text());
        return false;
    }
    return true;
}

bool Database::deleteFace(int employeeId)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM face_features WHERE employee_id = ?"));
    q.addBindValue(employeeId);
    return q.exec();
}

QVector<QPair<int, QByteArray>> Database::allFaceFeatures() const{
    QVector<QPair<int, QByteArray>> list;
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("SELECT employee_id, feature FROM face_features"));
    while (q.next())
        list.append(qMakePair(q.value(0).toInt(), q.value(1).toByteArray()));
    return list;
}

// ============================================================================
//  考勤
// ============================================================================

bool Database::insertAttendance(AttendanceRecord *rec)
{
    if (rec->punchTime.isEmpty())
        rec->punchTime = Utils::nowDateTime();
    if (rec->workDate.isEmpty())
        rec->workDate = rec->punchTime.left(10);

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO attendance(employee_id, type, state, punch_time, work_date, minutes_late, "
        "source, similarity, card_no) VALUES(?,?,?,?,?,?,?,?,?)"));
    q.addBindValue(rec->employeeId);
    q.addBindValue(rec->type);
    q.addBindValue(rec->state);
    q.addBindValue(rec->punchTime);
    q.addBindValue(rec->workDate);
    q.addBindValue(rec->minutesLate);
    q.addBindValue(rec->source);
    q.addBindValue(rec->similarity);
    q.addBindValue(rec->cardNo);
    if (!q.exec()) {
        setError(QStringLiteral("写入考勤失败: ") + q.lastError().text());
        return false;
    }
    rec->id = q.lastInsertId().toInt();
    return true;
}

QVector<AttendanceRecord> Database::attendanceRecords(const QString &fromDate,
                                                      const QString &toDate,
                                                      int employeeId,
                                                      const QString &keyword) const
{
    QVector<AttendanceRecord> list;
    QString sql = QStringLiteral(
        "SELECT a.id, a.employee_id, e.emp_no, e.name, e.department, a.type, a.state, a.punch_time, "
        "a.minutes_late, a.source, a.similarity, a.card_no, a.work_date "
        "FROM attendance a JOIN employees e ON e.id = a.employee_id WHERE a.work_date BETWEEN ? AND ?");
    if (employeeId > 0)
        sql += QStringLiteral(" AND a.employee_id = ?");
    if (!keyword.trimmed().isEmpty())
        sql += QStringLiteral(" AND (e.emp_no LIKE ? OR e.name LIKE ? OR e.department LIKE ?)");
    sql += QStringLiteral(" ORDER BY a.punch_time DESC, a.id DESC LIMIT 2000");

    QSqlQuery q(m_db);
    q.prepare(sql);
    q.addBindValue(fromDate);
    q.addBindValue(toDate);
    if (employeeId > 0)
        q.addBindValue(employeeId);
    if (!keyword.trimmed().isEmpty()) {
        const QString kw = QStringLiteral("%") + keyword.trimmed() + QStringLiteral("%");
        q.addBindValue(kw);
        q.addBindValue(kw);
        q.addBindValue(kw);
    }
    if (!q.exec()) {
        setError(q.lastError().text());
        return list;
    }
    while (q.next())
        list.append(attendanceFromQuery(q));
    return list;
}

bool Database::lastPunchToday(int employeeId, int *type, QString *time, int *recordId) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "SELECT id, type, punch_time FROM attendance WHERE employee_id=? AND work_date=? "
        "ORDER BY punch_time DESC, id DESC LIMIT 1"));
    q.addBindValue(employeeId);
    q.addBindValue(today());
    if (!q.exec() || !q.next())
        return false;
    if (recordId)
        *recordId = q.value(0).toInt();
    if (type)
        *type = q.value(1).toInt();
    if (time)
        *time = q.value(2).toString();
    return true;
}

QVector<DailySummary> Database::dailySummary(const QString &date, const QString &keyword) const
{
    QVector<DailySummary> list;
    QString sql = QStringLiteral("SELECT %1 FROM employees WHERE status = 0").arg(QString::fromLatin1(kEmployeeColumns));
    if (!keyword.trimmed().isEmpty())
        sql += QStringLiteral(" AND (emp_no LIKE :kw OR name LIKE :kw OR department LIKE :kw)");
    sql += QStringLiteral(" ORDER BY department ASC, emp_no ASC");

    QSqlQuery eq(m_db);
    eq.prepare(sql);
    if (!keyword.trimmed().isEmpty())
        eq.bindValue(QStringLiteral(":kw"), QStringLiteral("%") + keyword.trimmed() + QStringLiteral("%"));
    if (!eq.exec())
        return list;

    AppConfig cfg = config();
    QTime workStart, workEnd;
    Utils::parseClock(cfg.workStart, &workStart);
    Utils::parseClock(cfg.workEnd, &workEnd);

    while (eq.next()) {
        const Employee e = employeeFromQuery(eq);
        DailySummary d;
        d.employeeId = e.id;
        d.empNo      = e.empNo;
        d.name       = e.name;
        d.department = e.department;
        d.workDate   = date;

        QSqlQuery aq(m_db);
        aq.prepare(QStringLiteral(
            "SELECT type, punch_time, state, minutes_late FROM attendance "
            "WHERE employee_id=? AND work_date=? ORDER BY punch_time ASC"));
        aq.addBindValue(e.id);
        aq.addBindValue(date);
        if (aq.exec()) {
            bool late = false;
            int lateMin = 0;
            QString firstIn, lastOut;
            while (aq.next()) {
                const int type = aq.value(0).toInt();
                const QString pt = aq.value(1).toString();
                if (type == int(PunchType::ClockIn)) {
                    if (firstIn.isEmpty())
                        firstIn = pt;
                    if (aq.value(2).toInt() == int(AttendanceState::Late)) {
                        late = true;
                        lateMin = qMax(lateMin, aq.value(3).toInt());
                    }
                } else {
                    lastOut = pt;
                }
            }
            d.clockIn  = firstIn.isEmpty() ? QString() : firstIn.mid(11, 8);
            d.clockOut = lastOut.isEmpty() ? QString() : lastOut.mid(11, 8);

            if (!firstIn.isEmpty() && !lastOut.isEmpty()) {
                const QDateTime ti = QDateTime::fromString(firstIn, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
                const QDateTime to = QDateTime::fromString(lastOut, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
                if (ti.isValid() && to.isValid()) {
                    const int mins = int(ti.secsTo(to) / 60);
                    d.workHours = QString::number(mins / 60.0, 'f', 1) + QStringLiteral(" 小时");
                }
            }
            if (late) {
                d.state = int(AttendanceState::Late);
                d.minutesLate = lateMin;
            } else {
                d.state = int(AttendanceState::Normal);
            }
            if (!firstIn.isEmpty() && lastOut.isEmpty())
                d.state = int(AttendanceState::EarlyLeave);
        }
        list.append(d);
    }
    return list;
}

// ============================================================================
//  一卡通
// ============================================================================

bool Database::insertTransaction(CardTransaction *tx)
{
    if (tx->txTime.isEmpty())
        tx->txTime = Utils::nowDateTime();
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO card_transactions(employee_id, type, amount_cent, balance_cent, meal_name, "
        "remark, tx_time, operator_id) VALUES(?,?,?,?,?,?,?,?)"));
    q.addBindValue(tx->employeeId);
    q.addBindValue(tx->type);
    q.addBindValue(tx->amountCent);
    q.addBindValue(tx->balanceCent);
    q.addBindValue(tx->mealName);
    q.addBindValue(tx->remark);
    q.addBindValue(tx->txTime);
    q.addBindValue(tx->operatorId);
    if (!q.exec()) {
        setError(QStringLiteral("写入交易失败: ") + q.lastError().text());
        return false;
    }
    tx->id = q.lastInsertId().toInt();
    return true;
}

QVector<CardTransaction> Database::transactions(const QString &fromDate,
                                                const QString &toDate,
                                                int employeeId,
                                                int type,
                                                const QString &keyword) const
{
    QVector<CardTransaction> list;
    QString sql = QStringLiteral(
        "SELECT t.id, t.employee_id, e.emp_no, e.name, t.type, t.amount_cent, t.balance_cent, "
        "t.meal_name, t.remark, t.tx_time, t.operator_id "
        "FROM card_transactions t JOIN employees e ON e.id = t.employee_id "
        "WHERE date(t.tx_time) BETWEEN ? AND ?");
    if (employeeId > 0)
        sql += QStringLiteral(" AND t.employee_id = ?");
    if (type >= 0)
        sql += QStringLiteral(" AND t.type = ?");
    if (!keyword.trimmed().isEmpty())
        sql += QStringLiteral(" AND (e.emp_no LIKE ? OR e.name LIKE ?)");
    sql += QStringLiteral(" ORDER BY t.tx_time DESC, t.id DESC LIMIT 2000");

    QSqlQuery q(m_db);
    q.prepare(sql);
    q.addBindValue(fromDate);
    q.addBindValue(toDate);
    if (employeeId > 0)
        q.addBindValue(employeeId);
    if (type >= 0)
        q.addBindValue(type);
    if (!keyword.trimmed().isEmpty()) {
        const QString kw = QStringLiteral("%") + keyword.trimmed() + QStringLiteral("%");
        q.addBindValue(kw);
        q.addBindValue(kw);
    }
    if (!q.exec()) {
        setError(q.lastError().text());
        return list;
    }
    while (q.next())
        list.append(txFromQuery(q));
    return list;
}

bool Database::updateBalance(int employeeId, int deltaCent, int *newBalanceCent)
{
    if (!m_db.isOpen())
        return false;

    // 注意：调用方可能已经处在一个事务中（例如生成演示数据时）。
    // QSQLITE 不支持嵌套事务，如果这里再 BEGIN 会失败并连带把外层事务回滚掉，
    // 所以只有最外层才开启/提交事务。
    const bool outer = !m_inTransaction;
    if (outer) {
        if (!m_db.transaction()) {
            setError(QStringLiteral("开启事务失败: ") + m_db.lastError().text());
            return false;
        }
        m_inTransaction = true;
    }

    auto fail = [this, outer](const QString &msg) {
        setError(msg);
        if (outer) {
            m_db.rollback();
            m_inTransaction = false;
        }
        return false;
    };

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT balance_cent FROM employees WHERE id = ?"));
    q.addBindValue(employeeId);
    if (!q.exec() || !q.next())
        return fail(QStringLiteral("余额读取失败"));

    const int oldBal = q.value(0).toInt();
    const int newBal = oldBal + deltaCent;
    if (newBal < 0)
        return fail(QStringLiteral("余额不足"));

    QSqlQuery u(m_db);
    u.prepare(QStringLiteral("UPDATE employees SET balance_cent=?, updated_at=? WHERE id=?"));
    u.addBindValue(newBal);
    u.addBindValue(Utils::nowDateTime());
    u.addBindValue(employeeId);
    if (!u.exec())
        return fail(QStringLiteral("余额更新失败: ") + u.lastError().text());

    if (outer) {
        if (!m_db.commit()) {
            m_inTransaction = false;
            return fail(QStringLiteral("事务提交失败"));
        }
        m_inTransaction = false;
    }

    if (newBalanceCent)
        *newBalanceCent = newBal;
    return true;
}

bool Database::hasMealToday(int employeeId, const QString &mealName) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "SELECT COUNT(*) FROM card_transactions WHERE employee_id=? AND type=? AND meal_name=? "
        "AND date(tx_time)=?"));
    q.addBindValue(employeeId);
    q.addBindValue(int(CardTxType::Meal));
    q.addBindValue(mealName);
    q.addBindValue(today());
    if (q.exec() && q.next())
        return q.value(0).toInt() > 0;
    return false;
}

// ============================================================================
//  统计
// ============================================================================

DashboardStats Database::dashboardStats(const QString &date) const
{
    DashboardStats s;
    s.totalEmployees = countEmployees(true);

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT COUNT(DISTINCT employee_id) FROM attendance WHERE work_date=? AND type=0"));
    q.addBindValue(date);
    if (q.exec() && q.next())
        s.clockedIn = q.value(0).toInt();
    s.absentCount = qMax(0, s.totalEmployees - s.clockedIn);

    q.prepare(QStringLiteral(
        "SELECT COUNT(DISTINCT employee_id) FROM attendance WHERE work_date=? AND type=0 AND state=1"));
    q.addBindValue(date);
    if (q.exec() && q.next())
        s.lateCount = q.value(0).toInt();

    q.prepare(QStringLiteral(
        "SELECT COUNT(*), COALESCE(SUM(amount_cent),0) FROM card_transactions "
        "WHERE date(tx_time)=? AND type=1"));
    q.addBindValue(date);
    if (q.exec() && q.next()) {
        s.mealCount  = q.value(0).toInt();
        s.mealAmount = q.value(1).toDouble() / 100.0;
    }

    q.prepare(QStringLiteral(
        "SELECT COALESCE(SUM(amount_cent),0) FROM card_transactions WHERE date(tx_time)=? AND type=0"));
    q.addBindValue(date);
    if (q.exec() && q.next())
        s.topUpAmount = q.value(0).toDouble() / 100.0;

    q.exec(QStringLiteral("SELECT COUNT(*) FROM employees WHERE status=0 AND card_no <> ''"));
    if (q.next())
        s.cardHolders = q.value(0).toInt();

    return s;
}

QVector<QPair<QString, int>> Database::departmentAttendance(const QString &date) const
{
    QVector<QPair<QString, int>> list;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "SELECT e.department, COUNT(DISTINCT a.employee_id) FROM attendance a "
        "JOIN employees e ON e.id=a.employee_id WHERE a.work_date=? AND a.type=0 "
        "GROUP BY e.department ORDER BY COUNT(DISTINCT a.employee_id) DESC"));
    q.addBindValue(date);
    if (q.exec()) {
        while (q.next())
            list.append(qMakePair(q.value(0).toString(), q.value(1).toInt()));
    }
    return list;
}

QVector<QPair<QString, double>> Database::recentMealAmounts(int days) const
{
    QVector<QPair<QString, double>> list;
    for (int i = days - 1; i >= 0; --i) {
        const QDate d = QDate::currentDate().addDays(-i);
        QSqlQuery q(m_db);
        q.prepare(QStringLiteral(
            "SELECT COALESCE(SUM(amount_cent),0) FROM card_transactions WHERE date(tx_time)=? AND type=1"));
        q.addBindValue(d.toString(QStringLiteral("yyyy-MM-dd")));
        double v = 0.0;
        if (q.exec() && q.next())
            v = q.value(0).toDouble() / 100.0;
        list.append(qMakePair(d.toString(QStringLiteral("MM-dd")), v));
    }
    return list;
}

// ============================================================================
//  配置
// ============================================================================

QString Database::setting(const QString &key, const QString &def) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT value FROM settings WHERE key = ?"));
    q.addBindValue(key);
    if (q.exec() && q.next())
        return q.value(0).toString();
    return def;
}

bool Database::setSetting(const QString &key, const QString &value)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO settings(key, value) VALUES(?, ?) "
        "ON CONFLICT(key) DO UPDATE SET value=excluded.value"));
    q.addBindValue(key);
    q.addBindValue(value);
    return q.exec();
}

bool Database::clearSettings()
{
    return exec(QStringLiteral("DELETE FROM settings"));
}

AppConfig Database::config() const
{
    AppConfig c;
    c.workStart      = setting(QStringLiteral("work_start"), c.workStart);
    c.workEnd        = setting(QStringLiteral("work_end"), c.workEnd);
    c.lateGraceMin   = setting(QStringLiteral("late_grace"), QString::number(c.lateGraceMin)).toInt();
    c.minWorkMinutes = setting(QStringLiteral("min_work_minutes"), QString::number(c.minWorkMinutes)).toInt();

    c.breakfastPrice = setting(QStringLiteral("breakfast_price"), QString::number(c.breakfastPrice)).toDouble();
    c.lunchPrice     = setting(QStringLiteral("lunch_price"), QString::number(c.lunchPrice)).toDouble();
    c.dinnerPrice    = setting(QStringLiteral("dinner_price"), QString::number(c.dinnerPrice)).toDouble();
    c.mealLimit      = setting(QStringLiteral("meal_limit"), QString::number(c.mealLimit)).toDouble();
    c.lowBalanceWarn = setting(QStringLiteral("low_balance"), QString::number(c.lowBalanceWarn)).toDouble();

    c.faceThreshold  = setting(QStringLiteral("face_threshold"), QString::number(c.faceThreshold)).toDouble();
    c.faceMinSize    = setting(QStringLiteral("face_min_size"), QString::number(c.faceMinSize)).toInt();
    c.recognizeIntervalMs = setting(QStringLiteral("recognize_interval"),
                                    QString::number(c.recognizeIntervalMs)).toInt();

    c.cameraSource = setting(QStringLiteral("camera_source"), c.cameraSource);
    c.photoPath    = setting(QStringLiteral("photo_path"), c.photoPath);

    c.serialPort   = setting(QStringLiteral("serial_port"));
    c.baudRate     = setting(QStringLiteral("serial_baud"), QString::number(c.baudRate)).toInt();
    c.deviceMode   = setting(QStringLiteral("device_mode"), c.deviceMode);

    c.theme        = setting(QStringLiteral("theme"), c.theme);
    c.companyName  = setting(QStringLiteral("company_name"), c.companyName);
    return c;
}

bool Database::saveConfig(const AppConfig &c)
{
    m_db.transaction();
    bool ok = true;
    ok &= setSetting(QStringLiteral("work_start"), c.workStart);
    ok &= setSetting(QStringLiteral("work_end"), c.workEnd);
    ok &= setSetting(QStringLiteral("late_grace"), QString::number(c.lateGraceMin));
    ok &= setSetting(QStringLiteral("min_work_minutes"), QString::number(c.minWorkMinutes));
    ok &= setSetting(QStringLiteral("breakfast_price"), QString::number(c.breakfastPrice, 'f', 2));
    ok &= setSetting(QStringLiteral("lunch_price"), QString::number(c.lunchPrice, 'f', 2));
    ok &= setSetting(QStringLiteral("dinner_price"), QString::number(c.dinnerPrice, 'f', 2));
    ok &= setSetting(QStringLiteral("meal_limit"), QString::number(c.mealLimit, 'f', 2));
    ok &= setSetting(QStringLiteral("low_balance"), QString::number(c.lowBalanceWarn, 'f', 2));
    ok &= setSetting(QStringLiteral("face_threshold"), QString::number(c.faceThreshold, 'f', 3));
    ok &= setSetting(QStringLiteral("face_min_size"), QString::number(c.faceMinSize));
    ok &= setSetting(QStringLiteral("recognize_interval"), QString::number(c.recognizeIntervalMs));
    ok &= setSetting(QStringLiteral("camera_source"), c.cameraSource);
    ok &= setSetting(QStringLiteral("photo_path"), c.photoPath);
    ok &= setSetting(QStringLiteral("serial_port"), c.serialPort);
    ok &= setSetting(QStringLiteral("serial_baud"), QString::number(c.baudRate));
    ok &= setSetting(QStringLiteral("device_mode"), c.deviceMode);
    ok &= setSetting(QStringLiteral("theme"), c.theme);
    ok &= setSetting(QStringLiteral("company_name"), c.companyName);
    if (ok)
        m_db.commit();
    else
        m_db.rollback();
    return ok;
}
