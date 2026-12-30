// SPDX-FileCopyrightText: 2025 - 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.15
import QtQuick.Controls 2.0
import QtQuick.Effects
import org.deepin.dtk 1.0 as D
import org.deepin.dcc 1.0

Item {
    Accessible.id: "ScreenItem_Item"
    id: root
    property var screen
    property real translationX: 100
    property real translationY: 100
    property real scale: 0.1
    property real radius: 8
    property bool selected: false
    property real offset: (imgRepeater.count - 1) * 6
    signal pressed
    signal positionChanged
    signal released
    signal updatePosition

    // Home screen icon responsive sizing constants
    readonly property int homeIconMaxSize: 24
    readonly property real homeIconSizeRatio: 0.25
    readonly property int homeIconMinMargin: 4
    readonly property real homeIconMarginRatio: 0.04

    // Home screen icon responsive sizing
    readonly property int homeIconSize: Math.min(homeIconMaxSize, Math.round(root.width * homeIconSizeRatio))
    readonly property int homeIconMargin: Math.max(homeIconMinMargin, Math.round(root.width * homeIconMarginRatio))

    focus: true
    Repeater {
        id: imgRepeater
        model: screen.screenItems.length
        delegate: Image {
            id: image
            x: offset - index * 6
            y: offset - index * 6
            z: 1 - (0.01 * index)
            width: root.width - offset
            height: root.height - offset
            opacity: index != 0 ? 0.8 : 1
            source: "image://DccImage/" + screen.wallpaper
            mipmap: true
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: imageMask
                antialiasing: true
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
            Item {
                id: imageMask
                anchors.fill: parent
                layer.enabled: true
                visible: false
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 0.5
                    radius: root.radius
                }
            }
            Rectangle {
                anchors.fill: parent
                radius: root.radius
                color: "transparent"
                opacity: (index === 0 && root.selected) ? 0.7 : 0.2
                border.color: (index === 0 && root.selected) ? this.palette.window : "#000000"
                border.width: 2
                smooth: true
            }
        }
    }
    DccLabel {
        x: offset
        y: offset
        z: 2
        width: root.width - offset
        height: root.height - offset
        padding: root.radius + 5
        text: screen.displayName
        elide: Text.ElideMiddle
        color: "white"
        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowBlur: 0.01
            shadowColor: Qt.rgba(0.0, 0.0, 0.0, 0.7)
            shadowVerticalOffset: 1
        }
    }
    D.DciIcon {
        z: 2
        visible: screen && dccData.primaryScreen && (screen.name === dccData.primaryScreen.name)
        name: "home_screen"
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.bottomMargin: root.homeIconMargin
        anchors.rightMargin: root.homeIconMargin
        sourceSize: Qt.size(root.homeIconSize, root.homeIconSize)
    }
    Loader {
        x: offset
        y: offset
        z: 2
        width: root.width - offset
        height: root.height - offset
        active: root.selected
        sourceComponent: Rectangle {
            anchors.fill: parent
            radius: root.radius + 1
            color: "transparent"
            border.color: this.palette.highlight
            border.width: 2
            smooth: true
        }
    }
    MouseArea {
        z: 2
        anchors.fill: parent
        drag.target: parent
        onPressed: root.pressed()
        onPositionChanged: root.positionChanged()
        onReleased: root.released()
    }
    Component.onCompleted: updatePosition()

    Connections {
        target: screen
        function onXChanged() {
            updatePosition()
        }
        function onYChanged() {
            updatePosition()
        }
        function onWidthChanged() {
            updatePosition()
        }
        function onHeightChanged() {
            updatePosition()
        }
    }
}
