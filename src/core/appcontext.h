#ifndef APP_CONTEXT_H
#define APP_CONTEXT_H

// ============================================================================
//  appcontext.h - 全局上下文
//
//  * 保存当前登录用户
//  * 持有单人脸识别引擎实例（所有页面共用，避免重复加载 100MB 模型）
//  * 提供统一的人脸特征比对接口，业务页面不需要直接接触 SeetaFace
// ============================================================================

#include "core/models.h"

#include <QObject>
#include <QString>

#include <vector>

class FaceEngine;

class AppContext : public QObject
{
    Q_OBJECT
public:
    static AppContext &instance();

    void setCurrentUser(const Employee &emp) { m_user = emp; }
    Employee currentUser() const { return m_user; }
    bool isLoggedIn() const { return m_user.id > 0; }

    /** 人脸引擎（可能为空模板，需先调用 initFaceEngine） */
    FaceEngine *faceEngine();
    /** 加载模型，返回失败原因（成功返回空字符串） */
    QString initFaceEngine();
    bool faceEngineReady() const;

    /** 配置（每次从数据库读取，保证修改后立即生效） */
    AppConfig config() const;
    void saveConfig(const AppConfig &cfg);

    /** 当前主题名 dark / light */
    QString themeName() const;

    /** 应用数据目录 */
    QString dataDir() const;
    QString facesDir() const;

    /**
     * 在已录入人脸的员工中找出与 feature 最相似的人。
     * @param best      输出最佳匹配（可为空指针）
     * @param bestScore 输出最佳相似度
     */
    bool findBestMatch(const std::vector<float> &feature,
                       Employee *best, float *bestScore) const;

    /** 某个员工的人脸绑定关系是否建立 */
    bool hasFaceFeature(int employeeId) const;

    /** 业务数据发生变化后广播，各页面收到后自行刷新 */
    void notifyDataChanged() { emit dataChanged(); }

signals:
    void themeChanged(const QString &theme);
    void dataChanged();          //!< 任何业务数据变化（供页面刷新）

private:
    AppContext();
    ~AppContext();
    Q_DISABLE_COPY(AppContext)

    Employee    m_user;
    FaceEngine *m_face = nullptr;
    bool        m_faceTried = false;
};

#endif // APP_CONTEXT_H
