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
                text: qsTr("转换队列")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSection
                font.weight: Font.DemiBold
                color: Theme.textMain
            }

            Rectangle {
                radius: Theme.radiusBadge
                color: Theme.primarySoft
                implicitWidth: countText.implicitWidth + 14
                implicitHeight: 20

                Text {
                    id: countText
                    anchors.centerIn: parent
                    text: qsTr("%1 项").arg(taskModel.count)
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                    color: Theme.primaryText
                }
            }

            Text {
                visible: converterController.isScanning
                text: qsTr("正在扫描…")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                color: Theme.primary
            }

            Item {
                Layout.fillWidth: true
            }

            StyledButton {
                visible: taskModel.failedCount > 0 && !converterController.isRunning
                text: qsTr("重试失败")
                variant: "secondary"
                implicitHeight: 26
                fontSize: Theme.fontCaption
                onClicked: {
                    if (taskModel.resetFailedTasks() > 0) {
                        converterController.startBatchConvert()
                    }
                }
            }

            StyledButton {
                visible: taskModel.count > 0 && taskModel.pendingCount < taskModel.count && !converterController.isRunning
                text: qsTr("重置队列")
                variant: "ghost"
                implicitHeight: 26
                fontSize: Theme.fontCaption
                onClicked: taskModel.resetAllTasks()
            }

            StyledButton {
                visible: taskModel.completedCount > 0
                text: qsTr("移除已完成图片")
                variant: "ghost"
                implicitHeight: 26
                fontSize: Theme.fontCaption
                onClicked: taskModel.clearCompleted()
            }

            StyledButton {
                visible: taskModel.count > 0
                text: qsTr("清空列表")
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

                add: Transition {
                    NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 160 }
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

                // 清新薄荷绿矢量空态图标（替代系统 emoji）
                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    width: 56
                    height: 56
                    radius: 10
                    color: Theme.bgDropZone
                    border.width: 1
                    border.color: Theme.borderDropZone

                    Canvas {
                        anchors.centerIn: parent
                        width: 28
                        height: 24
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.reset()
                            ctx.strokeStyle = Theme.primary
                            ctx.fillStyle = Theme.primarySoft
                            ctx.lineWidth = 1.8
                            ctx.lineJoin = "round"
                            ctx.lineCap = "round"
                            // 圆角相框
                            ctx.beginPath()
                            ctx.roundedRect(1.5, 1.5, 25, 21, 4, 4)
                            ctx.fill()
                            ctx.stroke()
                            // 太阳圆点
                            ctx.fillStyle = Theme.primary
                            ctx.beginPath()
                            ctx.arc(8.5, 8.2, 2.2, 0, Math.PI * 2)
                            ctx.fill()
                            // 山峰折线
                            ctx.beginPath()
                            ctx.moveTo(4, 19)
                            ctx.lineTo(10.5, 12.2)
                            ctx.lineTo(15.2, 16.5)
                            ctx.lineTo(19, 13)
                            ctx.lineTo(24, 19)
                            ctx.stroke()
                        }
                    }
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("队列中还没有图片")
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    color: Theme.textSecondary
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("拖入文件/文件夹，或点击上方按钮批量导入")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
            }
        }
    }
}
