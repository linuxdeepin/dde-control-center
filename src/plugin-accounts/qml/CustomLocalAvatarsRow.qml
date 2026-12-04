// SPDX-FileCopyrightText: 2025 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import Qt.labs.platform 1.1
import org.deepin.dtk 1.0 as D
import org.deepin.dcc 1.0

Item {
    id: root
    property string userId
    property string filter: "icons/local"
    property string currentAvatar
    property string previewUrl: ""

    signal requireFileDialog()

    implicitHeight: 100
    width: parent ? parent.width : 460

    Component.onCompleted: {
        const currentNoQuery = (root.currentAvatar || "").toString().replace("file://", "")
        const isCustom = currentNoQuery.indexOf("/local/") >= 0 || currentNoQuery.indexOf("/avatars/") >= 0
        
        if (isCustom) {
            // For custom avatars, try to get from cache
            const cached = dccData.customAvatarFromCache()
            if (cached && cached.length > 0) {
                root.currentAvatar = cached
            }
        }
        // For system avatars, keep the original currentAvatar value from dialog

        // Initialize icon model with incremental sync
        var initPaths = row.allIcons.slice(0, Math.min(5, row.allIcons.length))
        syncModel(initPaths)
    }

    RowLayout {
        id: row
        spacing: 12
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter

        property var allIcons: dccData.avatars(root.userId, root.filter, "")
        ListModel {
            id: iconModel
        }

        Repeater {
            model: iconModel
            delegate: D.ItemDelegate {
                id: delegate
                property bool isAddButton: model.path == "add"
                property string modelPathNoQuery: (model.path || "").toString().replace("file://", "")
                property string currentNoQuery: (root.currentAvatar || "").toString().replace("file://", "")
                property bool currentIsCustom: currentNoQuery.indexOf("/local/") >= 0 || currentNoQuery.indexOf("/avatars/") >= 0
                // 检查是否直接匹配，或者当前是自定义头像且列表中没有匹配项时选中第一个自定义头像
                property bool isFirstCustomInList: !isAddButton && index === 1
                property bool isSelected: {
                    if (isAddButton) return false
                    // 直接路径匹配
                    if (currentNoQuery.length > 0 && currentNoQuery === modelPathNoQuery) return true
                    if (currentIsCustom && currentNoQuery.indexOf("/var/lib/") >= 0 && isFirstCustomInList) return true
                    return false
                }
                implicitHeight: 72
                implicitWidth: 72
                checkable: false
                hoverEnabled: true
                background: Item {}
                onClicked: {
                    if (!delegate.isAddButton)
                        root.currentAvatar = model.path
                }

                // add 按钮
                Loader {
                    active: delegate.isAddButton
                    sourceComponent: Item {
                        implicitHeight: 72
                        implicitWidth: 72
                        Button {
                            id: control
                            width: 60
                            height: 60
                            padding: 0
                            leftPadding: 0
                            rightPadding: 0
                            topPadding: 0
                            bottomPadding: 0
                            icon {
                                name: model.path
                                height: 60
                                width: 60
                            }
                            anchors.centerIn: parent
                            onClicked: root.requireFileDialog()
                        }
                    }
                }

                // 普通头像项
                Item {
                    id: iconSlot
                    width: 60
                    height: 60
                    anchors.centerIn: parent
                    clip: true

                    Rectangle {
                        id: avatarContainer
                        width: 60
                        height: 60
                        radius: 6
                        anchors.centerIn: parent
                        clip: true
                        visible: !delegate.isAddButton

                        Image {
                            id: img
                            source: {
                                if (delegate.isAddButton) return ""
                                if (delegate.isSelected && root.previewUrl.length > 0) {
                                    return root.previewUrl
                                }
                                return model.path || ""
                            }
                            cache: false
                            width: parent.width
                            height: parent.height
                            fillMode: Image.PreserveAspectCrop
                            anchors.centerIn: parent
                            antialiasing: true
                            smooth: true
                        }

                        D.DciIcon {
                            id: fallbackImg
                            palette: D.DTK.makeIconPalette(delegate.palette)
                            mode: delegate.D.ColorSelector.controlState
                            theme: delegate.D.ColorSelector.controlTheme
                            fallbackToQIcon: false
                            name: model.path
                            sourceSize: Qt.size(60, 60)
                            anchors.centerIn: parent
                            visible: img.status === Image.Error || img.status === Image.Null
                            antialiasing: true
                        }
                    }
                }

                D.BoxShadow {
                    id: boxShadow
                    hollow: true
                    anchors.fill: iconSlot
                    shadowBlur: 3
                    spread: 3
                    shadowColor: delegate.palette.window
                    cornerRadius: 6
                }

                Rectangle {
                    id: background
                    radius: 8
                    anchors.fill: iconSlot
                    anchors.margins: -2
                    color: "transparent"
                    border.color: delegate.palette.highlight
                    border.width: 1
                    visible: delegate.isSelected
                    z: 10
                }

                D.IconLabel {
                    id: checkIcon
                    z: 99
                    icon {
                        name: "item_checked"
                        width: 20
                        height: 20
                        palette: D.DTK.makeIconPalette(delegate.palette)
                        mode: delegate.D.ColorSelector.controlState
                        theme: delegate.D.ColorSelector.controlTheme
                    }
                    width: 20
                    height: 20
                    x: background.x + background.width - width / 2 - 3
                    y: background.y - height / 2 + 5
                    visible: delegate.isSelected
                }

                D.ActionButton {
                    z: 99
                    visible: delegate.hovered && !delegate.isSelected && !delegate.isAddButton
                    focusPolicy: Qt.NoFocus
                    anchors.right: parent.right
                    anchors.top: parent.top
                    icon {
                        name: "entry_clear"
                        width: 20
                        height: 20
                    }
                    background: Rectangle { radius: 10 }
                    onClicked: {
                        if (typeof dccData.deleteUserIcon === 'function') {
                            dccData.deleteUserIcon(root.userId, model.path)
                        }
                    }
                }
            }
        }
    }

    function syncModel(newPaths) {
        // Incremental diff: only add/remove/insert changed items,
        // unchanged delegates stay in place (no flicker)
        var prefixLen = 0
        while (prefixLen < iconModel.count && prefixLen < newPaths.length
               && iconModel.get(prefixLen).path === newPaths[prefixLen]) {
            prefixLen++
        }
        var oldRemaining = iconModel.count - prefixLen
        var newRemaining = newPaths.length - prefixLen
        var suffixLen = 0
        while (suffixLen < oldRemaining && suffixLen < newRemaining
               && iconModel.get(iconModel.count - 1 - suffixLen).path === newPaths[newPaths.length - 1 - suffixLen]) {
            suffixLen++
        }
        // Remove changed items in the middle (from prefixLen to count - suffixLen - 1)
        var removeEnd = iconModel.count - suffixLen
        for (var k = removeEnd - 1; k >= prefixLen; k--) {
            iconModel.remove(k)
        }
        // Insert new items in the middle
        for (var j = prefixLen; j < newPaths.length - suffixLen; j++) {
            iconModel.insert(j, { path: newPaths[j] })
        }
    }

    function refresh() {
        row.allIcons = dccData.avatars(root.userId, root.filter, "")
        var newPaths = row.allIcons.slice(0, Math.min(5, row.allIcons.length))
        var curNoQuery = (root.currentAvatar || "")
        if (curNoQuery && newPaths.every(function(p){ return (p||"") !== curNoQuery })) {
            var idx = row.allIcons.findIndex(function(p){ return (p||"") === curNoQuery })
            if (idx >= 0) {
                var addBtn = newPaths.length > 0 ? newPaths[0] : "add"
                var selected = row.allIcons[idx]
                var others = newPaths.slice(1, 5)
                others = others.filter(function(p){ return (p||"") !== curNoQuery })
                newPaths = [addBtn].concat([selected]).concat(others).slice(0, Math.min(5, row.allIcons.length))
            }
        }
        if (root.currentAvatar && row.allIcons.indexOf(root.currentAvatar) < 0) {
            var curNoQuery2 = (root.currentAvatar || "")
            var existsNoQuery = row.allIcons.some(function(p){ return (p||"") === curNoQuery2 })
            if (!existsNoQuery) root.currentAvatar = ""
        }
        syncModel(newPaths)
        // Don't override currentAvatar from cache during refresh
    }

    Connections {
        target: dccData
        function onAvatarChanged(userId, avatar) {
            if (userId === root.userId)
                root.refresh()
        }
    }
}


