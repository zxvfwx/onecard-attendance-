#ifndef PAGE_KIOSK_H
#define PAGE_KIOSK_H

// ============================================================================
//  page_kiosk.h - 打卡工作台（核心页面）
//
//  布局：
//   +-------------------------------------------+------------------+
//   |  摄像头画面 + 人脸框                        |  考勤看板        |
//   |                                           |  今日签到/迟到... |
//   |-------------------------------------------|------------------|
//   |  识别结果卡片（人脸识别 / 刷卡）            |  最近动态列表     |
//   +-------------------------------------------+------------------+
//
//  功能：
//   * 人脸识别自动打卡（签到/签退自动判断，防重复）
//   * 刷卡自动打卡 + 食堂消费
//   * 手动刷卡/人工确认（没有硬件时的兜底）
//   * 识别成功音效 + 结果卡片动画
// ============================================================================

#include "core/models.h"
#include "device/cardreader.h"
#include "face/cameraworker.h"

#include <QWidget>

class FaceWidget;
class CardReader;
class QLabel;
class QPushButton;
class QTimer;
class QThread;
class QListWidget;
class QCamera;
class QCameraImageCapture;
class QStackedWidget;

class PageKiosk : public QWidget
{
    Q_OBJECT
public:
    explicit PageKiosk(QWidget *parent = nullptr);
    ~PageKiosk() override;

    void refresh();
    bool cameraRunning() const { return m_cameraRunning; }
    void setCameraActive(bool active);
    void stopCamera();
    void startCamera();

private slots:
    void showEvent(QShowEvent *event) override;

signals:
    void requestNavigate(int pageIndex);

private slots:
    void onWorkerFrame(const QImage &frame, const QRect &faceRect, int faceCount,
                       bool matched, const QString &name, float score);
    void onRecognize(const RecognitionResult &result);
    void onCardSwipe(const CardSwipe &swipe);
    void onReaderStateChanged(int state, const QString &text);

    void onCameraImageCaptured(int id, const QImage &image);

    void onSimulateSwipe();
    void onManualPunch();
    /** 照片模式下：用当前照片跑一次完整的人脸识别 + 打卡 */
    void onPhotoRecognize();

private:
    void buildUi();
    QWidget *buildLeftPanel();
    QWidget *buildRightPanel();
    void ensureWorker();
    void startSimulatedPreview();
    void pushGalleryToWorker();

    // ---- 照片模式（没有可用摄像头时，用一张人脸照片当输入）----
    /** 解析照片路径：配置优先，其次 exe 旁的 sample/demo_face.jpg */
    static QString resolvePhotoPath();
    /** 进入照片模式：显示照片 + 启用「照片识别」按钮 */
    void enablePhotoMode(const QString &path);
    bool inPhotoMode() const { return !m_photo.isNull(); }
    void showResult(const QString &title, const QString &name, const QString &detail,
                    int kind);   //!< kind: 0=成功 1=警告 2=失败
    void appendFeed(const QString &text, const QString &time, int kind);
    void updateStats();

    // ---- 面板 ----
    FaceWidget     *m_faceView = nullptr;
    QLabel         *m_resultTitle = nullptr;
    QLabel         *m_resultName = nullptr;
    QLabel         *m_resultDetail = nullptr;
    QLabel         *m_resultBadge = nullptr;
    QLabel         *m_modeBadge = nullptr;
    QLabel         *m_cameraStatus = nullptr;
    QLabel         *m_readerStatus = nullptr;   //!< 读卡器状态（独立显示，不再塞进人脸标题栏）
    QWidget        *m_resultCard = nullptr;

    QLabel         *m_statIn = nullptr;
    QLabel         *m_statLate = nullptr;
    QLabel         *m_statAbsent = nullptr;
    QLabel         *m_statMeal = nullptr;
    QLabel         *m_statMealAmount = nullptr;
    QLabel         *m_statTopup = nullptr;
    QListWidget    *m_feed = nullptr;

    // ---- 识别线程 ----
    CameraWorker   *m_worker = nullptr;

    // ---- 摄像头 ----
    QCamera              *m_camera = nullptr;
    QCameraImageCapture  *m_capture = nullptr;
    QTimer               *m_captureTimer = nullptr;
    bool                  m_cameraRunning = false;
    bool                  m_active = true;
    bool                  m_inflight = false;     // 上一帧是否还在处理
    QString               m_cameraName;          // 当前摄像头名称
    QString               m_cameraAdvice;        // 摄像头不可用时的解决建议

    // ---- 照片模式 ----
    QPushButton          *m_photoBtn = nullptr;  // 「照片识别」按钮
    QImage                m_photo;               // 当前照片
    QString               m_photoPath;           // 照片路径

    // ---- 人脸库自动刷新 ----
    QTimer               *m_galleryTimer = nullptr;
    qint64                m_gallerySig = 0;      //!< 特征库指纹，变化时才重新推送

    // ---- 读卡器 ----
    CardReader     *m_reader = nullptr;

    QTimer         *m_statsTimer = nullptr;
    QTimer         *m_resultTimer = nullptr;
    QString         m_lastSwipeCard;
};

#endif // PAGE_KIOSK_H
