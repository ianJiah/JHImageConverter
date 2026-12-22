import QtQuick
import QtQuick.Controls.Basic
import ImageConverter

// 统一风格按钮：支持 primary / secondary / ghost 三种视觉变体
Button {
    id: control

    property string variant: "secondary" // "primary" | "secondary" | "ghost" | "danger"
    property int cornerRadius: Theme.radiusButton
    property int fontSize: Theme.fontBody

    implicitHeight: variant === "primary" ? 40 : 32
    implicitWidth: Math.max(contentText.implicitWidth + 28, 68)
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    background: Rectangle {
        radius: control.cornerRadius
        color: {
            if (!control.enabled) {
                return Theme.borderSubtle
            }
            if (control.variant === "primary") {
                if (control.down) return Theme.primaryPressed
                if (control.hovered) return Theme.primaryHover
                return Theme.primary
            }
            if (control.variant === "danger") {
                return control.hovered ? Theme.dangerSoft : "transparent"
            }
            if (control.variant === "ghost") {
                return control.hovered ? Theme.bgDropZone : "transparent"
            }
            return control.down ? Theme.bgDropZoneHover : (control.hovered ? Theme.bgDropZone : Theme.bgCard)
        }
        border.width: control.variant === "secondary" ? 1 : 0
        border.color: control.hovered ? Theme.borderDropZone : Theme.borderSubtle

        Behavior on color {
            ColorAnimation { duration: 120 }
        }
        Behavior on border.color {
            ColorAnimation { duration: 120 }
        }
    }

    contentItem: Text {
        id: contentText
        text: control.text
        font.family: Theme.fontFamily
        font.pixelSize: control.fontSize
        font.weight: control.variant === "primary" ? Font.DemiBold : Font.Medium
        color: {
            if (!control.enabled) return Theme.textMuted
            if (control.variant === "primary") return Theme.textOnPrimary
            if (control.variant === "danger") return Theme.dangerText
            if (control.variant === "ghost") return control.hovered ? Theme.primaryText : Theme.textSecondary
            return control.hovered ? Theme.primaryText : Theme.textMain
        }
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
}
