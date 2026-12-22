import QtQuick
import QtQuick.Layouts
import ImageConverter

// 单个任务列表卡片：显示异步缩略图、文件名、格式流转胶囊、尺寸体积与状态徽章
Rectangle {
    id: root

    required property var taskId
    required property string sourcePath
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

    height: 70
    radius: 10
    color: rowHover.hovered ? Theme.bgSubtle : Theme.bgCard
    border.width: 1
    border.color: rowHover.hovered ? Theme.borderDropZone : Theme.borderSubtle

    Behavior on color {
        ColorAnimation { duration: 100 }
    }
    Behavior on border.color {
        ColorAnimation { duration: 100 }
    }

    HoverHandler {
        id: rowHover
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 12

        // 异步缩略图框
        Rectangle {
            Layout.preferredWidth: 50
            Layout.preferredHeight: 50
            radius: 8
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
                        text: root.sourceFormatName + " → " + conversionSettings.targetFormatName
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

        // 定位文件按钮
        Rectangle {
            visible: rowHover.hovered
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            radius: 6
            color: locateMouse.containsMouse ? Theme.bgDropZone : "transparent"

            Text {
                anchors.centerIn: parent
                text: "⌖"
                font.pixelSize: 13
                color: Theme.textSecondary
            }

            MouseArea {
                id: locateMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: converterController.revealInExplorer(root.sourcePath)
            }
        }

        // 移除按钮
        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            radius: 6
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
}
