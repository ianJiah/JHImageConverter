import QtQuick
import QtQuick.Layouts
import ImageConverter

// 色彩管理分区（专业模式显示）：ICC 色彩空间、渲染意图与黑点补偿
ColumnLayout {
    id: root

    spacing: 10
    Layout.fillWidth: true

    Text {
        text: "色彩管理 (ICC)"
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.textMain
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        Text {
            text: "目标色彩空间"
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        StyledComboBox {
            Layout.preferredWidth: 132
            model: ["保持原样", "sRGB", "Display P3", "Adobe RGB"]
            currentIndex: conversionSettings.colorSpace
            onActivated: function(idx) {
                conversionSettings.colorSpace = idx
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        Text {
            text: "渲染意图"
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        StyledComboBox {
            Layout.preferredWidth: 132
            model: ["感知", "相对比色", "饱和度", "绝对比色"]
            currentIndex: conversionSettings.renderingIntent
            onActivated: function(idx) {
                conversionSettings.renderingIntent = idx
            }
        }
    }

    StyledSwitch {
        label: "黑点补偿 (BPC)"
        description: "映射暗部动态范围，避免阴影死黑"
        checked: conversionSettings.blackPointCompensation
        onToggled: function(state) {
            conversionSettings.blackPointCompensation = state
        }
    }
}
