import QtQuick
import QtQuick.Layouts
import ImageConverter

// 移动端底部固定操作栏：展示整体转换进度、体积节省汇总与大尺寸「开始转换 / 停止」主按钮
Rectangle {
    id: root

    implicitHeight: column.implicitHeight + 20
    color: Theme.bgCard
    border.width: 0

    // 顶部细分割线
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 1
        color: Theme.borderSubtle
    }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 10
        spacing: 8

        // 批量转换整体进度条
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            visible: converterController.isRunning || (converterController.batchTotal > 0 && converterController.batchCompleted < converterController.batchTotal)

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: converterController.isCancelling ? "正在取消剩余任务…" : "转换进度"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textSecondary
                    Layout.fillWidth: true
                }

                Text {
                    text: converterController.batchCompleted + " / " + converterController.batchTotal
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                    color: Theme.primaryText
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 6
                radius: 3
                color: Theme.primarySoft
                clip: true

                Rectangle {
                    height: parent.height
                    width: parent.width * Math.max(0.0, Math.min(1.0, converterController.overallProgress))
                    radius: 3
                    color: Theme.primary

                    Behavior on width {
                        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                    }
                }
            }
        }

        // 已完成汇总与「打开相册 / 目录」快捷按钮
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: taskModel.completedCount > 0 && !converterController.isRunning

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 30
                radius: Theme.radiusBadge
                color: Theme.primarySoft
                visible: taskModel.savingsSummary.length > 0

                Text {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    text: taskModel.savingsSummary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.Medium
                    color: Theme.primaryText
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
            }

            Item {
                Layout.fillWidth: true
                visible: taskModel.savingsSummary.length === 0
            }

            StyledButton {
                text: converterController.isAndroid ? "打开相册" : "打开目录"
                variant: "secondary"
                implicitHeight: 30
                fontSize: Theme.fontCaption
                onClicked: converterController.openOutputFolder()
            }
        }

        // 全宽触摸友好主按钮（48px 高度）
        StyledButton {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            variant: "primary"
            fontSize: 15
            cornerRadius: 10
            text: converterController.isCancelling
                ? "正在取消…"
                : (converterController.isRunning
                    ? "停止转换"
                    : (taskModel.pendingCount > 0
                        ? "开始转换（" + taskModel.pendingCount + " 张 -> " + conversionSettings.targetFormatName + "）"
                        : "开始转换"))
            enabled: !converterController.isCancelling && (taskModel.count > 0 || converterController.isRunning)
            onClicked: {
                if (converterController.isRunning) {
                    converterController.cancelConvert()
                } else {
                    converterController.startBatchConvert()
                }
            }
        }
    }
}
