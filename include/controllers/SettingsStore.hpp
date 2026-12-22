#pragma once

#include "models/ConversionSettings.hpp"

#include <QObject>
#include <QString>
#include <QTimer>

namespace jh
{

// 设置持久化管理器：将用户偏好以 JSON 格式防抖保存至本地配置目录，并在启动时自动恢复
class SettingsStore : public QObject
{
    Q_OBJECT

public:
    // 构造设置持久化对象并绑定到 ConversionSettings
    explicit SettingsStore(ConversionSettings* settings, QObject* parent = nullptr);

    // 析构前若存在未落盘的更改则立即保存
    ~SettingsStore() override;

    // 从本地配置文件加载设置（文件不存在或损坏时安全保持默认值）
    void load();

    // 立即将当前设置写入配置文件
    void saveNow() const;

    // 获取配置文件绝对路径
    QString configFilePath() const;

private slots:
    // 监听设置变更，启动 400ms 防抖定时器避免拖动滑块时频繁写盘
    void scheduleSave();

private:
    ConversionSettings* m_settings = nullptr;   // 被持久化的转换设置模型
    QTimer m_saveTimer;                         // 400ms 防抖写入定时器
    bool m_isLoading = false;                   // 加载期间屏蔽触发重复保存
};

} // namespace jh
