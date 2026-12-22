#pragma once

#include "models/ConversionSettings.hpp"
#include "models/TaskListModel.hpp"

#include <QList>
#include <QObject>
#include <QString>
#include <QThreadPool>
#include <QUrl>

namespace jh
{

// 图片转换控制器：负责接收 QML 指令、后台扫描导入文件并调度批量转换生命周期
class ConverterController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool isRunning READ isRunning NOTIFY runningStateChanged)
    Q_PROPERTY(bool isScanning READ isScanning NOTIFY scanningStateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)

public:
    // 构造控制器并绑定任务模型与设置对象
    ConverterController(
        TaskListModel* taskModel,
        ConversionSettings* settings,
        QObject* parent = nullptr
    );

    // 是否正在执行批量转换
    bool isRunning() const { return m_isRunning; }

    // 是否正在扫描导入图片文件
    bool isScanning() const { return m_isScanning; }

    // 当前底部状态提示文本
    QString statusMessage() const { return m_statusMessage; }

    // 获取应用版本号
    QString appVersion() const;

    // 接收拖拽或文件选择对话框返回的 URL 列表并在后台线程扫描导入
    Q_INVOKABLE void addUrls(const QList<QUrl>& urls);

    // 设置自定义输出目录（接收 FolderDialog 返回的 URL）
    Q_INVOKABLE void setOutputDirFromUrl(const QUrl& url);

    // 启动当前队列中的批量转换任务（M1 基础骨架阶段仅校验参数并提示后续接入）
    Q_INVOKABLE void startBatchConvert();

    // 取消当前转换任务
    Q_INVOKABLE void cancelConvert();

    // 打开系统文件管理器定位指定文件
    Q_INVOKABLE void revealInExplorer(const QString& filePath);

    // 获取支持的文件对话框过滤器字符串列表
    Q_INVOKABLE QStringList nameFilters() const;

signals:
    // 转换运行状态变更
    void runningStateChanged(bool running);

    // 扫描导入状态变更
    void scanningStateChanged(bool scanning);

    // 底部状态提示文本变更
    void statusMessageChanged(const QString& message);

private:
    // 更新底部状态提示文本
    void setStatusMessage(const QString& message);

    TaskListModel* m_taskModel = nullptr;       // 任务队列数据模型
    ConversionSettings* m_settings = nullptr;   // 转换参数设置对象
    QThreadPool m_scanPool;                     // 文件扫描专用线程池（避免阻塞 UI 线程）
    bool m_isRunning = false;                   // 当前是否正在转换
    bool m_isScanning = false;                  // 当前是否正在扫描文件
    quint64 m_nextTaskId = 1;                   // 递增任务编号生成器
    QString m_statusMessage;                    // 当前提示文本
};

} // namespace jh
