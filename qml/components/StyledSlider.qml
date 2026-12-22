import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ImageConverter

// 清新薄荷绿滑块组件：左侧标题、右侧实时数值、下方圆润滑条
ColumnLayout {
    id: root

    property string label: ""
    property string valueSuffix: ""
    property int value: 80
    property int from: 0
    property int to: 100
    property int stepSize: 1
    property bool controlEnabled: true

    signal valueModified(int newValue)

    spacing: 4
    Layout.fillWidth: true
    opacity: controlEnabled ? 1.0 : 0.5

    RowLayout {
        Layout.fillWidth: true

        Text {
            text: root.label
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        Rectangle {
            radius: 5
            color: Theme.primarySoft
            implicitWidth: valueLabel.implicitWidth + 12
            implicitHeight: 20

            Text {
                id: valueLabel
                anchors.centerIn: parent
                text: root.value + root.valueSuffix
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                font.weight: Font.DemiBold
                color: Theme.primaryText
            }
        }
    }

    Slider {
        id: slider
        Layout.fillWidth: true
        implicitHeight: 22
        from: root.from
        to: root.to
        stepSize: root.stepSize
        value: root.value
        enabled: root.controlEnabled
        snapMode: Slider.SnapAlways

        onMoved: root.valueModified(Math.round(slider.value))

        background: Rectangle {
            x: slider.leftPadding
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            implicitWidth: 160
            implicitHeight: 5
            width: slider.availableWidth
            height: implicitHeight
            radius: 3
            color: Theme.borderSubtle

            Rectangle {
                width: slider.visualPosition * parent.width
                height: parent.height
                color: Theme.primary
                radius: 3
            }
        }

        handle: Rectangle {
            x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            implicitWidth: 16
            implicitHeight: 16
            radius: 8
            color: Theme.bgCard
            border.width: 2
            border.color: slider.pressed ? Theme.primaryHover : Theme.primary

            scale: slider.pressed ? 1.12 : (slider.hovered ? 1.06 : 1.0)
            Behavior on scale {
                NumberAnimation { duration: 100 }
            }
        }
    }
}
