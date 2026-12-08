#include "faceengine.h"
#include "core/utils.h"

// ---- SeetaFace6 头文件（只在本 cpp 中出现） --------------------------------
#include <seeta/FaceDetector.h>
#include <seeta/FaceLandmarker.h>
#include <seeta/FaceRecognizer.h>
#include <seeta/Common/Struct.h>

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>

#include <algorithm>
#include <cmath>
#include <cstring>

// ============================================================================
//  Impl - 隐藏 SeetaFace6 细节
// ============================================================================
struct FaceEngine::Impl
{
    seeta::FaceDetector   *detector   = nullptr;
    seeta::FaceLandmarker *landmarker = nullptr;
    seeta::FaceRecognizer *recognizer = nullptr;

    // 复用的缓冲区，避免每帧重新分配
    std::vector<unsigned char> gray;
    std::vector<unsigned char> bgr;

    ~Impl() { release(); }

    void release()
    {
        // 注意：析构顺序必须是 landmarker/recognizer 先于 detector
        delete landmarker;
        landmarker = nullptr;
        delete recognizer;
        recognizer = nullptr;
        delete detector;
        detector = nullptr;
    }
};

// ============================================================================
//  构造 / 析构
// ============================================================================

FaceEngine::FaceEngine()
    : d(new Impl)
{
    m_cfg = AppConfig();
}

FaceEngine::~FaceEngine()
{
    delete d;
    d = nullptr;
}

QStringList FaceEngine::candidateModelDirs()
{
    QStringList dirs;

    // 1) 编译期注入的路径（.pro 中的 SEETA_MODELS_DIR）
#ifdef SEETA_MODELS_DIR
    dirs << QString::fromLocal8Bit(SEETA_MODELS_DIR);
#endif

    // 2) 环境变量
    const QByteArray envModels = qgetenv("SEETA_MODELS");
    if (!envModels.isEmpty())
        dirs << QString::fromLocal8Bit(envModels);
    const QByteArray envRoot = qgetenv("SEETA_ROOT");
    if (!envRoot.isEmpty())
        dirs << QString::fromLocal8Bit(envRoot) + QStringLiteral("/models");

    // 3) 可执行文件所在目录及其上级（发布时把 models 放在 exe 旁边最方便）
    const QString appDir = QCoreApplication::applicationDirPath();
    dirs << appDir + QStringLiteral("/models")
         << appDir + QStringLiteral("/SeetaFace6/models")
         << appDir + QStringLiteral("/../models")
         << appDir + QStringLiteral("/../../SeetaFace6/models");

    // 4) 常见安装位置
    dirs << QStringLiteral("D:/tools/SeetaFace6/models")
         << QStringLiteral("C:/tools/SeetaFace6/models")
         << QStringLiteral("D:/SeetaFace6/models")
         << QStringLiteral("/opt/SeetaFace6/models")
         << QStringLiteral("/home/edu/opt/SeetaFace6/models");

    dirs.removeDuplicates();
    return dirs;
}

QString FaceEngine::resolvedModelDir()
{
    const QStringList required = QStringList() << QStringLiteral("face_detector.csta")
                                               << QStringLiteral("face_landmarker_pts5.csta")
                                               << QStringLiteral("face_recognizer.csta");
    for (const QString &dir : candidateModelDirs()) {
        bool ok = true;
        for (const QString &f : required) {
            if (!QFileInfo::exists(QDir(dir).filePath(f))) {
                ok = false;
                break;
            }
        }
        if (ok)
            return QDir::toNativeSeparators(QDir(dir).absolutePath());
    }
    return QString();
}

// ============================================================================
//  初始化
// ============================================================================

bool FaceEngine::init()
{
    m_error.clear();
    m_ready = false;
    m_mock  = false;

    if (d->detector) {
        m_ready = true;          // 已初始化过
        return true;
    }

    m_modelDir = resolvedModelDir();
    if (m_modelDir.isEmpty()) {
        // 没找到模型：进入模拟模式，界面照常可用
        m_mock = true;
        m_ready = true;
        m_featureSize = kMockFeatureSize;
        m_error = QStringLiteral("未找到 SeetaFace6 模型文件，已切换到模拟模式");
        qWarning() << "[FaceEngine]" << m_error;
        return false;
    }

    const QString det = QDir(m_modelDir).filePath(QStringLiteral("face_detector.csta"));
    const QString lm  = QDir(m_modelDir).filePath(QStringLiteral("face_landmarker_pts5.csta"));
    const QString rec = QDir(m_modelDir).filePath(QStringLiteral("face_recognizer.csta"));

    // SeetaFace6 的模型路径必须是本地 8 位编码字符串（中文路径在 Windows 上
    // 需要 toLocal8Bit，不能直接 toUtf8）
    const std::string sDet = QDir::toNativeSeparators(det).toLocal8Bit().toStdString();
    const std::string sLm  = QDir::toNativeSeparators(lm).toLocal8Bit().toStdString();
    const std::string sRec = QDir::toNativeSeparators(rec).toLocal8Bit().toStdString();

    try {
        d->detector = new seeta::FaceDetector(
            seeta::ModelSetting(sDet, seeta::ModelSetting::CPU, 0));
        // 夹在 [20, 60]：超过 60 会让 SeetaFace6 在正常办公距离下漏检整张脸，
    // 低于 20 又会产生大量误检。默认 40 是官方推荐值。
    const int minFace = qBound(20, m_cfg.faceMinSize, 60);
    d->detector->set(seeta::FaceDetector::PROPERTY_MIN_FACE_SIZE, double(minFace));
    qInfo("[Face] minFaceSize = %d (配置值 %d)", minFace, m_cfg.faceMinSize);

        d->landmarker = new seeta::FaceLandmarker(
            seeta::ModelSetting(sLm, seeta::ModelSetting::CPU, 0));

        d->recognizer = new seeta::FaceRecognizer(
            seeta::ModelSetting(sRec, seeta::ModelSetting::CPU, 0));

        m_featureSize = d->recognizer->GetExtractFeatureSize();
        if (m_featureSize <= 0)
            m_featureSize = 1024;
    } catch (const std::exception &e) {
        m_error = QStringLiteral("SeetaFace6 模型加载失败: ") + QString::fromUtf8(e.what());
        qCritical() << "[FaceEngine]" << m_error;
        d->release();
        return false;
    } catch (...) {
        m_error = QStringLiteral("SeetaFace6 模型加载失败（未知异常），请检查模型文件是否完整");
        qCritical() << "[FaceEngine]" << m_error;
        d->release();
        return false;
    }

    m_ready = true;
    m_mock  = false;
    qInfo() << "[FaceEngine] 模型加载成功:" << m_modelDir << "特征维度:" << m_featureSize;
    return true;
}

QImage FaceEngine::toRgb888(const QImage &image) const
{
    if (image.format() == QImage::Format_RGB888)
        return image;
    return image.convertToFormat(QImage::Format_RGB888);
}

// ============================================================================
//  检测
// ============================================================================

QVector<FaceBox> FaceEngine::detect(const QImage &image)
{
    QVector<FaceBox> out;
    if (!m_ready || !d->detector || image.isNull())
        return out;

    const QImage rgb = toRgb888(image);
    const int w = rgb.width();
    const int h = rgb.height();
    if (w < 8 || h < 8)
        return out;

    // QImage RGB888 每行有对齐填充，必须先按 bytesPerLine 拷贝成紧凑缓冲区
    const int lineBytes = w * 3;
    d->bgr.resize(size_t(lineBytes) * size_t(h));
    for (int y = 0; y < h; ++y) {
        const uchar *src = rgb.constScanLine(y);
        unsigned char *dst = d->bgr.data() + size_t(y) * size_t(lineBytes);
        for (int x = 0; x < w; ++x) {
            // SeetaFace6 推荐 BGR 三通道
            dst[x * 3 + 0] = src[x * 3 + 2];
            dst[x * 3 + 1] = src[x * 3 + 1];
            dst[x * 3 + 2] = src[x * 3 + 0];
        }
    }

    SeetaImageData img;
    img.width    = w;
    img.height   = h;
    img.channels = 3;
    img.data     = d->bgr.data();

    SeetaFaceInfoArray faces = d->detector->detect(img);
    for (int i = 0; i < faces.size; ++i) {
        const SeetaRect &r = faces.data[i].pos;
        FaceBox b;
        b.rect  = QRect(r.x, r.y, r.width, r.height).intersected(QRect(0, 0, w, h));
        b.score = faces.data[i].score;
        if (b.rect.width() > 0 && b.rect.height() > 0)
            out.append(b);
    }
    return out;
}

// ============================================================================
//  检测 + 关键点 + 特征
// ============================================================================

FaceExtract FaceEngine::extract(const QImage &image)
{
    FaceExtract res;
    if (image.isNull()) {
        res.error = QStringLiteral("图像为空");
        return res;
    }
    if (!m_ready) {
        res.error = m_error.isEmpty() ? QStringLiteral("人脸引擎未就绪") : m_error;
        return res;
    }

    // ---- 模拟模式：生成稳定的伪特征（同一区域越像，便于无摄像头也能演示） ----
    if (m_mock) {
        res.detected = true;
        res.faceCount = 1;
        res.detectScore = 0.95f;
        const int cw = image.width(), ch = image.height();
        res.rect = QRect(int(cw * 0.28), int(ch * 0.18), int(cw * 0.44), int(ch * 0.58));
        res.feature.resize(size_t(kMockFeatureSize));
        // 用图像尺寸与颜色均值做种子，保证同一画面得到相同特征
        const QImage small = image.scaled(16, 16, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                                 .convertToFormat(QImage::Format_RGB32);
        quint32 seed = quint32(cw * 73856093) ^ quint32(ch * 19349663);
        for (int y = 0; y < small.height(); ++y) {
            for (int x = 0; x < small.width(); ++x) {
                const QRgb px = small.pixel(x, y);
                seed = seed * 1664525u + quint32(qGray(px)) + 1013904223u;
            }
        }
        QRandomGenerator rng(seed);
        double norm = 0.0;
        for (size_t i = 0; i < res.feature.size(); ++i) {
            const float v = float(rng.generateDouble() * 2.0 - 1.0);
            res.feature[i] = v;
            norm += double(v) * double(v);
        }
        norm = std::sqrt(norm);
        if (norm > 1e-9) {
            for (size_t i = 0; i < res.feature.size(); ++i)
                res.feature[i] = float(double(res.feature[i]) / norm);
        }
        return res;
    }

    const QImage rgb = toRgb888(image);
    const int w = rgb.width();
    const int h = rgb.height();
    if (w < 8 || h < 8) {
        res.error = QStringLiteral("图像太小");
        return res;
    }

    // ---- 1) 紧凑拷贝成 BGR ----
    const int lineBytes = w * 3;
    d->bgr.resize(size_t(lineBytes) * size_t(h));
    for (int y = 0; y < h; ++y) {
        const uchar *src = rgb.constScanLine(y);
        unsigned char *dst = d->bgr.data() + size_t(y) * size_t(lineBytes);
        for (int x = 0; x < w; ++x) {
            dst[x * 3 + 0] = src[x * 3 + 2];
            dst[x * 3 + 1] = src[x * 3 + 1];
            dst[x * 3 + 2] = src[x * 3 + 0];
        }
    }
    SeetaImageData img;
    img.width = w;
    img.height = h;
    img.channels = 3;
    img.data = d->bgr.data();

    // ---- 2) 检测 ----
    SeetaFaceInfoArray faces = d->detector->detect(img);
    res.faceCount = faces.size;
    if (faces.size <= 0) {
        res.error = QStringLiteral("未检测到人脸");
        return res;
    }

    // 取面积最大的人脸作为主脸（避免背景路人干扰）
    int best = 0;
    int bestArea = 0;
    for (int i = 0; i < faces.size; ++i) {
        const int area = faces.data[i].pos.width * faces.data[i].pos.height;
        if (area > bestArea) {
            bestArea = area;
            best = i;
        }
    }
    const SeetaRect rect = faces.data[best].pos;
    res.rect = QRect(rect.x, rect.y, rect.width, rect.height).intersected(QRect(0, 0, w, h));
    res.detectScore = faces.data[best].score;
    res.detected = true;

    // ---- 3) 关键点 ----
    std::vector<SeetaPointF> points(size_t(d->landmarker->number()));
    d->landmarker->mark(img, rect, points.data());
    res.landmarks.reserve(points.size());
    for (const SeetaPointF &p : points)
        res.landmarks.push_back(QPointF(p.x, p.y));

    // ---- 4) 特征 ----
    const size_t dim = size_t(d->recognizer->GetExtractFeatureSize());
    res.feature.assign(dim, 0.f);
    if (!d->recognizer->Extract(img, points.data(), res.feature.data())) {
        res.feature.clear();
        res.error = QStringLiteral("特征提取失败，请正对摄像头后重试");
        return res;
    }
    return res;
}

// ============================================================================
//  检测（多张脸）
// ============================================================================

QVector<FaceExtract> FaceEngine::extractAll(const QImage &image, int maxFaces)
{
    QVector<FaceExtract> out;
    if (image.isNull() || !m_ready || m_mock || !d->detector)
        return out;

    const QImage rgb = toRgb888(image);
    const int w = rgb.width();
    const int h = rgb.height();
    if (w < 8 || h < 8)
        return out;

    const int lineBytes = w * 3;
    d->bgr.resize(size_t(lineBytes) * size_t(h));
    for (int y = 0; y < h; ++y) {
        const uchar *src = rgb.constScanLine(y);
        unsigned char *dst = d->bgr.data() + size_t(y) * size_t(lineBytes);
        for (int x = 0; x < w; ++x) {
            dst[x * 3 + 0] = src[x * 3 + 2];
            dst[x * 3 + 1] = src[x * 3 + 1];
            dst[x * 3 + 2] = src[x * 3 + 0];
        }
    }
    SeetaImageData img;
    img.width = w;
    img.height = h;
    img.channels = 3;
    img.data = d->bgr.data();

    SeetaFaceInfoArray faces = d->detector->detect(img);
    if (faces.size <= 0)
        return out;

    // 按面积从大到小排序，优先处理大脸（大脸特征更可靠）
    QVector<SeetaFaceInfo> list;
    list.reserve(faces.size);
    for (int i = 0; i < faces.size; ++i)
        list.push_back(faces.data[i]);
    std::sort(list.begin(), list.end(), [](const SeetaFaceInfo &a, const SeetaFaceInfo &b) {
        return a.pos.width * a.pos.height > b.pos.width * b.pos.height;
    });

    const size_t dim = size_t(d->recognizer->GetExtractFeatureSize());
    const int take = qMin(maxFaces, list.size());
    for (int i = 0; i < take; ++i) {
        const SeetaRect &rect = list.at(i).pos;
        FaceExtract ex;
        ex.detected = true;
        ex.faceCount = faces.size;
        ex.detectScore = list.at(i).score;
        ex.rect = QRect(rect.x, rect.y, rect.width, rect.height).intersected(QRect(0, 0, w, h));

        std::vector<SeetaPointF> points(size_t(d->landmarker->number()));
        d->landmarker->mark(img, rect, points.data());
        ex.landmarks.reserve(points.size());
        for (const SeetaPointF &pt : points)
            ex.landmarks.push_back(QPointF(pt.x, pt.y));

        ex.feature.assign(dim, 0.f);
        if (!d->recognizer->Extract(img, points.data(), ex.feature.data()))
            ex.feature.clear();

        out.push_back(ex);
    }
    return out;
}

// ============================================================================
//  相似度
// ============================================================================

float FaceEngine::similarity(const std::vector<float> &a, const std::vector<float> &b) const
{
    if (a.empty() || a.size() != b.size())
        return 0.0f;

    if (m_ready && !m_mock && d->recognizer) {
        // 真实模式：直接调用 SeetaFace 的相似度接口（与官方一致，最准确）
        return d->recognizer->CalculateSimilarity(a.data(), b.data());
    }
    // 模拟模式 / 引擎不可用：用余弦相似度兜底
    return Utils::cosineSimilarity(a, b);
}
