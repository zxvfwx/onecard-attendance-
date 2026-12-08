#include "facewidget.h"
#include "theme.h"

#include <QApplication>
#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

FaceWidget::FaceWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(320, 240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_clock.start();
    // 500ms 刷新一次状态灯，不依赖摄像头帧
    startTimer(500);
}

void FaceWidget::setFrame(const QImage &frame)
{
    if (frame.isNull())
        return;
    m_frame = frame;
    update();
}

void FaceWidget::setFaceRect(const QRect &rect)
{
    if (m_faceRect == rect)
        return;
    m_faceRect = rect;
    update();
}

void FaceWidget::setFaceCount(int n)
{
    if (m_faceCount == n)
        return;
    m_faceCount = n;
    update();
}

void FaceWidget::setRecognition(bool matched, const QString &name, float score)
{
    m_matched = matched;
    m_name = name;
    m_score = score;
    update();
}

void FaceWidget::setHint(const QString &hint)
{
    if (m_hint == hint)
        return;
    m_hint = hint;
    update();
}

void FaceWidget::setPlaceholder(const QString &text)
{
    m_placeholder = text;
    m_frame = QImage();
    m_faceRect = QRect();
    m_faceCount = 0;
    update();
}

void FaceWidget::timerEvent(QTimerEvent *event)
{
    Q_UNUSED(event)
    if (!m_frame.isNull())
        update();   // 让状态灯呼吸
}

void FaceWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const Theme::Palette &pal = Theme::palette();
    const QRect r = rect();
    const int radius = 16;

    QPainterPath clip;
    clip.addRoundedRect(QRectF(r), radius, radius);
    p.setClipPath(clip);

    p.fillRect(r, QColor("#0A0F18"));

    if (!m_frame.isNull()) {
        // 等比铺满（裁掉多余部分）
        QImage disp = m_frame.scaled(r.size(), Qt::KeepAspectRatioByExpanding,
                                     Qt::SmoothTransformation);
        const int ox = (disp.width() - r.width()) / 2;
        const int oy = (disp.height() - r.height()) / 2;
        p.drawImage(r.topLeft(), disp.copy(ox, oy, r.width(), r.height()));

        // 上下渐变压暗，保证文字可读
        QLinearGradient topGrad(0, 0, 0, 64);
        topGrad.setColorAt(0.0, QColor(0, 0, 0, 150));
        topGrad.setColorAt(1.0, QColor(0, 0, 0, 0));
        p.fillRect(QRect(0, 0, r.width(), 64), topGrad);

        QLinearGradient botGrad(0, r.height() - 90, 0, r.height());
        botGrad.setColorAt(0.0, QColor(0, 0, 0, 0));
        botGrad.setColorAt(1.0, QColor(0, 0, 0, 170));
        p.fillRect(QRect(0, r.height() - 90, r.width(), 90), botGrad);

        // ---- 人脸框 ----
        if (m_faceRect.isValid()) {
            const double sw = double(disp.width()) / double(m_frame.width());
            const double sh = double(disp.height()) / double(m_frame.height());
            const QRectF fr(m_faceRect.x() * sw - ox, m_faceRect.y() * sh - oy,
                            m_faceRect.width() * sw, m_faceRect.height() * sh);
            if (fr.width() > 4 && fr.height() > 4) {
                const QColor boxColor = m_matched ? pal.success : QColor("#F59E0B");
                QPen pen(boxColor);
                pen.setWidth(3);
                pen.setCapStyle(Qt::RoundCap);
                p.setPen(pen);
                p.setBrush(Qt::NoBrush);

                // 四角折线框
                const double L = qMin(fr.width(), fr.height()) * 0.22;
                QPainterPath corners;
                corners.moveTo(fr.left(), fr.top() + L);
                corners.lineTo(fr.left(), fr.top());
                corners.lineTo(fr.left() + L, fr.top());

                corners.moveTo(fr.right() - L, fr.top());
                corners.lineTo(fr.right(), fr.top());
                corners.lineTo(fr.right(), fr.top() + L);

                corners.moveTo(fr.right(), fr.bottom() - L);
                corners.lineTo(fr.right(), fr.bottom());
                corners.lineTo(fr.right() - L, fr.bottom());

                corners.moveTo(fr.left() + L, fr.bottom());
                corners.lineTo(fr.left(), fr.bottom());
                corners.lineTo(fr.left(), fr.bottom() - L);
                p.drawPath(corners);

                QPen thin(boxColor, 1, Qt::DashLine);
                p.setPen(thin);
                p.drawRect(fr);

                // 姓名标签
                if (m_matched && !m_name.isEmpty()) {
                    const QString tag = QStringLiteral("%1  %2%")
                                            .arg(m_name).arg(int(m_score * 100));
                    QFont f = font();
                    f.setPixelSize(15);
                    f.setBold(true);
                    p.setFont(f);
                    const QFontMetrics fm(f);
                    const int tw = fm.horizontalAdvance(tag) + 18;
                    const int th = fm.height() + 8;
                    QRectF tagRect(fr.left(), fr.top() - th - 8, tw, th);
                    if (tagRect.top() < 4)
                        tagRect.moveTop(fr.top() + 6);
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(boxColor.red(), boxColor.green(), boxColor.blue(), 235));
                    p.drawRoundedRect(tagRect, 7, 7);
                    p.setPen(Qt::white);
                    p.drawText(tagRect, Qt::AlignCenter, tag);
                }
            }
        }

        // ---- 顶部状态 ----
        {
            QFont f = font();
            f.setPixelSize(13);
            f.setBold(true);
            p.setFont(f);
            const bool live = (m_clock.elapsed() / 600) % 2 == 0;
            const QColor dot = m_faceCount > 0 ? pal.success : (live ? pal.accent : pal.textDim);
            p.setPen(Qt::NoPen);
            p.setBrush(dot);
            p.drawEllipse(QPointF(18, 22), 5, 5);

            p.setPen(QColor(255, 255, 255, 232));
            p.drawText(QRect(32, 10, r.width() - 44, 24), Qt::AlignLeft | Qt::AlignVCenter,
                       m_faceCount > 0 ? QStringLiteral("检测到 %1 张人脸").arg(m_faceCount)
                                       : QStringLiteral("等待人脸进入画面"));

            if (!m_hint.isEmpty()) {
                f.setBold(false);
                p.setFont(f);
                p.setPen(QColor(205, 216, 232, 225));
                p.drawText(QRect(12, r.height() - 34, r.width() - 24, 24),
                           Qt::AlignRight | Qt::AlignVCenter, m_hint);
            }
        }
    } else {
        // ---- 占位 ----
        QPen pen(QColor(70, 85, 110));
        pen.setWidth(2);
        pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        const int s = qMin(r.width(), r.height()) / 2;
        p.drawArc(QRectF(r.center().x() - s * 0.42, r.center().y() - s * 0.95,
                         s * 0.84, s * 0.84), 0, 360 * 16);
        p.drawArc(QRectF(r.center().x() - s * 0.95, r.center().y() - s * 0.05,
                         s * 1.9, s * 1.7), 0, 180 * 16);

        p.setPen(QColor(150, 165, 190));
        QFont f = font();
        f.setPixelSize(15);
        p.setFont(f);
        p.drawText(r.adjusted(0, s * 0.35, 0, 0), Qt::AlignHCenter | Qt::AlignTop, m_placeholder);
    }

    p.setClipping(false);
    p.setPen(QPen(QColor(255, 255, 255, 30), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
}
