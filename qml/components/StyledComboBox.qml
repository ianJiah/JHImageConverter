import QtQuick
import QtQuick.Controls.Basic
import ImageConverter

// 清新风格下拉选择框
ComboBox {
    id: control

    implicitHeight: 32
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    hoverEnabled: true

    background: Rectangle {
        radius: Theme.radiusControl
        color: control.hovered ? Theme.bgSubtle : Theme.bgCard
        border.width: 1
        border.color: control.popup.visible || control.hovered ? Theme.primary : Theme.borderSubtle

        Behavior on border.color {
            ColorAnimation { duration: 120 }
        }
    }

    contentItem: Text {
        leftPadding: 10
        rightPadding: control.indicator.width + 12
        text: control.displayText
        font: control.font
        color: Theme.textMain
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Text {
        x: control.width - width - 10
        y: (control.height - height) / 2
        text: "▾"
        font.pixelSize: 12
        color: Theme.textMuted
    }

    delegate: ItemDelegate {
        width: control.width
        height: 30
        highlighted: control.highlightedIndex === index

        contentItem: Text {
            text: control.textRole ? (Array.isArray(control.model) ? modelData[control.textRole] : model[control.textRole]) : modelData
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: highlighted ? Theme.primaryText : Theme.textMain
            verticalAlignment: Text.AlignVCenter
            leftPadding: 6
            elide: Text.ElideRight
        }

        background: Rectangle {
            color: highlighted ? Theme.primarySoft : "transparent"
            radius: 4
        }
    }

    popup: Popup {
        y: control.height + 4
        width: control.width
        padding: 4
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 220)

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}
        }

        background: Rectangle {
            color: Theme.bgCard
            border.width: 1
            border.color: Theme.borderSubtle
            radius: Theme.radiusControl
        }
    }
}
