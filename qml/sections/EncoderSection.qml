import QtQuick
import QtQuick.Layouts
import ImageConverter

// 编码参数分区：精简模式展示质量与无损，专业模式展开速度、色度抽样、位深、渐进式与 Alpha 质量
ColumnLayout {
    id: root

    spacing: 12
    Layout.fillWidth: true

    Text {
        text: "编码参数"
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
        color: Theme.textMain
    }

    StyledSlider {
        label: "图像质量"
        valueSuffix: "%"
        from: 1
        to: 100
        value: conversionSettings.quality
        controlEnabled: !conversionSettings.lossless
        onValueModified: function(val) {
            conversionSettings.quality = val
        }
    }

    StyledSwitch {
        label: "无损压缩"
        description: "尽可能保留全部像素细节"
        checked: conversionSettings.lossless
        onToggled: function(state) {
            conversionSettings.lossless = state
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
            label: "编码速度档位"
            valueSuffix: ""
            from: 0
            to: 9
            value: conversionSettings.encoderSpeed
            onValueModified: function(val) {
                conversionSettings.encoderSpeed = val
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Text {
                text: "色度抽样"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                color: Theme.textMain
                Layout.fillWidth: true
            }

            StyledComboBox {
                Layout.preferredWidth: 132
                model: ["4:2:0", "4:2:2", "4:4:4"]
                currentIndex: conversionSettings.chroma
                onActivated: function(idx) {
                    conversionSettings.chroma = idx
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Text {
                text: "输出位深"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                color: Theme.textMain
                Layout.fillWidth: true
            }

            StyledComboBox {
                Layout.preferredWidth: 132
                model: ["8-bit", "10-bit", "12-bit"]
                currentIndex: conversionSettings.bitDepth === 12 ? 2 : (conversionSettings.bitDepth === 10 ? 1 : 0)
                onActivated: function(idx) {
                    conversionSettings.bitDepth = idx === 2 ? 12 : (idx === 1 ? 10 : 8)
                }
            }
        }

        StyledSlider {
            label: "Alpha 通道质量"
            valueSuffix: "%"
            from: 1
            to: 100
            value: conversionSettings.alphaQuality
            onValueModified: function(val) {
                conversionSettings.alphaQuality = val
            }
        }

        StyledSwitch {
            label: "渐进式编码"
            description: "适用于 JPEG 等网页渐进加载场景"
            checked: conversionSettings.progressive
            onToggled: function(state) {
                conversionSettings.progressive = state
            }
        }
    }
}
