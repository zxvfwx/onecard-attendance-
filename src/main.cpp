// ============================================================================
//  main.cpp - 程序入口
//
//  启动流程：
//    1. 高 DPI / 字体 / 应用信息
//    2. 打开 SQLite 数据库（首次运行自动建表 + 演示数据）
//    3. 加载 SeetaFace6 人脸引擎（失败自动降级为模拟模式）
//    4. 登录窗口 -> 主窗口
//
//  调试参数（便于自动化测试/演示）：
//    --demo-login        跳过登录，直接以 A0001 管理员身份进入
//    --page=<N>          启动后切到第 N 个页面（0..5）
//    --screenshot=<file> 2.6 秒后截图保存并退出
//    --db=<path>         指定数据库文件
// ============================================================================

#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"
#include "face/faceengine.h"
#include "ui/dialog_register.h"
#include "ui/dialog_resetpwd.h"
#include "ui/icons.h"
#include "ui/logindialog.h"
#include "ui/mainwindow.h"
#include "ui/theme.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>
#include <QFontDatabase>
#include <QCamera>
#include <QCameraImageCapture>
#include <QCameraInfo>
#include <QEventLoop>
#include <QVideoFrame>
#include <QImage>

#include <seeta/FaceDetector.h>
#include <seeta/Common/Struct.h>
#include <QFontInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QStyleFactory>
#include <QTimer>

#include <cstdio>

namespace {

bool fontAvailable(const QString &name)
{
    const QStringList families = QFontDatabase().families();
    for (const QString &f : families) {
        if (f.compare(name, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

/** 选一个适合中文的字体，避免 Linux 上出现方块 */
void applyFont(QApplication &app)
{
    const QStringList prefer = QStringList()
        << QStringLiteral("Microsoft YaHei UI")
        << QStringLiteral("Microsoft YaHei")
        << QStringLiteral("PingFang SC")
        << QStringLiteral("Noto Sans CJK SC")
        << QStringLiteral("WenQuanYi Micro Hei")
        << QStringLiteral("SimHei");

    QFont f = app.font();
    for (const QString &name : prefer) {
        if (fontAvailable(name)) {
            f.setFamily(name);
            break;
        }
    }
    f.setPointSize(10);
    app.setFont(f);
}

// ============================================================================
//  业务自检：注册 / 改密 / 角色 三条主链路
//  用 --self-test 运行，全部通过返回 0。
// ============================================================================
namespace {

//! 从默认摄像头抓一帧；成功返回 true
//! 相机启动较慢，所以每 400ms 试一次，最多试 maxTries 次
static bool grabCameraFrame(QImage *out, int maxTries = 25, QString *err = nullptr)
{
    const QCameraInfo ci = QCameraInfo::defaultCamera();
    if (ci.isNull()) {
        if (err) *err = QStringLiteral("没有检测到摄像头");
        return false;
    }

    QCamera cam(ci);
    QCameraImageCapture cap(&cam);
    cap.setCaptureDestination(QCameraImageCapture::CaptureToBuffer);
    cap.setBufferFormat(QVideoFrame::Format_Jpeg);

    QEventLoop loop;
    bool got = false;
    int  tries = 0;

    QObject::connect(&cap, &QCameraImageCapture::imageCaptured,
                     [&](int, const QImage &img) {
                         if (!img.isNull()) {
                             *out = img;
                             got = true;
                         }
                         loop.quit();
                     });
    QObject::connect(&cap, static_cast<void (QCameraImageCapture::*)(int, QCameraImageCapture::Error, const QString &)>(&QCameraImageCapture::error),
                     [&](int, QCameraImageCapture::Error, const QString &msg) {
                         if (err) *err = msg;
                     });

    cam.setCaptureMode(QCamera::CaptureStillImage);
    cam.start();

    QTimer tryTimer;
    tryTimer.setInterval(400);
    QObject::connect(&tryTimer, &QTimer::timeout, [&]() {
        if (got || ++tries > maxTries) { loop.quit(); return; }
        cap.capture();
    });
    tryTimer.start();

    QTimer hardStop;
    hardStop.setSingleShot(true);
    hardStop.setInterval(maxTries * 400 + 3000);
    QObject::connect(&hardStop, &QTimer::timeout, [&]() { loop.quit(); });
    hardStop.start();

    loop.exec();
    cam.stop();
    if (!got && err && err->isEmpty())
        *err = QStringLiteral("摄像头没有返回画面（可能被占用）");
    return got;
}

} // namespace

int runSelfTest()
{
    int fails = 0;
    auto check = [&fails](bool ok, const char *what) {
        std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok)
            ++fails;
    };
    auto &db = Database::instance();

    std::printf("\n---- 自检开始 ----\n");

    const QString acct = QStringLiteral("T9001");
    const QString phone = QStringLiteral("13900009001");
    const QString pwd1 = QStringLiteral("test1234");
    const QString pwd2 = QStringLiteral("new5678");

    // 清掉上次可能残留的测试账号
    Employee old;
    if (db.employeeByNo(acct, &old))
        db.deleteEmployee(old.id);

    // ---- 1. 注册普通用户 ----
    Employee e;
    e.empNo = acct;
    e.name = QStringLiteral("自检用户");
    e.phone = phone;
    e.department = QStringLiteral("测试部");
    e.roleType = int(UserRole::Staff);
    e.status = int(EmployeeStatus::Active);
    e.hiredate = Utils::todayDate();
    check(db.insertEmployee(&e), "注册普通用户写入数据库");
    check(db.updatePassword(e.id, pwd1), "写入密码");

    Employee got;
    check(db.employeeByNo(acct, &got), "按账户查回员工");
    check(got.roleType == int(UserRole::Staff), "角色确认为普通用户");
    check(!got.isAdmin(), "isAdmin() 为假");

    // ---- 2. 密码校验 ----
    check(db.verifyPassword(e.id, pwd1), "正确密码校验通过");
    check(!db.verifyPassword(e.id, QStringLiteral("wrong")), "错误密码被拒绝");

    // ---- 3. 重置密码（不改角色）----
    check(db.updatePassword(e.id, pwd2), "重置密码");
    check(db.verifyPassword(e.id, pwd2), "新密码可用");
    check(!db.verifyPassword(e.id, pwd1), "旧密码失效");
    Employee after;
    db.employeeById(e.id, &after);
    check(after.roleType == int(UserRole::Staff), "重置密码后角色未被篡改为管理员");

    // ---- 4. 手机号找回 ----
    Employee byPhone;
    check(db.employeeByPhone(phone, &byPhone), "按手机号找回账户");
    check(byPhone.id == e.id, "手机号指向同一账户");

    // ---- 5. 管理员升级路径（setEmployeePassword 会提升为管理员）----
    check(db.setEmployeePassword(e.id, pwd1), "管理员重置密码");
    Employee promoted;
    db.employeeById(e.id, &promoted);
    check(promoted.isAdmin(), "setEmployeePassword 正确升级为管理员");

    // ---- 6. 管理员计数 ----
    check(db.countAdmins() >= 1, "管理员数量统计正常");

    // ---- 7. 卡号唯一性 ----
    const QString testCard = QStringLiteral("C0FFEE01");
    Employee c;
    c.empNo = QStringLiteral("T9002");
    c.name = QStringLiteral("自检卡用户");
    c.cardNo = testCard;
    c.phone = QStringLiteral("13900009002");
    c.status = int(EmployeeStatus::Active);
    c.hiredate = Utils::todayDate();
    check(db.insertEmployee(&c), "注册持卡用户");
    Employee byCard;
    check(db.employeeByCard(testCard, &byCard), "按卡号查到该用户");
    check(byCard.id == c.id, "卡号绑定正确");

    // ---- 8. 清理 ----
    db.deleteEmployee(e.id);
    db.deleteEmployee(c.id);
    Employee gone;
    check(!db.employeeByNo(acct, &gone), "测试账号已清理");

    std::printf("---- 自检结束：%s（失败 %d 项）----\n\n",
                fails == 0 ? "全部通过" : "存在失败", fails);
    std::fflush(stdout);
    return fails;
}

void printBanner(const AppConfig &cfg, bool faceOk, const QString &faceNote){
    std::printf("============================================================\n");
    std::printf("  智慧考勤 · 食堂一卡通系统   (Qt %s)\n", QT_VERSION_STR);
    std::printf("------------------------------------------------------------\n");
    std::printf("  公司     : %s\n", cfg.companyName.toLocal8Bit().constData());
    std::printf("  数据库   : %s\n", Database::instance().databasePath().toLocal8Bit().constData());
    std::printf("  人脸引擎 : %s  %s\n", faceOk ? "OK" : "DEGRADED",
                faceNote.toLocal8Bit().constData());
    std::printf("  上下班   : %s / %s  (迟到宽限 %d 分钟)\n",
                cfg.workStart.toLocal8Bit().constData(),
                cfg.workEnd.toLocal8Bit().constData(), cfg.lateGraceMin);
    std::printf("  默认管理员: A0001 / admin123\n");
    std::printf("============================================================\n");
    std::fflush(stdout);
}

} // namespace

int main(int argc, char *argv[])
{
#if QT_VERSION >= QT_VERSION_CHECK(5, 6, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling, true);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps, true);
#endif

    QApplication app(argc, argv);
    // 使用 Fusion 样式：跨平台外观一致，且下拉框/微调框的箭头绘制正常
    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        QApplication::setStyle(fusion);
    QApplication::setApplicationName(QStringLiteral("AttendanceCardSystem"));
    QApplication::setApplicationDisplayName(QStringLiteral("智慧考勤·食堂一卡通系统"));
    QApplication::setOrganizationName(QStringLiteral("DemoCorp"));
    QApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QApplication::setWindowIcon(Icons::appIcon());

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("智慧考勤·食堂一卡通系统"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption demoOpt(QStringLiteral("demo-login"),
                               QStringLiteral("跳过登录直接进入管理员界面"));
    QCommandLineOption pageOpt(QStringLiteral("page"), QStringLiteral("启动页面索引 0-5"),
                               QStringLiteral("n"), QStringLiteral("0"));
    QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("截图并退出"),
                               QStringLiteral("file"));
    QCommandLineOption dbOpt(QStringLiteral("db"), QStringLiteral("指定数据库文件"),
                             QStringLiteral("path"));
    QCommandLineOption shotDialogOpt(
        QStringLiteral("shot-dialog"),
        QStringLiteral("单独截图某个对话框：login / register / reset"), QStringLiteral("name"));
    QCommandLineOption loginAsOpt(
        QStringLiteral("login-as"),
        QStringLiteral("直接用指定工号登录（验证角色权限用）"), QStringLiteral("empNo"));
    QCommandLineOption selfTestOpt(
        QStringLiteral("self-test"),
        QStringLiteral("运行业务自检（注册/改密/角色）后退出"));
    QCommandLineOption enrollCamOpt(
        QStringLiteral("enroll-camera"),
        QStringLiteral("用摄像头现场采集人脸并录入指定工号（最贴近真实使用）"),
        QStringLiteral("empNo"));
    QCommandLineOption captureTestOpt(
        QStringLiteral("capture-test"),
        QStringLiteral("从摄像头抓一帧保存，并与已录入人脸比对，打印相似度"),
        QStringLiteral("file"));
    QCommandLineOption recognizeOpt(
        QStringLiteral("recognize-photo"),
        QStringLiteral("用一张照片做识别测试，打印匹配到的员工"),
        QStringLiteral("path"));
    QCommandLineOption enrollPhotoOpt(
        QStringLiteral("enroll-photo"),
        QStringLiteral("用一张照片给员工录入人脸，格式 工号=图片路径"),
        QStringLiteral("empNo=path"));
    parser.addOption(demoOpt);
    parser.addOption(loginAsOpt);
    parser.addOption(selfTestOpt);
    parser.addOption(pageOpt);
    parser.addOption(shotOpt);
    parser.addOption(dbOpt);
    parser.addOption(shotDialogOpt);
    parser.addOption(enrollPhotoOpt);
    parser.addOption(recognizeOpt);
    parser.addOption(captureTestOpt);
    parser.addOption(enrollCamOpt);
    parser.process(app);

    // ---- 0. 单实例保护 ----
    // 为什么要做：摄像头和串口都是独占资源。如果同时开两个实例，
    // 后启动的那个会拿不到相机、拿不到串口，然后"静默降级"成照片模式 /
    // 模拟读卡器，界面上看起来就像功能坏了，很难排查。
    // 这里改成明确提示"已经有一个在运行"。
    // 注意：带调试参数的调用（截图/自检/录人脸/识别测试）不参与单实例限制，
    //       否则自动化测试会被卡住。
    static QLockFile *g_singleLock = nullptr;
    {
        const bool isAutomation = parser.isSet(shotOpt) || parser.isSet(selfTestOpt)
                                  || parser.isSet(enrollPhotoOpt) || parser.isSet(recognizeOpt)
                                  || !parser.value(shotDialogOpt).isEmpty();
        if (!isAutomation) {
            g_singleLock = new QLockFile(
                QDir(QDir::tempPath()).filePath(QStringLiteral("AttendanceCardSystem.lock")));
            g_singleLock->setStaleLockTime(0);   // 进程崩溃后锁能自动失效
            if (!g_singleLock->tryLock(150)) {
                QMessageBox box;
                box.setWindowTitle(QStringLiteral("程序已在运行"));
                box.setIcon(QMessageBox::Information);
                box.setText(QStringLiteral("智慧考勤系统已经有一个窗口在运行了。"));
                box.setInformativeText(QStringLiteral(
                    "摄像头和读卡器同一时间只能被一个程序使用，\n"
                    "同时开两个窗口会导致后启动的那个找不到相机和串口。\n\n"
                    "请切换到已打开的窗口，或先把它关闭再启动新的。"));
                box.setStandardButtons(QMessageBox::Ok);
                box.exec();
                return 0;
            }
        }
    }

    // ---- 1. 数据库 ----
    if (!Database::instance().open(parser.value(dbOpt))) {
        qCritical() << "数据库初始化失败:" << Database::instance().lastError();
        return 1;
    }

    // ---- 2. 主题与字体 ----
    const AppConfig cfg = Database::instance().config();
    Theme::setModeFromName(cfg.theme);
    applyFont(app);
    app.setStyleSheet(Theme::styleSheet());

    // ---- 3. 人脸引擎 ----
    const QString faceErr = AppContext::instance().initFaceEngine();
    const bool faceOk = AppContext::instance().faceEngineReady();
    FaceEngine *eng = AppContext::instance().faceEngine();
    QString faceNote;
    if (eng) {
        if (eng->isMockMode())
            faceNote = QStringLiteral("[模拟模式] ") + faceErr;
        else if (!eng->isReady())
            faceNote = QStringLiteral("[失败] ") + faceErr;
        else
            faceNote = QStringLiteral("%1 维特征  model=%2")
                           .arg(eng->featureSize())
                           .arg(eng->modelDir());
    }
    printBanner(cfg, faceOk, faceNote);

    // ---- 3.5 业务自检（注册 / 改密 / 角色）----
    if (parser.isSet(selfTestOpt)) {
        const int fails = runSelfTest();
        Database::instance().close();
        return fails == 0 ? 0 : 2;
    }

    // ---- 3.53 用摄像头现场录入人脸 ----
    //  比上传证件照靠谱得多：证照和真人（发型/光线/角度）差异大时相似度会很低。
    if (parser.isSet(enrollCamOpt)) {
        const QString empNo = parser.value(enrollCamOpt).trimmed().toUpper();
        Employee emp;
        if (!Database::instance().employeeByNo(empNo, &emp)) {
            std::printf("找不到工号 %s\n", empNo.toLocal8Bit().constData());
            Database::instance().close();
            return 1;
        }
        FaceEngine *eng = AppContext::instance().faceEngine();
        if (!eng || !eng->isReady() || eng->isMockMode()) {
            std::printf("人脸引擎未就绪\n");
            Database::instance().close();
            return 1;
        }

        std::printf("开始采集，请在 %d 秒内正对摄像头、把整张脸放进画面...\n", 20);
        std::fflush(stdout);

        QImage bestImg;
        QRect  bestRect;
        std::vector<float> bestFeat;
        float  bestScore = 0.f;

        for (int round = 0; round < 5; ++round) {
            QImage frame;
            QString err;
            if (!grabCameraFrame(&frame, 12, &err)) {
                std::printf("  第 %d 次抓帧失败: %s\n", round + 1, err.toLocal8Bit().constData());
                continue;
            }
            const FaceExtract ex = eng->extract(frame);
            if (!ex.detected || !ex.hasFeature()) {
                std::printf("  第 %d 次：画面里没检测到人脸\n", round + 1);
                std::fflush(stdout);
                continue;
            }
            const int area = ex.rect.width() * ex.rect.height();
            std::printf("  第 %d 次：检测到人脸 %dx%d（面积 %d）\n",
                        round + 1, ex.rect.width(), ex.rect.height(), area);
            std::fflush(stdout);
            if (area > bestRect.width() * bestRect.height()) {
                bestImg = frame;
                bestRect = ex.rect;
                bestFeat = ex.feature;
                bestScore = ex.detectScore;
            }
            if (area > 120 * 120)
                break;      // 脸够大了，不用再抓
        }

        if (bestFeat.empty()) {
            std::printf(">> 没有采集到可用人脸，录入取消\n");
            Database::instance().close();
            return 2;
        }

        bestImg.save(QStringLiteral("enrolled_face.png"), "PNG");
        const QByteArray blob = Utils::featureToBlob(bestFeat);
        if (!Database::instance().saveFaceFeature(emp.id, blob) ||
            !Database::instance().setEmployeeFace(
                emp.id, true, QDir::current().filePath(QStringLiteral("enrolled_face.png")))) {
            std::printf(">> 写入数据库失败\n");
            Database::instance().close();
            return 1;
        }
        std::printf("已用摄像头画面为 %s（%s）录入人脸\n",
                    emp.name.toLocal8Bit().constData(), emp.empNo.toLocal8Bit().constData());
        std::printf("  人脸框 : %d,%d %dx%d (置信度 %.3f)\n",
                    bestRect.x(), bestRect.y(), bestRect.width(), bestRect.height(),
                    double(bestScore));
        std::printf("  特征   : %d 维, %d 字节\n", int(bestFeat.size()), blob.size());
        std::printf("  采样图 : enrolled_face.png\n");
        std::fflush(stdout);
        Database::instance().close();
        return 0;
    }

    // ---- 3.54 摄像头采集测试：抓一帧 + 实时比对 ----
    //  用途：判断"摄像头能出画面但认不出人"到底是没检测到脸、
    //        还是相似度不够（照片与真人差异太大）。
    if (parser.isSet(captureTestOpt)) {
        const QString outPath = parser.value(captureTestOpt);
        const QCameraInfo ci = QCameraInfo::defaultCamera();
        if (ci.isNull()) {
            std::printf("没有检测到摄像头\n");
            Database::instance().close();
            return 1;
        }
        std::printf("摄像头: %s\n", ci.description().toLocal8Bit().constData());

        QCamera cam(ci);
        QCameraImageCapture cap(&cam);
        cap.setCaptureDestination(QCameraImageCapture::CaptureToBuffer);
        cap.setBufferFormat(QVideoFrame::Format_Jpeg);

        QEventLoop loop;
        QImage   frame;
        bool     got = false;
        int      tries = 0;

        QObject::connect(&cap, &QCameraImageCapture::imageCaptured,
                         [&](int, const QImage &img) {
                             if (img.isNull()) { loop.quit(); return; }
                             frame = img;
                             got = true;
                             loop.quit();
                         });
        QObject::connect(&cap, static_cast<void (QCameraImageCapture::*)(int, QCameraImageCapture::Error, const QString &)>(&QCameraImageCapture::error),
                         [&](int, QCameraImageCapture::Error, const QString &msg) {
                             std::printf("  采集错误: %s\n", msg.toLocal8Bit().constData());
                         });

        cam.setCaptureMode(QCamera::CaptureStillImage);
        cam.start();

        // 每 400ms 试图抓一帧，最多试 20 次（相机启动慢，前几次会失败）
        QTimer captureTimer;
        captureTimer.setInterval(400);
        QObject::connect(&captureTimer, &QTimer::timeout, [&]() {
            if (got || ++tries > 20) { loop.quit(); return; }
            cap.capture();
        });
        captureTimer.start();

        QTimer hardStop;
        hardStop.setSingleShot(true);
        hardStop.setInterval(15000);
        QObject::connect(&hardStop, &QTimer::timeout, [&]() { loop.quit(); });
        hardStop.start();

        loop.exec();
        cam.stop();

        if (!got) {
            std::printf("15 秒内没抓到画面（相机被占用或驱动异常）\n");
            Database::instance().close();
            return 1;
        }
        frame.save(outPath, "PNG");
        std::printf("已保存画面: %s (%dx%d)\n",
                    outPath.toLocal8Bit().constData(), frame.width(), frame.height());

        FaceEngine *eng = AppContext::instance().faceEngine();
        if (!eng || !eng->isReady() || eng->isMockMode()) {
            std::printf("人脸引擎未就绪\n");
            Database::instance().close();
            return 1;
        }
        const FaceExtract ex = eng->extract(frame);
        if (!ex.detected || !ex.hasFeature()) {
            std::printf(">> 引擎 extract 未检测到人脸：%s\n", ex.error.toLocal8Bit().constData());

            // ---- 对照实验：用全新检测器 + 更小的最小人脸尺寸再试一次 ----
            const AppConfig ccc = Database::instance().config();
            std::printf("   引擎配置 faceMinSize=%d  threshold=%.2f\n",
                        ccc.faceMinSize, double(ccc.faceThreshold));
            const QImage rgb = frame.convertToFormat(QImage::Format_RGB888);
            const int w = rgb.width(), h = rgb.height();
            std::vector<unsigned char> bgr(size_t(w) * h * 3);
            for (int y = 0; y < h; ++y) {
                const uchar *s = rgb.constScanLine(y);
                unsigned char *d2 = bgr.data() + size_t(y) * w * 3;
                for (int x = 0; x < w; ++x) {
                    d2[x * 3 + 0] = s[x * 3 + 2];
                    d2[x * 3 + 1] = s[x * 3 + 1];
                    d2[x * 3 + 2] = s[x * 3 + 0];
                }
            }
            SeetaImageData si;
            si.width = w; si.height = h; si.channels = 3; si.data = bgr.data();
            const QString md = FaceEngine::resolvedModelDir();
            const std::string detPath =
                QDir::toNativeSeparators(QDir(md).filePath("face_detector.csta"))
                    .toLocal8Bit().toStdString();
            try {
                seeta::FaceDetector fresh(seeta::ModelSetting(detPath, seeta::ModelSetting::CPU, 0));
                for (double ms : { 40.0, 80.0, 20.0 }) {
                    fresh.set(seeta::FaceDetector::PROPERTY_MIN_FACE_SIZE, ms);
                    const SeetaFaceInfoArray fa = fresh.detect(si);
                    std::printf("   全新检测器(最小脸 %.0fpx): %d 张\n", ms, fa.size);
                    if (fa.size > 0) {
                        std::printf("      rect=(%d,%d %dx%d) score=%.3f\n",
                                    fa.data[0].pos.x, fa.data[0].pos.y,
                                    fa.data[0].pos.width, fa.data[0].pos.height,
                                    fa.data[0].score);
                    }
                }
            } catch (const std::exception &e) {
                std::printf("   对照检测异常: %s\n", e.what());
            }
            std::printf("   （若对照能检出而引擎不能，说明引擎内部状态有问题）\n");
            Database::instance().close();
            return 2;
        }
        std::printf("检测到人脸: %d,%d %dx%d (置信度 %.3f)，共 %d 张\n",
                    ex.rect.x(), ex.rect.y(), ex.rect.width(), ex.rect.height(),
                    double(ex.detectScore), ex.faceCount);

        // 关键对比：工作线程会先把画面缩到 640 宽再识别，
        // 这里也跑一遍，确认缩放本身会不会让检测失效。
        {
            QImage small = frame;
            if (small.width() > 640)
                small = small.scaledToWidth(640, Qt::FastTransformation);
            const FaceExtract ex2 = eng->extract(small);
            std::printf("缩放到 %dx%d 后检测: %s",
                        small.width(), small.height(),
                        ex2.detected ? "检测到人脸" : "未检测到");
            if (ex2.detected)
                std::printf(" (%dx%d)", ex2.rect.width(), ex2.rect.height());
            std::printf("\n");
        }

        Employee best;
        float score = 0.f;
        if (!AppContext::instance().findBestMatch(ex.feature, &best, &score)) {
            std::printf(">> 库里没有任何已录入的人脸\n");
            Database::instance().close();
            return 2;
        }
        const AppConfig c2 = Database::instance().config();
        std::printf("最相似: %s（%s）相似度 %.4f\n",
                    best.name.toLocal8Bit().constData(),
                    best.empNo.toLocal8Bit().constData(), double(score));
        std::printf("判定阈值 %.2f -> %s\n", double(c2.faceThreshold),
                    score >= c2.faceThreshold ? "同一人 ✅ 可以打卡" : "不够相似 ❌ 认不出来");
        std::fflush(stdout);
        Database::instance().close();
        return score >= c2.faceThreshold ? 0 : 3;
    }

    // ---- 3.55 照片识别测试（验证比对链路，不写考勤）----
    if (parser.isSet(recognizeOpt)) {
        const QString imgPath = parser.value(recognizeOpt).trimmed();
        QImage img(imgPath);
        if (img.isNull()) {
            std::printf("图片读取失败: %s\n", imgPath.toLocal8Bit().constData());
            Database::instance().close();
            return 1;
        }

        FaceEngine *eng = AppContext::instance().faceEngine();
        if (!eng || !eng->isReady() || eng->isMockMode()) {
            std::printf("人脸引擎未就绪\n");
            Database::instance().close();
            return 1;
        }

        const FaceExtract ex = eng->extract(img);
        if (!ex.detected || !ex.hasFeature()) {
            std::printf("引擎 extract 未检测到人脸：%s\n", ex.error.toLocal8Bit().constData());

            // 对照：用全新检测器再试，判断是"图像问题"还是"引擎实例问题"
            const QImage rgb = img.convertToFormat(QImage::Format_RGB888);
            const int w = rgb.width(), h = rgb.height();
            std::vector<unsigned char> bgr(size_t(w) * h * 3);
            for (int y = 0; y < h; ++y) {
                const uchar *s = rgb.constScanLine(y);
                unsigned char *d2 = bgr.data() + size_t(y) * w * 3;
                for (int x = 0; x < w; ++x) {
                    d2[x * 3 + 0] = s[x * 3 + 2];
                    d2[x * 3 + 1] = s[x * 3 + 1];
                    d2[x * 3 + 2] = s[x * 3 + 0];
                }
            }
            SeetaImageData si;
            si.width = w; si.height = h; si.channels = 3; si.data = bgr.data();
            std::printf("   图像 %dx%d\n", w, h);
            try {
                const QString md = FaceEngine::resolvedModelDir();
                const std::string dp = QDir::toNativeSeparators(
                        QDir(md).filePath(QStringLiteral("face_detector.csta")))
                        .toLocal8Bit().toStdString();
                seeta::FaceDetector fresh(seeta::ModelSetting(dp, seeta::ModelSetting::CPU, 0));
                for (double ms : { 40.0, 80.0 }) {
                    fresh.set(seeta::FaceDetector::PROPERTY_MIN_FACE_SIZE, ms);
                    const SeetaFaceInfoArray fa = fresh.detect(si);
                    std::printf("   全新检测器(最小脸 %.0f): %d 张\n", ms, fa.size);
                }
            } catch (const std::exception &e) {
                std::printf("   对照异常: %s\n", e.what());
            }
            Database::instance().close();
            return 1;
        }

        Employee best;
        float score = 0.f;
        const bool matched = AppContext::instance().findBestMatch(ex.feature, &best, &score);
        std::printf("照片: %s\n", imgPath.toLocal8Bit().constData());
        std::printf("人脸框: %d,%d %dx%d (置信度 %.3f)\n",
                    ex.rect.x(), ex.rect.y(), ex.rect.width(), ex.rect.height(),
                    double(ex.detectScore));
        std::printf("特征: %d 维\n", int(ex.feature.size()));

        if (!matched) {
            std::printf(">> 库里没有任何已录入的人脸\n");
            Database::instance().close();
            return 2;
        }
        std::printf("最相似: %s（%s）相似度 %.4f\n",
                    best.name.toLocal8Bit().constData(),
                    best.empNo.toLocal8Bit().constData(), double(score));
        const bool same = eng->isSamePerson(score);
        std::printf("阈值 %.2f -> %s\n", double(cfg.faceThreshold),
                    same ? "判定为同一人 ✅" : "低于阈值，判定为陌生人 ❌");
        std::fflush(stdout);
        Database::instance().close();
        return same ? 0 : 3;
    }

    // ---- 3.6 用照片录入人脸（无需摄像头）----
    //   用法：AttendanceCardSystem.exe --enroll-photo=A0011=D:\path\face.jpg
    //   用途：摄像头不可用时也能把人脸录进系统；也方便批量导入。
    if (parser.isSet(enrollPhotoOpt)) {
        const QString spec = parser.value(enrollPhotoOpt);
        const int eq = spec.indexOf(QLatin1Char('='));
        if (eq <= 0 || eq >= spec.size() - 1) {
            std::printf("格式错误，应为 工号=图片路径\n");
            Database::instance().close();
            return 1;
        }
        const QString empNo = spec.left(eq).trimmed().toUpper();
        const QString imgPath = spec.mid(eq + 1).trimmed();

        Employee emp;
        if (!Database::instance().employeeByNo(empNo, &emp)) {
            std::printf("找不到工号 %s\n", empNo.toLocal8Bit().constData());
            Database::instance().close();
            return 1;
        }

        QImage img(imgPath);
        if (img.isNull()) {
            std::printf("图片读取失败: %s\n", imgPath.toLocal8Bit().constData());
            Database::instance().close();
            return 1;
        }

        FaceEngine *eng = AppContext::instance().faceEngine();
        if (!eng || !eng->isReady() || eng->isMockMode()) {
            std::printf("人脸引擎未就绪，无法录入（model=%s）\n",
                        eng ? eng->modelDir().toLocal8Bit().constData() : "(null)");
            Database::instance().close();
            return 1;
        }

        const FaceExtract ex = eng->extract(img);
        if (!ex.detected || !ex.hasFeature()) {
            std::printf("照片里没检测到可用人脸：%s\n", ex.error.toLocal8Bit().constData());
            Database::instance().close();
            return 1;
        }

        const QByteArray blob = Utils::featureToBlob(ex.feature);
        if (!Database::instance().saveFaceFeature(emp.id, blob) ||
            !Database::instance().setEmployeeFace(emp.id, true, imgPath)) {
            std::printf("写入数据库失败\n");
            Database::instance().close();
            return 1;
        }

        std::printf("已为 %s（%s）录入人脸\n", emp.name.toLocal8Bit().constData(),
                    emp.empNo.toLocal8Bit().constData());
        std::printf("  照片   : %s\n", imgPath.toLocal8Bit().constData());
        std::printf("  人脸框 : %d,%d %dx%d (置信度 %.3f)\n",
                    ex.rect.x(), ex.rect.y(), ex.rect.width(), ex.rect.height(),
                    double(ex.detectScore));
        std::printf("  特征   : %d 维, %d 字节\n", int(ex.feature.size()), blob.size());
        std::fflush(stdout);

        Database::instance().close();
        return 0;
    }

    // ---- 4. 登录 ----
    // 截图调试模式：把某一个对话框单独显示出来截图后退出
    const QString shotDialog = parser.value(QStringLiteral("shot-dialog"));
    if (!shotDialog.isEmpty()) {
        const QString path = parser.value(shotOpt);
        QDialog *dlg = nullptr;
        if (shotDialog == QStringLiteral("login"))
            dlg = new LoginDialog;
        else if (shotDialog == QStringLiteral("register"))
            dlg = new DialogRegister;
        else if (shotDialog == QStringLiteral("reset"))
            dlg = new DialogResetPwd;
        if (!dlg) {
            std::printf("未知的对话框：%s\n", shotDialog.toLocal8Bit().constData());
            return 1;
        }
        dlg->show();
        QTimer::singleShot(1200, dlg, [dlg, path]() {
            const bool ok = dlg->grab().save(path);
            std::printf("对话框截图%s: %s\n", ok ? "已保存" : "失败",
                        path.toLocal8Bit().constData());
            std::fflush(stdout);
            QCoreApplication::quit();
        });
        return app.exec();
    }

    if (parser.isSet(loginAsOpt)) {
        Employee who;
        const QString no = parser.value(loginAsOpt).trimmed().toUpper();
        if (!Database::instance().employeeByNo(no, &who)) {
            std::printf("找不到账户：%s\n", no.toLocal8Bit().constData());
            return 1;
        }
        AppContext::instance().setCurrentUser(who);
        std::printf("以 %s（%s）身份进入\n", who.empNo.toLocal8Bit().constData(),
                    who.isAdmin() ? "管理员" : "普通用户");
    } else if (parser.isSet(demoOpt)) {
        Employee admin;
        if (Database::instance().employeeByNo(QStringLiteral("A0001"), &admin))
            AppContext::instance().setCurrentUser(admin);
    } else {
        LoginDialog login;
        if (login.exec() != QDialog::Accepted) {
            std::printf("已取消登录，退出。\n");
            std::fflush(stdout);
            return 0;
        }
        AppContext::instance().setCurrentUser(login.loggedInUser());
        std::printf("登录成功：%s（%s）\n",
                    login.loggedInUser().name.toLocal8Bit().constData(),
                    login.loggedInUser().isAdmin() ? "管理员" : "员工");
        std::fflush(stdout);
    }

    // ---- 5. 主窗口 ----
    MainWindow *win = new MainWindow;
    win->setAttribute(Qt::WA_DeleteOnClose);
    win->resize(1360, 860);

    if (QScreen *scr = QGuiApplication::primaryScreen()) {
        const QRect avail = scr->availableGeometry();
        if (avail.width() < 1400 || avail.height() < 900)
            win->showMaximized();
        else {
            win->move(avail.center() - QPoint(win->width() / 2, win->height() / 2));
            win->show();
        }
    } else {
        win->show();
    }

    const int page = parser.value(pageOpt).toInt();
    if (page > 0)
        QTimer::singleShot(600, win, [win, page]() { win->navigateTo(page); });

    if (parser.isSet(shotOpt)) {
        const QString path = parser.value(shotOpt);
        QTimer::singleShot(2800, win, [win, path]() {
            const QPixmap pm = win->grab();
            const bool ok = pm.save(path);
            std::printf("截图%s: %s\n", ok ? "已保存" : "失败", path.toLocal8Bit().constData());
            std::fflush(stdout);
            QCoreApplication::quit();
        });
    }

    const int code = app.exec();
    Database::instance().close();
    return code;
}
