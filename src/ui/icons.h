#ifndef ICONS_H
#define ICONS_H

// ============================================================================
//  icons.h - 纯代码绘制的矢量图标
//
//  不依赖任何图片资源，避免中文路径/打包丢失图标的问题。
//  所有图标按 24x24 设计，绘制时缩放到指定尺寸，颜色可自定义。
// ============================================================================

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

namespace Icons {

enum class Glyph {
    Dashboard,     //!< 仪表 / 首页
    Face,          //!< 人脸
    Card,          //!< 饭卡
    Users,         //!< 员工
    Records,       //!< 记录
    Chart,         //!< 报表
    Settings,      //!< 设置
    Logout,        //!< 退出
    Power,         //!< 电源
    Clock,         //!< 时钟
    Check,         //!< 对勾
    Close,         //!< 叉
    Warning,       //!< 警告
    Plus,          //!< 加号
    Search,        //!< 搜索
    Money,         //!< 钱袋
    Camera,        //!< 相机
    Refresh,       //!< 刷新
    Delete,        //!< 垃圾桶
    Edit,          //!< 铅笔
    Export,        //!< 导出
    ArrowRight,    //!< 右箭头
    ArrowLeft,     //!< 左箭头
    Fingerprint,   //!< 指纹
    Chip,          //!< 芯片（读卡器）
    Bell,          //!< 铃铛
    Shield,        //!< 盾牌
    Building       //!< 公司
};

/** 生成指定尺寸、颜色的图标位图 */
QPixmap pixmap(Glyph g, int size, const QColor &color);

/** 生成 QIcon（自动兼容高 DPI，提供多尺寸） */
QIcon icon(Glyph g, const QColor &color);

/** 应用图标（窗口/任务栏） */
QIcon appIcon();

} // namespace Icons

#endif // ICONS_H
