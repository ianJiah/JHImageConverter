import QtQuick
import QtQuick.Layouts
import ImageConverter

// 自定义无边框窗口标题栏：图标、标题、版本徽章及窗口控制按钮
Rectangle {
    id: root

    property var targetWindow: null

    implicitHeight: 46
    color: Theme.bgWindow

    // 窗口拖拽与双击最大化区域
    DragHandler {
        id: dragHandler
        target: null
        onActiveChanged: {
            if (active && root.targetWindow) {
                root.targetWindow.startSystemMove()
            }
        }
    }

    TapHandler {
        onDoubleTapped: {
            if (!root.targetWindow) return
            if (root.targetWindow.visibility === Window.Maximized) {
                root.targetWindow.showNormal()
            } else {
                root.targetWindow.showMaximized()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 8
        spacing: 10

        // 清新绿应用图标
        Image {
            source: "qrc:/qt/qml/ImageConverter/resources/icons/app_icon.svg"
            sourceSize.width: 24
            sourceSize.height: 24
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            fillMode: Image.PreserveAspectFit
        }

        // 应用标题
        Text {
            text: "JHImageConverter"
            font.family: Theme.fontFamily
            font.pixelSize: 14
            font.weight: Font.DemiBold
            color: Theme.textMain
        }

        // 副标题与版本徽章
        Rectangle {
            radius: Theme.radiusBadge
            color: Theme.primarySoft
            implicitWidth: badgeText.implicitWidth + 12
            implicitHeight: 20

            Text {
                id: badgeText
                anchors.centerIn: parent
                text: "v" + converterController.appVersion
                font.family: Theme.fontFamily
                font.pixelSize: 10
                font.weight: Font.DemiBold
                color: Theme.primaryText
            }
        }

        Text {
            text: qsTr("批量图片转换器")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }

        Item {
            Layout.fillWidth: true
        }

        // 多语言切换下拉框（简体中文 / 繁體中文 / English / 日本語）
        StyledComboBox {
            id: langCombo
            Layout.preferredWidth: 112
            implicitHeight: 28
            font.pixelSize: Theme.fontCaption
            model: languageManager.availableLanguages
            textRole: "label"
            currentIndex: {
                var langs = languageManager.availableLanguages
                for (var i = 0; i < langs.length; ++i) {
                    if (langs[i].code === languageManager.currentLanguage) {
                        return i
                    }
                }
                return 0
            }
            onActivated: function(idx) {
                var langs = languageManager.availableLanguages
                if (idx >= 0 && idx < langs.length) {
                    languageManager.setLanguage(langs[idx].code)
                }
            }
        }

        // 最小化按钮
        Rectangle {
            width: 34
            height: 28
            radius: 4
            color: minMouse.containsMouse ? Theme.borderSubtle : "transparent"

            Rectangle {
                anchors.centerIn: parent
                width: 11
                height: 1.5
                radius: 1
                color: Theme.textSecondary
            }

            MouseArea {
                id: minMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: if (root.targetWindow) root.targetWindow.showMinimized()
            }
        }

        // 最大化 / 还原按钮
        Rectangle {
            width: 34
            height: 28
            radius: 4
            color: maxMouse.containsMouse ? Theme.borderSubtle : "transparent"

            Rectangle {
                anchors.centerIn: parent
                width: 10
                height: 10
                radius: 2
                color: "transparent"
                border.width: 1.5
                border.color: Theme.textSecondary
            }

            MouseArea {
                id: maxMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (!root.targetWindow) return
                    if (root.targetWindow.visibility === Window.Maximized) {
                        root.targetWindow.showNormal()
                    } else {
                        root.targetWindow.showMaximized()
                    }
                }
            }
        }

        // 关闭按钮
        Rectangle {
            width: 34
            height: 28
            radius: 4
            color: closeMouse.containsMouse ? Theme.dangerText : "transparent"

            Text {
                anchors.centerIn: parent
                text: "✕"
                font.pixelSize: 12
                color: closeMouse.containsMouse ? Theme.textOnPrimary : Theme.textSecondary
            }

            MouseArea {
                id: closeMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: if (root.targetWindow) root.targetWindow.close()
            }
        }
    }
}
