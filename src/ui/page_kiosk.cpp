#include "page_kiosk.h"
#include "facewidget.h"
#include "theme.h"
#include "icons.h"
#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"
#include "device/cameracheck.h"
#include "device/cardreader.h"
#include "face/faceengine.h"
#include "service/attendance_service.h"
#include "service/card_service.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFileInfo>
#include <QCamera>
#include <QCameraImageCapture>
#include <QCameraInfo>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QRandomGenerator>
#include <QShortcut>
#include <QShowEvent>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QLabel *label(const QString &text, const QString &obj = QString(),
              Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter)
{
    QLabel *l = new QLabel(text);
    if (!obj.isEmpty())
        l->setObjectName(obj);
    l->setAlignment(align);
    return l;
}

QFrame *vline()
{
    QFrame *f = new QFrame;
    f->setFrameShape(QFrame::VLine);
    f->setFixedWidth(1);
    f->setStyleSheet(QStringLiteral("background:%1; border:none;").arg(Theme::palette().border.name()));
    return f;
}

/** 生成一个统计卡片 */
QWidget *statCard(Icons::Glyph glyph, const QColor &color, const QString &title,
                  QLabel **valueOut, const QString &hint = QString())
{
    QFrame *card = new QFrame;
    card->setObjectName(QStringLiteral("StatCard"));
    QVBoxLayout *v = new QVBoxLayout(card);
    v->setContentsMargins(16, 14, 16, 14);
    v->setSpacing(6);

    QHBoxLayout *head = new QHBoxLayout;
    head->setSpacing(8);
    QLabel *icon = new QLabel;
    icon->setPixmap(Icons::pixmap(glyph, 18, color));
    icon->setFixedSize(18, 18);
    QLabel *t = label(title, QStringLiteral("DimSmall"));
    head->addWidget(icon);
    head->addWidget(t);
    head->addStretch(1);
    v->addLayout(head);

    QLabel *value = label(QStringLiteral("0"), QStringLiteral("BigNumber"));
    value->setStyleSheet(QStringLiteral("font-size:28px; font-weight:700; color:%1;")
                             .arg(color.name()));
    v->addWidget(value);

    if (!hint.isEmpty()) {
        QLabel *h = label(hint, QStringLiteral("DimSmall"));
        v->addWidget(h);
    } else {
        v->addSpacing(14);
    }

    if (valueOut)
        *valueOut = value;
    return card;
}

} // namespace

// ============================================================================
//  构造
// ============================================================================

PageKiosk::PageKiosk(QWidget *parent)
    : QWidget(parent)
{
    buildUi();

    // 读卡器
    m_reader = new CardReader(this);
    connect(m_reader, &CardReader::swipe, this, &PageKiosk::onCardSwipe);
    connect(m_reader, &CardReader::stateChanged, this,
            [this](ReaderState st, const QString &text) {
                onReaderStateChanged(int(st), text);
            });
    connect(m_reader, &CardReader::errorOccurred, this, [this](const QString &msg) {
        if (m_cameraStatus)
            m_cameraStatus->setText(msg);
    });

    const AppConfig cfg = AppContext::instance().config();
    if (cfg.deviceMode == QStringLiteral("simulate")) {
        m_reader->open(QStringLiteral("-"), cfg.baudRate);
    } else {
        m_reader->open(cfg.serialPort, cfg.baudRate);
    }
    // open() 可能在 connect 之前就完成了，这里再同步一次读卡器状态显示
    onReaderStateChanged(int(m_reader->state()), m_reader->stateText());

    // 统计刷新
    m_statsTimer = new QTimer(this);
    m_statsTimer->setInterval(3000);
    connect(m_statsTimer, &QTimer::timeout, this, &PageKiosk::updateStats);
    m_statsTimer->start();

    // 结果卡片自动收起
    m_resultTimer = new QTimer(this);
    m_resultTimer->setSingleShot(true);
    m_resultTimer->setInterval(8000);
    connect(m_resultTimer, &QTimer::timeout, this, [this]() {
        if (!m_resultCard)
            return;
        QPropertyAnimation *anim = new QPropertyAnimation(m_resultCard, "maximumHeight", this);
        anim->setDuration(320);
        anim->setStartValue(m_resultCard->height());
        anim->setEndValue(0);
        anim->setEasingCurve(QEasingCurve::InOutCubic);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    });

    // 空格 = 模拟刷卡（没有硬件时非常方便）
    QShortcut *swipeShortcut = new QShortcut(QKeySequence(Qt::Key_Space), this);
    swipeShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(swipeShortcut, &QShortcut::activated, this, &PageKiosk::onSimulateSwipe);

    updateStats();

    // 构造函数里窗口尚未显示，这里用队列调用延迟启动摄像头，
    // 保证 showEvent 之后才真正打开设备
    QMetaObject::invokeMethod(this, "startCamera", Qt::QueuedConnection);
}

PageKiosk::~PageKiosk()
{
    stopCamera();
    if (m_worker)
        m_worker->stopWorker();
}

// ============================================================================
//  界面
// ============================================================================

QWidget *PageKiosk::buildLeftPanel()
{
    QWidget *panel = new QWidget;
    panel->setObjectName(QStringLiteral("PageRoot"));
    QVBoxLayout *v = new QVBoxLayout(panel);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(14);

    // ---- 摄像头卡片 ----
    QFrame *camCard = new QFrame;
    camCard->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *cv = new QVBoxLayout(camCard);
    cv->setContentsMargins(14, 14, 14, 14);
    cv->setSpacing(10);

    QHBoxLayout *camHead = new QHBoxLayout;
    camHead->setSpacing(10);
    QLabel *camIcon = new QLabel;
    camIcon->setPixmap(Icons::pixmap(Icons::Glyph::Camera, 20, Theme::palette().primary));
    camIcon->setFixedSize(20, 20);
    camHead->addWidget(camIcon);
    camHead->addWidget(label(QStringLiteral("人脸识别打卡"), QStringLiteral("H3")));
    camHead->addStretch(1);

    m_modeBadge = label(QStringLiteral("初始化中"), QStringLiteral("PillDim"));
    camHead->addWidget(m_modeBadge);
    cv->addLayout(camHead);

    m_faceView = new FaceWidget;
    m_faceView->setMinimumHeight(260);
    cv->addWidget(m_faceView, 1);

    // 摄像头状态行
    QHBoxLayout *statusRow = new QHBoxLayout;
    statusRow->setSpacing(8);
    m_cameraStatus = label(QStringLiteral("摄像头未启动"), QStringLiteral("DimSmall"));
    statusRow->addWidget(m_cameraStatus);

    QLabel *sep = new QLabel(QStringLiteral("·"));
    sep->setObjectName(QStringLiteral("DimSmall"));
    statusRow->addWidget(sep);

    m_readerStatus = label(QStringLiteral("读卡器未连接"), QStringLiteral("DimSmall"));
    statusRow->addWidget(m_readerStatus);
    statusRow->addStretch(1);

    m_photoBtn = new QPushButton(QStringLiteral("照片识别"));
    m_photoBtn->setObjectName(QStringLiteral("Primary"));
    m_photoBtn->setCursor(Qt::PointingHandCursor);
    m_photoBtn->setVisible(true);
    m_photoBtn->setToolTip(QStringLiteral("用 sample/demo_face.jpg 这张照片跑一次人脸识别打卡\n"
                                          "（没有摄像头时也能演示刷脸流程）"));
    connect(m_photoBtn, &QPushButton::clicked, this, &PageKiosk::onPhotoRecognize);
    statusRow->addWidget(m_photoBtn);

    QPushButton *simBtn = new QPushButton(QStringLiteral("模拟刷卡 (空格)"));
    simBtn->setObjectName(QStringLiteral("Ghost"));
    simBtn->setCursor(Qt::PointingHandCursor);
    simBtn->setIcon(Icons::icon(Icons::Glyph::Card, Theme::palette().textDim));
    connect(simBtn, &QPushButton::clicked, this, &PageKiosk::onSimulateSwipe);
    statusRow->addWidget(simBtn);

    QPushButton *manualBtn = new QPushButton(QStringLiteral("人工补卡"));
    manualBtn->setObjectName(QStringLiteral("Ghost"));
    manualBtn->setCursor(Qt::PointingHandCursor);
    manualBtn->setIcon(Icons::icon(Icons::Glyph::Edit, Theme::palette().textDim));
    connect(manualBtn, &QPushButton::clicked, this, &PageKiosk::onManualPunch);
    statusRow->addWidget(manualBtn);

    cv->addLayout(statusRow);
    v->addWidget(camCard, 1);

    // ---- 结果卡片 ----
    m_resultCard = new QFrame;
    m_resultCard->setObjectName(QStringLiteral("Card"));
    m_resultCard->setMaximumHeight(0);
    QHBoxLayout *rv = new QHBoxLayout(m_resultCard);
    rv->setContentsMargins(20, 16, 20, 16);
    rv->setSpacing(16);

    m_resultBadge = label(QStringLiteral("✓"), QStringLiteral("PillOk"));
    m_resultBadge->setFixedSize(52, 52);
    m_resultBadge->setAlignment(Qt::AlignCenter);
    m_resultBadge->setStyleSheet(QStringLiteral(
        "background:%1; color:#FFFFFF; border-radius:26px; font-size:24px; font-weight:700;")
        .arg(Theme::palette().success.name()));
    rv->addWidget(m_resultBadge);

    QVBoxLayout *rtext = new QVBoxLayout;
    rtext->setSpacing(2);
    m_resultTitle = label(QStringLiteral("请面对摄像头"), QStringLiteral("H2"));
    m_resultName = label(QString(), QStringLiteral("DimSmall"));
    m_resultDetail = label(QString(), QStringLiteral("Dim"));
    m_resultDetail->setWordWrap(true);
    rtext->addWidget(m_resultTitle);
    rtext->addWidget(m_resultName);
    rtext->addWidget(m_resultDetail);
    rv->addLayout(rtext, 1);
    v->addWidget(m_resultCard);

    return panel;
}

QWidget *PageKiosk::buildRightPanel()
{
    QWidget *panel = new QWidget;
    panel->setObjectName(QStringLiteral("PageRoot"));
    panel->setFixedWidth(360);
    QVBoxLayout *v = new QVBoxLayout(panel);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(14);

    // ---- 今日概览 ----
    QFrame *statsCard = new QFrame;
    statsCard->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *sv = new QVBoxLayout(statsCard);
    sv->setContentsMargins(16, 14, 16, 14);
    sv->setSpacing(12);

    QHBoxLayout *sh = new QHBoxLayout;
    sh->addWidget(label(QStringLiteral("今日概览"), QStringLiteral("H3")));
    sh->addStretch(1);
    QLabel *today = label(QDate::currentDate().toString(QStringLiteral("M月d日")),
                          QStringLiteral("DimSmall"));
    sh->addWidget(today);
    sv->addLayout(sh);

    QGridLayout *grid = new QGridLayout;
    grid->setSpacing(10);

    QWidget *c1 = statCard(Icons::Glyph::Check, Theme::palette().success,
                           QStringLiteral("已签到"), &m_statIn, QStringLiteral("人"));
    QWidget *c2 = statCard(Icons::Glyph::Clock, Theme::palette().warning,
                           QStringLiteral("迟到"), &m_statLate, QStringLiteral("人"));
    QWidget *c3 = statCard(Icons::Glyph::Warning, Theme::palette().danger,
                           QStringLiteral("未签到"), &m_statAbsent, QStringLiteral("人"));
    QWidget *c4 = statCard(Icons::Glyph::Card, Theme::palette().primary,
                           QStringLiteral("今日消费"), &m_statMeal, QStringLiteral("笔"));
    grid->addWidget(c1, 0, 0);
    grid->addWidget(c2, 0, 1);
    grid->addWidget(c3, 1, 0);
    grid->addWidget(c4, 1, 1);
    sv->addLayout(grid);

    // 金额行
    QFrame *moneyRow = new QFrame;
    moneyRow->setStyleSheet(QStringLiteral(
        "background:%1; border-radius:10px;").arg(Theme::palette().surfaceAlt.name()));
    QHBoxLayout *ml = new QHBoxLayout(moneyRow);
    ml->setContentsMargins(14, 10, 14, 10);

    QVBoxLayout *mL = new QVBoxLayout;
    mL->setSpacing(0);
    mL->addWidget(label(QStringLiteral("食堂营业额"), QStringLiteral("DimSmall")));
    m_statMealAmount = label(QStringLiteral("￥0.00"), QStringLiteral("H3"));
    mL->addWidget(m_statMealAmount);
    ml->addLayout(mL);
    ml->addStretch(1);
    ml->addWidget(vline());
    ml->addSpacing(10);

    QVBoxLayout *mR = new QVBoxLayout;
    mR->setSpacing(0);
    mR->addWidget(label(QStringLiteral("充值金额"), QStringLiteral("DimSmall")));
    m_statTopup = label(QStringLiteral("￥0.00"), QStringLiteral("H3"));
    mR->addWidget(m_statTopup);
    ml->addLayout(mR);
    sv->addWidget(moneyRow);

    v->addWidget(statsCard);

    // ---- 最近动态 ----
    QFrame *feedCard = new QFrame;
    feedCard->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *fv = new QVBoxLayout(feedCard);
    fv->setContentsMargins(16, 14, 16, 14);
    fv->setSpacing(10);

    QHBoxLayout *fh = new QHBoxLayout;
    fh->addWidget(label(QStringLiteral("实时动态"), QStringLiteral("H3")));
    fh->addStretch(1);
    QPushButton *moreBtn = new QPushButton(QStringLiteral("查看全部"));
    moreBtn->setObjectName(QStringLiteral("Ghost"));
    moreBtn->setCursor(Qt::PointingHandCursor);
    moreBtn->setStyleSheet(QStringLiteral("font-size:12px; padding:4px 10px;"));
    connect(moreBtn, &QPushButton::clicked, this, [this]() { emit requestNavigate(3); });
    fh->addWidget(moreBtn);
    fv->addLayout(fh);

    m_feed = new QListWidget;
    m_feed->setSelectionMode(QAbstractItemView::NoSelection);
    m_feed->setFocusPolicy(Qt::NoFocus);
    m_feed->setFrameShape(QFrame::NoFrame);
    m_feed->setStyleSheet(QStringLiteral("background:transparent; border:none;"));
    m_feed->setWordWrap(true);
    fv->addWidget(m_feed, 1);

    v->addWidget(feedCard, 1);
    return panel;
}

void PageKiosk::buildUi()
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 20);
    root->setSpacing(0);

    QHBoxLayout *cols = new QHBoxLayout;
    cols->setSpacing(16);
    cols->addWidget(buildLeftPanel(), 1);
    cols->addWidget(buildRightPanel());
    root->addLayout(cols, 1);
}

// ============================================================================
//  统计 / 动态
// ============================================================================

void PageKiosk::updateStats()
{
    const DashboardStats s = Database::instance().dashboardStats(Utils::todayDate());
    if (m_statIn)         m_statIn->setText(QString::number(s.clockedIn));
    if (m_statLate)       m_statLate->setText(QString::number(s.lateCount));
    if (m_statAbsent)     m_statAbsent->setText(QString::number(s.absentCount));
    if (m_statMeal)       m_statMeal->setText(QString::number(s.mealCount));
    if (m_statMealAmount) m_statMealAmount->setText(QStringLiteral("￥") + QString::number(s.mealAmount, 'f', 2));
    if (m_statTopup)      m_statTopup->setText(QStringLiteral("￥") + QString::number(s.topUpAmount, 'f', 2));
}

void PageKiosk::appendFeed(const QString &text, const QString &time, int kind)
{
    if (!m_feed)
        return;
    const Theme::Palette &p = Theme::palette();
    const QColor dot = kind == 0 ? p.success : (kind == 1 ? p.warning : p.danger);

    QString html = QStringLiteral(
        "<div style='padding:2px 0;'>"
        "<span style='color:%1;'>●</span> "
        "<span style='color:%2; font-size:12px;'>%3</span> "
        "<span style='color:%4;'>%5</span></div>")
        .arg(dot.name(), p.textDim.name(), time, p.text.name(), text.toHtmlEscaped());

    QListWidgetItem *item = new QListWidgetItem;
    QLabel *lbl = new QLabel(html);
    lbl->setWordWrap(true);
    lbl->setTextFormat(Qt::RichText);
    item->setSizeHint(QSize(0, 34));
    m_feed->insertItem(0, item);
    m_feed->setItemWidget(item, lbl);
    while (m_feed->count() > 40)
        delete m_feed->takeItem(m_feed->count() - 1);
}

void PageKiosk::showResult(const QString &title, const QString &name, const QString &detail,
                           int kind)
{
    if (!m_resultCard)
        return;

    // 提示音：成功一声短"嘀"，警告两声，失败一声长"嘟"
    // （用系统提示音实现，不引入额外音频依赖）
    switch (kind) {
    case 0:   // 成功
        QApplication::beep();
        break;
    case 1:   // 警告（迟到/重复）
        QApplication::beep();
        QTimer::singleShot(140, []() { QApplication::beep(); });
        break;
    default:  // 失败
        QApplication::beep();
        QTimer::singleShot(90, []() { QApplication::beep(); });
        QTimer::singleShot(180, []() { QApplication::beep(); });
        break;
    }
    const Theme::Palette &p = Theme::palette();
    QColor c = p.success;
    QString glyph = QStringLiteral("✓");
    if (kind == 1) { c = p.warning; glyph = QStringLiteral("!"); }
    if (kind == 2) { c = p.danger;  glyph = QStringLiteral("✕"); }

    m_resultBadge->setText(glyph);
    m_resultBadge->setStyleSheet(QStringLiteral(
        "background:%1; color:#FFFFFF; border-radius:26px; font-size:%2; font-weight:700;")
        .arg(c.name(), kind == 0 ? QStringLiteral("24px") : QStringLiteral("22px")));
    m_resultTitle->setText(title);
    m_resultTitle->setStyleSheet(QStringLiteral("font-size:19px; font-weight:700; color:%1;")
                                     .arg(c.name()));
    m_resultName->setText(name);
    m_resultDetail->setText(detail);

    // 展开动画。
    // sizeHint() 对“自动换行的 QLabel”常常偏小，导致卡片底部被裁掉，
    // 所以这里用控件内容高度算一个足够大的目标值，再留一点内边距。
    m_resultCard->setMaximumHeight(0);
    m_resultCard->ensurePolished();
    int target = m_resultCard->sizeHint().height();
    if (m_resultDetail && m_resultDetail->heightForWidth(m_resultCard->width()) > 0)
        target = qMax(target, m_resultDetail->heightForWidth(m_resultCard->width()) + 90);
    // 结果卡片高度封顶，避免它变高时把摄像头预览挤变形
    target = qBound(96, target, 168);

    QPropertyAnimation *anim = new QPropertyAnimation(m_resultCard, "maximumHeight", m_resultCard);
    anim->setDuration(260);
    anim->setStartValue(0);
    anim->setEndValue(target);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->start(QAbstractAnimation::DeleteWhenStopped);

    m_resultTimer->start();
}

// ============================================================================
//  人脸识别流水线
// ============================================================================

void PageKiosk::ensureWorker()
{
    if (m_worker)
        return;

    // CameraWorker 自身派生自 QThread：线程里跑事件循环做识别，
    // 主线程采集到的每一帧通过队列信号投递进去。
    m_worker = new CameraWorker(this);
    m_worker->setEngine(AppContext::instance().faceEngine());
    m_worker->setConfig(AppContext::instance().config());

    connect(m_worker, &CameraWorker::frameReady, this, &PageKiosk::onWorkerFrame);
    connect(m_worker, &CameraWorker::recognize, this, &PageKiosk::onRecognize);

    // 特征库/模拟头像必须由主线程从数据库取出后投递给工作线程
    pushGalleryToWorker();

    // 人脸库定时自查：
    //   工作线程持有的特征库是主线程推过去的快照，如果程序运行期间
    //   在别处（比如 --enroll-photo 命令行、另一个实例）新录了人脸，
    //   当前进程是感知不到的，会一直报"还没有员工录入人脸"。
    //   这里每隔几秒比对一次指纹，变了就重新推送。
    if (!m_galleryTimer) {
        m_galleryTimer = new QTimer(this);
        m_galleryTimer->setInterval(4000);
        connect(m_galleryTimer, &QTimer::timeout, this, [this]() {
            if (!m_worker)
                return;
            const FaceFeatureList feats = Database::instance().allFaceFeatures();
            qint64 sig = qint64(feats.size()) * 1000003;
            for (const auto &f : feats)
                sig = sig * 31 + f.first * 7 + f.second.size();
            if (sig == m_gallerySig)
                return;
            m_gallerySig = sig;
            pushGalleryToWorker();
            qInfo() << "[Kiosk] 人脸库已更新，共" << feats.size() << "条";
        });
        m_galleryTimer->start();
    }

    // 启动工作线程：run() 内部会完成初始化并进入事件循环
    m_worker->start();
}

void PageKiosk::pushGalleryToWorker()
{
    if (!m_worker)
        return;
    const FaceFeatureList features = Database::instance().allFaceFeatures();

    qint64 sig = qint64(features.size()) * 1000003;
    for (const auto &f : features)
        sig = sig * 31 + f.first * 7 + f.second.size();
    m_gallerySig = sig;

    const EmployeeList employees = Database::instance().employees(QString(), false);
    QMetaObject::invokeMethod(m_worker, "setGallery", Qt::QueuedConnection,
                              Q_ARG(FaceFeatureList, features),
                              Q_ARG(EmployeeList, employees));

    // 模拟画面头像：随机挑一个已录入人脸的员工照片
    QPixmap avatar;
    QString avatarName;
    QStringList candidates;
    const QString dbDir = QFileInfo(Database::instance().databasePath()).absolutePath();
    for (const Employee &e : employees) {
        if (!e.hasFace || e.facePath.isEmpty())
            continue;
        const QString path = QDir::isAbsolutePath(e.facePath)
                                 ? e.facePath
                                 : dbDir + QLatin1Char('/') + e.facePath;
        if (QFileInfo::exists(path))
            candidates << path + QLatin1Char('\n') + e.name;
    }
    if (!candidates.isEmpty()) {
        const int idx = QRandomGenerator::global()->bounded(candidates.size());
        const QStringList parts = candidates.at(idx).split(QLatin1Char('\n'));
        const QImage img(parts.at(0));
        if (!img.isNull()) {
            avatar = QPixmap::fromImage(img.scaled(240, 240, Qt::KeepAspectRatio,
                                                   Qt::SmoothTransformation));
            avatarName = parts.at(1);
        }
    }
    QMetaObject::invokeMethod(m_worker, "setSimulatorAvatar", Qt::QueuedConnection,
                              Q_ARG(QImage, avatar.toImage()), Q_ARG(QString, avatarName));
}

void PageKiosk::onWorkerFrame(const QImage &frame, const QRect &faceRect, int faceCount,
                              bool matched, const QString &name, float score)
{
    if (!m_active || !m_faceView)
        return;
    m_faceView->setFrame(frame);
    m_faceView->setFaceRect(faceRect);
    m_faceView->setFaceCount(faceCount);
    if (matched)
        m_faceView->setRecognition(true, name, score);
    else
        m_faceView->setRecognition(false, QString(), score);

    // 调试用逐帧日志：设置环境变量 ATTENDANCE_FACE_LOG=1 后，
    // 每秒打印一次当前识别状态，方便排查"画面正常但打不上卡"。
    if (qEnvironmentVariableIsSet("ATTENDANCE_FACE_LOG")) {
        static qint64 lastLog = 0;
        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        if (nowMs - lastLog > 1000) {
            lastLog = nowMs;
            std::printf("[Face] faceCount=%d matched=%d name=%s score=%.4f\n",
                        faceCount, matched ? 1 : 0,
                        name.isEmpty() ? "-" : name.toUtf8().constData(),
                        double(score));
            std::fflush(stdout);
        }
    }

    m_inflight = false;
}

void PageKiosk::onRecognize(const RecognitionResult &result)
{
    if (!m_active)
        return;

    if (!result.valid) {
        m_faceView->setHint(result.hint);
        return;
    }
    m_faceView->setHint(result.hint);

    if (!result.accepted)
        return;   // 还没通过防抖，不触发业务

    if (!result.matched) {
        showResult(QStringLiteral("未识别到已登记员工"),
                   QString(),
                   QStringLiteral("请正对摄像头；新员工请先在「员工与发卡」页面录入人脸"),
                   2);
        appendFeed(QStringLiteral("陌生人刷脸，未匹配到员工"), Utils::timeText(QTime::currentTime()), 2);
        return;
    }

    const PunchResult pr = AttendanceService::punch(result.employee, VerifySource::Face,
                                                    double(result.score));
    if (!pr.ok) {
        const int kind = pr.duplicate ? 1 : 2;
        showResult(pr.title, QStringLiteral("%1 · %2").arg(pr.employee.name, pr.employee.empNo),
                   pr.message, kind);
        appendFeed(QStringLiteral("%1：%2").arg(pr.employee.name, pr.title),
                   Utils::timeText(QTime::currentTime()), kind);
        return;
    }

    const int kind = (pr.late || pr.earlyLeave) ? 1 : 0;
    showResult(pr.title,
               QStringLiteral("%1 · %2 · %3")
                   .arg(pr.employee.name, pr.employee.empNo, pr.employee.department),
               pr.message + QStringLiteral("\n识别相似度 %1%").arg(int(result.score * 100)),
               kind);
    appendFeed(QStringLiteral("%1 %2（人脸 %3%）")
                   .arg(pr.employee.name, pr.title).arg(int(result.score * 100)),
               Utils::timeText(QTime::currentTime()), kind);
    updateStats();
}

// ============================================================================
//  刷卡
// ============================================================================

void PageKiosk::onCardSwipe(const CardSwipe &swipe)
{
    const AppConfig cfg = AppContext::instance().config();

    Employee emp;
    if (!Database::instance().employeeByCard(swipe.cardNo, &emp)) {
        showResult(QStringLiteral("未绑定的卡片"),
                   QStringLiteral("卡号 %1").arg(swipe.cardNo),
                   QStringLiteral("该卡尚未绑定员工，请到「员工与发卡」页面发卡"),
                   2);
        appendFeed(QStringLiteral("未知卡号 %1 刷卡").arg(swipe.cardNo),
                   Utils::timeText(QTime::currentTime()), 2);
        return;
    }

    m_lastSwipeCard = swipe.cardNo;

    // 先打卡，再看是否要消费
    const PunchResult pr = AttendanceService::punch(emp, VerifySource::Card, 0.0);

    QString detail;
    QString title;
    int kind = 0;

    if (pr.ok) {
        title = pr.title;
        detail = pr.message;
        kind = (pr.late || pr.earlyLeave) ? 1 : 0;
    } else if (pr.duplicate) {
        title = QStringLiteral("再次刷卡");
        detail = pr.message;
        kind = 1;
    } else {
        title = pr.title;
        detail = pr.message;
        kind = 2;
    }

    // 打卡完成后紧接着扣餐费（同一餐次当天只扣一次）
    const QString meal = CardService::currentMealName();
    const CardResult cr = CardService::consumeByMeal(emp, meal);
    if (cr.ok) {
        title += QStringLiteral(" · ") + cr.title;
        detail += QStringLiteral("\n%1 %2，余额 %3")
                      .arg(meal, Utils::centToMoney(cr.amountCent),
                           Utils::centToMoney(cr.balanceCent));
    } else if (cr.title == QStringLiteral("余额不足")
               || cr.title == QStringLiteral("重复消费")) {
        detail += QStringLiteral("\n食堂：") + cr.message;
        if (kind == 0)
            kind = 1;
    }
    // 其它错误（例如超额）忽略，不打断打卡流程

    showResult(title,
               QStringLiteral("%1 · %2 · 卡号 %3")
                   .arg(emp.name, emp.empNo, swipe.cardNo),
               detail, kind);
    appendFeed(QStringLiteral("%1 刷卡%2").arg(emp.name, cr.ok ? (QStringLiteral("消费 ") + meal) : QString()),
               Utils::timeText(QTime::currentTime()), kind);
    updateStats();
}

void PageKiosk::onReaderStateChanged(int state, const QString &text)
{
    if (!m_readerStatus)
        return;

    const Theme::Palette &pal = Theme::palette();
    m_readerStatus->setText(QStringLiteral("读卡器：") + text);

    // 用颜色区分：连上=绿，模拟=橙，异常=红，关闭=灰
    QColor c = pal.textDim;
    switch (static_cast<ReaderState>(state)) {
    case ReaderState::Waiting:   c = pal.success; break;
    case ReaderState::Simulated: c = pal.accent;  break;
    case ReaderState::Error:     c = pal.danger;  break;
    case ReaderState::Closed:    c = pal.textDim; break;
    }
    m_readerStatus->setStyleSheet(Theme::textStyle(c, 12));
}

void PageKiosk::onSimulateSwipe()
{
    if (!m_reader)
        return;
    m_reader->simulateSwipe();
}

void PageKiosk::onManualPunch()
{
    // 选择一个员工，按当前时间补卡（用于忘记带卡/摄像头故障）
    const QVector<Employee> emps = Database::instance().employees(QString(), true);
    if (emps.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("暂无在职员工"));
        return;
    }

    QStringList items;
    for (const Employee &e : emps)
        items << QStringLiteral("%1  %2（%3）").arg(e.name, e.empNo, e.department);

    bool ok = false;
    const QString choice = QInputDialog::getItem(this, QStringLiteral("人工补卡"),
                                                 QStringLiteral("请选择员工："), items, 0, false, &ok);
    if (!ok || choice.isEmpty())
        return;
    const int idx = items.indexOf(choice);
    if (idx < 0)
        return;

    const PunchResult pr = AttendanceService::punch(emps.at(idx), VerifySource::Manual, 0.0);
    const int kind = pr.ok ? ((pr.late || pr.earlyLeave) ? 1 : 0) : (pr.duplicate ? 1 : 2);
    showResult(pr.title,
               QStringLiteral("%1 · %2").arg(pr.employee.name, pr.employee.empNo),
               pr.message + QStringLiteral("\n（人工补录）"), kind);
    appendFeed(QStringLiteral("%1 %2（人工补录）").arg(pr.employee.name, pr.title),
               Utils::timeText(QTime::currentTime()), kind);
    updateStats();
}

// ============================================================================
//  照片模式
//
//  背景：某些 Windows 环境下桌面程序拿不到摄像头（DirectShow 返回
//  E_ACCESSDENIED），或者机器上压根没有摄像头。这时人脸识别流程仍然可以
//  用一张图片完整演示：照片当输入 -> 检测 -> 提特征 -> 比对 -> 写考勤。
// ============================================================================

QString PageKiosk::resolvePhotoPath()
{
    const AppConfig cfg = AppContext::instance().config();
    QStringList cands;
    if (!cfg.photoPath.isEmpty())
        cands << cfg.photoPath;

    const QString exeDir = QCoreApplication::applicationDirPath();
    cands << exeDir + QStringLiteral("/sample/demo_face.jpg")
          << exeDir + QStringLiteral("/demo_face.jpg")
          << QDir::currentPath() + QStringLiteral("/sample/demo_face.jpg")
          << QDir::currentPath() + QStringLiteral("/demo_face.jpg");

    for (const QString &c : cands) {
        if (!c.isEmpty() && QFileInfo::exists(c))
            return c;
    }
    return QString();
}

void PageKiosk::enablePhotoMode(const QString &path)
{
    const QString p = path.isEmpty() ? resolvePhotoPath() : path;
    const Theme::Palette &pal = Theme::palette();

    if (p.isEmpty()) {
        if (m_cameraStatus) {
            m_cameraStatus->setText(
                QStringLiteral("照片模式：未找到 sample/demo_face.jpg（见 sample/README.md）"));
            m_cameraStatus->setStyleSheet(Theme::textStyle(pal.danger, 12));
        }
        if (m_faceView)
            m_faceView->setPlaceholder(
                QStringLiteral("没有可用摄像头\n也找不到照片文件\n请把照片放到 sample/demo_face.jpg"));
        return;
    }

    QImage img(p);
    if (img.isNull()) {
        if (m_cameraStatus) {
            m_cameraStatus->setText(QStringLiteral("照片模式：图片读取失败"));
            m_cameraStatus->setStyleSheet(Theme::textStyle(pal.danger, 12));
        }
        return;
    }

    m_photo     = img;
    m_photoPath = p;
    m_cameraRunning = true;

    // 立刻跑一次检测，把脸框画出来（不写考勤）
    QRect  faceRect;
    int    faceCount = 0;
    FaceEngine *eng = AppContext::instance().faceEngine();
    if (eng && eng->isReady()) {
        eng->setConfig(AppContext::instance().config());
        const FaceExtract ex = eng->extract(img);
        if (ex.detected) {
            faceRect  = ex.rect;
            faceCount = ex.faceCount;
        }
    }

    if (m_faceView) {
        m_faceView->setPlaceholder(QString());
        m_faceView->setFrame(img);
        m_faceView->setFaceRect(faceRect);
        m_faceView->setFaceCount(faceCount);
    }
    if (m_photoBtn)
        m_photoBtn->setVisible(true);
    if (m_cameraStatus) {
        m_cameraStatus->setText(
            QStringLiteral("照片模式 · %1").arg(QFileInfo(p).fileName()));
        m_cameraStatus->setStyleSheet(Theme::textStyle(pal.accent, 12));
    }
    if (m_modeBadge)
        m_modeBadge->setText(QStringLiteral("照片模式"));
}

void PageKiosk::onPhotoRecognize()
{
    if (m_photo.isNull())
        return;

    const Theme::Palette &pal = Theme::palette();
    FaceEngine *eng = AppContext::instance().faceEngine();
    if (!eng || !eng->isReady()) {
        showResult(QStringLiteral("人脸引擎未就绪"), QString(),
                   eng ? eng->errorString() : QStringLiteral("模型未加载"), 2);
        return;
    }
    eng->setConfig(AppContext::instance().config());

    const FaceExtract ex = eng->extract(m_photo);
    if (m_faceView) {
        m_faceView->setFrame(m_photo);
        m_faceView->setFaceRect(ex.rect);
        m_faceView->setFaceCount(ex.faceCount);
    }

    if (!ex.detected) {
        if (m_faceView)
            m_faceView->setRecognition(false, QString(), 0.f);
        showResult(QStringLiteral("照片里没有检测到人脸"),
                   QFileInfo(m_photoPath).fileName(), ex.error, 2);
        appendFeed(QStringLiteral("照片中未检测到人脸"),
                   Utils::timeText(QTime::currentTime()), 2);
        return;
    }

    Employee best;
    float    score = 0.f;
    if (!AppContext::instance().findBestMatch(ex.feature, &best, &score)) {
        if (m_faceView)
            m_faceView->setRecognition(false, QString(), 0.f);
        showResult(QStringLiteral("没有可比对的人脸"), QString(),
                   QStringLiteral("请先在「员工」页面给某位员工录入人脸"), 2);
        appendFeed(QStringLiteral("相册为空，无人脸可比对"),
                   Utils::timeText(QTime::currentTime()), 2);
        return;
    }

    if (!eng->isSamePerson(score)) {
        if (m_faceView)
            m_faceView->setRecognition(false, best.name, score);
        showResult(QStringLiteral("未识别到已登记员工"), best.name,
                   QStringLiteral("最相似的是 %1，相似度 %2，低于设定阈值")
                       .arg(best.name)
                       .arg(QString::number(double(score), 'f', 3)),
                   2);
        appendFeed(QStringLiteral("照片比对失败（最高 %1%）").arg(int(score * 100)),
                   Utils::timeText(QTime::currentTime()), 2);
        return;
    }

    if (m_faceView)
        m_faceView->setRecognition(true, best.name, score);

    const PunchResult pr = AttendanceService::punch(best, VerifySource::Face, double(score));
    if (!pr.ok) {
        const int kind = pr.duplicate ? 1 : 2;
        showResult(pr.title,
                   QStringLiteral("%1 · %2").arg(pr.employee.name, pr.employee.empNo),
                   pr.message, kind);
        appendFeed(QStringLiteral("%1：%2").arg(pr.employee.name, pr.title),
                   Utils::timeText(QTime::currentTime()), kind);
        return;
    }

    const int kind = (pr.late || pr.earlyLeave) ? 1 : 0;
    showResult(pr.title,
               QStringLiteral("%1 · %2 · %3")
                   .arg(pr.employee.name, pr.employee.empNo, pr.employee.department),
               pr.message + QStringLiteral("\n识别相似度 %1%").arg(int(score * 100)),
               kind);
    appendFeed(QStringLiteral("%1 %2（照片识别 %3%）")
                   .arg(pr.employee.name, pr.title).arg(int(score * 100)),
               Utils::timeText(QTime::currentTime()), kind);
    Q_UNUSED(pal)
    updateStats();
}

// ============================================================================
//  摄像头控制
// ============================================================================

void PageKiosk::startCamera()
{
    if (m_cameraRunning)
        return;
    if (!m_active)
        return;

    ensureWorker();
    const AppConfig cfg = AppContext::instance().config();
    m_worker->setConfig(cfg);

    // 配置里明确要求「照片模式」时，根本不去碰摄像头
    if (cfg.cameraSource == QStringLiteral("photo")) {
        m_cameraRunning = true;
        enablePhotoMode(cfg.photoPath);
        return;
    }

    const QList<QCameraInfo> cams = QCameraInfo::availableCameras();
    if (cams.isEmpty()) {
        // 没有可用摄像头：先诊断原因，给出用户能照着做的提示，
        // 同时让 worker 跑模拟画面保证流程可演示。
        m_cameraRunning = true;
        const CameraCheck::Result diag = CameraCheck::diagnose();
        m_cameraStatus->setText(diag.reason);
        m_cameraStatus->setStyleSheet(Theme::textStyle(Theme::palette().warning, 12));
        if (m_faceView)
            m_faceView->setPlaceholder(QStringLiteral("摄像头不可用\n%1").arg(diag.reason));
        m_cameraAdvice = diag.advice;
        qWarning() << "[Kiosk] 摄像头不可用:" << diag.reason << diag.advice;
        // 用照片模式顶上，保证人脸流程仍可演示
        enablePhotoMode(QString());
        return;
    }

    m_cameraName = cams.first().description();
    m_camera = new QCamera(cams.first(), this);
    QCameraViewfinderSettings vf;
    vf.setResolution(640, 480);
    m_camera->setViewfinderSettings(vf);

    m_capture = new QCameraImageCapture(m_camera, this);
    m_capture->setCaptureDestination(QCameraImageCapture::CaptureToBuffer);
    m_capture->setBufferFormat(QVideoFrame::Format_Jpeg);

    connect(m_capture, &QCameraImageCapture::imageCaptured,
            this, &PageKiosk::onCameraImageCaptured);
    connect(m_capture, static_cast<void (QCameraImageCapture::*)(int, QCameraImageCapture::Error, const QString &)>(&QCameraImageCapture::error), this,
            [this](int, QCameraImageCapture::Error, const QString &msg) {
                // 这里是最常见的失败点：设备枚举到了，但采集链路建不起来。
                // 用 CameraCheck 诊断出真实原因（隐私开关 / 被占用 / 无设备），
                // 而不是把 Qt 的原始英文错误直接甩给用户。
                const CameraCheck::Result diag = CameraCheck::diagnose();
                if (m_cameraStatus) {
                    m_cameraStatus->setText(diag.reason);
                    m_cameraStatus->setStyleSheet(Theme::textStyle(Theme::palette().warning, 12));
                }
                if (m_faceView)
                    m_faceView->setPlaceholder(QStringLiteral("摄像头不可用\n%1").arg(diag.reason));
                m_cameraAdvice = diag.advice;
                qWarning() << "[Kiosk] 采集失败:" << msg << "| 诊断:" << diag.reason
                           << diag.advice;
                enablePhotoMode(QString());
            });

    m_camera->setCaptureMode(QCamera::CaptureStillImage);

    // 摄像头状态跟踪：ActiveState 表示真正出画面；
    // 如果启动后一直回不到 ActiveState（常见于摄像头被其它程序独占），
    // 就提示用户，让 worker 继续跑模拟画面，保证演示流程不中断。
    connect(m_camera, &QCamera::stateChanged, this, [this](QCamera::State st) {
        if (!m_cameraStatus)
            return;
        if (st == QCamera::ActiveState) {
            m_cameraName = m_cameraName.isEmpty() ? QStringLiteral("已连接") : m_cameraName;
            m_cameraStatus->setText(QStringLiteral("摄像头：%1").arg(m_cameraName));
            m_cameraStatus->setStyleSheet(
                Theme::textStyle(Theme::palette().success, 12));
            if (m_modeBadge)
                m_modeBadge->setText(QStringLiteral("人脸识别中"));
        } else if (st == QCamera::UnloadedState) {
            m_cameraStatus->setText(QStringLiteral("摄像头无法启动（可能被其它程序占用），已使用模拟画面"));
        }
    });
    m_camera->start();

    // 2.5 秒后仍未激活：诊断为具体原因，提示用户，并降级到模拟画面
    QTimer::singleShot(2500, this, [this]() {
        if (m_camera && m_camera->state() != QCamera::ActiveState && m_cameraStatus) {
            const CameraCheck::Result diag = CameraCheck::diagnose();
            m_cameraStatus->setText(diag.reason);
            m_cameraStatus->setStyleSheet(Theme::textStyle(Theme::palette().warning, 12));
            if (m_faceView)
                m_faceView->setPlaceholder(QStringLiteral("摄像头不可用\n%1").arg(diag.reason));
            m_cameraAdvice = diag.advice;
            qWarning() << "[Kiosk] 摄像头不可用:" << diag.reason << diag.advice;
            enablePhotoMode(QString());
        }
    });

    m_captureTimer = new QTimer(this);
    m_captureTimer->setInterval(qMax(100, AppContext::instance().config().recognizeIntervalMs));
    connect(m_captureTimer, &QTimer::timeout, this, [this]() {
        if (!m_camera || !m_capture)
            return;
        if (m_camera->state() != QCamera::ActiveState)
            return;
        if (m_inflight)
            return;
        m_inflight = true;
        m_capture->capture();
    });
    m_captureTimer->start();

    m_cameraRunning = true;
    // 有的后端在 start() 里就同步到达 ActiveState 了，此时前面的 stateChanged
    // 已经把状态写好；这里若无条件再写「正在启动」会把正确的状态覆盖掉，
    // 导致界面一直停在"正在启动摄像头"。所以按当前实际状态决定显示什么。
    if (m_camera->state() == QCamera::ActiveState) {
        m_cameraStatus->setText(QStringLiteral("摄像头：%1").arg(m_cameraName));
        m_cameraStatus->setStyleSheet(Theme::textStyle(Theme::palette().success, 12));
        if (m_modeBadge)
            m_modeBadge->setText(QStringLiteral("人脸识别中"));
    } else {
        m_cameraStatus->setText(QStringLiteral("正在启动摄像头：%1").arg(m_cameraName));
    }
}

void PageKiosk::onCameraImageCaptured(int id, const QImage &image)
{
    Q_UNUSED(id)
    if (image.isNull() || !m_worker || !m_cameraRunning) {
        m_inflight = false;
        return;
    }
    QMetaObject::invokeMethod(m_worker, "processFrame", Qt::QueuedConnection,
                              Q_ARG(QImage, image));
}

void PageKiosk::startSimulatedPreview()
{
    std::printf("[Kiosk] startSimulatedPreview worker=%p\n", (void*)m_worker); std::fflush(stdout);
    if (!m_worker)
        return;
    const bool ok = QMetaObject::invokeMethod(m_worker, "requestSimulatedFrames", Qt::QueuedConnection);
    std::printf("[Kiosk] invoke requestSimulatedFrames -> %d\n", int(ok)); std::fflush(stdout);
}

void PageKiosk::stopCamera()
{
    if (m_captureTimer) {
        m_captureTimer->stop();
        m_captureTimer->deleteLater();
        m_captureTimer = nullptr;
    }
    if (m_worker)
        m_worker->stopWorker();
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
    m_cameraRunning = false;
    m_inflight = false;
}

void PageKiosk::setCameraActive(bool active)
{
    m_active = active;
    if (active)
        startCamera();
    else
        stopCamera();
}

void PageKiosk::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // 页面首次出现时再启动摄像头/模拟画面
    if (!m_cameraRunning && m_active)
        startCamera();
}

void PageKiosk::refresh()
{
    updateStats();
    if (m_reader) {
        const AppConfig cfg = AppContext::instance().config();
        if (cfg.deviceMode != QStringLiteral("simulate"))
            m_reader->open(cfg.serialPort, cfg.baudRate);
    }
    if (m_worker) {
        m_worker->setConfig(AppContext::instance().config());
        pushGalleryToWorker();
    }
    if (!m_cameraRunning)
        startCamera();
}
