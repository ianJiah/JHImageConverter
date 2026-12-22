import QtQuick
import QtQuick.Layouts
import ImageConverter

// 清新薄荷绿开关行组件
RowLayout {
    id: root

    property string label: ""
    property string description: ""
    property bool checked: false
    property bool controlEnabled: true

    signal toggled(bool newState)

    Layout.fillWidth: true
    spacing: 10
    opacity: controlEnabled ? 1.0 : 0.5

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 1

        Text {
            text: root.label
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
            elide: Text.ElideRight
        }

        Text {
            visible: root.description.length > 0
            text: root.description
            font.family: Theme.fontFamily
            font.pixelSize: 10
            color: Theme.textMuted
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
    }

    Rectangle {
        id: track
        implicitWidth: 38
        implicitHeight: 22
        radius: 11
        color: root.checked ? Theme.primary : Theme.borderStrong

        Behavior on color {
            ColorAnimation { duration: 140 }
        }

        Rectangle {
            width: 16
            height: 16
            radius: 8
            y: 3
            x: root.checked ? parent.width - width - 3 : 3
            color: Theme.bgCard

            Behavior on x {
                NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
            }
        }

        MouseArea {
            anchors.fill: parent
            enabled: root.controlEnabled
            cursorShape: Qt.PointingHandCursor
            onClicked: root.toggled(!root.checked)
        }
    }
}
