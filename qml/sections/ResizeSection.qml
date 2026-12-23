import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ImageConverter

// 尺寸与重采样分区：支持保持原尺寸、按宽高/长边/百分比缩放及插值算法选择
ColumnLayout {
    id: root

    spacing: 10
    Layout.fillWidth: true

    Text {
        text: qsTr("尺寸调整")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.textMain
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        Text {
            text: qsTr("缩放模式")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        StyledComboBox {
            Layout.preferredWidth: 146
            model: [qsTr("保持原始尺寸"), qsTr("指定宽高"), qsTr("等比框内适应"), qsTr("限制长边"), qsTr("按百分比")]
            currentIndex: conversionSettings.resizeMode
            onActivated: function(idx) {
                conversionSettings.resizeMode = idx
            }
        }
    }

    // 像素宽高输入（指定宽高 / 等比框内适应 / 限制长边）
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        visible: conversionSettings.resizeMode === 1 || conversionSettings.resizeMode === 2 || conversionSettings.resizeMode === 3

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Text {
                text: conversionSettings.resizeMode === 3 ? qsTr("长边 (px)") : qsTr("宽度 (px)")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }

            SpinBox {
                Layout.fillWidth: true
                implicitHeight: 32
                from: 0
                to: 32768
                value: conversionSettings.targetWidth
                editable: true
                onValueModified: conversionSettings.targetWidth = value
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            visible: conversionSettings.resizeMode !== 3

            Text {
                text: qsTr("高度 (px)")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }

            SpinBox {
                Layout.fillWidth: true
                implicitHeight: 32
                from: 0
                to: 32768
                value: conversionSettings.targetHeight
                editable: true
                onValueModified: conversionSettings.targetHeight = value
            }
        }
    }

    // 百分比滑块
    StyledSlider {
        visible: conversionSettings.resizeMode === 4
        label: qsTr("缩放比例")
        valueSuffix: "%"
        from: 10
        to: 400
        stepSize: 5
        value: conversionSettings.scalePercent
        onValueModified: function(val) {
            conversionSettings.scalePercent = val
        }
    }

    StyledSwitch {
        visible: conversionSettings.resizeMode === 1
        label: qsTr("锁定宽高比")
        checked: conversionSettings.keepAspectRatio
        onToggled: function(state) {
            conversionSettings.keepAspectRatio = state
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        visible: conversionSettings.resizeMode !== 0

        Text {
            text: qsTr("重采样算法")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        StyledComboBox {
            Layout.preferredWidth: 146
            model: [
                "Lanczos3",
                qsTr("双三次 (Bicubic)"),
                qsTr("双线性 (Bilinear)"),
                qsTr("最近邻 (Nearest)"),
                "Lanczos2",
                "Mitchell-Netravali",
                qsTr("区域平均 (Area)"),
                "Spline36"
            ]
            currentIndex: conversionSettings.resampleFilter
            onActivated: function(idx) {
                conversionSettings.resampleFilter = idx
            }
        }
    }
}
