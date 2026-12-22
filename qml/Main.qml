import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import ImageConverter

// JHImageConverter 主窗口：无边框清新薄荷绿双栏布局
ApplicationWindow {
    id: mainWindow

    visible: true
    width: 1080
    height: 700
    minimumWidth: 880
    minimumHeight: 580
    title: "JHImageConverter - 批量图片转换器"
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"

    // 外层圆角窗口容器
    Rectangle {
        id: shell
        anchors.fill: parent
        color: Theme.bgWindow
        radius: mainWindow.visibility === Window.Maximized ? 0 : 12
        border.width: mainWindow.visibility === Window.Maximized ? 0 : 1
        border.color: Theme.borderStrong
        clip: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // 自定义标题栏
            TitleBar {
                Layout.fillWidth: true
                targetWindow: mainWindow
            }

            // 主工作区：左侧任务队列 + 右侧设置面板
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 4
                Layout.bottomMargin: 8
                spacing: 16

                LeftTaskPanel {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    onSelectFilesRequested: fileDialog.open()
                    onSelectFolderRequested: folderDialog.open()
                }

                RightSettingsPanel {
                    Layout.preferredWidth: 340
                    Layout.minimumWidth: 300
                    Layout.fillHeight: true
                    onSelectOutputDirRequested: outputDirDialog.open()
                }
            }

            // 底部轻量状态栏
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                color: "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 10

                    Rectangle {
                        width: 7
                        height: 7
                        radius: 4
                        color: converterController.isScanning ? Theme.warningText : Theme.primary
                    }

                    Text {
                        text: converterController.statusMessage
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    Text {
                        text: converterController.engineSummary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                    }
                }
            }
        }
    }

    // 图片多选对话框
    FileDialog {
        id: fileDialog
        title: "选择要转换的图片"
        fileMode: FileDialog.OpenFiles
        nameFilters: converterController.nameFilters()
        onAccepted: converterController.addUrls(selectedFiles)
    }

    // 文件夹选择对话框
    FolderDialog {
        id: folderDialog
        title: "选择包含图片的文件夹"
        onAccepted: converterController.addUrls([selectedFolder])
    }

    // 自定义输出目录对话框
    FolderDialog {
        id: outputDirDialog
        title: "选择输出目录"
        onAccepted: converterController.setOutputDirFromUrl(selectedFolder)
    }

    // 常用桌面快捷键
    Shortcut {
        sequence: "Ctrl+O"
        onActivated: fileDialog.open()
    }
    Shortcut {
        sequence: "Ctrl+Shift+O"
        onActivated: folderDialog.open()
    }
    Shortcut {
        sequence: "Ctrl+Return"
        onActivated: if (taskModel.count > 0 && !converterController.isRunning) converterController.startBatchConvert()
    }
    Shortcut {
        sequence: "Escape"
        onActivated: if (converterController.isRunning) converterController.cancelConvert()
    }

    // 无边框窗口四边与四角拖拽缩放热区
    readonly property int resizeMargin: 6

    MouseArea {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: mainWindow.resizeMargin
        visible: mainWindow.visibility !== Window.Maximized
        cursorShape: Qt.SizeVerCursor
        onPressed: mainWindow.startSystemResize(Qt.TopEdge)
    }
    MouseArea {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: mainWindow.resizeMargin
        visible: mainWindow.visibility !== Window.Maximized
        cursorShape: Qt.SizeVerCursor
        onPressed: mainWindow.startSystemResize(Qt.BottomEdge)
    }
    MouseArea {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: mainWindow.resizeMargin
        visible: mainWindow.visibility !== Window.Maximized
        cursorShape: Qt.SizeHorCursor
        onPressed: mainWindow.startSystemResize(Qt.LeftEdge)
    }
    MouseArea {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: mainWindow.resizeMargin
        visible: mainWindow.visibility !== Window.Maximized
        cursorShape: Qt.SizeHorCursor
        onPressed: mainWindow.startSystemResize(Qt.RightEdge)
    }
    MouseArea {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: mainWindow.resizeMargin * 2
        height: mainWindow.resizeMargin * 2
        visible: mainWindow.visibility !== Window.Maximized
        cursorShape: Qt.SizeFDiagCursor
        onPressed: mainWindow.startSystemResize(Qt.RightEdge | Qt.BottomEdge)
    }
}
