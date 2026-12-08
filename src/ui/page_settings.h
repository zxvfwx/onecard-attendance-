#ifndef PAGE_SETTINGS_H
#define PAGE_SETTINGS_H

// ============================================================================
//  page_settings.h - 系统设置
//
//  * 公司信息与界面主题
//  * 考勤规则（上班/下班时间、迟到宽限）
//  * 饭卡规则（三餐价格、单次限额、低余额提醒）
//  * 人脸识别（阈值、最小人脸、识别间隔）
//  * 读卡器（串口、波特率、模式）
//  * 系统信息（数据库路径、模型路径、身份证）与演示数据重置
// ============================================================================

#include <QWidget>

class QTimeEdit;
class QSpinBox;
class QDoubleSpinBox;
class QLineEdit;
class QComboBox;
class QLabel;
class QSlider;
class QPushButton;

class PageSettings : public QWidget
{
    Q_OBJECT
public:
    explicit PageSettings(QWidget *parent = nullptr);

    void refresh();

private slots:
    void onSave();
    void onReset();
    void onResetDemo();
    void onTestReader();

private:
    void buildUi();
    QWidget *buildAttendanceGroup();
    QWidget *buildMealGroup();
    QWidget *buildFaceGroup();
    QWidget *buildDeviceGroup();
    QWidget *buildSystemGroup();

    // 考勤
    QTimeEdit      *m_workStart = nullptr;
    QTimeEdit      *m_workEnd = nullptr;
    QSpinBox       *m_grace = nullptr;

    // 饭卡
    QDoubleSpinBox *m_breakfast = nullptr;
    QDoubleSpinBox *m_lunch = nullptr;
    QDoubleSpinBox *m_dinner = nullptr;
    QDoubleSpinBox *m_limit = nullptr;
    QDoubleSpinBox *m_lowBalance = nullptr;

    // 人脸
    QSlider        *m_threshold = nullptr;
    QLabel         *m_thresholdLabel = nullptr;
    QSpinBox       *m_minFace = nullptr;
    QSpinBox       *m_interval = nullptr;

    // 设备
    QComboBox      *m_mode = nullptr;
    QComboBox      *m_port = nullptr;
    QComboBox      *m_baud = nullptr;

    // 系统
    QLineEdit      *m_company = nullptr;
    QComboBox      *m_theme = nullptr;
    QLabel         *m_sysInfo = nullptr;
    QLabel         *m_readerTest = nullptr;
};

#endif // PAGE_SETTINGS_H
