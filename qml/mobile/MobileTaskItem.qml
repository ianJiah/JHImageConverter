import QtQuick
import QtQuick.Layouts
import ImageConverter

// 移动端任务卡片组件：专为触摸操作优化，无悬停依赖，支持点击查看错误、快捷分享、单图重转与移除
Rectangle {
    id: root

    required property var taskId
    required property string sourcePath
    required property string outputPath
    required property string fileName
    required property string sourceFormatName
    required property string dimensionsText
    required property string fileSizeText
    required property string outputSizeText
    required property int statusCode
    required property string statusText
    required property int progress
    required property string errorMessage
    required property string thumbnailUrl
    required property string targetFormatName

    signal errorClicked(string title, string message)

    readonly property bool isCompleted: root.statusCode === 3
    readonly property bool isFailed: root.statusCode === 4
    readonly property bool isSkipped: root.statusCode === 5
    readonly property bool isCancelled: root.statusCode === 6
    readonly property bool isProcessing: root.statusCode === 1 || root.statusCode === 2
    readonly property bool canReconvert: !converterController.isRunning && (root.isCompleted || root.isFailed || root.isSkipped || root.isCancelled)

    implicitHeight: 84
    radius: Theme.radiusCard
    color: Theme.bgCard
    border.width: 1
    border.color: root.isFailed ? Theme.dangerText : (root.isCompleted ? Theme.borderDropZone : Theme.borderSubtle)

    RowLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 10

        // 圆角异步缩略图
        Rectangle {
            Layout.preferredWidth: 56
            Layout.preferredHeight: 56
            radius: 8
            color: Theme.bgSubtle
            clip: true
            border.width: 1
            border.color: Theme.borderSubtle

            Image {
                anchors.fill: parent
                source: root.thumbnailUrl
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: true
                sourceSize.width: 112
                sourceSize.height: 112
            }

            Text {
                anchors.centerIn: parent
                visible: parent.children[0].status !== Image.Ready
                text: root.sourceFormatName
                font.family: Theme.fontFamily
                font.pixelSize: 10
                font.weight: Font.DemiBold
                color: Theme.textMuted
            }
        }

        // 文件信息 + 状态 + 进度条
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Text {
                Layout.fillWidth: true
                text: root.fileName
                font.family: Theme.fontFamily
                font.pixelSize: 13
                font.weight: Font.Medium
                color: Theme.textMain
                elide: Text.ElideMiddle
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                // 原格式 / 转换方向徽章
                Rectangle {
                    implicitWidth: srcFmtText.implicitWidth + 10
                    implicitHeight: 18
                    radius: 4
                    color: Theme.bgWindow

                    Text {
                        id: srcFmtText
                        anchors.centerIn: parent
                        text: root.targetFormatName.length > 0
                            ? root.sourceFormatName + " → " + root.targetFormatName
                            : root.sourceFormatName
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        font.weight: Font.Medium
                        color: root.isCompleted ? Theme.primaryText : Theme.textSecondary
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: root.outputSizeText.length > 0
                        ? root.fileSizeText + " → " + root.outputSizeText
                        : (root.dimensionsText.length > 0
                            ? root.dimensionsText + " · " + root.fileSizeText
                            : root.fileSizeText)
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    color: Theme.textMuted
                    elide: Text.ElideRight
                }
            }

            // 单任务状态与进度
            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Rectangle {
                    implicitWidth: statusLbl.implicitWidth + 10
                    implicitHeight: 18
                    radius: 4
                    color: root.isCompleted ? Theme.primarySoft
                        : (root.isFailed ? Theme.dangerSoft
                        : (root.isSkipped ? Theme.warningSoft
                        : (root.isProcessing ? Theme.infoSoft : Theme.bgSubtle)))

                    Text {
                        id: statusLbl
                        anchors.centerIn: parent
                        text: root.isProcessing ? (root.statusText + " " + root.progress + "%") : root.statusText
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        font.weight: Font.Medium
                        color: root.isCompleted ? Theme.primaryText
                            : (root.isFailed ? Theme.dangerText
                            : (root.isSkipped ? Theme.warningText
                            : (root.isProcessing ? Theme.infoText : Theme.textMuted)))
                    }
                }

                // 处理中进度条
                Rectangle {
                    visible: root.isProcessing
                    Layout.fillWidth: true
                    height: 4
                    radius: 2
                    color: Theme.infoSoft
                    clip: true

                    Rectangle {
                        height: parent.height
                        width: parent.width * Math.max(0, Math.min(100, root.progress)) / 100.0
                        radius: 2
                        color: Theme.primary
                    }
                }

                // 失败/跳过时点击查看详情
                Text {
                    visible: (root.isFailed || root.isSkipped) && root.errorMessage.length > 0
                    Layout.fillWidth: true
                    text: qsTr("点此查看原因")
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                    color: root.isFailed ? Theme.dangerText : Theme.warningText
                    elide: Text.ElideRight
                }
            }
        }

        // 右侧触摸操作区：分享 / 重转 / 移除
        ColumnLayout {
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredWidth: root.canReconvert ? 88 : 54
            spacing: 4

            StyledButton {
                visible: root.isCompleted && root.outputPath.length > 0
                Layout.fillWidth: true
                implicitHeight: 28
                variant: "secondary"
                fontSize: 11
                text: converterController.isAndroid ? qsTr("分享") : qsTr("定位")
                onClicked: converterController.shareFile(root.outputPath)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                visible: !root.isProcessing

                StyledButton {
                    visible: root.canReconvert
                    Layout.fillWidth: true
                    implicitHeight: root.isCompleted ? 26 : 32
                    variant: "ghost"
                    fontSize: 11
                    text: qsTr("重转")
                    onClicked: converterController.reconvertTask(root.taskId)
                }

                StyledButton {
                    Layout.fillWidth: true
                    implicitHeight: root.isCompleted ? 26 : 32
                    variant: "danger"
                    fontSize: 11
                    text: qsTr("移除")
                    onClicked: taskModel.removeTask(root.taskId)
                }
            }
        }
    }

    // 失败/跳过整行点击弹窗提示（代替桌面端 Hover ToolTip）
    MouseArea {
        anchors.fill: parent
        anchors.rightMargin: root.canReconvert ? 100 : 66
        enabled: (root.isFailed || root.isSkipped) && root.errorMessage.length > 0
        onClicked: root.errorClicked(root.fileName, root.errorMessage)
    }
}
