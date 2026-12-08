#include "cameraworker.h"
#include "faceengine.h"
#include "core/database.h"
#include "core/utils.h"

#include <QCameraInfo>
#include <QHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QPainter>
#include <QLinearGradient>
#include <QRandomGenerator>
#include <QTimer>

#include <cmath>
#include <cstdio>

namespace {
// 滑动窗口确认：最近 kWindow 次分析中，同一个人命中 >= kConfirmHits 次即确认。
// 比"连续 N 帧"宽容得多 —— 相似度在阈值附近抖动时不会前功尽弃。
const int    kWindow        = 6;      // 观察窗口大小（次）
const int    kConfirmHits   = 2;      // 窗口内命中多少次就确认
// 确认后要冷却一段时间，否则人还站在镜头前就会被连续判成
// "签到 + 签退"（实测 4 秒时会连着打两条）。10 秒足够人走开。
const qint64 kCooldownMs    = 10000;  // 确认后的冷却时间
// 识别前的最宽像素。
// 曾经设成 640，结果把画面从 1280x720 缩到 640x360 之后，
// 原本能检出的人脸（316x225）直接检不出来了 —— 这是"画面正常却
// 永远认不出人"的真正原因。检测器需要足够的像素才能框住脸，
// 所以这里只对超大画幅做限制，1280 宽以内一律保持原样。
const int    kRecogMaxWidth = 1280;
const int    kSimIntervalMs = 40;     // 模拟画面帧间隔（25fps）

bool gVerbose = qEnvironmentVariableIsSet("ATTENDANCE_VERBOSE");
}

#define WORKER_LOG(...) do { if (gVerbose) { std::printf(__VA_ARGS__); std::fflush(stdout); } } while (0)

// ============================================================================
//  构造 / 析构
// ============================================================================

CameraWorker::CameraWorker(QObject *parent)
    : QThread(parent)
    , m_stopRequested(false)
{
    // 队列连接要用到这些类型，必须先注册，否则 invokeMethod 会被静默丢弃
    qRegisterMetaType<FaceFeatureList>("FaceFeatureList");
    qRegisterMetaType<EmployeeList>("EmployeeList");
    qRegisterMetaType<RecognitionResult>("RecognitionResult");

    m_cfg = AppConfig();
}

CameraWorker::~CameraWorker()
{
    stopWorker();
}

void CameraWorker::setEngine(FaceEngine *engine)
{
    m_engine = engine;
    m_galleryLoaded = false;
}

void CameraWorker::setConfig(const AppConfig &cfg)
{
    m_cfg = cfg;
    if (m_engine)
        m_engine->setConfig(cfg);
}

QStringList CameraWorker::availableCameras()
{
    QStringList list;
    for (const QCameraInfo &info : QCameraInfo::availableCameras())
        list << info.description();
    return list;
}

void CameraWorker::stopWorker()
{
    m_stopRequested.store(true);
    if (isRunning()) {
        requestInterruption();
        // 唤醒处于 exec() 的事件循环
        QMetaObject::invokeMethod(this, "quit", Qt::QueuedConnection);
        wait(4000);
    }
}

// ============================================================================
//  线程主体：事件驱动 + 帧时钟
// ============================================================================

void CameraWorker::run()
{
    WORKER_LOG("[Worker] thread started\n");
    initialize();

    // 30ms 帧时钟：只有模拟模式会真正产出画面
    QTimer clockTimer;
    clockTimer.setInterval(30);
    QObject::connect(&clockTimer, &QTimer::timeout, this, &CameraWorker::tickSimulator);
    clockTimer.start();
    WORKER_LOG("[Worker] clock timer active=%d\n", int(clockTimer.isActive()));

    const int code = exec();
    WORKER_LOG("[Worker] event loop exited code=%d\n", code);
}

void CameraWorker::initialize()
{
    if (m_started)
        return;
    m_started = true;
    m_streak = 0;
    m_streakId = 0;
    m_cooldownUntil = 0;

    scanCameras();
    prepareSimulator();

    emit statusChanged(m_simulated ? QStringLiteral("模拟摄像头运行中（无硬件或不可用）")
                                   : QStringLiteral("摄像头：%1").arg(m_cameraDesc));
    WORKER_LOG("[Worker] start done simulated=%d cams=%d\n", int(m_simulated), m_gallery.size());
}

void CameraWorker::scanCameras()
{
    const QStringList cams = availableCameras();
    m_simulated = cams.isEmpty();
    m_cameraDesc = cams.isEmpty() ? QStringLiteral("模拟摄像头") : cams.first();
}

// ============================================================================
//  模拟画面
// ============================================================================

void CameraWorker::setSimulatorAvatar(const QImage &avatar, const QString &name)
{
    m_simAvatar = avatar;
    m_simName = name.isEmpty() ? QStringLiteral("待识别") : name;
}

void CameraWorker::prepareSimulator()
{
    // 模拟画面里的头像由主线程随机挑选后通过 setSimulatorAvatar 传入，
    // 这里只重置时间轴，工作线程不访问数据库。
    m_simStartMs = QDateTime::currentMSecsSinceEpoch();
    m_lastSimMs = 0;
}

void CameraWorker::requestSimulatedFrames()
{
    if (!m_started)
        return;
    if (!m_simulated) {
        m_simulated = true;
        emit statusChanged(QStringLiteral("摄像头不可用，已切换到模拟画面"));
    }
    prepareSimulator();
    WORKER_LOG("[Worker] simulated frames requested\n");
}

void CameraWorker::tickSimulator()
{
    if (m_stopRequested.load() || !m_started || !m_simulated)
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastSimMs < kSimIntervalMs)
        return;
    m_lastSimMs = now;

    // 注意：这里运行在非 GUI 线程，绝对不能用 QPainter（Qt 要求绘制在 GUI 线程）。
    // 因此模拟画面用最基础的像素填充 + 手写绘制来生成。
    const int W = 640, H = 480;
    QImage img(W, H, QImage::Format_RGB32);

    const quint32 topColor = qRgb(28, 36, 50);
    const quint32 botColor = qRgb(12, 16, 24);
    for (int y = 0; y < H; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const double t01 = double(y) / double(H);
        const int r = int(28 + (12 - 28) * t01);
        const int g = int(36 + (16 - 36) * t01);
        const int b = int(50 + (24 - 50) * t01);
        const quint32 c = qRgb(r, g, b);
        for (int x = 0; x < W; ++x)
            line[x] = c;
    }
    Q_UNUSED(topColor)
    Q_UNUSED(botColor)

    const double s = double(now - m_simStartMs) / 1000.0;
    const int cx = int(W / 2 + std::sin(s * 0.9) * 26);
    const int cy = int(H / 2 + std::sin(s * 1.3) * 12);

    // 绘制人脸区域（头像或简笔人）
    if (!m_simAvatar.isNull()) {
        const QImage av = m_simAvatar.convertToFormat(QImage::Format_RGB32);
        const int aw = av.width(), ah = av.height();
        const int ox = cx - aw / 2, oy = cy - ah / 2;
        for (int y = 0; y < ah; ++y) {
            const int dy = oy + y;
            if (dy < 0 || dy >= H)
                continue;
            const QRgb *srcLine = reinterpret_cast<const QRgb *>(av.constScanLine(y));
            QRgb *dstLine = reinterpret_cast<QRgb *>(img.scanLine(dy));
            for (int x = 0; x < aw; ++x) {
                const int dx = ox + x;
                if (dx < 0 || dx >= W)
                    continue;
                dstLine[dx] = srcLine[x];
            }
        }
    } else {
        // 头部（椭圆） + 肩膀（圆角块）
        const int headR = 62, headCy = cy - 60;
        for (int y = headCy - 74; y <= headCy + 74; ++y) {
            if (y < 0 || y >= H)
                continue;
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = cx - headR; x <= cx + headR; ++x) {
                if (x < 0 || x >= W)
                    continue;
                const double nx = double(x - cx) / double(headR);
                const double ny = double(y - headCy) / 74.0;
                if (nx * nx + ny * ny <= 1.0)
                    line[x] = qRgb(214, 176, 148);
            }
        }
        const QRect body(cx - 70, cy - 20, 140, 190);
        for (int y = body.top(); y <= body.bottom(); ++y) {
            if (y < 0 || y >= H)
                continue;
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int x = body.left(); x <= body.right(); ++x) {
                if (x < 0 || x >= W)
                    continue;
                const int dx = qMin(x - body.left(), body.right() - x);
                const int dy = qMin(y - body.top(), body.bottom() - y);
                if (dx + dy >= 40)
                    line[x] = qRgb(64, 78, 96);
            }
        }
    }

    // 扫描线
    const int scanY = int((now - m_simStartMs) / 6) % H;
    for (int y = qMax(0, scanY - 40); y < qMin(H, scanY + 10); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        const double k = double(y - (scanY - 40)) / 50.0;
        const int a = int(qBound(0.0, k, 1.0) * 80.0);
        for (int x = 0; x < W; ++x) {
            const QRgb c = line[x];
            line[x] = qRgb(int(qRed(c) * (1 - a / 255.0) + 0 * (a / 255.0)),
                           int(qGreen(c) * (1 - a / 255.0) + 220 * (a / 255.0)),
                           int(qBlue(c) * (1 - a / 255.0) + 255 * (a / 255.0)));
        }
    }

    // 左上角标记（简单色块，避免在非 GUI 线程用字体渲染）
    for (int y = 14; y < 30; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 14; x < 30; ++x)
            line[x] = qRgb(0, 220, 255);
    }

    processFrame(img);
}
// ============================================================================
//  特征库
// ============================================================================

void CameraWorker::setGallery(const FaceFeatureList &features, const EmployeeList &employees)
{
    // 特征数据由主线程从数据库读出后传进来：
    // QSqlDatabase 连接不能跨线程使用，工作线程里绝不能碰数据库。
    m_gallery.clear();
    QHash<int, Employee> byId;
    for (const Employee &e : employees)
        byId.insert(e.id, e);

    QVector<QPair<int, QByteArray> > pending = features;
    for (int i = 0; i < pending.size(); ++i) {
        const int id = pending.at(i).first;
        if (!byId.contains(id))
            continue;
        const Employee emp = byId.value(id);
        if (!emp.isActive())
            continue;   // 停用员工不参与识别
        GalleryEntry ge;
        ge.employeeId = id;
        ge.employee = emp;
        ge.feature = Utils::blobToFeature(pending.at(i).second);
        if (ge.feature.empty())
            continue;
        m_gallery.append(ge);
    }
    m_galleryLoaded = true;
    qInfo() << "[CameraWorker] 特征库已加载，共" << m_gallery.size() << "人";
    emit statusChanged(QStringLiteral("已加载 %1 个人脸特征").arg(m_gallery.size()));
}
// ============================================================================
//  识别
// ============================================================================

RecognitionResult CameraWorker::analyze(const QImage &frame)
{
    RecognitionResult r;
    if (!m_engine || !m_engine->isReady())
        return r;


    QImage work = frame;
    if (work.width() > kRecogMaxWidth)
        work = work.scaledToWidth(kRecogMaxWidth, Qt::SmoothTransformation);

    // 画面里可能有多张脸（同事、路人）。全部提特征，逐个与库比对，
    // 取最相似的那张 —— 否则别人靠近时会把主角挤掉，永远认不出。
    const QVector<FaceExtract> all = m_engine->extractAll(work, 4);
    if (all.isEmpty()) {
        r.hint = QStringLiteral("未检测到人脸");
        return r;
    }
    r.faceCount = all.first().faceCount;

    // 先挑一张作为"主脸"用于显示（面积最大的那张）
    FaceExtract ex = all.first();
    for (const FaceExtract &c : all) {
        if (c.rect.width() * c.rect.height() > ex.rect.width() * ex.rect.height())
            ex = c;
    }

    // 有特征库时：在所有脸里找全局最相似的一张
    float    bestAll    = -1.f;
    int      bestAllIdx = -1;
    FaceExtract bestFace = ex;
    for (const FaceExtract &c : all) {
        if (!c.hasFeature())
            continue;
        for (int i = 0; i < m_gallery.size(); ++i) {
            const float s = m_engine->similarity(c.feature, m_gallery.at(i).feature);
            if (s > bestAll) {
                bestAll = s;
                bestAllIdx = i;
                bestFace = c;
            }
        }
    }
    if (bestAllIdx >= 0) {
        // 有比对结果时，用最相似的那张脸做后续显示与判定
        ex = bestFace;
    }

    r.valid = true;
    r.feature = ex.feature;

    const double sx = double(frame.width()) / double(work.width());
    const double sy = double(frame.height()) / double(work.height());
    r.faceRect = QRect(int(ex.rect.x() * sx), int(ex.rect.y() * sy),
                       int(ex.rect.width() * sx), int(ex.rect.height() * sy));

    const QRect r0 = r.faceRect.intersected(frame.rect());
    if (r0.isValid())
        r.faceThumb = frame.copy(r0).scaled(160, 160, Qt::KeepAspectRatio,
                                            Qt::SmoothTransformation);

    if (ex.feature.empty()) {
        r.hint = ex.error;
        return r;
    }

    float best = bestAll > 0.f ? bestAll : 0.f;
    int bestIdx = bestAllIdx;
    if (bestIdx < 0) {
        // 前面没有可用特征时兜底再算一次
        for (int i = 0; i < m_gallery.size(); ++i) {
            if (!ex.hasFeature())
                break;
            const float score = m_engine->similarity(ex.feature, m_gallery.at(i).feature);
            if (score > best) {
                best = score;
                bestIdx = i;
            }
        }
    }
    r.score = best;

    const bool same = (bestIdx >= 0) && m_engine->isSamePerson(best);
    if (same) {
        r.matched = true;
        r.employee = m_gallery.at(bestIdx).employee;
        r.hint = QStringLiteral("%1（相似度 %2）")
                     .arg(r.employee.name, QString::number(best, 'f', 3));
    } else {
        r.hint = m_gallery.isEmpty()
                     ? QStringLiteral("还没有员工录入人脸，先到「员工」页录入")
                     : QStringLiteral("陌生人（最高相似度 %1）").arg(QString::number(best, 'f', 3));
    }

    // ---- 防抖 ----
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int id = same ? r.employee.id : -1;

    // 记录本次分析结果，只保留最近 kWindow 条
    RecentHit hit;
    hit.id = id;
    hit.score = same ? best : 0.f;
    m_recent.append(hit);
    while (m_recent.size() > kWindow)
        m_recent.removeFirst();

    if (!same)
        return r;                      // 没认出人：不确认，但之前的命中记录保留

    // 统计窗口内同一个人的命中次数
    int hits = 0;
    for (const RecentHit &h : m_recent) {
        if (h.id == id)
            ++hits;
    }

    if (hits >= kConfirmHits && now >= m_cooldownUntil) {
        r.accepted = true;
        qInfo("[Cam] 确认识别 %s（相似度 %.3f，窗口命中 %d/%d）",
              r.employee.name.toUtf8().constData(), double(best), hits, kWindow);
        m_cooldownUntil = now + kCooldownMs;
        m_recent.clear();
        m_streakId = 0;
        m_streak = 0;
    }
    return r;
}

void CameraWorker::processFrame(const QImage &frame)
{
    if (m_stopRequested.load() || frame.isNull() || !m_started)
        return;
    if (!m_engine || !m_engine->isReady()) {
        emit frameReady(frame, QRect(), 0, false, QStringLiteral("引擎未就绪"), 0.f);
        return;
    }

    const RecognitionResult r = analyze(frame);

    emit frameReady(frame, r.faceRect, r.faceCount, r.matched,
                    r.matched ? r.employee.name : QString(), r.score);
    emit recognize(r);
}
