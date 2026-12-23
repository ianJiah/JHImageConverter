import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ImageConverter

// 编码参数分区：精简模式展示质量与无损，专业模式展开速度、色度抽样、位深、渐进式与 Alpha 质量；按目标格式动态启用/禁用并提示
ColumnLayout {
    id: root

    readonly property var caps: converterController.formatCapabilities(conversionSettings.targetFormat)
    readonly property string fmtName: conversionSettings.targetFormatName

    spacing: 12
    Layout.fillWidth: true

    Text {
        text: qsTr("编码参数")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.textMain
    }

    StyledSlider {
        label: qsTr("图像质量")
        valueSuffix: "%"
        from: 1
        to: 100
        value: conversionSettings.quality
        controlEnabled: root.caps.quality && !conversionSettings.lossless
        onValueModified: function(val) {
            conversionSettings.quality = val
        }
        ToolTip.visible: !root.caps.quality && qualityHover.hovered
        ToolTip.delay: 250
        ToolTip.text: qsTr("%1 为无损格式，无需调整有损质量").arg(root.fmtName)
        HoverHandler { id: qualityHover }
    }

    StyledSwitch {
        label: qsTr("无损压缩")
        description: root.caps.alwaysLossless
            ? qsTr("%1 固定为无损格式").arg(root.fmtName)
            : (root.caps.lossless ? qsTr("尽可能保留全部像素细节") : qsTr("%1 仅支持有损压缩").arg(root.fmtName))
        checked: root.caps.alwaysLossless ? true : (root.caps.lossless && conversionSettings.lossless)
        controlEnabled: root.caps.lossless && !root.caps.alwaysLossless
        onToggled: function(state) {
            conversionSettings.lossless = state
        }
    }

    // 目标文件体积上限（全内存自适应降质量 / 等比缩小 / 二分回升）
    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        readonly property var sizePresets: [0, 100, 200, 500, 1000, 2000, 5000]

        Text {
            text: qsTr("目标体积上限")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            color: Theme.textMain
            Layout.fillWidth: true
        }

        StyledComboBox {
            Layout.preferredWidth: 132
            model: [qsTr("不限制"), "100 KB", "200 KB", "500 KB", "1 MB", "2 MB", "5 MB"]
            currentIndex: {
                var idx = parent.sizePresets.indexOf(conversionSettings.targetFileSizeKB)
                return idx >= 0 ? idx : 0
            }
            onActivated: function(idx) {
                conversionSettings.targetFileSizeKB = parent.sizePresets[idx]
            }
        }
    }

    // 专业模式扩展项
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 12
        visible: conversionSettings.proMode
        opacity: conversionSettings.proMode ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 180 } }

        StyledSlider {
            label: qsTr("编码速度档位")
            valueSuffix: ""
            from: 0
            to: 9
            value: conversionSettings.encoderSpeed
            controlEnabled: root.caps.encoderSpeed
            onValueModified: function(val) {
                conversionSettings.encoderSpeed = val
            }
            ToolTip.visible: !root.caps.encoderSpeed && speedHover.hovered
            ToolTip.delay: 250
            ToolTip.text: qsTr("%1 当前不使用速度档位").arg(root.fmtName)
            HoverHandler { id: speedHover }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            opacity: root.caps.chroma ? 1.0 : 0.5

            Text {
                text: qsTr("色度抽样")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                color: Theme.textMain
                Layout.fillWidth: true
            }

            StyledComboBox {
                Layout.preferredWidth: 132
                model: ["4:2:0", "4:2:2", "4:4:4"]
                currentIndex: conversionSettings.chroma
                enabled: root.caps.chroma
                onActivated: function(idx) {
                    conversionSettings.chroma = idx
                }
            }

            ToolTip.visible: !root.caps.chroma && chromaHover.hovered
            ToolTip.delay: 250
            ToolTip.text: qsTr("仅 JPG / AVIF / HEIC 支持色度抽样")
            HoverHandler { id: chromaHover }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            opacity: root.caps.bitDepthSelectable ? 1.0 : 0.5

            Text {
                text: qsTr("输出位深")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                color: Theme.textMain
                Layout.fillWidth: true
            }

            StyledComboBox {
                Layout.preferredWidth: 132
                model: ["8-bit", "10-bit", "12-bit"]
                currentIndex: root.caps.bitDepthSelectable
                    ? (conversionSettings.bitDepth === 12 ? 2 : (conversionSettings.bitDepth === 10 ? 1 : 0))
                    : 0
                enabled: root.caps.bitDepthSelectable
                onActivated: function(idx) {
                    conversionSettings.bitDepth = idx === 2 ? 12 : (idx === 1 ? 10 : 8)
                }
            }

            ToolTip.visible: !root.caps.bitDepthSelectable && depthHover.hovered
            ToolTip.delay: 250
            ToolTip.text: qsTr("当前仅 AVIF 支持手动选择 10/12-bit 输出位深")
            HoverHandler { id: depthHover }
        }

        StyledSlider {
            label: qsTr("Alpha 通道质量")
            valueSuffix: "%"
            from: 1
            to: 100
            value: conversionSettings.alphaQuality
            controlEnabled: root.caps.alphaQuality && !conversionSettings.lossless
            onValueModified: function(val) {
                conversionSettings.alphaQuality = val
            }
            ToolTip.visible: !root.caps.alphaQuality && alphaHover.hovered
            ToolTip.delay: 250
            ToolTip.text: qsTr("仅 WebP / AVIF 支持独立 Alpha 质量")
            HoverHandler { id: alphaHover }
        }

        StyledSwitch {
            label: qsTr("渐进式编码")
            description: root.caps.progressive
                ? qsTr("适用于网页渐进加载场景")
                : qsTr("%1 当前不支持渐进式编码").arg(root.fmtName)
            checked: root.caps.progressive && conversionSettings.progressive
            controlEnabled: root.caps.progressive
            onToggled: function(state) {
                conversionSettings.progressive = state
            }
        }
    }
}
