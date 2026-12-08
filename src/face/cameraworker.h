#ifndef CAMERAWORKER_H
#define CAMERAWORKER_H

// ============================================================================
//  cameraworker.h - 人脸识别工作线程
//
//  线程模型
//  ---------
//   主线程(QCamera 采集) --frameCaptured-->  CameraWorker（独立线程）
//   CameraWorker 负责 检测 / 特征提取 / 比对 / 防抖，结果通过信号回到主线程画界面。
//
//  为什么用“专用线程类”而不是 QObject + moveToThread + QTimer：
//   QTimer 的启停必须在定时器所属线程执行，跨线程处理稍有不慎事件循环就收不到
//   timeout（本工程实际踩过这个坑）。这里用 QThread::run() 自己跑一个
//   “事件驱动 + 帧时钟”的循环，既简单又稳定：
//     * exec() 处理跨线程投递的槽调用（processFrame 等）
//     * 每 40ms 唤醒一次，若处于模拟模式就生成一帧测试画面并识别
//
//  防抖（Debounce）
//  ---------------
//   同一个人连续被识别到 kConfirmStreak 次才确认，避免单帧误识别；
//   确认一次后冷却 kCooldownMs 毫秒，避免重复打卡。
//
//  无摄像头回退
//  -----------
//   检测不到摄像头、或摄像头被其它程序占用时，自动生成「模拟画面」，
//   配合 FaceEngine 的模拟模式，整套流程在没有硬件的电脑上也能演示。
// ============================================================================

#include "core/models.h"

#include <QImage>
#include <QMetaType>
#include <QVector>
#include <QObject>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QThread>

#include <atomic>
#include <vector>

class FaceEngine;

//! 特征库数据类型（用别名避免 Q_ARG 宏里出现逗号）
typedef QVector<QPair<int, QByteArray> > FaceFeatureList;
typedef QVector<Employee> EmployeeList;

//! 一次识别结果
struct RecognitionResult
{
    bool                  valid    = false; //!< 是否检测到人脸并成功提取特征
    bool                  matched  = false; //!< 是否匹配到已登记员工
    bool                  accepted = false; //!< 是否通过防抖确认（可以触发业务）
    Employee              employee;
    float                 score    = 0.f;   //!< 相似度
    int                   faceCount = 0;
    QRect                 faceRect;         //!< 主脸框（原图坐标）
    std::vector<float>    feature;
    QImage                faceThumb;        //!< 人脸缩略图
    QString               hint;             //!< 给界面的提示文字
};

class CameraWorker : public QThread
{
    Q_OBJECT
public:
    explicit CameraWorker(QObject *parent = nullptr);
    ~CameraWorker() override;

    /** 设置识别引擎（不拥有所有权，引擎在主线程创建） */
    void setEngine(FaceEngine *engine);
    void setConfig(const AppConfig &cfg);

    bool    isSimulated() const { return m_simulated; }
    QString cameraDescription() const { return m_cameraDesc; }
    static QStringList availableCameras();

    void stopWorker();

signals:
    // ---- 给主线程的界面信号 ----
    void frameReady(const QImage &frame, const QRect &faceRect, int faceCount,
                    bool matched, const QString &name, float score);
    void recognize(const RecognitionResult &result);
    void statusChanged(const QString &text);

public slots:
    /** 处理主线程投递过来的一帧图像 */
    void processFrame(const QImage &frame);
    /**
     * 设置人脸特征库。
     * 注意：QSqlDatabase 连接不能跨线程使用，特征与员工信息必须由主线程
     * 从数据库读出后再传进来，工作线程内绝不访问数据库。
     */
    void setGallery(const FaceFeatureList &features, const EmployeeList &employees);
    /** 设置模拟画面里的头像（由主线程挑选） */
    void setSimulatorAvatar(const QImage &avatar, const QString &name);
    /** 摄像头不可用：请求生成模拟画面，保证界面有实时预览 */
    void requestSimulatedFrames();

protected:
    void run() override;

private:
    struct GalleryEntry
    {
        int                employeeId = 0;
        Employee           employee;
        std::vector<float> feature;
    };

    void initialize();
    RecognitionResult analyze(const QImage &frame);
    void tickSimulator();
    void prepareSimulator();
    void scanCameras();

    FaceEngine           *m_engine = nullptr;
    AppConfig             m_cfg;
    QVector<GalleryEntry> m_gallery;
    bool                  m_galleryLoaded = false;

    std::atomic<bool>     m_stopRequested;
    bool                  m_started    = false;
    bool                  m_simulated  = false;
    QString               m_cameraDesc;

    // 防抖状态（仅工作线程访问）
    int                   m_streakId = 0;
    int                   m_streak = 0;
    qint64                m_cooldownUntil = 0;

    //! 最近几次分析的命中记录（employeeId, score），用于滑动窗口确认。
    //! 之前用"连续 3 帧都命中"，只要一帧相似度抖到阈值以下就全部清零，
    //! 而实测相似度常在阈值附近浮动（如 0.70 vs 0.62），导致永远凑不满 3 帧。
    struct RecentHit { int id; float score; };
    QVector<RecentHit>    m_recent;

    // 模拟画面
    qint64                m_simStartMs = 0;
    QImage                m_simAvatar;
    QString               m_simName;
    qint64                m_lastSimMs = 0;
};


// ============================================================================
//  跨线程传参必须注册元类型
//
//  setGallery() / recognize() 都是跨线程的队列连接。Qt 的 QueuedConnection
//  在传递自定义类型前，要求该类型已用 Q_DECLARE_METATYPE + qRegisterMetaType
//  注册；否则调用会被**静默丢弃**（只在 stderr 留一行警告）。
//
//  之前的症状就是：画面能显示、人脸能检测出来，但工作线程里的人脸库一直
//  是空的（setGallery 从没执行），于是永远 matched=0，刷脸永远打不上卡。
// ============================================================================
Q_DECLARE_METATYPE(FaceFeatureList)
Q_DECLARE_METATYPE(EmployeeList)
Q_DECLARE_METATYPE(RecognitionResult)

#endif // CAMERAWORKER_H
