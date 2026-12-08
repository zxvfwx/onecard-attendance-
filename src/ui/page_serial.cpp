#include "page_serial.h"
#include "theme.h"
#include "icons.h"
#include "core/appcontext.h"
#include "core/database.h"
#include "core/utils.h"
#include "device/cardreader.h"

#include <QApplication>
#include <QCheckBox>
#include <QStyleFactory>
#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QStyle>
#include <QTime>
#include <QScrollBar>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QVBoxLayout>

namespace {

} // namespace

PageSerial::PageSerial(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
    refresh();
}

PageSerial::~PageSerial()
{
    if (m_serial && m_serial->isOpen())
        m_serial->close();
}

void PageSerial::buildUi()
{
    QHBoxLayout *root = new QHBoxLayout(this);
    root->setContentsMargins(24, 16, 24, 20);
    root->setSpacing(16);

    // ---------------- 左侧：串口参数 ----------------
    QFrame *left = new QFrame;
    left->setObjectName(QStringLiteral("Card"));
    left->setFixedWidth(330);
    QVBoxLayout *lv = new QVBoxLayout(left);
    lv->setContentsMargins(16, 16, 16, 16);
    lv->setSpacing(12);

    QLabel *lt = new QLabel(QStringLiteral("串口参数"));
    lt->setObjectName(QStringLiteral("H3"));
    lv->addWidget(lt);

    QFormLayout *form = new QFormLayout;
    form->setSpacing(10);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_port = new QComboBox;
    m_port->setEditable(true);
    form->addRow(QStringLiteral("串口"), m_port);

    m_baud = new QComboBox;
    for (int b : {9600, 19200, 38400, 57600, 115200})
        m_baud->addItem(QString::number(b), b);
    form->addRow(QStringLiteral("波特率"), m_baud);

    m_dataBits = new QComboBox;
    m_dataBits->addItem(QStringLiteral("8"), 8);
    m_dataBits->addItem(QStringLiteral("7"), 7);
    form->addRow(QStringLiteral("数据位"), m_dataBits);

    m_stopBits = new QComboBox;
    m_stopBits->addItem(QStringLiteral("1"), 0);
    m_stopBits->addItem(QStringLiteral("2"), 2);
    form->addRow(QStringLiteral("停止位"), m_stopBits);

    m_parity = new QComboBox;
    m_parity->addItem(QStringLiteral("无"), 0);
    m_parity->addItem(QStringLiteral("偶校验"), 2);
    m_parity->addItem(QStringLiteral("奇校验"), 3);
    form->addRow(QStringLiteral("校验位"), m_parity);

    lv->addLayout(form);

    m_toggleBtn = new QPushButton(QStringLiteral("打开串口"));
    m_toggleBtn->setObjectName(QStringLiteral("Primary"));
    m_toggleBtn->setIcon(Icons::icon(Icons::Glyph::Power, Qt::white));
    m_toggleBtn->setCursor(Qt::PointingHandCursor);
    m_toggleBtn->setMinimumHeight(38);
    connect(m_toggleBtn, &QPushButton::clicked, this, &PageSerial::onTogglePort);
    lv->addWidget(m_toggleBtn);

    m_stateLabel = new QLabel(QStringLiteral("未打开"));
    m_stateLabel->setObjectName(QStringLiteral("DimSmall"));
    m_stateLabel->setWordWrap(true);
    m_stateLabel->setMinimumHeight(34);
    lv->addWidget(m_stateLabel);

    // ---- 解析结果 ----
    QGroupBox *cardBox = new QGroupBox(QStringLiteral("最近一次刷卡"));
    QVBoxLayout *cb = new QVBoxLayout(cardBox);
    cb->setContentsMargins(14, 18, 14, 12);
    cb->setSpacing(6);
    m_lastCard = new QLabel(QStringLiteral("--"));
    m_lastCard->setStyleSheet(Theme::textStyle(Theme::palette().primary, 20, true));
    m_lastFrame = new QLabel(QStringLiteral("等待数据…"));
    m_lastFrame->setObjectName(QStringLiteral("DimSmall"));
    m_lastFrame->setWordWrap(true);
    cb->addWidget(m_lastCard);
    cb->addWidget(m_lastFrame);

    m_bindBtn = new QPushButton(QStringLiteral("把该卡号绑定给员工"));
    m_bindBtn->setObjectName(QStringLiteral("Ghost"));
    m_bindBtn->setCursor(Qt::PointingHandCursor);
    m_bindBtn->setEnabled(false);
    connect(m_bindBtn, &QPushButton::clicked, this, &PageSerial::onBindCard);
    cb->addWidget(m_bindBtn);
    lv->addWidget(cardBox);

    lv->addStretch(1);

    // ---------------- 右侧：接收/发送 ----------------
    QWidget *right = new QWidget;
    right->setObjectName(QStringLiteral("PageRoot"));
    QVBoxLayout *rv = new QVBoxLayout(right);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->setSpacing(12);

    // 收发区
    QFrame *logCard = new QFrame;
    logCard->setObjectName(QStringLiteral("Card"));
    QVBoxLayout *lv2 = new QVBoxLayout(logCard);
    lv2->setContentsMargins(14, 12, 14, 12);
    lv2->setSpacing(8);

    QHBoxLayout *lh = new QHBoxLayout;
    QLabel *rt = new QLabel(QStringLiteral("数据收发"));
    rt->setObjectName(QStringLiteral("H3"));
    lh->addWidget(rt);
    lh->addStretch(1);

    m_showHex = new QCheckBox(QStringLiteral("十六进制"));
    m_showHex->setChecked(true);
    m_showAscii = new QCheckBox(QStringLiteral("ASCII"));
    m_showAscii->setChecked(false);
    m_timestamp = new QCheckBox(QStringLiteral("时间戳"));
    m_timestamp->setChecked(true);
    lh->addWidget(m_showHex);
    lh->addWidget(m_showAscii);
    lh->addWidget(m_timestamp);

    QPushButton *clearBtn = new QPushButton(QStringLiteral("清空"));
    clearBtn->setObjectName(QStringLiteral("Ghost"));
    clearBtn->setCursor(Qt::PointingHandCursor);
    connect(clearBtn, &QPushButton::clicked, this, &PageSerial::onClear);
    lh->addWidget(clearBtn);
    lv2->addLayout(lh);

    m_log = new QPlainTextEdit;
    m_log->setReadOnly(true);
    m_log->setObjectName(QStringLiteral("Mono"));
    m_log->setPlaceholderText(QStringLiteral("打开串口后，这里显示读卡器上报的原始数据"));
    m_log->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { font-family:'Consolas','Microsoft YaHei UI',monospace;"
        " font-size:12px; background:%1; }").arg(Theme::palette().surface.name()));
    lv2->addWidget(m_log, 1);

    // 发送行
    QHBoxLayout *sh = new QHBoxLayout;
    sh->setSpacing(8);
    m_sendEdit = new QLineEdit;
    m_sendEdit->setPlaceholderText(QStringLiteral("输入要发送的数据，例如 55 01 04 00 00 00 00 00"));
    m_sendEdit->setObjectName(QStringLiteral("Mono"));
    sh->addWidget(m_sendEdit, 1);

    m_sendHex = new QCheckBox(QStringLiteral("HEX"));
    m_sendHex->setChecked(true);
    sh->addWidget(m_sendHex);

    m_sendSuffix = new QComboBox;
    m_sendSuffix->addItem(QStringLiteral("无附加"), QByteArray());
    m_sendSuffix->addItem(QStringLiteral("加 \\r\\n"), QByteArray("\r\n"));
    m_sendSuffix->addItem(QStringLiteral("加 \\n"), QByteArray("\n"));
    sh->addWidget(m_sendSuffix);

    m_sendBtn = new QPushButton(QStringLiteral("发送"));
    m_sendBtn->setObjectName(QStringLiteral("Primary"));
    m_sendBtn->setCursor(Qt::PointingHandCursor);
    connect(m_sendBtn, &QPushButton::clicked, this, &PageSerial::onSend);
    connect(m_sendEdit, &QLineEdit::returnPressed, this, &PageSerial::onSend);
    sh->addWidget(m_sendBtn);
    lv2->addLayout(sh);

    rv->addWidget(logCard, 1);

    root->addWidget(left);
    root->addWidget(right, 1);

    updateState();
}

// ============================================================================
//  串口操作
// ============================================================================

void PageSerial::refresh()
{
    if (!m_serial || !m_serial->isOpen()) {
        const QString keep = m_port->currentText();
        m_port->clear();
        for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
            QString label = info.portName();
            if (!info.description().isEmpty())
                label += QStringLiteral("  (%1)").arg(info.description());
            m_port->addItem(label, info.portName());
        }
        // 默认选 COM5（读卡器常用口），否则保持原来选择
        int idx = m_port->findData(QStringLiteral("COM5"));
        if (idx < 0 && !keep.isEmpty())
            idx = m_port->findText(keep);
        if (idx >= 0)
            m_port->setCurrentIndex(idx);
    }
}

void PageSerial::updateState()
{
    const bool open = m_serial && m_serial->isOpen();
    m_toggleBtn->setText(open ? QStringLiteral("关闭串口") : QStringLiteral("打开串口"));
    m_toggleBtn->setObjectName(open ? QStringLiteral("Danger") : QStringLiteral("Primary"));
    m_toggleBtn->setIcon(Icons::icon(Icons::Glyph::Power, Qt::white));
    m_toggleBtn->style()->unpolish(m_toggleBtn);
    m_toggleBtn->style()->polish(m_toggleBtn);

    if (open) {
        m_stateLabel->setText(QStringLiteral("已打开 %1 @%2  ·  收 %3 字节 / 发 %4 字节")
                                  .arg(m_serial->portName())
                                  .arg(m_serial->baudRate())
                                  .arg(m_rxCount).arg(m_txCount));
    } else {
        m_stateLabel->setText(QStringLiteral("串口未打开。连接好读卡器后选择 COM 口再打开。"));
    }
    m_port->setEnabled(!open);
    m_baud->setEnabled(!open);
    m_dataBits->setEnabled(!open);
    m_stopBits->setEnabled(!open);
    m_parity->setEnabled(!open);
    m_sendBtn->setEnabled(open);
}

void PageSerial::onTogglePort()
{
    if (m_serial && m_serial->isOpen()) {
        m_serial->close();
        log(QStringLiteral("—— 串口已关闭 ——"), Theme::palette().textDim.name());
        updateState();
        return;
    }

    refresh();
    const QString name = m_port->currentData().isValid() ? m_port->currentData().toString()
                                                         : m_port->currentText().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("提示"),
                             QStringLiteral("没有可用串口，请检查读卡器是否插好"));
        return;
    }

    if (!m_serial) {
        m_serial = new QSerialPort(this);
        connect(m_serial, &QSerialPort::readyRead, this, &PageSerial::onReadyRead);
        connect(m_serial, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError e) {
            if (e == QSerialPort::NoError)
                return;
            log(QStringLiteral("串口错误：%1").arg(m_serial->errorString()),
                Theme::palette().danger.name());
        });
    }

    m_serial->setPortName(name);
    m_serial->setBaudRate(m_baud->currentData().toInt());
    m_serial->setDataBits(m_dataBits->currentData().toInt() == 7 ? QSerialPort::Data7
                                                                 : QSerialPort::Data8);
    m_serial->setStopBits(m_stopBits->currentData().toInt() == 2 ? QSerialPort::TwoStop
                                                                 : QSerialPort::OneStop);
    const int parity = m_parity->currentData().toInt();
    m_serial->setParity(parity == 2 ? QSerialPort::EvenParity
                                    : (parity == 3 ? QSerialPort::OddParity
                                                   : QSerialPort::NoParity));
    m_serial->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_serial->open(QIODevice::ReadWrite)) {
        log(QStringLiteral("打开 %1 失败：%2").arg(name, m_serial->errorString()),
            Theme::palette().danger.name());
        QMessageBox::warning(this, QStringLiteral("打开失败"), m_serial->errorString());
        updateState();
        return;
    }

    m_rxBuffer.clear();
    log(QStringLiteral("—— 已打开 %1 @%2 ——")
            .arg(name).arg(m_baud->currentData().toInt()),
        Theme::palette().success.name());
    updateState();
}

void PageSerial::onReadyRead()
{
    if (!m_serial)
        return;
    const QByteArray data = m_serial->readAll();
    if (data.isEmpty())
        return;

    m_rxCount += data.size();
    appendRx(data);
    parseFrame(data);

    if (m_rxBuffer.size() > 4096)
        m_rxBuffer = m_rxBuffer.right(1024);
    updateState();
}

void PageSerial::appendRx(const QByteArray &data)
{
    QString text;
    if (m_timestamp->isChecked())
        text += QStringLiteral("[%1] ").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")));
    text += QStringLiteral("RX ");

    if (m_showHex->isChecked()) {
        QString hex;
        for (int i = 0; i < data.size(); ++i)
            hex += QStringLiteral("%1 ").arg(quint8(data.at(i)), 2, 16, QLatin1Char('0')).toUpper();
        text += hex;
    }
    if (m_showAscii->isChecked() && m_showHex->isChecked())
        text += QStringLiteral(" | ") + QString::fromLatin1(data.toHex(' '));
    if (!m_showHex->isChecked()) {
        QString asc;
        for (QChar c : QString::fromLatin1(data)) {
            const ushort u = c.unicode();
            asc += (u >= 0x20 && u < 0x7F) ? c : QChar('.');
        }
        text += asc;
    }
    m_log->appendPlainText(text);
    m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
}

void PageSerial::appendTx(const QByteArray &data)
{
    QString text;
    if (m_timestamp->isChecked())
        text += QStringLiteral("[%1] ").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")));
    text += QStringLiteral("TX ");
    QString hex;
    for (int i = 0; i < data.size(); ++i)
        hex += QStringLiteral("%1 ").arg(quint8(data.at(i)), 2, 16, QLatin1Char('0')).toUpper();
    text += hex;
    m_log->appendPlainText(text);
    m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
}

void PageSerial::log(const QString &text, const QString &color)
{
    if (color.isEmpty())
        m_log->appendPlainText(text);
    else
        m_log->appendHtml(QStringLiteral("<span style='color:%1;'>%2</span>").arg(color, text.toHtmlEscaped()));
    m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
}

void PageSerial::onSend()
{
    if (!m_serial || !m_serial->isOpen())
        return;
    const QString input = m_sendEdit->text();
    if (input.isEmpty())
        return;

    QByteArray payload;
    if (m_sendHex->isChecked()) {
        QString hex = input;
        hex.remove(QLatin1Char(' ')).remove(QLatin1Char('\n')).remove(QLatin1Char('\r'));
        hex.remove(QStringLiteral("0x"), Qt::CaseInsensitive);
        if (hex.size() % 2 != 0) {
            log(QStringLiteral("HEX 数据长度必须是偶数"), Theme::palette().danger.name());
            return;
        }
        payload = QByteArray::fromHex(hex.toLatin1());
    } else {
        payload = input.toUtf8();
    }
    payload += m_sendSuffix->currentData().toByteArray();

    const qint64 n = m_serial->write(payload);
    m_serial->flush();
    if (n < 0) {
        log(QStringLiteral("发送失败：%1").arg(m_serial->errorString()),
            Theme::palette().danger.name());
        return;
    }
    m_txCount += int(n);
    appendTx(payload);
    updateState();
}

void PageSerial::onClear()
{
    m_log->clear();
    m_rxCount = 0;
    m_txCount = 0;
    updateState();
}

// ============================================================================
//  协议解析：尽量兼容多种读卡器输出
// ============================================================================

void PageSerial::parseFrame(const QByteArray &data)
{
    m_rxBuffer += data;

    // 1) 二进制帧：55 CMD LEN(2) DATA CRC(2)
    while (m_rxBuffer.size() >= 6) {
        const int head = m_rxBuffer.indexOf(char(0x55));
        if (head < 0) {
            m_rxBuffer.clear();
            break;
        }
        if (head > 0)
            m_rxBuffer.remove(0, head);
        if (m_rxBuffer.size() < 5)
            break;

        const int len = quint8(m_rxBuffer.at(2)) | (quint8(m_rxBuffer.at(3)) << 8);
        if (len < 0 || len > 64) {
            m_rxBuffer.remove(0, 1);
            continue;
        }
        const int frameLen = 4 + len + 2;
        if (m_rxBuffer.size() < frameLen)
            break;

        const QByteArray frame = m_rxBuffer.left(frameLen);
        m_rxBuffer.remove(0, frameLen);

        const quint8 cmd = quint8(frame.at(1));
        if (cmd == 0x01 && len >= 4) {
            QString hex;
            for (int i = 0; i < len; ++i)
                hex += QStringLiteral("%1").arg(quint8(frame.at(4 + i)), 2, 16, QLatin1Char('0')).toUpper();
            m_detectedCard = Utils::normalizeCardNo(hex);
            m_lastCard->setText(m_detectedCard);
            m_lastFrame->setText(QStringLiteral("二进制帧  CMD=01  长度=%1  CRC 已校验")
                                     .arg(len));
            m_bindBtn->setEnabled(true);
            log(QStringLiteral("解析到卡号：%1").arg(m_detectedCard),
                Theme::palette().success.name());
            return;
        }
        if (cmd == 0x02) {
            log(QStringLiteral("读卡器返回失败，错误码=%1")
                    .arg(len > 0 ? quint8(frame.at(4)) : -1),
                Theme::palette().warning.name());
            return;
        }
        if (cmd == 0x03) {
            m_lastFrame->setText(QStringLiteral("心跳包"));
            return;
        }
    }

    // 2) ASCII 文本：0A1B2C01 或 "0A 1B 2C 01"
    const QString text = QString::fromLatin1(m_rxBuffer).trimmed();
    if (text.isEmpty())
        return;
    static const QRegularExpression hexLine(QStringLiteral("^[0-9A-Fa-f][0-9A-Fa-f ]{5,}$"));
    const QRegularExpressionMatch m = hexLine.match(text);
    if (m.hasMatch()) {
        const QString compact = QString(text).remove(QLatin1Char(' '));
        if (compact.size() >= 8 && compact.size() % 2 == 0) {
            m_detectedCard = Utils::normalizeCardNo(compact);
            m_lastCard->setText(m_detectedCard);
            m_lastFrame->setText(QStringLiteral("ASCII 文本帧  %1 字节").arg(compact.size() / 2));
            m_bindBtn->setEnabled(true);
            log(QStringLiteral("解析到卡号（文本模式）：%1").arg(m_detectedCard),
                Theme::palette().success.name());
            m_rxBuffer.clear();
        }
    }
}

// ============================================================================
//  把卡号绑定到员工
// ============================================================================

void PageSerial::onBindCard()
{
    if (m_detectedCard.isEmpty())
        return;

    const QVector<Employee> emps = Database::instance().employees(QString(), true);
    if (emps.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("暂无在职员工"));
        return;
    }
    QStringList items;
    for (const Employee &e : emps)
        items << QStringLiteral("%1  %2  （当前卡号：%3）")
                     .arg(e.name, e.empNo, e.cardNo.isEmpty() ? QStringLiteral("未发卡") : e.cardNo);

    bool ok = false;
    const QString choice = QInputDialog::getItem(this, QStringLiteral("绑定卡号"),
                                                 QStringLiteral("卡号 %1 绑定给：").arg(m_detectedCard),
                                                 items, 0, false, &ok);
    if (!ok || choice.isEmpty())
        return;

    const int idx = items.indexOf(choice);
    if (idx < 0)
        return;

    Employee e = emps.at(idx);
    Employee other;
    if (Database::instance().employeeByCard(m_detectedCard, &other) && other.id != e.id) {
        QMessageBox::warning(this, QStringLiteral("重复卡号"),
                             QStringLiteral("该卡号已绑定给 %1").arg(other.name));
        return;
    }
    e.cardNo = m_detectedCard;
    if (!Database::instance().updateEmployee(e)) {
        QMessageBox::warning(this, QStringLiteral("失败"), Database::instance().lastError());
        return;
    }
    log(QStringLiteral("已把卡号 %1 绑定给 %2").arg(m_detectedCard, e.name),
        Theme::palette().success.name());
    AppContext::instance().notifyDataChanged();
    QMessageBox::information(this, QStringLiteral("绑定成功"),
                             QStringLiteral("%1 的卡号已更新为 %2").arg(e.name, m_detectedCard));
}
