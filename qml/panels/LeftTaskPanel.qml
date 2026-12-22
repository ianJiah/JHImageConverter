import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ImageConverter

// 左侧任务面板卡片：上方拖拽上传区，中间统计与清理栏，下方虚拟化任务列表
Rectangle {
    id: root

    signal selectFilesRequested()
    signal selectFolderRequested()

    radius: Theme.radiusCard
    color: Theme.bgCard
    border.width: 1
    border.color: Theme.borderSubtle

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 14

        // 拖拽上传区域
        DropZone {
            Layout.fillWidth: true
            onSelectFilesRequested: root.selectFilesRequested()
            onSelectFolderRequested: root.selectFolderRequested()
        }

        // 队列统计与快捷操作栏
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "转换队列"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSection
                font.weight: Font.DemiBold
                color: Theme.textMain
            }

            Rectangle {
                radius: 10
                color: Theme.primarySoft
                implicitWidth: countText.implicitWidth + 14
                implicitHeight: 20

                Text {
                    id: countText
                    anchors.centerIn: parent
                    text: taskModel.count + " 项"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                    color: Theme.primaryText
                }
            }

            Text {
                visible: converterController.isScanning
                text: "正在扫描…"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                color: Theme.primary
            }

            Item {
                Layout.fillWidth: true
            }

            StyledButton {
                visible: taskModel.completedCount > 0
                text: "清理已完成"
                variant: "ghost"
                implicitHeight: 26
                fontSize: Theme.fontCaption
                onClicked: taskModel.clearCompleted()
            }

            StyledButton {
                visible: taskModel.count > 0
                text: "清空列表"
                variant: "danger"
                implicitHeight: 26
                fontSize: Theme.fontCaption
                onClicked: taskModel.clearAll()
            }
        }

        // 虚拟化任务队列列表与空状态
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: taskListView
                anchors.fill: parent
                clip: true
                spacing: 8
                model: taskModel
                visible: taskModel.count > 0
                boundsBehavior: Flickable.StopAtBounds

                delegate: TaskItemDelegate {
                    width: taskListView.width - (taskScrollBar.visible ? 10 : 0)
                }

                ScrollBar.vertical: ScrollBar {
                    id: taskScrollBar
                    policy: ScrollBar.AsNeeded
                }
            }

            // 空列表引导提示
            ColumnLayout {
                anchors.centerIn: parent
                visible: taskModel.count === 0
                spacing: 8

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    width: 48
                    height: 48
                    radius: 14
                    color: Theme.bgWindow
                    border.width: 1
                    border.color: Theme.borderSubtle

                    Text {
                        anchors.centerIn: parent
                        text: "🖼"
                        font.pixelSize: 20
                        opacity: 0.75
                    }
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "队列中还没有图片"
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    color: Theme.textSecondary
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "拖入文件/文件夹，或点击上方按钮批量导入"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
            }
        }
    }
}
