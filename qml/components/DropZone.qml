import QtQuick
import QtQuick.Layouts
import ImageConverter

// 拖拽上传区域：使用 Canvas 绘制薄荷绿虚线边框，支持拖入图片或文件夹
Item {
    id: root

    signal selectFilesRequested()
    signal selectFolderRequested()

    implicitHeight: 152

    property bool isDragOver: dropArea.containsDrag

    Rectangle {
        id: bg
        anchors.fill: parent
        radius: Theme.radiusCard
        color: root.isDragOver ? Theme.bgDropZoneHover : Theme.bgDropZone

        Behavior on color {
            ColorAnimation { duration: 140 }
        }
    }

    // 薄荷绿圆角虚线边框
    Canvas {
        id: dashedBorder
        anchors.fill: parent

        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Connections {
            target: root
            function onIsDragOverChanged() { dashedBorder.requestPaint() }
        }

        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var r = Theme.radiusCard
            var pad = 1.5
            var w = width - pad * 2
            var h = height - pad * 2

            ctx.beginPath()
            ctx.moveTo(pad + r, pad)
            ctx.lineTo(pad + w - r, pad)
            ctx.arcTo(pad + w, pad, pad + w, pad + r, r)
            ctx.lineTo(pad + w, pad + h - r)
            ctx.arcTo(pad + w, pad + h, pad + w - r, pad + h, r)
            ctx.lineTo(pad + r, pad + h)
            ctx.arcTo(pad, pad + h, pad, pad + h - r, r)
            ctx.lineTo(pad, pad + r)
            ctx.arcTo(pad, pad, pad + r, pad, r)
            ctx.closePath()

            ctx.setLineDash([7, 5])
            ctx.lineWidth = root.isDragOver ? 2.2 : 1.5
            ctx.strokeStyle = root.isDragOver ? Theme.primary : Theme.borderDropZone
            ctx.stroke()
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 8
        width: parent.width - 32

        // 圆形上传图标徽章
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            width: 40
            height: 40
            radius: 20
            color: root.isDragOver ? Theme.primary : Theme.primarySoft

            Behavior on color {
                ColorAnimation { duration: 140 }
            }

            Text {
                anchors.centerIn: parent
                text: "↑"
                font.pixelSize: 20
                font.weight: Font.Bold
                color: root.isDragOver ? Theme.textOnPrimary : Theme.primary
            }
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: root.isDragOver ? qsTr("松开鼠标即可添加图片") : qsTr("拖拽图片或文件夹到这里")
            font.family: Theme.fontFamily
            font.pixelSize: 13
            font.weight: Font.DemiBold
            color: root.isDragOver ? Theme.primaryText : Theme.textMain
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("支持 JPG / PNG / WebP / AVIF / HEIC / JXL / TIFF / BMP")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 2
            spacing: 10

            StyledButton {
                text: qsTr("选择图片")
                variant: "secondary"
                onClicked: root.selectFilesRequested()
            }

            StyledButton {
                text: qsTr("选择文件夹")
                variant: "secondary"
                onClicked: root.selectFolderRequested()
            }
        }
    }

    DropArea {
        id: dropArea
        anchors.fill: parent
        onDropped: function(drop) {
            if (drop.hasUrls) {
                converterController.addUrls(drop.urls)
                drop.acceptProposedAction()
            }
        }
    }
}
