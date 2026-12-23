import QtQuick
import QtQuick.Layouts
import ImageConverter

// 图像变换分区：支持顺时针旋转（0/90/180/270°）、水平/垂直镜像翻转与快捷灰度转换
ColumnLayout {
    id: root

    spacing: 10
    Layout.fillWidth: true

    // 记录开启灰度前的色彩空间，关闭灰度时自动恢复
    property int previousColorSpace: 1

    Text {
        text: qsTr("图像变换")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.textMain
    }

    // 旋转角度快捷选择
    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        Text {
            text: qsTr("旋转角度")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        SegmentedToggle {
            Layout.preferredWidth: 184
            implicitHeight: 30
            options: ["0°", "90°", "180°", "270°"]
            currentIndex: {
                if (conversionSettings.rotationDegrees === 90) return 1
                if (conversionSettings.rotationDegrees === 180) return 2
                if (conversionSettings.rotationDegrees === 270) return 3
                return 0
            }
            onIndexChangedByUser: function(idx) {
                var angles = [0, 90, 180, 270]
                conversionSettings.rotationDegrees = angles[idx]
            }
        }
    }

    // 水平 / 垂直翻转开关
    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        StyledButton {
            Layout.fillWidth: true
            implicitHeight: 30
            fontSize: Theme.fontCaption
            variant: conversionSettings.flipHorizontal ? "primary" : "secondary"
            text: qsTr("水平翻转")
            onClicked: conversionSettings.flipHorizontal = !conversionSettings.flipHorizontal
        }

        StyledButton {
            Layout.fillWidth: true
            implicitHeight: 30
            fontSize: Theme.fontCaption
            variant: conversionSettings.flipVertical ? "primary" : "secondary"
            text: qsTr("垂直翻转")
            onClicked: conversionSettings.flipVertical = !conversionSettings.flipVertical
        }
    }

    // 快捷灰度转换开关（与专业模式色彩空间联动）
    StyledSwitch {
        label: qsTr("转换为灰度图")
        description: qsTr("将 RGB / RGBA 图像转换为单通道灰度输出")
        checked: conversionSettings.colorSpace === 4
        onToggled: function(state) {
            if (state) {
                if (conversionSettings.colorSpace !== 4) {
                    root.previousColorSpace = conversionSettings.colorSpace
                }
                conversionSettings.colorSpace = 4
            } else {
                conversionSettings.colorSpace = (root.previousColorSpace === 4 ? 1 : root.previousColorSpace)
            }
        }
    }

    // 透明边缘自动裁剪开关（仅去除 alpha == 0 的留白边缘，保留纯色背景）
    StyledSwitch {
        label: qsTr("裁剪透明边缘")
        description: qsTr("自动去除图像四周完全透明的留白区域")
        checked: conversionSettings.trimTransparentBorders
        onToggled: function(state) {
            conversionSettings.trimTransparentBorders = state
        }
    }
}
