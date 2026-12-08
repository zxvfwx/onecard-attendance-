#include "theme.h"

namespace {

Theme::Mode g_mode = Theme::Mode::Light;

// ---------------------------------------------------------------------------
//  浅色主题（默认）：白底 + 深青绿主色
// ---------------------------------------------------------------------------
const Theme::Palette kLight = {
    QColor("#F4F6F8"),   // bg
    QColor("#FFFFFF"),   // surface
    QColor("#F7F9FA"),   // surfaceAlt
    QColor("#DDE3E8"),   // border
    QColor("#1B2A33"),   // text
    QColor("#657886"),   // textDim
    QColor("#0F766E"),   // primary
    QColor("#0B5D56"),   // primaryDark
    QColor("#E6F2F0"),   // primarySoft
    QColor("#B45309"),   // accent（金额用琥珀）
    QColor("#15803D"),   // success
    QColor("#B45309"),   // warning
    QColor("#B91C1C"),   // danger
    QColor("#0F766E"),   // navBar
    QColor("#FFFFFF")    // navText
};

// ---------------------------------------------------------------------------
//  深色主题：大屏展示用
// ---------------------------------------------------------------------------
const Theme::Palette kDark = {
    QColor("#0F1A1D"),   // bg
    QColor("#16242A"),   // surface
    QColor("#1B2C33"),   // surfaceAlt
    QColor("#28404A"),   // border
    QColor("#E8F1F2"),   // text
    QColor("#8FA8B2"),   // textDim
    QColor("#14B8A6"),   // primary
    QColor("#0D9488"),   // primaryDark
    QColor("#123A38"),   // primarySoft
    QColor("#F59E0B"),   // accent
    QColor("#34D399"),   // success
    QColor("#FBBF24"),   // warning
    QColor("#F87171"),   // danger
    QColor("#0B1417"),   // navBar
    QColor("#E8F1F2")    // navText
};

QString hex(const QColor &c)
{
    return c.name(QColor::HexRgb);
}

QString rgba(const QColor &c, double alpha)
{
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(c.red()).arg(c.green()).arg(c.blue())
        .arg(QString::number(qBound(0.0, alpha, 1.0), 'f', 2));
}

} // namespace

namespace Theme {

Mode currentMode() { return g_mode; }
void setMode(Mode mode) { g_mode = mode; }

void setModeFromName(const QString &name)
{
    g_mode = (name.compare(QStringLiteral("dark"), Qt::CaseInsensitive) == 0)
                 ? Mode::Dark : Mode::Light;
}

QString modeName()
{
    return g_mode == Theme::Mode::Dark ? QStringLiteral("dark") : QStringLiteral("light");
}

bool isDark() { return g_mode == Theme::Mode::Dark; }

const Palette &palette()
{
    return g_mode == Theme::Mode::Dark ? kDark : kLight;
}

QString textStyle(const QColor &c, int px, bool bold)
{
    QString s = QStringLiteral("color:%1;").arg(hex(c));
    if (px > 0)
        s += QStringLiteral(" font-size:%1px;").arg(px);
    if (bold)
        s += QStringLiteral(" font-weight:700;");
    return s;
}

QString styleSheet()
{
    const Palette &p = palette();
    const bool dark = isDark();

    QString qss;
    qss.reserve(20000);

    // ---------------- 基础 ----------------
    qss += QStringLiteral(
        "QWidget { color:%1;"
        " font-family:'Microsoft YaHei UI','Microsoft YaHei','PingFang SC',"
        "'Noto Sans CJK SC','WenQuanYi Micro Hei',sans-serif; font-size:13px; }\n"
        "QMainWindow, QDialog { background:%2; }\n"
        "QToolTip { background:%3; color:%1; border:1px solid %4; padding:6px 8px;"
        " border-radius:6px; }\n")
        .arg(hex(p.text), hex(p.bg), hex(p.surface), hex(p.border));

    // ---------------- 容器 ----------------
    qss += QStringLiteral(
        "QWidget#PageRoot { background:%1; }\n"
        "QFrame#Card, QWidget#Card { background:%2; border:1px solid %3; border-radius:10px; }\n"
        "QFrame#StatCard { background:%2; border:1px solid %3; border-radius:10px; }\n"
        "QFrame#LoginPanel { background:%2; border:1px solid %3; border-radius:12px; }\n"
        "QWidget#NavBar { background:%4; }\n"
        "QFrame#PageHeader { background:%2; border-bottom:1px solid %3; }\n")
        .arg(hex(p.bg), hex(p.surface), hex(p.border), hex(p.navBar));

    // ---------------- 顶栏导航 ----------------
    qss += QStringLiteral(
        "QLabel#NavBrand { color:%1; font-size:19px; font-weight:700; }\n"
        "QLabel#NavBrandSub { color:%2; font-size:12px; }\n"
        "QLabel#NavUser { color:%1; font-size:13px; }\n"
        "QPushButton#NavTab { background:transparent; border:none; color:%3;"
        " padding:9px 11px; border-radius:6px; font-size:13px; }\n"
        "QPushButton#NavTab:hover { background:%4; color:%1; }\n"
        "QPushButton#NavTab:checked { background:%5; color:%1; font-weight:600; }\n"
        "QPushButton#NavAction { background:transparent; border:1px solid %4; color:%1;"
        " padding:7px 14px; border-radius:6px; }\n"
        "QPushButton#NavAction:hover { background:%4; }\n")
        .arg(hex(p.navText), rgba(p.navText, 0.70), rgba(p.navText, 0.82),
             rgba(p.navText, 0.16), rgba(p.navText, 0.24));

    // ---------------- 文字层级 ----------------
    qss += QStringLiteral(
        "QLabel#H1 { font-size:24px; font-weight:700; color:%1; }\n"
        "QLabel#H2 { font-size:18px; font-weight:700; color:%1; }\n"
        "QLabel#H3 { font-size:15px; font-weight:600; color:%1; }\n"
        "QLabel#PageTitle { font-size:22px; font-weight:700; color:%1; }\n"
        "QLabel#Dim { color:%2; }\n"
        "QLabel#DimSmall { color:%2; font-size:12px; }\n"
        "QLabel#BigNumber { font-size:28px; font-weight:700; color:%1; }\n"
        "QLabel#Mono { font-family:'Consolas','JetBrains Mono','DejaVu Sans Mono',monospace; }\n")
        .arg(hex(p.text), hex(p.textDim));

    // ---------------- 按钮 ----------------
    QString btn = QStringLiteral(
        "QPushButton { background:@surface; color:@text; border:1px solid @border;"
        " border-radius:6px; padding:7px 16px; min-height:20px; }\n"
        "QPushButton:has-menu { padding-right: 26px; }\n"
        "QPushButton[withIcon=\"true\"] { padding-left: 30px; }\n"
        "QPushButton:hover { background:@surfaceAlt; border-color:@primary; }\n"
        "QPushButton:pressed { background:@primarySoft; }\n"
        "QPushButton:disabled { color:@dimText; border-color:@border; background:@surfaceAlt; }\n"
        "QPushButton#Primary { background:@primary; color:#FFFFFF; border:1px solid @primary;"
        " font-weight:600; }\n"
        "QPushButton#Primary:hover { background:@primaryDark; border-color:@primaryDark; }\n"
        "QPushButton#Primary:pressed { background:@primaryDark; }\n"
        "QPushButton#Primary:disabled { background:@border; color:@dimText; border-color:@border; }\n"
        "QPushButton#Success { background:@success; color:#FFFFFF; border:1px solid @success;"
        " font-weight:600; }\n"
        "QPushButton#Danger { background:@danger; color:#FFFFFF; border:1px solid @danger;"
        " font-weight:600; }\n"
        "QPushButton#Ghost { background:transparent; border:1px solid @border; }\n"
        "QPushButton#Ghost:hover { background:@surfaceAlt; border-color:@primary; }\n"
        "QPushButton#Link { background:transparent; border:none; color:@primary; padding:2px 4px; }\n"
        "QPushButton#BigAction { background:@surfaceAlt; border:1px solid @border;"
        " border-radius:10px; font-size:15px; font-weight:600; padding:14px; }\n"
        "QPushButton#BigAction:hover { border-color:@primary; background:@primarySoft; }\n");
    btn = btn.replace(QStringLiteral("@surfaceAlt"), hex(p.surfaceAlt));
    btn = btn.replace(QStringLiteral("@surface"), hex(p.surface));
    btn = btn.replace(QStringLiteral("@border"), hex(p.border));
    btn = btn.replace(QStringLiteral("@text"), hex(p.text));
    btn = btn.replace(QStringLiteral("@dimText"), hex(p.textDim));
    btn = btn.replace(QStringLiteral("@primaryDark"), hex(p.primaryDark));
    btn = btn.replace(QStringLiteral("@primarySoft"), hex(p.primarySoft));
    btn = btn.replace(QStringLiteral("@primary"), hex(p.primary));
    btn = btn.replace(QStringLiteral("@success"), hex(p.success));
    btn = btn.replace(QStringLiteral("@danger"), hex(p.danger));
    qss += btn;

    // ---------------- 输入控件 ----------------
    qss += QStringLiteral(
        "QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QDateEdit, QTimeEdit,"
        " QTextEdit, QPlainTextEdit {"
        " background:%1; border:1px solid %2; border-radius:6px; padding:6px 10px;"
        " selection-background-color:%3; selection-color:#FFFFFF; }\n"
        "QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus,"
        " QDateEdit:focus, QTimeEdit:focus, QTextEdit:focus, QPlainTextEdit:focus {"
        " border:1px solid %3; }\n"
        "QLineEdit:disabled, QComboBox:disabled { color:%4; background:%5; }\n"
        "QComboBox::drop-down { border:none; width:22px; }\n"
        "QComboBox QAbstractItemView { background:%1; border:1px solid %2;"
        " selection-background-color:%3; selection-color:#FFFFFF; outline:none; padding:4px; }\n"
        "QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button,"
        " QDoubleSpinBox::down-button { width:16px; background:transparent; border:none; }\n")
        .arg(hex(p.surface), hex(p.border), hex(p.primary), hex(p.textDim), hex(p.surfaceAlt));

    // ---------------- 表格 ----------------
    qss += QStringLiteral(
        "QTableView, QTableWidget { background:%1; alternate-background-color:%2;"
        " gridline-color:%3; border:1px solid %3; border-radius:8px;"
        " selection-background-color:%4; selection-color:#FFFFFF; outline:none; }\n"
        "QTableView::item, QTableWidget::item { padding:6px 8px; border:none; }\n"
        "QHeaderView::section { background:%2; color:%5; padding:9px 8px; border:none;"
        " border-bottom:1px solid %3; font-weight:600; }\n"
        "QTableCornerButton::section { background:%2; border:none; }\n")
        .arg(hex(p.surface), hex(p.surfaceAlt), hex(p.border), hex(p.primary), hex(p.textDim));

    // ---------------- 列表 ----------------
    qss += QStringLiteral(
        "QListWidget, QListView, QTreeWidget { background:%1; border:1px solid %2;"
        " border-radius:8px; outline:none; }\n"
        "QListWidget::item { padding:8px; border-radius:6px; }\n"
        "QListWidget::item:selected { background:%3; color:#FFFFFF; }\n"
        "QListWidget::item:hover { background:%4; }\n")
        .arg(hex(p.surface), hex(p.border), hex(p.primary), hex(p.surfaceAlt));

    // ---------------- 滚动条 ----------------
    qss += QStringLiteral(
        "QScrollBar:vertical { background:transparent; width:10px; margin:2px; }\n"
        "QScrollBar::handle:vertical { background:%1; border-radius:5px; min-height:30px; }\n"
        "QScrollBar::handle:vertical:hover { background:%2; }\n"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }\n"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background:transparent; }\n"
        "QScrollBar:horizontal { background:transparent; height:10px; margin:2px; }\n"
        "QScrollBar::handle:horizontal { background:%1; border-radius:5px; min-width:30px; }\n"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width:0; }\n"
        "QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background:transparent; }\n")
        .arg(hex(p.border), hex(p.textDim));

    // ---------------- 其他 ----------------
    qss += QStringLiteral(
        "QGroupBox { border:1px solid %1; border-radius:8px; margin-top:14px;"
        " padding-top:12px; font-weight:600; background:%2; }\n"
        "QGroupBox::title { subcontrol-origin:margin; left:14px; padding:0 6px; color:%3; }\n"
        "QTabWidget::pane { border:1px solid %1; border-radius:8px; top:-1px; background:%2; }\n"
        "QTabBar::tab { background:transparent; color:%4; padding:9px 20px; border-radius:6px;"
        " margin-right:4px; }\n"
        "QTabBar::tab:selected { background:%5; color:#FFFFFF; }\n"
        "QTabBar::tab:hover:!selected { background:%6; }\n"
        "QProgressBar { border:1px solid %1; border-radius:6px; text-align:center;"
        " background:%6; height:14px; color:%3; }\n"
        "QProgressBar::chunk { background:%5; border-radius:5px; }\n"
        "QCheckBox, QRadioButton { spacing:8px; }\n"
        "QCheckBox::indicator, QRadioButton::indicator { width:16px; height:16px; }\n"
        "QStatusBar { background:%2; border-top:1px solid %1; color:%4; }\n"
        "QStatusBar::item { border:none; }\n"
        "QSplitter::handle { background:%1; }\n"
        "QFrame#HSep { background:%1; }\n")
        .arg(hex(p.border), hex(p.surface), hex(p.text), hex(p.textDim),
             hex(p.primary), hex(p.surfaceAlt));

    // ---------------- 状态药丸 ----------------
    qss += QStringLiteral(
        "QLabel#PillOk { background:%1; color:#FFFFFF; border-radius:9px; padding:2px 10px;"
        " font-size:12px; font-weight:600; }\n"
        "QLabel#PillWarn { background:%2; color:#FFFFFF; border-radius:9px; padding:2px 10px;"
        " font-size:12px; font-weight:600; }\n"
        "QLabel#PillBad { background:%3; color:#FFFFFF; border-radius:9px; padding:2px 10px;"
        " font-size:12px; font-weight:600; }\n"
        "QLabel#PillDim { background:%4; color:%5; border-radius:9px; padding:2px 10px;"
        " font-size:12px; font-weight:600; }\n")
        .arg(hex(p.success), hex(p.warning), hex(p.danger), hex(p.surfaceAlt), hex(p.textDim));

    if (dark) {
        qss += QStringLiteral(
            "QGroupBox { background:%1; }\n"
            "QTableView, QTableWidget { gridline-color:%2; }\n")
            .arg(hex(p.surface), hex(p.border));
    }

    return qss;
}

} // namespace Theme
