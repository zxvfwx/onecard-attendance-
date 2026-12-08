#ifndef DIALOG_ENROLL_H
#define DIALOG_ENROLL_H

// ============================================================================
//  dialog_enroll.h - 人脸录入
//
//  流程：
//   1. 打开摄像头（无摄像头时可用“上传照片”）
//   2. 实时检测人脸并提示质量（正脸、大小、多人）
//   3. 点击“采集”，需要连续采到 3 张不同角度的有效照片
//   4. 计算平均特征并写入数据库，同时保存头像照片
// ============================================================================

#include "core/models.h"
#include "face/cameraworker.h"

#include <QDialog>
#include <QImage>
#include <QVector>

#include <vector>

class FaceWidget;
class QLabel;
class QPushButton;
class QTimer;
class QThread;
class QProgressBar;
class QCamera;
class QCameraImageCapture;

class DialogEnroll : public QDialog
{
    Q_OBJECT
public:
    explicit DialogEnroll(const Employee &emp, QWidget *parent = nullptr);
    ~DialogEnroll() override;

private slots:
    void onCaptureTick();
    void onCaptured(int id, const QImage &image);
    void onStartCapture();
    void onUpload();
    void onSave();
    void onRetake();

private:
    void buildUi();
    bool startCamera();
    void stopCamera();
    /** 处理一帧：检测 + 质量判断；合格则返回特征 */
    bool processFrame(const QImage &frame, std::vector<float> *feature,
                      QImage *thumb, QString *reject);

    Employee    m_emp;
    QVector<std::vector<float>> m_samples;
    QVector<QImage>  m_thumbs;

    FaceWidget       *m_view = nullptr;
    QLabel           *m_tip = nullptr;
    QLabel           *m_counter = nullptr;
    QProgressBar     *m_progress = nullptr;
    QPushButton      *m_captureBtn = nullptr;
    QPushButton      *m_saveBtn = nullptr;
    QPushButton      *m_uploadBtn = nullptr;
    QPushButton      *m_retakeBtn = nullptr;

    QCamera          *m_camera = nullptr;
    QCameraImageCapture *m_capture = nullptr;
    QTimer           *m_timer = nullptr;
    bool              m_capturing = false;
    bool              m_busy = false;
    QString           m_modelError;
};

#endif // DIALOG_ENROLL_H
