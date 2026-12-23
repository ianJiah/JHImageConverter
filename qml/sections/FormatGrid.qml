import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ImageConverter

// 输出格式选择网格：8 种格式一键切换，自动标识当前构建已接入与待扩展格式
ColumnLayout {
    id: root

    spacing: 8
    Layout.fillWidth: true

    readonly property var formats: [
        { code: 1, name: "JPG" },
        { code: 2, name: "PNG" },
        { code: 3, name: "WebP" },
        { code: 4, name: "AVIF" },
        { code: 5, name: "HEIC" },
        { code: 6, name: "JXL" },
        { code: 7, name: "TIFF" },
        { code: 8, name: "BMP" }
    ]

    Text {
        text: qsTr("输出格式")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.textMain
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 4
        rowSpacing: 8
        columnSpacing: 8

        Repeater {
            model: root.formats

            Rectangle {
                required property var modelData
                readonly property bool isSupported: converterController.isFormatSupported(modelData.code)
                readonly property bool isSelected: conversionSettings.targetFormat === modelData.code && isSupported

                Layout.fillWidth: true
                Layout.preferredHeight: 34
                radius: Theme.radiusControl
                opacity: isSupported ? 1.0 : 0.55
                color: isSelected
                    ? Theme.primary
                    : (isSupported && cellHover.hovered ? Theme.bgDropZone : (isSupported ? Theme.bgCard : Theme.bgSubtle))
                border.width: 1
                border.color: isSelected
                    ? Theme.primary
                    : (isSupported && cellHover.hovered ? Theme.borderDropZone : Theme.borderSubtle)

                Behavior on color {
                    ColorAnimation { duration: 120 }
                }
                Behavior on border.color {
                    ColorAnimation { duration: 120 }
                }

                HoverHandler {
                    id: cellHover
                }

                Text {
                    anchors.centerIn: parent
                    text: modelData.name
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.weight: isSelected ? Font.DemiBold : Font.Medium
                    color: isSelected
                        ? Theme.textOnPrimary
                        : (!isSupported ? Theme.textMuted : (cellHover.hovered ? Theme.primaryText : Theme.textMain))
                }

                // 未接入格式右上角小圆点指示
                Rectangle {
                    visible: !parent.isSupported
                    width: 5
                    height: 5
                    radius: 3
                    color: Theme.warningText
                    opacity: 0.7
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: 4
                }

                ToolTip.visible: !isSupported && cellHover.hovered
                ToolTip.delay: 250
                ToolTip.text: qsTr("当前版本暂不支持导出 %1").arg(modelData.name)

                MouseArea {
                    anchors.fill: parent
                    cursorShape: parent.isSupported ? Qt.PointingHandCursor : Qt.ForbiddenCursor
                    onClicked: {
                        if (parent.isSupported) {
                            conversionSettings.targetFormat = modelData.code
                        } else {
                            converterController.notifyMessage(
                                qsTr("当前版本暂不支持导出 %1 格式。").arg(modelData.name)
                            )
                        }
                    }
                }
            }
        }
    }
}
