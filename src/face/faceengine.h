#ifndef FACEENGINE_H
#define FACEENGINE_H

// ============================================================================
//  faceengine.h - SeetaFace6 人脸引擎封装
//
//  职责：
//    * 加载 face_detector / face_landmarker_pts5 / face_recognizer 三个模型
//    * 人脸检测（检测框 + 置信度）
//    * 关键点定位 + 特征提取（SeetaFace6 为 1024 维浮点向量）
//    * 特征相似度计算
//    * 找不到模型 / 没有摄像头时自动进入「模拟模式」，保证程序能演示
//
//  线程安全：引擎内部不加锁，由调用方（CameraWorker 单线程）串行调用。
//  设计要点：本头文件不包含任何 seeta:: 头文件，SeetaFace6 全部细节藏在
//            faceengine.cpp 的 Impl 里（PIMPL），界面层只依赖这里的纯 Qt 类型。
// ============================================================================

#include "core/models.h"

#include <QImage>
#include <QPointF>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVector>

#include <vector>

//! 检测到的人脸框
struct FaceBox
{
    QRect rect;         //!< 原图坐标系下的人脸框
    float score = 0.f;  //!< 检测置信度 0~1
};

//! 一次完整的人脸提取结果
struct FaceExtract
{
    bool                 detected    = false; //!< 是否检测到人脸
    QRect                rect;                //!< 主脸框（最大的一张脸）
    float                detectScore = 0.f;   //!< 检测置信度
    int                  faceCount   = 0;     //!< 画面中的人脸数量
    std::vector<float>   feature;             //!< 特征向量（1024 维）
    std::vector<QPointF> landmarks;           //!< 5 个关键点（原图坐标）
    QString              error;               //!< 失败原因（给界面用）

    bool hasFeature() const { return !feature.empty(); }
};

class FaceEngine
{
public:
    // 模拟模式下的「虚拟特征维度」，与真实引擎保持一致，方便切换
    static const int kMockFeatureSize = 1024;

    FaceEngine();
    ~FaceEngine();

    void setConfig(const AppConfig &cfg) { m_cfg = cfg; }
    AppConfig config() const { return m_cfg; }

    /**
     * 初始化模型。
     *  真实模型加载成功 -> isReady()==true,  isMockMode()==false
     *  模型目录找不到    -> isReady()==true,  isMockMode()==true（自动降级）
     *  模型存在但加载失败 -> isReady()==false, errorString() 给出原因
     */
    bool init();

    bool    isReady() const { return m_ready; }
    bool    isMockMode() const { return m_mock; }
    QString errorString() const { return m_error; }
    QString modelDir() const { return m_modelDir; }
    int     featureSize() const { return m_featureSize; }

    /** 只做人脸检测，速度快，用于画框 */
    QVector<FaceBox> detect(const QImage &image);

    /** 检测 + 关键点 + 特征提取，用于识别与录入 */
    FaceExtract extract(const QImage &image);

    /** 提取画面中所有人脸（按面积从大到小，最多 maxFaces 张）。
     *
     *  为什么需要：摄像头前常有第二个人（同事、路人）。只看"最大的一张脸"
     *  会在别人靠近时把主角挤掉，导致相似度暴跌、始终认不出。
     *  调用方可以拿这组结果逐个与特征库比对，取最相似的那张。 */
    QVector<FaceExtract> extractAll(const QImage &image, int maxFaces = 4);

    /** 两特征相似度（0~1，越大越像） */
    float similarity(const std::vector<float> &a, const std::vector<float> &b) const;

    /** 是否达到阈值，判定为同一人 */
    bool isSamePerson(float score) const { return score >= m_cfg.faceThreshold; }

    /** 搜索可用的模型目录 */
    static QStringList candidateModelDirs();
    static QString resolvedModelDir();

private:
    struct Impl;
    Impl     *d;
    AppConfig m_cfg;
    bool      m_ready       = false;
    bool      m_mock        = false;
    int       m_featureSize = 0;
    QString   m_error;
    QString   m_modelDir;

    /** 把各种格式的 QImage 统一转成 RGB888（SeetaFace 要求 BGR/灰度，转换在 cpp 里做） */
    QImage toRgb888(const QImage &image) const;
};

#endif // FACEENGINE_H
