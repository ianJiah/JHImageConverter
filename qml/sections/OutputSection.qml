import QtQuick
import QtQuick.Layouts
import ImageConverter

// 底部固定输出栏：输出目录、重名策略与全宽「开始转换」主按钮
ColumnLayout {
    id: root

    signal selectOutputDirRequested()

    spacing: 10
    Layout.fillWidth: true

    StyledSwitch {
        label: qsTr("输出到源文件目录")
        checked: conversionSettings.outputToSourceDir
        onToggled: function(state) {
            conversionSettings.outputToSourceDir = state
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        visible: !conversionSettings.outputToSourceDir

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            radius: Theme.radiusControl
            color: Theme.bgWindow
            border.width: 1
            border.color: Theme.borderSubtle

            Text {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                text: conversionSettings.outputDir.length > 0 ? conversionSettings.outputDir : qsTr("请选择输出目录…")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                color: conversionSettings.outputDir.length > 0 ? Theme.textMain : Theme.textMuted
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideMiddle
            }
        }

        StyledButton {
            text: qsTr("浏览")
            variant: "secondary"
            onClicked: root.selectOutputDirRequested()
        }
    }

    StyledSwitch {
        visible: !conversionSettings.outputToSourceDir
        label: qsTr("保留原目录结构")
        description: qsTr("按导入文件夹的相对子路径创建输出目录")
        checked: conversionSettings.preserveFolderStructure
        onToggled: function(state) {
            conversionSettings.preserveFolderStructure = state
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        visible: conversionSettings.proMode

        Text {
            text: qsTr("重名处理")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        StyledComboBox {
            Layout.preferredWidth: 132
            model: [qsTr("自动重命名"), qsTr("覆盖原文件"), qsTr("跳过")]
            currentIndex: conversionSettings.conflictPolicy
            onActivated: function(idx) {
                conversionSettings.conflictPolicy = idx
            }
        }
    }

    StyledSwitch {
        visible: conversionSettings.proMode
        label: qsTr("仅在体积更小时保存")
        description: qsTr("同格式且未改动像素时，若输出未变小则跳过")
        checked: conversionSettings.onlyIfSmaller
        onToggled: function(state) {
            conversionSettings.onlyIfSmaller = state
        }
    }

    // 批量转换整体进度条（运行中或本批刚结束时展示）
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4
        visible: converterController.isRunning || (converterController.batchTotal > 0 && converterController.batchCompleted < converterController.batchTotal)

        RowLayout {
            Layout.fillWidth: true

            Text {
                text: qsTr("转换进度")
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

    // 批量转换体积节省汇总与快捷打开输出目录
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        visible: taskModel.completedCount > 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 28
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
            text: qsTr("打开目录")
            variant: "secondary"
            implicitHeight: 28
            fontSize: Theme.fontCaption
            onClicked: converterController.openOutputFolder()
        }
    }

    // 全宽薄荷绿主操作按钮
    StyledButton {
        Layout.fillWidth: true
        Layout.preferredHeight: 42
        variant: "primary"
        fontSize: 14
        text: converterController.isCancelling
            ? qsTr("正在取消…")
            : (converterController.isRunning
                ? qsTr("停止转换")
                : (taskModel.pendingCount > 0
                    ? qsTr("开始转换（%1 项）").arg(taskModel.pendingCount)
                    : (taskModel.count > 0
                        ? qsTr("重新转换（%1 项）").arg(taskModel.count)
                        : qsTr("开始转换"))))
        enabled: !converterController.isCancelling && (taskModel.count > 0 || converterController.isRunning)
        onClicked: {
            if (converterController.isRunning) {
                converterController.cancelConvert()
            } else if (taskModel.pendingCount > 0) {
                converterController.startBatchConvert()
            } else if (taskModel.count > 0 && taskModel.resetAllTasks() > 0) {
                converterController.startBatchConvert()
            }
        }
    }
}
