#ifndef FACEWIDGET_H
#define FACEWIDGET_H

// ============================================================================
//  facewidget.h - 摄像头预览 + 人脸框叠加显示
//
//  功能：
//   * 等比缩放显示摄像头画面，黑边居中
//   * 绘制人脸框（识别成功绿色 / 陌生人橙色）、关键点、姓名标签
//   * 顶部状态条、左下角提示、右下角识别耗时
//   * 未识别时显示“请正对摄像头”提示
// ============================================================================

#include <QElapsedTimer>
#include <QImage>
#include <QPixmap>
#include <QRect>
#include <QString>
#include <QWidget>

class FaceWidget : public QWidget
{
    Q_OBJECT
public:
    explicit FaceWidget(QWidget *parent = nullptr);

    void setFrame(const QImage &frame);
    void setFaceRect(const QRect &rect);
    void setFaceCount(int n);
    void setRecognition(bool matched, const QString &name, float score);
    void setHint(const QString &hint);
    void setPlaceholder(const QString &text);

    /** 当前显示的原始帧（用于“拍照录入”取图） */
    QImage currentFrame() const { return m_frame; }

    QSize sizeHint() const override { return QSize(640, 480); }
    QSize minimumSizeHint() const override { return QSize(320, 240); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void timerEvent(QTimerEvent *event) override;

private:
    QImage  m_frame;
    QRect   m_faceRect;
    int     m_faceCount = 0;
    bool    m_matched = false;
    QString m_name;
    float   m_score = 0.f;
    QString m_hint;
    QString m_placeholder = QStringLiteral("摄像头未启动");
    QElapsedTimer m_clock;
};

#endif // FACEWIDGET_H
