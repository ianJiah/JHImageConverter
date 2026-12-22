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
        label: "输出到源文件目录"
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
                text: conversionSettings.outputDir.length > 0 ? conversionSettings.outputDir : "请选择输出目录…"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                color: conversionSettings.outputDir.length > 0 ? Theme.textMain : Theme.textMuted
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideMiddle
            }
        }

        StyledButton {
            text: "浏览"
            variant: "secondary"
            onClicked: root.selectOutputDirRequested()
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        visible: conversionSettings.proMode

        Text {
            text: "重名处理"
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        StyledComboBox {
            Layout.preferredWidth: 120
            model: ["自动重命名", "覆盖原文件", "跳过"]
            currentIndex: conversionSettings.conflictPolicy
            onActivated: function(idx) {
                conversionSettings.conflictPolicy = idx
            }
        }
    }

    // 全宽薄荷绿主操作按钮
    StyledButton {
        Layout.fillWidth: true
        Layout.preferredHeight: 42
        variant: "primary"
        fontSize: 14
        text: converterController.isRunning
            ? "停止转换"
            : (taskModel.pendingCount > 0
                ? "开始转换（" + taskModel.pendingCount + " 项）"
                : "开始转换")
        enabled: taskModel.count > 0 || converterController.isRunning
        onClicked: {
            if (converterController.isRunning) {
                converterController.cancelConvert()
            } else {
                converterController.startBatchConvert()
            }
        }
    }
}
