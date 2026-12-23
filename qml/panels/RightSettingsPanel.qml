import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ImageConverter

// 右侧设置面板卡片：顶部精简/专业切换，中部可滚动参数分区，底部固定输出与转换按钮
Rectangle {
    id: root

    signal selectOutputDirRequested()

    radius: Theme.radiusCard
    color: Theme.bgCard
    border.width: 1
    border.color: Theme.borderSubtle

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 14

        // 顶部模式切换
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            SegmentedToggle {
                Layout.fillWidth: true
                options: [qsTr("精简模式"), qsTr("专业模式")]
                currentIndex: conversionSettings.proMode ? 1 : 0
                onIndexChangedByUser: function(idx) {
                    conversionSettings.proMode = (idx === 1)
                }
            }

            StyledButton {
                text: qsTr("重置")
                variant: "ghost"
                implicitHeight: 34
                fontSize: Theme.fontCaption
                onClicked: conversionSettings.resetDefaults()
            }
        }

        // 分割线
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: Theme.borderSubtle
        }

        // 中部可滚动参数区
        Flickable {
            id: settingsFlick
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: settingsContent.implicitHeight + 8
            boundsBehavior: Flickable.StopAtBounds

            ColumnLayout {
                id: settingsContent
                width: settingsFlick.width - (settingsScrollBar.visible ? 10 : 0)
                spacing: 16

                FormatGrid {}

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Theme.borderSubtle
                }

                EncoderSection {}

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Theme.borderSubtle
                    visible: conversionSettings.proMode
                }

                ColorSection {
                    visible: conversionSettings.proMode
                    opacity: conversionSettings.proMode ? 1.0 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 180 } }
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Theme.borderSubtle
                }

                TransformSection {}

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Theme.borderSubtle
                }

                ResizeSection {}

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Theme.borderSubtle
                    visible: conversionSettings.proMode
                }

                MetadataSection {
                    visible: conversionSettings.proMode
                    opacity: conversionSettings.proMode ? 1.0 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 180 } }
                }
            }

            ScrollBar.vertical: ScrollBar {
                id: settingsScrollBar
                policy: ScrollBar.AsNeeded
            }
        }

        // 底部分割线
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: Theme.borderSubtle
        }

        // 底部固定输出与主转换按钮
        OutputSection {
            onSelectOutputDirRequested: root.selectOutputDirRequested()
        }
    }
}
