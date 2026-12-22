import QtQuick
import ImageConverter

// 分段切换控件：用于一键切换「精简 / 专业」模式
Rectangle {
    id: root

    property var options: ["精简模式", "专业模式"]
    property int currentIndex: 0

    signal indexChangedByUser(int index)

    implicitHeight: 36
    radius: 10
    color: Theme.bgWindow
    border.width: 1
    border.color: Theme.borderSubtle

    // 滑动选中背景胶囊
    Rectangle {
        id: indicator
        width: (root.width - 6) / Math.max(1, root.options.length)
        height: root.height - 6
        y: 3
        x: 3 + root.currentIndex * width
        radius: 7
        color: Theme.bgCard
        border.width: 1
        border.color: Theme.borderSubtle

        Behavior on x {
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }
    }

    Row {
        anchors.fill: parent
        anchors.margins: 3

        Repeater {
            model: root.options

            Item {
                width: (root.width - 6) / Math.max(1, root.options.length)
                height: root.height - 6

                Text {
                    anchors.centerIn: parent
                    text: modelData
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.weight: root.currentIndex === index ? Font.DemiBold : Font.Normal
                    color: root.currentIndex === index ? Theme.primaryText : Theme.textMuted

                    Behavior on color {
                        ColorAnimation { duration: 150 }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (root.currentIndex !== index) {
                            root.currentIndex = index
                            root.indexChangedByUser(index)
                        }
                    }
                }
            }
        }
    }
}
