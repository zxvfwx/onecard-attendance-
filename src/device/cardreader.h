#ifndef CARDREADER_H
#define CARDREADER_H

// ============================================================================
//  cardreader.h - 串口 IC 读卡器（STM32 + RC522）
//
//  本工程配套的读卡器是 STM32F103 + RC522，通过 CH340（USB 转串口）连接电脑。
//  从固件（资料里的 *.hex）中还原出来的输出格式是【UTF-8 中文文本】：
//
//    卡的类型为：%x%x%x\r\n
//    卡号：%x-%x-%x-%x\r\n
//    密钥验证成功\r\n
//    1扇区3块DATA: <每个字节 %02x>
//    读卡失败\r\n                     ← 失败时
//
//  另一版固件（带充值扣款）是“命令行式”协议，支持这些命令：
//    get / write / add / del / balance / init
//  返回形如：
//    MFRC522 Test Program Start....
//    balance %d %d
//    init %d %d
//    add %d %d %d
//    del %d %d %d
//
//  因此解析器设计为【多协议自适应】：
//    1) 二进制帧  55 CMD LEN(2) DATA CRC(2)（CRC16/MODBUS）
//    2) UTF-8 文本：匹配「卡号：」「DATA:」「UID:」等关键字
//    3) 纯文本十六进制：0A1B2C01 / 0A 1B 2C 01
//    4) 十进制卡号（韦根 26/34 风格）：1234567890
//
//  收包采用「空闲切帧」：串口空闲 350ms 即认为一帧结束，
//  这样不依赖固定的换行符，对未知固件也能工作。
// ============================================================================

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QScopedPointer>
#include <QString>

class QSerialPort;
class QTimer;

//! 一次刷卡事件
struct CardSwipe
{
    QString cardNo;        //!< 规范化后的卡号（8 位大写十六进制）
    QString rawHex;        //!< 原始数据（十六进制，调试用）
    QString rawText;       //!< 原始数据（UTF-8 文本，调试用）
    bool    fromSimulator = false;
};

//! 读卡器运行状态
enum class ReaderState {
    Closed = 0,
    Waiting,        //!< 串口已打开，等待读卡
    Simulated,      //!< 模拟模式
    Error
};

class CardReader : public QObject
{
    Q_OBJECT
public:
    explicit CardReader(QObject *parent = nullptr);
    ~CardReader() override;

    /** 打开读卡器；serialPort 为空时自动选择 CH340 之类的 USB 串口 */
    bool open(const QString &serialPort, int baudRate);
    void close();
    bool isOpen() const;
    bool isSimulated() const { return m_simulated; }
    ReaderState state() const { return m_state; }
    QString portName() const { return m_portName; }
    int     baudRate() const { return m_baud; }
    QString stateText() const;

    /** 可用串口列表："COM5" 之类 */
    static QStringList availablePorts();

    /** 模拟刷卡：由界面按键或测试代码调用 */
    void simulateSwipe(const QString &cardNo = QString());

    /**
     * 给读卡器发送命令（用于「获取卡号以及充值扣款」版固件）。
     * 例如 sendCommand("balance") / sendCommand("get")。
     * 会自动追加 \r\n。
     */
    bool sendCommand(const QString &cmd);

    /** 原始发送（十六进制或文本） */
    bool sendRaw(const QByteArray &data);

    /**
     * 轮询模式：STM32 固件不会主动上报，需要周期性发送 get 命令，
     * 有卡时才回「卡号:xx-xx-xx-xx」。打开串口后默认开启。
     */
    void setPollMode(bool enabled);
    bool pollMode() const { return m_pollEnabled; }

    /** CRC16/MODBUS，供二进制帧协议与文档使用 */
    static quint16 crc16(const QByteArray &data);

public slots:
    void onReadyRead();

signals:
    void swipe(const CardSwipe &swipe);
    void stateChanged(ReaderState state, const QString &text);
    void errorOccurred(const QString &message);
    /** 收到未识别的原始数据（供「串口调试」页面显示） */
    void rawData(const QByteArray &data);

private slots:
    void onIdleTimeout();
    void onPollTimeout();

private:
    void setState(ReaderState st, const QString &text = QString());
    void startSimulator();
    void processChunk(const QByteArray &chunk);

    // 各种协议的解析，返回 true 表示成功识别出卡号
    bool tryBinaryFrame(const QByteArray &chunk, CardSwipe *out);
    bool tryUtf8Text(const QByteArray &chunk, CardSwipe *out);
    bool tryPlainHex(const QByteArray &chunk, CardSwipe *out);

    void emitSwipe(const CardSwipe &s);
    void collectSimCards();

    QScopedPointer<QSerialPort> m_port;
    QTimer    *m_idleTimer = nullptr;   //!< 空闲切帧
    QTimer    *m_pollTimer = nullptr;   //!< 轮询 get
    bool       m_pollEnabled = false;
    QByteArray m_buffer;
    QList<QString> m_simCards;          //!< 模拟刷卡用的卡号池
    int        m_simIndex = 0;
    bool       m_simulated = false;
    bool       m_open = false;
    QString    m_portName;
    int        m_baud = 115200;
    ReaderState m_state = ReaderState::Closed;
    QString    m_lastCard;              //!< 上一次已上报的卡号（去重）
    qint64     m_lastSwipeMs = 0;
    bool       m_protocolKnown = true;  //!< 已识别出文本协议则不必再轮询试探
};

#endif // CARDREADER_H
