#ifndef THEME_H
#define THEME_H

// ============================================================================
//  theme.h - 全局配色与样式表
//
//  配色思路（自主设计，不走常见的“科技蓝”）：
//    主色：深青绿 #0F766E —— 考勤/饭卡这类“办公+食堂”场景更沉稳耐看
//    强调：琥珀 #D97706 —— 用于消费/充值等金额相关的强调
//    成功/警告/危险：绿 / 琥珀 / 深红
//
//  两套主题：
//    light（默认）：白底 + 顶栏深青绿，贴近日常办公系统
//    dark （大屏）：深底 + 同主色，适合挂在食堂/门厅的显示屏
// ============================================================================

#include <QColor>
#include <QString>

namespace Theme {

enum class Mode {
    Light = 0,
    Dark  = 1
};

struct Palette
{
    QColor bg;            //!< 页面背景
    QColor surface;       //!< 卡片背景
    QColor surfaceAlt;    //!< 次级背景 / 表头
    QColor border;        //!< 边框
    QColor text;          //!< 主文字
    QColor textDim;       //!< 次要文字
    QColor primary;       //!< 主色
    QColor primaryDark;   //!< 主色加深（按下/顶栏）
    QColor primarySoft;   //!< 主色浅底（选中态/标签）
    QColor accent;        //!< 强调色（金额/数字）
    QColor success;
    QColor warning;
    QColor danger;
    QColor navBar;        //!< 顶栏 / 侧栏
    QColor navText;       //!< 顶栏文字
};

Mode    currentMode();
void    setMode(Mode mode);
void    setModeFromName(const QString &name);   //!< "light" / "dark"
QString modeName();
bool    isDark();

const Palette &palette();

/** 生成完整 QSS */
QString styleSheet();

/** 便捷：给 QLabel 用的行内颜色样式 */
QString textStyle(const QColor &c, int px = 0, bool bold = false);

} // namespace Theme

#endif // THEME_H
