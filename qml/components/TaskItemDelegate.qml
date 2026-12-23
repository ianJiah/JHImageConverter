import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import ImageConverter

// 单个任务列表卡片：显示异步缩略图、文件名、格式流转胶囊、尺寸体积、状态徽章与任务进度条
Rectangle {
    id: root

    required property var taskId
    required property string sourcePath
    required property string outputPath
    required property string fileName
    required property string sourceFormatName
    required property string dimensionsText
    required property string fileSizeText
    required property string outputSizeText
    required property int statusCode
    required property string statusText
    required property int progress
    required property string errorMessage
    required property string thumbnailUrl
    required property string targetFormatName

    height: 70
    radius: 6
    color: rowHover.hovered ? Theme.bgSubtle : Theme.bgCard
    border.width: 1
    border.color: rowHover.hovered ? Theme.borderDropZone : Theme.borderSubtle
    clip: true

    Behavior on color {
        ColorAnimation { duration: 100 }
    }
    Behavior on border.color {
        ColorAnimation { duration: 100 }
    }

    HoverHandler {
        id: rowHover
    }

    ToolTip.visible: rowHover.hovered && root.errorMessage.length > 0 && (root.statusCode === 4 || root.statusCode === 5)
    ToolTip.delay: 300
    ToolTip.text: root.errorMessage

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 12

        // 异步缩略图框
        Rectangle {
            Layout.preferredWidth: 50
            Layout.preferredHeight: 50
            radius: 5
            color: Theme.bgWindow
            border.width: 1
            border.color: Theme.borderSubtle
            clip: true

            Image {
                id: thumbImage
                anchors.fill: parent
                anchors.margins: 1
                source: root.thumbnailUrl
                sourceSize.width: 96
                sourceSize.height: 96
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: true
            }

            Text {
                anchors.centerIn: parent
                visible: thumbImage.status !== Image.Ready
                text: root.sourceFormatName
                font.family: Theme.fontFamily
                font.pixelSize: 9
                font.weight: Font.DemiBold
                color: Theme.textMuted
            }
        }

        // 文件信息主列
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Text {
                text: root.fileName
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody + 1
                font.weight: Font.Medium
                color: Theme.textMain
                Layout.fillWidth: true
                elide: Text.ElideMiddle
            }

            RowLayout {
                spacing: 8

                // 格式流转胶囊（如 JPG -> WebP）
                Rectangle {
                    radius: Theme.radiusBadge
                    color: Theme.primarySoft
                    implicitWidth: flowLabel.implicitWidth + 12
                    implicitHeight: 19

                    Text {
                        id: flowLabel
                        anchors.centerIn: parent
                        text: root.sourceFormatName + " → " + (root.targetFormatName.length > 0 ? root.targetFormatName : conversionSettings.targetFormatName)
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        color: Theme.primaryText
                    }
                }

                // 分辨率与体积信息（完成后展示输出体积对比）
                Text {
                    text: root.outputSizeText.length > 0
                        ? (root.dimensionsText + "  ·  " + root.fileSizeText + " → " + root.outputSizeText)
                        : (root.dimensionsText + "  ·  " + root.fileSizeText)
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                    elide: Text.ElideRight
                }
            }
        }

        // 状态徽章
        Rectangle {
            radius: Theme.radiusBadge
            implicitWidth: statusLabel.implicitWidth + 14
            implicitHeight: 24
            color: {
                if (root.statusCode === 3) return Theme.primarySoft      // Completed
                if (root.statusCode === 4) return Theme.dangerSoft       // Failed
                if (root.statusCode === 2) return Theme.infoSoft         // Processing
                if (root.statusCode === 5) return Theme.bgWindow         // Skipped
                return Theme.warningSoft                                 // Pending / Queued / Cancelled
            }

            Text {
                id: statusLabel
                anchors.centerIn: parent
                text: root.statusText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                font.weight: Font.Medium
                color: {
                    if (root.statusCode === 3) return Theme.primaryText
                    if (root.statusCode === 4) return Theme.dangerText
                    if (root.statusCode === 2) return Theme.infoText
                    if (root.statusCode === 5) return Theme.textMuted
                    return Theme.warningText
                }
            }
        }

        // 单图重新转换按钮（仅对已结束的非运行态任务且悬停时显示）
        Rectangle {
            visible: rowHover.hovered && !converterController.isRunning && root.statusCode >= 3
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            radius: 4
            color: retryMouse.containsMouse ? Theme.primarySoft : "transparent"

            Text {
                anchors.centerIn: parent
                text: "↻"
                font.pixelSize: 14
                font.weight: Font.Medium
                color: retryMouse.containsMouse ? Theme.primaryText : Theme.textSecondary
            }

            ToolTip.visible: retryMouse.containsMouse
            ToolTip.delay: 300
            ToolTip.text: qsTr("重新转换此图片")

            MouseArea {
                id: retryMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: converterController.reconvertTask(root.taskId)
            }
        }

        // 定位文件按钮（已完成优先定位输出文件，否则定位源文件）
        Rectangle {
            visible: rowHover.hovered
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            radius: 4
            color: locateMouse.containsMouse ? Theme.bgDropZone : "transparent"

            Text {
                anchors.centerIn: parent
                text: "⌖"
                font.pixelSize: 13
                color: Theme.textSecondary
            }

            ToolTip.visible: locateMouse.containsMouse
            ToolTip.delay: 300
            ToolTip.text: (root.statusCode === 3 && root.outputPath.length > 0) ? qsTr("在文件夹中定位输出文件") : qsTr("在文件夹中定位源文件")

            MouseArea {
                id: locateMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    var target = (root.statusCode === 3 && root.outputPath.length > 0) ? root.outputPath : root.sourcePath
                    converterController.revealInExplorer(target)
                }
            }
        }

        // 移除按钮
        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            radius: 4
            color: delMouse.containsMouse ? Theme.dangerSoft : "transparent"

            Text {
                anchors.centerIn: parent
                text: "✕"
                font.pixelSize: 11
                color: delMouse.containsMouse ? Theme.dangerText : Theme.textMuted
            }

            MouseArea {
                id: delMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: taskModel.removeTask(root.taskId)
            }
        }
    }

    // 单任务底部进度细条（仅在处理中显示）
    Rectangle {
        visible: root.statusCode === 2
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 3
        color: Theme.primarySoft

        Rectangle {
            height: parent.height
            width: parent.width * Math.max(0.05, Math.min(1.0, root.progress / 100.0))
            color: Theme.primary

            Behavior on width {
                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
            }
        }
    }
}
