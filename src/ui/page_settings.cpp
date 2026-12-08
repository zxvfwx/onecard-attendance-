#include "page_settings.h"
#include "theme.h"
#include "icons.h"
#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"
#include "device/cardreader.h"
#include "face/faceengine.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QTimeEdit>
#include <QVBoxLayout>

namespace {

QGroupBox *makeGroup(const QString &title)
{
    QGroupBox *g = new QGroupBox(title);
    return g;
}

QFormLayout *formOf(QGroupBox *g)
{
    QFormLayout *f = new QFormLayout(g);
    f->setContentsMargins(18, 22, 18, 16);
    f->setSpacing(12);
    f->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return f;
}

QLabel *hintLabel(const QString &text)
{
    QLabel *l = new QLabel(text);
    l->setObjectName(QStringLiteral("DimSmall"));
    l->setWordWrap(true);
    return l;
}

} // namespace

PageSettings::PageSettings(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
    refresh();
}

// ============================================================================
//  分组
// ============================================================================

QWidget *PageSettings::buildAttendanceGroup()
{
    QGroupBox *g = makeGroup(QStringLiteral("考勤规则"));
    QFormLayout *f = formOf(g);

    m_workStart = new QTimeEdit;
    m_workStart->setDisplayFormat(QStringLiteral("HH:mm"));
    f->addRow(QStringLiteral("上班时间"), m_workStart);

    m_workEnd = new QTimeEdit;
    m_workEnd->setDisplayFormat(QStringLiteral("HH:mm"));
    f->addRow(QStringLiteral("下班时间"), m_workEnd);

    m_grace = new QSpinBox;
    m_grace->setRange(0, 60);
    m_grace->setSuffix(QStringLiteral(" 分钟"));
    f->addRow(QStringLiteral("迟到宽限"), m_grace);

    f->addRow(QString(), hintLabel(
        QStringLiteral("晚于“上班时间 + 迟到宽限”签到记迟到；早于下班时间签退记早退。")));
    return g;
}

QWidget *PageSettings::buildMealGroup()
{
    QGroupBox *g = makeGroup(QStringLiteral("饭卡 / 食堂规则"));
    QFormLayout *f = formOf(g);

    auto moneySpin = [](double maxV) {
        QDoubleSpinBox *s = new QDoubleSpinBox;
        s->setRange(0.0, maxV);
        s->setDecimals(2);
        s->setPrefix(QStringLiteral("￥"));
        s->setSingleStep(1.0);
        return s;
    };

    m_breakfast = moneySpin(200);
    m_lunch = moneySpin(200);
    m_dinner = moneySpin(200);
    m_limit = moneySpin(2000);
    m_lowBalance = moneySpin(2000);

    f->addRow(QStringLiteral("早餐单价"), m_breakfast);
    f->addRow(QStringLiteral("午餐单价"), m_lunch);
    f->addRow(QStringLiteral("晚餐单价"), m_dinner);
    f->addRow(QStringLiteral("单次消费上限"), m_limit);
    f->addRow(QStringLiteral("低余额提醒"), m_lowBalance);
    return g;
}

QWidget *PageSettings::buildFaceGroup()
{
    QGroupBox *g = makeGroup(QStringLiteral("人脸识别"));
    QFormLayout *f = formOf(g);

    QWidget *thrWrap = new QWidget;
    QHBoxLayout *th = new QHBoxLayout(thrWrap);
    th->setContentsMargins(0, 0, 0, 0);
    th->setSpacing(12);
    m_threshold = new QSlider(Qt::Horizontal);
    m_threshold->setRange(50, 90);   // 0.50 ~ 0.90
    m_thresholdLabel = new QLabel(QStringLiteral("0.62"));
    m_thresholdLabel->setFixedWidth(48);
    m_thresholdLabel->setStyleSheet(QStringLiteral("font-weight:700;"));
    connect(m_threshold, &QSlider::valueChanged, this, [this](int v) {
        m_thresholdLabel->setText(QString::number(v / 100.0, 'f', 2));
    });
    th->addWidget(m_threshold, 1);
    th->addWidget(m_thresholdLabel);
    f->addRow(QStringLiteral("相似度阈值"), thrWrap);

    m_minFace = new QSpinBox;
    m_minFace->setRange(40, 300);
    m_minFace->setSuffix(QStringLiteral(" px"));
    m_minFace->setRange(20, 60);
    m_minFace->setToolTip(QStringLiteral(
        "检测器能识别的最小人脸像素，官方默认 40。\n"
        "调大会导致正常距离下完全检测不到人脸（实测 80 就会漏检），\n"
        "建议保持 40，靠「相似度阈值」来控制严格程度。"));
    f->addRow(QStringLiteral("最小人脸"), m_minFace);

    m_interval = new QSpinBox;
    m_interval->setRange(80, 2000);
    m_interval->setSingleStep(20);
    m_interval->setSuffix(QStringLiteral(" ms"));
    f->addRow(QStringLiteral("识别间隔"), m_interval);

    f->addRow(QString(), hintLabel(
        QStringLiteral("阈值越高越不容易误认，但更容易认不出；SeetaFace6 官方推荐 0.62 左右。")));
    return g;
}

QWidget *PageSettings::buildDeviceGroup()
{
    QGroupBox *g = makeGroup(QStringLiteral("读卡器 / 设备"));
    QFormLayout *f = formOf(g);

    m_mode = new QComboBox;
    m_mode->addItem(QStringLiteral("自动（优先真实串口，失败则模拟）"), QStringLiteral("auto"));
    m_mode->addItem(QStringLiteral("串口读卡器"), QStringLiteral("serial"));
    m_mode->addItem(QStringLiteral("模拟读卡器（空格键刷卡）"), QStringLiteral("simulate"));
    f->addRow(QStringLiteral("工作模式"), m_mode);

    m_port = new QComboBox;
    m_port->setEditable(true);
    f->addRow(QStringLiteral("串口"), m_port);

    m_baud = new QComboBox;
    for (int b : {115200, 9600, 19200, 38400, 57600})
        m_baud->addItem(QString::number(b), b);
    f->addRow(QStringLiteral("波特率"), m_baud);

    QPushButton *testBtn = new QPushButton(QStringLiteral("刷新串口列表"));
    testBtn->setObjectName(QStringLiteral("Ghost"));
    testBtn->setCursor(Qt::PointingHandCursor);
    connect(testBtn, &QPushButton::clicked, this, &PageSettings::onTestReader);
    f->addRow(QString(), testBtn);

    m_readerTest = hintLabel(QString());
    f->addRow(QString(), m_readerTest);
    return g;
}

QWidget *PageSettings::buildSystemGroup()
{
    QGroupBox *g = makeGroup(QStringLiteral("系统信息"));
    QFormLayout *f = formOf(g);

    m_sysInfo = new QLabel;
    m_sysInfo->setTextFormat(Qt::RichText);
    m_sysInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    f->addRow(QString(), m_sysInfo);

    QHBoxLayout *actions = new QHBoxLayout;
    QPushButton *resetDemo = new QPushButton(QStringLiteral("重置为演示数据"));
    resetDemo->setObjectName(QStringLiteral("Ghost"));
    resetDemo->setCursor(Qt::PointingHandCursor);
    connect(resetDemo, &QPushButton::clicked, this, &PageSettings::onResetDemo);
    actions->addWidget(resetDemo);
    actions->addStretch(1);
    f->addRow(QString(), actions);
    return g;
}

void PageSettings::buildUi()
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 20);
    root->setSpacing(14);

    // ---- 顶部工具条 ----
    QFrame *top = new QFrame;
    top->setObjectName(QStringLiteral("Card"));
    QHBoxLayout *th = new QHBoxLayout(top);
    th->setContentsMargins(20, 14, 20, 14);
    th->setSpacing(12);

    th->addWidget(new QLabel(QStringLiteral("公司名称")));
    m_company = new QLineEdit;
    m_company->setFixedWidth(240);
    th->addWidget(m_company);

    th->addSpacing(16);
    th->addWidget(new QLabel(QStringLiteral("界面主题")));
    m_theme = new QComboBox;
    m_theme->addItem(QStringLiteral("深色（大厅大屏）"), QStringLiteral("dark"));
    m_theme->addItem(QStringLiteral("浅色（办公环境）"), QStringLiteral("light"));
    m_theme->setFixedWidth(190);
    th->addWidget(m_theme);
    th->addStretch(1);

    QPushButton *resetBtn = new QPushButton(QStringLiteral("恢复默认"));
    resetBtn->setObjectName(QStringLiteral("Ghost"));
    resetBtn->setCursor(Qt::PointingHandCursor);
    connect(resetBtn, &QPushButton::clicked, this, &PageSettings::onReset);
    th->addWidget(resetBtn);

    QPushButton *saveBtn = new QPushButton(QStringLiteral("保存设置"));
    saveBtn->setObjectName(QStringLiteral("Primary"));
    saveBtn->setIcon(Icons::icon(Icons::Glyph::Check, Qt::white));
    saveBtn->setCursor(Qt::PointingHandCursor);
    connect(saveBtn, &QPushButton::clicked, this, &PageSettings::onSave);
    th->addWidget(saveBtn);

    root->addWidget(top);

    // ---- 可滚动表单 ----
    QScrollArea *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    QWidget *content = new QWidget;
    content->setObjectName(QStringLiteral("PageRoot"));
    QGridLayout *grid = new QGridLayout(content);
    grid->setContentsMargins(0, 0, 8, 8);
    grid->setSpacing(16);

    grid->addWidget(buildAttendanceGroup(), 0, 0);
    grid->addWidget(buildMealGroup(), 0, 1);
    grid->addWidget(buildFaceGroup(), 1, 0);
    grid->addWidget(buildDeviceGroup(), 1, 1);
    grid->addWidget(buildSystemGroup(), 2, 0, 1, 2);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    grid->setRowStretch(3, 1);

    scroll->setWidget(content);
    root->addWidget(scroll, 1);
}

// ============================================================================
//  数据
// ============================================================================

void PageSettings::refresh()
{
    const AppConfig c = Database::instance().config();

    QTime t;
    if (Utils::parseClock(c.workStart, &t)) m_workStart->setTime(t);
    if (Utils::parseClock(c.workEnd, &t))   m_workEnd->setTime(t);
    m_grace->setValue(c.lateGraceMin);

    m_breakfast->setValue(c.breakfastPrice);
    m_lunch->setValue(c.lunchPrice);
    m_dinner->setValue(c.dinnerPrice);
    m_limit->setValue(c.mealLimit);
    m_lowBalance->setValue(c.lowBalanceWarn);

    m_threshold->setValue(int(c.faceThreshold * 100));
    m_thresholdLabel->setText(QString::number(c.faceThreshold, 'f', 2));
    m_minFace->setValue(c.faceMinSize);
    m_interval->setValue(c.recognizeIntervalMs);

    m_mode->setCurrentIndex(qMax(0, m_mode->findData(c.deviceMode)));

    m_port->clear();
    m_port->addItem(QStringLiteral("自动选择"), QString());
    for (const QString &p : CardReader::availablePorts())
        m_port->addItem(p, p);
    const int portIdx = m_port->findData(c.serialPort);
    if (portIdx >= 0)
        m_port->setCurrentIndex(portIdx);
    else if (!c.serialPort.isEmpty())
        m_port->setEditText(c.serialPort);

    m_baud->setCurrentIndex(qMax(0, m_baud->findData(c.baudRate)));

    m_company->setText(c.companyName);
    const int th = m_theme->findData(c.theme);
    m_theme->setCurrentIndex(th >= 0 ? th : 0);

    // ---- 系统信息 ----
    FaceEngine *eng = AppContext::instance().faceEngine();
    QString modeText;
    if (!eng) {
        modeText = QStringLiteral("未初始化");
    } else if (eng->isMockMode()) {
        modeText = QStringLiteral("<span style='color:%1;'>模拟模式（未找到模型文件）</span>")
                       .arg(Theme::palette().warning.name());
    } else if (eng->isReady()) {
        modeText = QStringLiteral("<span style='color:%1;'>SeetaFace6 已加载 · %2 维特征</span>")
                       .arg(Theme::palette().success.name())
                       .arg(eng->featureSize());
    } else {
        modeText = QStringLiteral("<span style='color:%1;'>加载失败：%2</span>")
                       .arg(Theme::palette().danger.name(),
                            eng->errorString().toHtmlEscaped());
    }

    const QStringList ports = CardReader::availablePorts();
    m_sysInfo->setText(QStringLiteral(
        "<table cellspacing='2' cellpadding='4'>"
        "<tr><td style='color:%1;'>数据库</td><td>%2</td></tr>"
        "<tr><td style='color:%1;'>模型目录</td><td>%3</td></tr>"
        "<tr><td style='color:%1;'>人脸引擎</td><td>%4</td></tr>"
        "<tr><td style='color:%1;'>员工总数</td><td>%5 人（在职 %6 人）</td></tr>"
        "<tr><td style='color:%1;'>已录入人脸</td><td>%7 人</td></tr>"
        "<tr><td style='color:%1;'>可用串口</td><td>%8</td></tr>"
        "</table>")
        .arg(Theme::palette().textDim.name(),
             Database::instance().databasePath().toHtmlEscaped(),
             (eng ? eng->modelDir() : QString()).toHtmlEscaped(),
             modeText)
        .arg(Database::instance().countEmployees(false))
        .arg(Database::instance().countEmployees(true))
        .arg(Database::instance().allFaceFeatures().size())
        .arg(ports.isEmpty() ? QStringLiteral("无（刷卡功能使用模拟模式）")
                             : ports.join(QStringLiteral(", "))));

    m_readerTest->setText(ports.isEmpty()
                              ? QStringLiteral("未检测到串口设备，打卡台可使用空格键模拟刷卡")
                              : QStringLiteral("检测到 %1 个串口").arg(ports.size()));
}

// ============================================================================
//  操作
// ============================================================================

void PageSettings::onTestReader()
{
    refresh();
    const QStringList ports = CardReader::availablePorts();
    QMessageBox::information(this, QStringLiteral("串口列表"),
                             ports.isEmpty()
                                 ? QStringLiteral("未检测到串口设备。\n可以连接 USB 读卡器后重试，"
                                                  "或在打卡台按空格键模拟刷卡。")
                                 : QStringLiteral("检测到串口：\n") + ports.join(QStringLiteral("\n")));
}

void PageSettings::onSave()
{
    AppConfig c = Database::instance().config();
    c.workStart = m_workStart->time().toString(QStringLiteral("HH:mm"));
    c.workEnd = m_workEnd->time().toString(QStringLiteral("HH:mm"));
    c.lateGraceMin = m_grace->value();

    c.breakfastPrice = m_breakfast->value();
    c.lunchPrice = m_lunch->value();
    c.dinnerPrice = m_dinner->value();
    c.mealLimit = m_limit->value();
    c.lowBalanceWarn = m_lowBalance->value();

    c.faceThreshold = m_threshold->value() / 100.0;
    c.faceMinSize = m_minFace->value();
    c.recognizeIntervalMs = m_interval->value();

    c.deviceMode = m_mode->currentData().toString();
    const QVariant portData = m_port->currentData();
    c.serialPort = (portData.isValid() && !portData.toString().isEmpty())
                       ? portData.toString()
                       : m_port->currentText().trimmed();
    if (c.serialPort == QStringLiteral("自动选择"))
        c.serialPort.clear();
    c.baudRate = m_baud->currentData().toInt();

    c.companyName = m_company->text().trimmed().isEmpty()
                        ? QStringLiteral("示例科技有限公司")
                        : m_company->text().trimmed();
    c.theme = m_theme->currentData().toString();

    if (c.mealLimit > 0 && c.mealLimit < c.lunchPrice) {
        const auto ret = QMessageBox::question(
            this, QStringLiteral("提示"),
            QStringLiteral("单次消费上限（￥%1）低于午餐价格（￥%2），可能导致无法扣费，仍要保存吗？")
                .arg(c.mealLimit).arg(c.lunchPrice),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ret != QMessageBox::Yes)
            return;
    }

    if (!Database::instance().saveConfig(c)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), Database::instance().lastError());
        return;
    }

    const QString oldTheme = Theme::modeName();
    Theme::setModeFromName(c.theme);

    if (FaceEngine *eng = AppContext::instance().faceEngine())
        eng->setConfig(c);

    QMessageBox::information(this, QStringLiteral("已保存"),
                             QStringLiteral("设置已生效。\n人脸识别相关参数在重新进入打卡台后生效。"));
    if (oldTheme != c.theme)
        AppContext::instance().notifyDataChanged();
    refresh();
}

void PageSettings::onReset()
{
    const auto ret = QMessageBox::question(
        this, QStringLiteral("恢复默认"),
        QStringLiteral("确定把所有设置恢复为默认值吗？（不会删除业务数据）"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;

    Database::instance().clearSettings();
    Database::instance().saveConfig(AppConfig());
    Theme::setModeFromName(AppConfig().theme);
    AppContext::instance().notifyDataChanged();
    refresh();
    QMessageBox::information(this, QStringLiteral("完成"), QStringLiteral("已恢复默认设置"));
}

void PageSettings::onResetDemo()
{
    const auto ret = QMessageBox::warning(
        this, QStringLiteral("重置演示数据"),
        QStringLiteral("将清空所有员工、考勤、消费记录并重新生成演示数据！\n"
                       "此操作不可恢复，确定继续吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;

    Database::instance().resetDemoData();
    AppContext::instance().notifyDataChanged();
    refresh();
    QMessageBox::information(this, QStringLiteral("完成"),
                             QStringLiteral("演示数据已重新生成。\n管理员账号：A0001 / admin123"));
}
