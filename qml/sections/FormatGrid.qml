import QtQuick
import QtQuick.Layouts
import ImageConverter

// 输出格式选择网格：8 种主流格式一键切换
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
        text: "输出格式"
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
                readonly property bool isSelected: conversionSettings.targetFormat === modelData.code

                Layout.fillWidth: true
                Layout.preferredHeight: 34
                radius: Theme.radiusControl
                color: isSelected ? Theme.primary : (cellHover.hovered ? Theme.bgDropZone : Theme.bgCard)
                border.width: 1
                border.color: isSelected ? Theme.primary : (cellHover.hovered ? Theme.borderDropZone : Theme.borderSubtle)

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
                    color: isSelected ? Theme.textOnPrimary : (cellHover.hovered ? Theme.primaryText : Theme.textMain)
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: conversionSettings.targetFormat = modelData.code
                }
            }
        }
    }
}
