#include "cardreader.h"
#include "core/database.h"
#include "core/utils.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QTimer>

#include <cstdio>

namespace {

const char   kFrameHead = char(0x55);
const quint8 kCmdCardOk = 0x01;
const quint8 kCmdCardErr = 0x02;
const quint8 kCmdHeartbeat = 0x03;
const int    kMaxPayload = 64;

// 空闲切帧时间：串口静默这么久就认为一帧结束
const int    kIdleFlushMs = 350;

// 同一张卡的去重窗口（避免轮询 get 时重复上报）
const qint64 kSwipeDedupMs = 2500;

// 轮询 get 的间隔
const int    kPollIntervalMs = 400;

bool gVerbose = qEnvironmentVariableIsSet("ATTENDANCE_VERBOSE");

} // namespace

#define READER_LOG(...) do { if (gVerbose) { std::printf(__VA_ARGS__); std::fflush(stdout); } } while (0)

// ============================================================================
//  CRC16/MODBUS
// ============================================================================

quint16 CardReader::crc16(const QByteArray &data)
{
    quint16 crc = 0xFFFF;
    for (int i = 0; i < data.size(); ++i) {
        crc ^= quint8(data.at(i));
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 0x0001)
                crc = quint16((crc >> 1) ^ 0xA001);
            else
                crc = quint16(crc >> 1);
        }
    }
    return crc;
}

// ============================================================================
//  生命周期
// ============================================================================

CardReader::CardReader(QObject *parent)
    : QObject(parent)
{
    m_idleTimer = new QTimer(this);
    m_idleTimer->setSingleShot(true);
    m_idleTimer->setInterval(kIdleFlushMs);
    connect(m_idleTimer, &QTimer::timeout, this, &CardReader::onIdleTimeout);

    // 轮询 get：STM32 固件是被动应答式，只有收到命令才回卡号
    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(kPollIntervalMs);
    connect(m_pollTimer, &QTimer::timeout, this, &CardReader::onPollTimeout);
}

void CardReader::setPollMode(bool enabled)
{
    m_pollEnabled = enabled;
    if (!m_pollTimer)
        return;
    if (enabled && m_open && !m_simulated)
        m_pollTimer->start();
    else
        m_pollTimer->stop();
}

void CardReader::onPollTimeout()
{
    if (!m_open || !m_port || !m_port->isOpen())
        return;
    // get 获取卡号；无卡时固件通常无返回或返回失败，忽略即可
    sendRaw(QByteArray("get\r\n"));
}

CardReader::~CardReader()
{
    close();
}

QStringList CardReader::availablePorts()
{
    QStringList list;
    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts())
        list << info.portName();
    return list;
}

bool CardReader::isOpen() const
{
    return m_open;
}

QString CardReader::stateText() const
{
    switch (m_state) {
    case ReaderState::Closed:    return QStringLiteral("已关闭");
    case ReaderState::Waiting:   return QStringLiteral("等待刷卡 · %1 @%2").arg(m_portName).arg(m_baud);
    case ReaderState::Simulated: return QStringLiteral("模拟读卡器（按空格刷卡）");
    case ReaderState::Error:     return QStringLiteral("读卡器异常");
    }
    return QStringLiteral("-");
}

void CardReader::setState(ReaderState st, const QString &text)
{
    // 注意：调用方常写成 setState(X, stateText())，而 stateText() 在进入本函数
    // 之前就已经求值完毕，那时 m_state 还是旧值 —— 会导致界面显示上一个状态的文字
    // （典型症状：读卡器明明已经连上，标签却一直显示"已关闭"）。
    // 因此这里统一以「更新后的 m_state」为准重新生成文字，忽略传入值。
    Q_UNUSED(text)
    m_state = st;
    emit stateChanged(st, stateText());
}

void CardReader::collectSimCards()
{
    m_simCards.clear();
    for (const Employee &e : Database::instance().employees(QString(), true)) {
        if (!e.cardNo.trimmed().isEmpty())
            m_simCards.append(Utils::normalizeCardNo(e.cardNo));
    }
}

bool CardReader::open(const QString &serialPort, int baudRate)
{
    close();
    collectSimCards();

    // ---- 选择端口：优先 CH340 之类的 USB 串口 ----
    QString portName = serialPort.trimmed();
    if (portName.isEmpty()) {
        const QList<QSerialPortInfo> infos = QSerialPortInfo::availablePorts();
        // 1) 优先已知的 USB 转串口芯片
        for (const QSerialPortInfo &info : infos) {
            const quint16 vid = info.vendorIdentifier();
            if (vid == 0x1A86 || vid == 0x0403 || vid == 0x10C4 || vid == 0x067B) {
                portName = info.portName();
                break;
            }
        }
        // 2) 其次任何带 VID 的串口
        if (portName.isEmpty()) {
            for (const QSerialPortInfo &info : infos) {
                if (info.hasVendorIdentifier()) {
                    portName = info.portName();
                    break;
                }
            }
        }
        // 3) 最后随便一个
        if (portName.isEmpty() && !infos.isEmpty())
            portName = infos.first().portName();
    }

    if (portName.isEmpty()) {
        startSimulator();
        return true;
    }

    m_port.reset(new QSerialPort(this));
    m_port->setPortName(portName);
    m_baud = baudRate > 0 ? baudRate : 115200;
    m_port->setBaudRate(m_baud);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_port->open(QIODevice::ReadWrite)) {
        const QString err = m_port->errorString();
        m_port.reset();
        emit errorOccurred(QStringLiteral("串口 %1 打开失败：%2").arg(portName, err));
        startSimulator();
        return false;
    }

    // 注意：不要打开 DTR/RTS —— 很多 STM32 板子把 DTR 接到复位脚，
    // 一打开就会被拉低导致单片机一直复位、收不到数据。
    m_port->setDataTerminalReady(false);
    m_port->setRequestToSend(false);

    connect(m_port.data(), &QSerialPort::readyRead, this, &CardReader::onReadyRead);

    m_portName = portName;
    m_open = true;
    m_simulated = false;
    m_buffer.clear();
    m_lastCard.clear();
    m_lastSwipeMs = 0;

    setState(ReaderState::Waiting);
    READER_LOG("[Reader] opened %s @%d\n", portName.toLocal8Bit().constData(), m_baud);

    // STM32 固件为被动应答，开串口后立即开始轮询 get
    setPollMode(true);
    return true;
}

void CardReader::startSimulator()
{
    m_simulated = true;
    m_open = false;
    m_portName.clear();
    m_buffer.clear();
    setState(ReaderState::Simulated);
}

void CardReader::close()
{
    if (m_idleTimer)
        m_idleTimer->stop();
    if (m_pollTimer)
        m_pollTimer->stop();
    m_pollEnabled = false;
    if (m_port) {
        if (m_port->isOpen())
            m_port->close();
        m_port.reset();
    }
    m_open = false;
    m_simulated = false;
    m_buffer.clear();
    if (m_state != ReaderState::Closed)
        setState(ReaderState::Closed);
}

// ============================================================================
//  收发
// ============================================================================

bool CardReader::sendRaw(const QByteArray &data)
{
    if (!m_port || !m_port->isOpen())
        return false;
    const qint64 n = m_port->write(data);
    m_port->flush();
    return n == data.size();
}

bool CardReader::sendCommand(const QString &cmd)
{
    return sendRaw(cmd.toUtf8() + QByteArray("\r\n"));
}

void CardReader::onReadyRead()
{
    if (!m_port)
        return;
    const QByteArray chunk = m_port->readAll();
    if (chunk.isEmpty())
        return;

    m_buffer += chunk;
    emit rawData(chunk);

    // 收到换行就立即处理已完成的行，同时重启空闲计时器兜底
    while (true) {
        const int nl = m_buffer.indexOf('\n');
        if (nl < 0)
            break;
        QByteArray line = m_buffer.left(nl);
        m_buffer.remove(0, nl + 1);
        if (!line.isEmpty() && line.endsWith('\r'))
            line.chop(1);
        if (!line.isEmpty())
            processChunk(line);
    }

    // 没有换行的数据（例如二进制帧）靠空闲切帧
    if (!m_buffer.isEmpty()) {
        if (m_idleTimer)
            m_idleTimer->start();
    }
    if (m_buffer.size() > 4096)
        m_buffer.clear();
}

void CardReader::onIdleTimeout()
{
    if (m_buffer.isEmpty())
        return;
    const QByteArray pending = m_buffer;
    m_buffer.clear();
    processChunk(pending);
}

// ============================================================================
//  解析
// ============================================================================

void CardReader::processChunk(const QByteArray &chunk)
{
    if (chunk.isEmpty())
        return;

    CardSwipe s;

    // 1) 二进制帧
    if (tryBinaryFrame(chunk, &s)) {
        emitSwipe(s);
        return;
    }

    // 2) UTF-8 中文文本（本工程 STM32 固件的真实格式）
    if (tryUtf8Text(chunk, &s)) {
        emitSwipe(s);
        return;
    }

    // 3) 纯十六进制文本
    if (tryPlainHex(chunk, &s)) {
        emitSwipe(s);
        return;
    }

    READER_LOG("[Reader] unparsed: %s\n", chunk.toHex(' ').constData());
}

// ---- 2) UTF-8 文本协议 ------------------------------------------------------

bool CardReader::tryUtf8Text(const QByteArray &chunk, CardSwipe *out)
{
    // 固件输出示例：
    //   初始化完成
    //   MFRC522 Test Program Start...
    //   initializing the S50.....
    //   卡的类型为: 400
    //   卡号:5d-bd-7-2b
    //   A密钥验证成功
    //   B密钥验证成功
    //   写卡成功
    const QString text = QString::fromUtf8(chunk);

    // 只要有中文字符或已知关键字，才按文本协议处理
    const bool looksText = text.contains(QStringLiteral("卡号"))
                           || text.contains(QStringLiteral("扇区"))
                           || text.contains(QStringLiteral("密钥"))
                           || text.contains(QStringLiteral("S50"))
                           || text.contains(QStringLiteral("MFRC522"))
                           || text.contains(QStringLiteral("DATA"))
                           || text.contains(QStringLiteral("balance"))
                           || text.contains(QStringLiteral("UID"))
                           || text.contains(QStringLiteral("卡的类型"));
    if (!looksText)
        return false;

    // ---- 卡号：5d-bd-7-2b  /  卡号:5DBD072B ----
    static const QRegularExpression reDash(
        QStringLiteral("卡号\\s*[:：]\\s*([0-9A-Fa-f]{1,2}(?:\\s*-\\s*[0-9A-Fa-f]{1,2}){3,7})"));
    QRegularExpressionMatch m = reDash.match(text);
    QString hex;
    if (m.hasMatch()) {
        // 把 a-b-c-d 拼成 AABBCCDD（每段补足 2 位）
        const QStringList parts = m.captured(1).split(QLatin1Char('-'));
        for (const QString &p : parts) {
            QString t = p.trimmed();
            while (t.size() < 2)
                t.prepend(QLatin1Char('0'));
            hex += t;
        }
    }

    if (hex.isEmpty()) {
        // ---- 卡号：5DBD072B（连写）----
        static const QRegularExpression rePlain(
            QStringLiteral("卡号\\s*[:：]\\s*([0-9A-Fa-f]{8,16})"));
        m = rePlain.match(text);
        if (m.hasMatch())
            hex = m.captured(1);
    }

    if (hex.isEmpty()) {
        // ---- 1扇区3块DATA: 后面跟一串 %02x ----
        static const QRegularExpression reData(
            QStringLiteral("DATA\\s*[:：]\\s*([0-9A-Fa-f]{8,64})"));
        m = reData.match(text);
        if (m.hasMatch())
            hex = m.captured(1).left(8);
    }

    if (hex.isEmpty()) {
        // ---- UID: xxxx ----
        static const QRegularExpression reUid(
            QStringLiteral("UID\\s*[:：]\\s*([0-9A-Fa-f]{8,16})"));
        m = reUid.match(text);
        if (m.hasMatch())
            hex = m.captured(1);
    }

    if (hex.isEmpty())
        return false;

    out->cardNo  = Utils::normalizeCardNo(hex);
    out->rawHex  = QString::fromLatin1(chunk.toHex(' ').toUpper());
    out->rawText = text.trimmed();
    m_protocolKnown = true;
    return !out->cardNo.isEmpty();
}

// ---- 1) 二进制帧 ------------------------------------------------------------

bool CardReader::tryBinaryFrame(const QByteArray &chunk, CardSwipe *out)
{
    if (chunk.size() < 5 || chunk.at(0) != kFrameHead)
        return false;

    const quint8 cmd = quint8(chunk.at(1));
    const int payload = quint8(chunk.at(2)) | (quint8(chunk.at(3)) << 8);
    if (payload < 0 || payload > kMaxPayload)
        return false;
    if (chunk.size() < 4 + payload + 2)
        return false;

    const QByteArray body = chunk.mid(1, 1 + 2 + payload);
    const quint16 crcCalc = crc16(body);
    const quint16 crcRecv = quint16(quint8(chunk.at(4 + payload)))
                            | quint16(quint8(chunk.at(5 + payload)) << 8);
    if (crcCalc != crcRecv) {
        emit errorOccurred(QStringLiteral("读卡器数据校验失败（CRC 不匹配）"));
        return false;
    }

    if (cmd == kCmdCardOk && payload >= 4) {
        QString hex;
        for (int i = 0; i < payload; ++i)
            hex += QStringLiteral("%1").arg(quint8(chunk.at(4 + i)), 2, 16, QLatin1Char('0')).toUpper();
        out->cardNo  = Utils::normalizeCardNo(hex);
        out->rawHex  = QString::fromLatin1(chunk.toHex(' ').toUpper());
        out->rawText = QString::fromLatin1(chunk);
        return !out->cardNo.isEmpty();
    }
    if (cmd == kCmdCardErr) {
        emit errorOccurred(QStringLiteral("读卡器返回读卡失败"));
        return false;
    }
    return false;   // 心跳包
}

// ---- 3) 纯十六进制文本 ------------------------------------------------------

bool CardReader::tryPlainHex(const QByteArray &chunk, CardSwipe *out)
{
    const QString text = QString::fromUtf8(chunk).trimmed();
    if (text.isEmpty())
        return false;

    // 只允许十六进制和空格/横杠
    static const QRegularExpression reHex(
        QStringLiteral("^[0-9A-Fa-f][0-9A-Fa-f\\s\\-]{6,63}$"));
    if (!reHex.match(text).hasMatch())
        return false;

    QString compact = text;
    compact.remove(QLatin1Char(' ')).remove(QLatin1Char('-')).remove(QLatin1Char(':'));
    if (compact.size() < 8 || compact.size() % 2 != 0)
        return false;

    out->cardNo  = Utils::normalizeCardNo(compact);
    out->rawHex  = QString::fromLatin1(chunk.toHex(' ').toUpper());
    out->rawText = text;
    return !out->cardNo.isEmpty();
}

// ============================================================================
//  上报（带去重）
// ============================================================================

void CardReader::emitSwipe(const CardSwipe &s)
{
    if (s.cardNo.isEmpty())
        return;

    // 轮询 get 时同一张卡会被反复读到，这里做时间窗去重
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (s.cardNo == m_lastCard && (now - m_lastSwipeMs) < kSwipeDedupMs)
        return;

    m_lastCard = s.cardNo;
    m_lastSwipeMs = now;

    READER_LOG("[Reader] card=%s\n", s.cardNo.toLocal8Bit().constData());
    emit swipe(s);
}

// ============================================================================
//  模拟刷卡
// ============================================================================

void CardReader::simulateSwipe(const QString &cardNo)
{
    CardSwipe s;
    s.fromSimulator = true;
    if (!cardNo.trimmed().isEmpty()) {
        s.cardNo = Utils::normalizeCardNo(cardNo);
    } else if (!m_simCards.isEmpty()) {
        s.cardNo = m_simCards.at(m_simIndex % m_simCards.size());
        ++m_simIndex;
    } else {
        s.cardNo = QStringLiteral("5DBD072B");
    }
    s.rawHex = s.cardNo;
    s.rawText = s.cardNo;
    emit swipe(s);
}
