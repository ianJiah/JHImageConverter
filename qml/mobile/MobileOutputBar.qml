import QtQuick
import QtQuick.Layouts
import ImageConverter

// 移动端底部固定操作栏：快捷输出格式切换胶囊、整体进度条、体积汇总与全宽主按钮
Rectangle {
    id: root

    // 是否显示底部快捷格式栏（通常仅在「任务」页开启，避免与设置页格式网格重复）
    property bool showQuickFormatBar: true

    // 构建当前版本已接入编码器的快捷格式列表
    readonly property var supportedFormats: {
        var defs = [
            { code: 1, name: "JPG" },
            { code: 2, name: "PNG" },
            { code: 3, name: "WebP" },
            { code: 4, name: "AVIF" },
            { code: 5, name: "HEIC" },
            { code: 6, name: "JXL" },
            { code: 7, name: "TIFF" },
            { code: 8, name: "BMP" }
        ]
        var list = []
        for (var i = 0; i < defs.length; ++i) {
            if (converterController.isFormatSupported(defs[i].code)) {
                list.push(defs[i])
            }
        }
        return list
    }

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

        // 快捷输出格式选择栏（非运行态常驻显示，无需切换设置页即可一键改格式）
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: root.showQuickFormatBar && !converterController.isRunning && root.supportedFormats.length > 0

            Text {
                text: qsTr("格式")
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.Medium
                color: Theme.textSecondary
            }

            Flickable {
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                contentWidth: formatChipsRow.implicitWidth
                contentHeight: 32
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.HorizontalFlick

                Row {
                    id: formatChipsRow
                    spacing: 6
                    height: 32

                    Repeater {
                        model: root.supportedFormats

                        Rectangle {
                            required property var modelData
                            readonly property bool isSelected: conversionSettings.targetFormat === modelData.code

                            width: Math.max(52, chipText.implicitWidth + 20)
                            height: 30
                            anchors.verticalCenter: parent.verticalCenter
                            radius: 15
                            color: isSelected ? Theme.primary : Theme.bgWindow
                            border.width: 1
                            border.color: isSelected ? Theme.primary : Theme.borderSubtle

                            Behavior on color {
                                ColorAnimation { duration: 120 }
                            }
                            Behavior on border.color {
                                ColorAnimation { duration: 120 }
                            }

                            Text {
                                id: chipText
                                anchors.centerIn: parent
                                text: modelData.name
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                font.weight: isSelected ? Font.DemiBold : Font.Medium
                                color: isSelected ? Theme.textOnPrimary : Theme.textMain
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: conversionSettings.targetFormat = modelData.code
                            }
                        }
                    }
                }
            }
        }

        // 批量转换整体进度条
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            visible: converterController.isRunning || (converterController.batchTotal > 0 && converterController.batchCompleted < converterController.batchTotal)

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: converterController.isCancelling ? qsTr("正在取消剩余任务…") : qsTr("转换进度")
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
                text: converterController.isAndroid ? qsTr("打开相册") : qsTr("打开目录")
                variant: "secondary"
                implicitHeight: 30
                fontSize: Theme.fontCaption
                onClicked: converterController.openOutputFolder()
            }
        }

        // 全宽触摸友好主按钮（48px 高度，支持智能「重新转换」）
        StyledButton {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            variant: "primary"
            fontSize: 15
            cornerRadius: 10
            text: converterController.isCancelling
                ? qsTr("正在取消…")
                : (converterController.isRunning
                    ? qsTr("停止转换")
                    : (taskModel.pendingCount > 0
                        ? qsTr("开始转换（%1 张 → %2）").arg(taskModel.pendingCount).arg(conversionSettings.targetFormatName)
                        : (taskModel.count > 0
                            ? qsTr("重新转换（%1 张 → %2）").arg(taskModel.count).arg(conversionSettings.targetFormatName)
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
}
