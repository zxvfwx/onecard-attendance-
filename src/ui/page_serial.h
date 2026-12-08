#ifndef PAGE_SERIAL_H
#define PAGE_SERIAL_H

// ============================================================================
//  page_serial.h - 串口调试（读卡器联机调试）
//
//  功能对标“串口助手”，专门用于排查读卡器：
//    * 选择串口 / 波特率，打开关闭
//    * 实时显示收到的原始数据（十六进制 + ASCII 双栏）
//    * 显示解析结果：卡号、帧类型、CRC 校验是否通过
//    * 手动发送数据（十六进制），用于给读卡器发命令
//    * 一键把收到的卡号绑定到某个员工（发卡）
// ============================================================================

#include <QWidget>

class QComboBox;
class QPlainTextEdit;
class QLineEdit;
class QLabel;
class QPushButton;
class QCheckBox;
class QSerialPort;

class PageSerial : public QWidget
{
    Q_OBJECT
public:
    explicit PageSerial(QWidget *parent = nullptr);
    ~PageSerial() override;

    void refresh();

private slots:
    void onTogglePort();
    void onReadyRead();
    void onSend();
    void onClear();
    void onBindCard();

private:
    void buildUi();
    void appendRx(const QByteArray &data);
    void appendTx(const QByteArray &data);
    void log(const QString &text, const QString &color = QString());
    void parseFrame(const QByteArray &data);
    void updateState();

    QComboBox      *m_port = nullptr;
    QComboBox      *m_baud = nullptr;
    QComboBox      *m_dataBits = nullptr;
    QComboBox      *m_stopBits = nullptr;
    QComboBox      *m_parity = nullptr;
    QPushButton    *m_toggleBtn = nullptr;
    QLabel         *m_stateLabel = nullptr;

    QPlainTextEdit *m_log = nullptr;
    QCheckBox      *m_showHex = nullptr;
    QCheckBox      *m_showAscii = nullptr;
    QCheckBox      *m_timestamp = nullptr;

    QLineEdit      *m_sendEdit = nullptr;
    QCheckBox      *m_sendHex = nullptr;
    QComboBox      *m_sendSuffix = nullptr;
    QPushButton    *m_sendBtn = nullptr;

    QLabel         *m_lastCard = nullptr;
    QLabel         *m_lastFrame = nullptr;
    QPushButton    *m_bindBtn = nullptr;

    QSerialPort    *m_serial = nullptr;
    QByteArray      m_rxBuffer;
    QString         m_detectedCard;
    int             m_rxCount = 0;
    int             m_txCount = 0;
};

#endif // PAGE_SERIAL_H
