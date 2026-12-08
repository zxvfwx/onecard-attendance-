#include "appcontext.h"
#include "database.h"
#include "utils.h"
#include "face/faceengine.h"

#include <QDebug>
#include <QFileInfo>
#include <QStandardPaths>

AppContext &AppContext::instance()
{
    static AppContext ctx;
    return ctx;
}

AppContext::AppContext()
{
}

AppContext::~AppContext()
{
    delete m_face;
    m_face = nullptr;
}

QString AppContext::dataDir() const
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QFileInfo(Database::instance().databasePath()).absolutePath();
    return base;
}

QString AppContext::facesDir() const
{
    const QString dir = dataDir() + QStringLiteral("/faces");
    Utils::ensureDir(dir);
    return dir;
}

FaceEngine *AppContext::faceEngine()
{
    if (!m_face) {
        m_face = new FaceEngine();
        m_face->setConfig(config());
    }
    return m_face;
}

QString AppContext::initFaceEngine()
{
    if (m_face && m_face->isReady())
        return QString();

    m_faceTried = true;
    FaceEngine *eng = faceEngine();
    eng->setConfig(config());

    if (eng->init()) {
        qInfo() << "[AppContext] 人脸引擎就绪，特征维度 =" << eng->featureSize()
                << "模式 =" << (eng->isMockMode() ? "模拟" : "真实");
        return QString();
    }
    return eng->errorString();
}

bool AppContext::faceEngineReady() const
{
    return m_face && m_face->isReady();
}

AppConfig AppContext::config() const
{
    return Database::instance().config();
}

void AppContext::saveConfig(const AppConfig &cfg)
{
    Database::instance().saveConfig(cfg);
    if (m_face)
        m_face->setConfig(cfg);
    emit themeChanged(cfg.theme);
}

QString AppContext::themeName() const
{
    return Database::instance().setting(QStringLiteral("theme"), QStringLiteral("light"));
}

bool AppContext::hasFaceFeature(int employeeId) const
{
    std::vector<float> f;
    return Database::instance().faceFeature(employeeId, &f);
}

bool AppContext::findBestMatch(const std::vector<float> &feature,
                               Employee *best, float *bestScore) const
{
    if (bestScore)
        *bestScore = 0.0f;
    if (feature.empty() || !m_face || !m_face->isReady())
        return false;

    const QVector<QPair<int, QByteArray>> all = Database::instance().allFaceFeatures();
    float top = 0.0f;
    int topId = 0;

    for (const QPair<int, QByteArray> &p : all) {
        const std::vector<float> ref = Utils::blobToFeature(p.second);
        if (ref.empty() || ref.size() != feature.size())
            continue;
        const float score = m_face->similarity(feature, ref);
        if (score > top) {
            top = score;
            topId = p.first;
        }
    }

    if (bestScore)
        *bestScore = top;
    if (topId == 0)
        return false;

    Employee emp;
    if (!Database::instance().employeeById(topId, &emp))
        return false;
    if (best)
        *best = emp;
    return true;
}
