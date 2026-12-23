import QtQuick
import QtQuick.Layouts
import ImageConverter

// 色彩管理分区（专业模式显示）：ICC 色彩空间、渲染意图与黑点补偿
ColumnLayout {
    id: root

    spacing: 10
    Layout.fillWidth: true

    Text {
        text: qsTr("色彩管理 (ICC)")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.textMain
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        Text {
            text: qsTr("目标色彩空间")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        StyledComboBox {
            Layout.preferredWidth: 146
            model: [qsTr("保持原样"), "sRGB", "Display P3", "Adobe RGB", qsTr("灰度 (Grayscale)")]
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
            text: qsTr("渲染意图")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        StyledComboBox {
            Layout.preferredWidth: 146
            model: [qsTr("感知"), qsTr("相对比色"), qsTr("饱和度"), qsTr("绝对比色")]
            currentIndex: conversionSettings.renderingIntent
            onActivated: function(idx) {
                conversionSettings.renderingIntent = idx
            }
        }
    }

    StyledSwitch {
        label: qsTr("黑点补偿 (BPC)")
        description: qsTr("映射暗部动态范围，避免阴影死黑")
        checked: conversionSettings.blackPointCompensation
        onToggled: function(state) {
            conversionSettings.blackPointCompensation = state
        }
    }
}
