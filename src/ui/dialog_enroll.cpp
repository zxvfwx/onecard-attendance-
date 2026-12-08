#include "dialog_enroll.h"
#include "facewidget.h"
#include "icons.h"
#include "theme.h"
#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"
#include "face/faceengine.h"

#include <QCamera>
#include <QCameraImageCapture>
#include <QCameraInfo>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <cmath>

namespace {
const int kSampleTarget = 3;   // 需要采集的样本张数
const int kMinFacePx    = 90;  // 人脸框最短边低于该值则提示靠近
}

DialogEnroll::DialogEnroll(const Employee &emp, QWidget *parent)
    : QDialog(parent)
    , m_emp(emp)
{
    buildUi();
    if (!startCamera()) {
        m_tip->setText(QStringLiteral("摄像头不可用，可点击“上传照片”录入人脸"));
    }
}

DialogEnroll::~DialogEnroll()
{
    stopCamera();
}

void DialogEnroll::buildUi()
{
    setWindowTitle(QStringLiteral("人脸录入 - %1").arg(m_emp.name));
    setWindowIcon(Icons::appIcon());
    setMinimumSize(760, 660);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(22, 20, 22, 18);
    root->setSpacing(12);

    QLabel *title = new QLabel(QStringLiteral("为 %1 录入人脸").arg(m_emp.name));
    title->setObjectName(QStringLiteral("H2"));
    root->addWidget(title);

    QLabel *sub = new QLabel(QStringLiteral("工号 %1 · %2  ·  请正对摄像头，保持光线充足")
                                 .arg(m_emp.empNo, m_emp.department));
    sub->setObjectName(QStringLiteral("DimSmall"));
    root->addWidget(sub);

    m_view = new FaceWidget;
    m_view->setMinimumHeight(380);
    m_view->setPlaceholder(QStringLiteral("正在启动摄像头…"));
    root->addWidget(m_view, 1);

    m_tip = new QLabel(QStringLiteral("请将人脸置于画面中央"));
    m_tip->setAlignment(Qt::AlignCenter);
    m_tip->setStyleSheet(QStringLiteral("font-size:14px; font-weight:600;"));
    root->addWidget(m_tip);

    m_progress = new QProgressBar;
    m_progress->setRange(0, kSampleTarget);
    m_progress->setValue(0);
    m_progress->setFormat(QStringLiteral("已采集 %v / %m 张"));
    root->addWidget(m_progress);

    QHBoxLayout *btns = new QHBoxLayout;
    btns->setSpacing(10);

    m_uploadBtn = new QPushButton(QStringLiteral("上传照片"));
    m_uploadBtn->setObjectName(QStringLiteral("Ghost"));
    m_uploadBtn->setIcon(Icons::icon(Icons::Glyph::Camera, Theme::palette().textDim));
    m_uploadBtn->setCursor(Qt::PointingHandCursor);
    connect(m_uploadBtn, &QPushButton::clicked, this, &DialogEnroll::onUpload);
    btns->addWidget(m_uploadBtn);

    m_retakeBtn = new QPushButton(QStringLiteral("重新采集"));
    m_retakeBtn->setObjectName(QStringLiteral("Ghost"));
    m_retakeBtn->setIcon(Icons::icon(Icons::Glyph::Refresh, Theme::palette().textDim));
    m_retakeBtn->setCursor(Qt::PointingHandCursor);
    connect(m_retakeBtn, &QPushButton::clicked, this, &DialogEnroll::onRetake);
    btns->addWidget(m_retakeBtn);

    btns->addStretch(1);

    QPushButton *cancelBtn = new QPushButton(QStringLiteral("取消"));
    cancelBtn->setObjectName(QStringLiteral("Ghost"));
    cancelBtn->setCursor(Qt::PointingHandCursor);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btns->addWidget(cancelBtn);

    m_captureBtn = new QPushButton(QStringLiteral("开始采集"));
    m_captureBtn->setObjectName(QStringLiteral("Primary"));
    m_captureBtn->setIcon(Icons::icon(Icons::Glyph::Face, Qt::white));
    m_captureBtn->setCursor(Qt::PointingHandCursor);
    m_captureBtn->setMinimumWidth(130);
    connect(m_captureBtn, &QPushButton::clicked, this, &DialogEnroll::onStartCapture);
    btns->addWidget(m_captureBtn);

    m_saveBtn = new QPushButton(QStringLiteral("保存"));
    m_saveBtn->setObjectName(QStringLiteral("Success"));
    m_saveBtn->setIcon(Icons::icon(Icons::Glyph::Check, Qt::white));
    m_saveBtn->setCursor(Qt::PointingHandCursor);
    m_saveBtn->setEnabled(false);
    m_saveBtn->setMinimumWidth(110);
    connect(m_saveBtn, &QPushButton::clicked, this, &DialogEnroll::onSave);
    btns->addWidget(m_saveBtn);

    root->addLayout(btns);
}

// ============================================================================
//  摄像头
// ============================================================================

bool DialogEnroll::startCamera()
{
    FaceEngine *eng = AppContext::instance().faceEngine();
    if (!eng || !eng->isReady()) {
        m_modelError = eng ? eng->errorString() : QStringLiteral("人脸引擎未初始化");
        m_view->setPlaceholder(QStringLiteral("人脸引擎不可用"));
        return false;
    }

    const QList<QCameraInfo> cams = QCameraInfo::availableCameras();
    if (cams.isEmpty())
        return false;

    m_camera = new QCamera(cams.first(), this);
    QCameraViewfinderSettings vf;
    vf.setResolution(640, 480);
    m_camera->setViewfinderSettings(vf);

    m_capture = new QCameraImageCapture(m_camera, this);
    m_capture->setCaptureDestination(QCameraImageCapture::CaptureToBuffer);
    m_capture->setBufferFormat(QVideoFrame::Format_Jpeg);
    connect(m_capture, &QCameraImageCapture::imageCaptured, this, &DialogEnroll::onCaptured);
    connect(m_capture, static_cast<void (QCameraImageCapture::*)(int, QCameraImageCapture::Error, const QString &)>(&QCameraImageCapture::error), this,
            [this](int, QCameraImageCapture::Error, const QString &msg) {
                m_busy = false;
                if (m_tip)
                    m_tip->setText(QStringLiteral("摄像头错误：") + msg);
            });

    m_camera->setCaptureMode(QCamera::CaptureStillImage);
    m_camera->start();

    m_timer = new QTimer(this);
    m_timer->setInterval(220);
    connect(m_timer, &QTimer::timeout, this, &DialogEnroll::onCaptureTick);
    m_timer->start();
    m_view->setPlaceholder(QStringLiteral("正在启动摄像头…"));
    return true;
}

void DialogEnroll::stopCamera()
{
    if (m_timer) {
        m_timer->stop();
        m_timer->deleteLater();
        m_timer = nullptr;
    }
    if (m_camera) {
        m_camera->stop();
        m_camera->unload();
        m_camera->deleteLater();
        m_camera = nullptr;
    }
    if (m_capture) {
        m_capture->deleteLater();
        m_capture = nullptr;
    }
}

void DialogEnroll::onCaptureTick()
{
    if (!m_camera || !m_capture || m_busy)
        return;
    if (m_camera->state() != QCamera::ActiveState)
        return;
    m_busy = true;
    m_capture->capture();
}

// ============================================================================
//  帧处理
// ============================================================================

bool DialogEnroll::processFrame(const QImage &frame, std::vector<float> *feature,
                                QImage *thumb, QString *reject)
{
    FaceEngine *eng = AppContext::instance().faceEngine();
    if (!eng || !eng->isReady()) {
        if (reject) *reject = QStringLiteral("人脸引擎不可用");
        return false;
    }

    const FaceExtract ex = eng->extract(frame);
    if (!ex.detected) {
        if (reject) *reject = QStringLiteral("未检测到人脸，请正对摄像头");
        return false;
    }
    if (ex.faceCount > 1) {
        if (reject) *reject = QStringLiteral("画面中检测到 %1 张人脸，请只保留一人").arg(ex.faceCount);
        return false;
    }
    if (ex.feature.empty()) {
        if (reject) *reject = ex.error.isEmpty() ? QStringLiteral("特征提取失败") : ex.error;
        return false;
    }
    if (ex.rect.width() < kMinFacePx || ex.rect.height() < kMinFacePx) {
        if (reject) *reject = QStringLiteral("人脸太小，请靠近摄像头");
        return false;
    }

    if (feature)
        *feature = ex.feature;
    if (thumb) {
        const int dx = ex.rect.width() / 5;
        const int dy = ex.rect.height() / 5;
        const QRect r = ex.rect.adjusted(-dx, -dy, dx, dy).intersected(frame.rect());
        if (r.isValid())
            *thumb = frame.copy(r).scaled(160, 160, Qt::KeepAspectRatio,
                                          Qt::SmoothTransformation);
    }
    return true;
}

void DialogEnroll::onCaptured(int id, const QImage &image)
{
    Q_UNUSED(id)
    m_busy = false;
    if (image.isNull())
        return;

    std::vector<float> feature;
    QImage thumb;
    QString reject;

    if (!processFrame(image, &feature, &thumb, &reject)) {
        m_view->setFrame(image);
        m_view->setFaceCount(0);
        m_view->setRecognition(false, QString(), 0.f);
        if (m_capturing)
            m_tip->setText(reject);
        return;
    }

    m_view->setFrame(image);
    m_view->setFaceCount(1);
    m_view->setRecognition(true, QStringLiteral("已检测"), 0.99f);

    if (!m_capturing) {
        m_tip->setText(QStringLiteral("已检测到人脸，点击“开始采集”"));
        return;
    }

    FaceEngine *eng = AppContext::instance().faceEngine();
    for (const std::vector<float> &s : m_samples) {
        if (eng->similarity(s, feature) > 0.985f) {
            m_tip->setText(QStringLiteral("请稍微改变角度以采集第 %1 张").arg(m_samples.size() + 1));
            return;
        }
    }

    m_samples.append(feature);
    m_thumbs.append(thumb);
    m_progress->setValue(m_samples.size());

    if (m_samples.size() >= kSampleTarget) {
        m_capturing = false;
        m_captureBtn->setEnabled(false);
        m_saveBtn->setEnabled(true);
        m_tip->setText(QStringLiteral("采集完成，点击“保存”写入人脸数据"));
        m_tip->setStyleSheet(QStringLiteral("font-size:14px; font-weight:600; color:%1;")
                                 .arg(Theme::palette().success.name()));
    } else {
        m_tip->setText(QStringLiteral("已采集 %1/%2，请微调头部角度")
                           .arg(m_samples.size()).arg(kSampleTarget));
    }
}

void DialogEnroll::onStartCapture()
{
    m_samples.clear();
    m_thumbs.clear();
    m_progress->setValue(0);
    m_capturing = true;
    m_saveBtn->setEnabled(false);
    m_tip->setStyleSheet(QStringLiteral("font-size:14px; font-weight:600;"));
    m_tip->setText(QStringLiteral("采集中…请保持正脸并缓慢左右转动"));
}

void DialogEnroll::onRetake()
{
    m_capturing = false;
    m_samples.clear();
    m_thumbs.clear();
    m_progress->setValue(0);
    m_captureBtn->setEnabled(true);
    m_saveBtn->setEnabled(false);
    m_tip->setStyleSheet(QStringLiteral("font-size:14px; font-weight:600;"));
    m_tip->setText(QStringLiteral("请将人脸置于画面中央"));
}

void DialogEnroll::onUpload()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择照片"), QString(),
        QStringLiteral("图片 (*.jpg *.jpeg *.png *.bmp)"));
    if (path.isEmpty())
        return;

    const QImage img(path);
    if (img.isNull()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("无法读取该图片"));
        return;
    }

    std::vector<float> feature;
    QImage thumb;
    QString reject;
    if (!processFrame(img, &feature, &thumb, &reject)) {
        QMessageBox::warning(this, QStringLiteral("照片不合格"), reject);
        return;
    }

    m_view->setFrame(img);
    m_view->setFaceCount(1);
    m_view->setRecognition(true, QStringLiteral("照片合格"), 0.99f);

    m_samples.clear();
    m_thumbs.clear();
    m_samples.append(feature);
    m_thumbs.append(thumb);
    m_progress->setValue(m_samples.size());
    m_capturing = false;
    m_captureBtn->setEnabled(false);
    m_saveBtn->setEnabled(true);
    m_tip->setText(QStringLiteral("照片有效，可直接保存（建议用摄像头采集 3 张更准确）"));
}

void DialogEnroll::onSave()
{
    if (m_samples.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"), QStringLiteral("还没有采集到人脸"));
        return;
    }

    FaceEngine *eng = AppContext::instance().faceEngine();
    if (!eng || !eng->isReady()) {
        QMessageBox::warning(this, QStringLiteral("失败"),
                             QStringLiteral("人脸引擎不可用，无法保存特征"));
        return;
    }

    // 多张样本取平均后归一化，提升鲁棒性
    const size_t dim = m_samples.first().size();
    std::vector<float> mean(dim, 0.f);
    for (const std::vector<float> &s : m_samples) {
        if (s.size() != dim)
            continue;
        for (size_t i = 0; i < dim; ++i)
            mean[i] += s[i];
    }
    const float inv = 1.0f / float(m_samples.size());
    double norm = 0.0;
    for (float &v : mean) {
        v *= inv;
        norm += double(v) * double(v);
    }
    if (norm > 1e-12) {
        const double n = std::sqrt(norm);
        for (float &v : mean)
            v = float(double(v) / n);
    }

    const QByteArray blob = Utils::featureToBlob(mean);
    if (!Database::instance().saveFaceFeature(m_emp.id, blob)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), Database::instance().lastError());
        return;
    }

    // 保存头像照片（相对数据库目录）
    QString relPath;
    if (!m_thumbs.isEmpty()) {
        const QString facesDir = AppContext::instance().facesDir();
        const QString fileName = QStringLiteral("%1_%2.jpg").arg(m_emp.empNo, Utils::randomHex(3));
        const QString absPath = QDir(facesDir).filePath(fileName);
        if (Utils::ensureDir(facesDir) && m_thumbs.first().save(absPath, "JPG", 86))
            relPath = QStringLiteral("faces/") + fileName;
    }

    Database::instance().setEmployeeFace(m_emp.id, true, relPath);
    QMessageBox::information(this, QStringLiteral("录入成功"),
                             QStringLiteral("%1 的人脸已录入（%2 张样本，%3 维特征）")
                                 .arg(m_emp.name)
                                 .arg(m_samples.size())
                                 .arg(int(dim)));
    accept();
}
