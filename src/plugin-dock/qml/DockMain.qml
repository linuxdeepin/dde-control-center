//SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
//
//SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick 2.15
import QtQuick.Window 2.15
import QtQuick.Controls 2.3
import QtQuick.Layouts 1.15

import org.deepin.dcc 1.0
import org.deepin.dtk 1.0 as D

DccObject {
    readonly property int modeDelegateWidth: 144
    readonly property int modeDelegateHeight: 72
    readonly property int modeDelegatePadding: 4
    readonly property int modeDelegateRadius: 9
    
    DccTitleObject {
        name: "taskBarTitle"
        weight: 500
        parentName: "personalization/dock"
        displayName: qsTr("Dock")
    }

    DccObject {
        name: "taskBarModeGroup"
        parentName: "personalization/dock"
        weight: 600
        pageType: DccObject.Item
        page: DccGroupView {}

        DccObject {
            accessibleId: "DockDockmode"
            name: "dockmode"
            parentName: "personalization/dock/taskBarModeGroup"
            displayName: qsTr("Mode")
            weight: 10
            pageType: DccObject.Item
            page: ColumnLayout {
                Label {
                    Layout.topMargin: 10
                    font: D.DTK.fontManager.t7
                    text: dccObj.displayName
                    Layout.leftMargin: 10
                }
                Flow {
                    id: modeLayout
                    spacing: 10
                    Layout.fillWidth: true
                    Layout.bottomMargin: 10
                    Layout.leftMargin: 10

                    ListModel {
                        id: modeData
                        ListElement { text: qsTr("Classic Mode"); icon: "effcient_left"; value: 1 }
                        ListElement { text: qsTr("Centered Mode"); icon: "effcient_center"; value: 0 }
                        ListElement { text: qsTr("Fashion Mode"); icon: "fashion"; value: 2 }
                    }

                    Repeater {
                        id: modeRepeater
                        model: modeData
                        ColumnLayout {
                            D.ItemDelegate {
                                id: modeDelegate
                                Accessible.id: "DockMain_ItemDelegate_" + index
                                Layout.preferredWidth: modeDelegateWidth
                                Layout.preferredHeight: modeDelegateHeight
                                Layout.alignment: Qt.AlignHCenter
                                Layout.margins: 0
                                checkable: false
                                backgroundVisible: false
                                focusPolicy: Qt.TabFocus
                                activeFocusOnTab: index === 0
                                padding: modeDelegatePadding

                                function activate() {
                                    dccData.dockInter.setDisplayMode(model.value)
                                }

                                background: Rectangle {
                                    radius: modeDelegateRadius
                                    color: "transparent"
                                    border.width: dccData.dockInter.DisplayMode === model.value || modeDelegate.activeFocus ? 2 : 0
                                    border.color: D.DTK.platformTheme.activeColor
                                }

                                contentItem: Control {
                                    id: iconControl

                                    contentItem: D.DciIcon {
                                        palette: D.DTK.makeIconPalette(iconControl.palette)
                                        theme: iconControl.D.ColorSelector.controlTheme
                                        sourceSize: Qt.size(iconControl.width, iconControl.height)
                                        name: model.icon
                                    }
                                }

                                onClicked: activate()
                                Keys.onSpacePressed: activate()
                                Keys.onReturnPressed: activate()

                                Keys.onLeftPressed: {
                                    if (index > 0) {
                                        modeRepeater.itemAt(index - 1).children[0].forceActiveFocus()
                                    }
                                }

                                Keys.onRightPressed: {
                                    if (index < modeRepeater.count - 1) {
                                        modeRepeater.itemAt(index + 1).children[0].forceActiveFocus()
                                    }
                                }
                            }

                            Text {
                                text: model.text
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                font: D.DTK.fontManager.t9
                                color: dccData.dockInter.DisplayMode === model.value ? 
                                    D.DTK.platformTheme.activeColor : this.palette.windowText
                            }
                        }
                    }
                }
            }
        }
    }

    DccObject {
        name: "dockSettingsGroup"
        parentName: "personalization/dock"
        weight: 700
        pageType: DccObject.Item
        page: DccGroupView {}

        DccObject {
            accessibleId: "DockDocksize"
            name: "docksize"
            parentName: "personalization/dock/dockSettingsGroup"
            displayName: qsTr("Dock size")
            weight: 10
            pageType: DccObject.Editor
            page: RowLayout {
                spacing: 10
                Label {
                    Layout.alignment: Qt.AlignVCenter
                    font: D.DTK.fontManager.t7
                    text: qsTr("Small")
                }
                D.Slider {
                    Accessible.id: "DockMain_Slider"
                    Layout.alignment: Qt.AlignVCenter
                    id: balanceSlider
                    handleType: Slider.HandleType.ArrowBottom
                    implicitHeight: 24
                    highlightedPassedGroove: true
                    stepSize: 1
                    value: {
                        if (balanceSlider.pressed) {
                            return balanceSlider.value
                        }

                        return dccData.dockInter.DisplayMode === 2 ? dccData.dockInter.WindowSizeFashion : dccData.dockInter.WindowSizeEfficient
                    } 
                    from: 37
                    to: 100

                    onValueChanged: {
                        if (pressed) {
                            dccData.dockInter.resizeDock(value, true)
                        }
                    }

                    onPressedChanged: {
                        dccData.dockInter.resizeDock(value, pressed)
                    }
                }
                D.Label {
                    Layout.alignment: Qt.AlignVCenter
                    font: D.DTK.fontManager.t7
                    text: qsTr("Large")
                }
            }
        }
        DccObject {
            accessibleId: "DockLockedDock"
            name: "lockedDock"
            parentName: "personalization/dock/dockSettingsGroup"
            displayName: qsTr("Lock the Dock")
            weight: 20
            pageType: DccObject.Editor
            page: Switch {
                Accessible.id: "DockMain_Switch"
                checked: dccData.dockInter.locked 
                onCheckedChanged: {
                    if (dccData.dockInter.locked != checked)
                        dccData.dockInter.setLocked(checked)
                }
            }
        }
        DccObject {
            accessibleId: "DockPositionInScreen"
            name: "positionInScreen"
            parentName: "personalization/dock/dockSettingsGroup"
            displayName: qsTr("Position on the screen")
            weight: 100
            pageType: DccObject.Editor
            page: CustomComBobox {
                accessibleId: "DockPositionInScreenBox"
                flat: true
                readonly property bool fashionMode: dccData.dockInter.DisplayMode === 2
                model: alignModel
                currentIndex: indexByValue(dccData.dockInter.Position)

                ListModel {
                    id: alignModel
                    ListElement { text: qsTr("Top"); value: 0 }
                    ListElement { text: qsTr("Bottom"); value: 2 }
                    ListElement { text: qsTr("Left"); value: 3 }
                    ListElement { text: qsTr("Right"); value: 1 }
                }

                function updateAlignModel() {
                    if (fashionMode) {
                        if (alignModel.count > 2)
                            alignModel.remove(2, alignModel.count - 2)
                    } else if (alignModel.count === 2) {
                        alignModel.append({ text: qsTr("Left"), value: 3 })
                        alignModel.append({ text: qsTr("Right"), value: 1 })
                    }
                }

                Component.onCompleted: updateAlignModel()
                onFashionModeChanged: updateAlignModel()

                onActivated: function(index) {
                    dccData.dockInter.setPosition(model.get(index).value)
                }
            }
        }

        DccObject {
            accessibleId: "DockPositionInScreen_2"
            name: "hideMode"
            parentName: "personalization/dock/dockSettingsGroup"
            displayName: qsTr("Status")
            weight: 200
            pageType: DccObject.Editor
            page: CustomComBobox {
                accessibleId: "DockPositionInScreen_2Box"
                flat: true
                model: hideModel
                currentIndex: indexByValue(dccData.dockInter.HideMode)

                ListModel {
                    id: hideModel
                    ListElement { text: qsTr("Keep shown"); value: 0 }
                    ListElement { text: qsTr("Keep hidden"); value: 1 }
                    ListElement { text: qsTr("Smart hide"); value: 2 }
                }

                onCurrentIndexChanged: {
                    var selectedValue = model.get(currentIndex).value;
                    dccData.dockInter.setHideMode(selectedValue)
                }
            }
        }
        DccObject {
            accessibleId: "DockCombineApp"
            name: "combineApp"
            parentName: "personalization/dock/dockSettingsGroup"
            displayName: qsTr("Combine application icons")
            weight: 200
            pageType: DccObject.Editor
            description: dccData.dockInter.DisplayMode === 2
                         ? qsTr("App icons are always grouped on the taskbar in Fashion Mode.")
                         : ""
            page: Switch {
                Accessible.id: "DockMain_Switch_2"
                checked: dccData.combineApp
                onCheckedChanged: {
                    if (dccData.combineApp !== checked)
                        dccData.setCombineApp(checked)
                }
            }
        }
    }

    DccObject {
        name: "multiscreenGroup"
        id: displays
        readonly property var policy: dccData.dockInter.displayPolicy
        readonly property bool modern: policy.dockDisplayScope !== undefined
        readonly property bool ready: dccData.dockInter.displayPolicyReady
        readonly property bool legacy: !modern && ready && policy.showInPrimary !== undefined
        readonly property int displayIndex: {
            if (modern)
                return policy.dockDisplayScope
            if (legacy)
                return dccData.dockInter.showInPrimary ? 0 : 1
            return -1
        }
        readonly property bool extended: dccData.displayMode === 2 && dccData.monitorCount > 1
        readonly property bool allOutputs: extended && policy.dockDisplayScope === 2
        parentName: "personalization/dock"
        weight: 800
        pageType: DccObject.Item
        page: DccGroupView {}

        DccObject {
            accessibleId: "DockMultiscreenItem"
            name: "multiscreenItem"
            parentName: "personalization/dock/multiscreenGroup"
            displayName: qsTr("Multiple Displays")
            description: qsTr("Set the position of the taskbar on the screen")
            visible: displays.extended && (displays.legacy || (displays.modern && displays.policy.dockDisplayScopeVisible))
            weight: 10
            pageType: DccObject.Editor
            page: CustomComBobox {
                accessibleId: "DockMultiscreenItemBox"
                flat: true
                enabled: displays.ready && (displays.legacy || (displays.modern && displays.policy.dockDisplayScopeEnabled))
                model: displays.modern ? showModeModel : (displays.legacy ? legacyModel : null)
                currentIndex: displays.displayIndex
                implicitWidth: 260
                ListModel {
                    id: legacyModel
                    ListElement { text: qsTr("Only on main"); value: 0 }
                    ListElement { text: qsTr("On screen where the cursor is"); value: 1 }
                }
                ListModel {
                    id: showModeModel
                    ListElement { text: qsTr("Only on main"); value: 0 }
                    ListElement { text: qsTr("On screen where the cursor is"); value: 1 }
                    ListElement { text: qsTr("On all displays"); value: 2 }
                }
                onActivated: function(index) {
                    if (displays.modern) {
                        dccData.dockInter.setDisplayPolicy("dockDisplayScope", index)
                        currentIndex = Qt.binding(() => displays.displayIndex)
                    } else if (displays.legacy) {
                        dccData.dockInter.setShowInPrimary(index === 0)
                    }
                }
            }
        }

        DccObject {
            name: "appDisplayScope"
            accessibleId: "DockAppDisplayScope"
            parentName: "personalization/dock/multiscreenGroup"
            weight: 20
            displayName: qsTr("Show applications on")
            visible: displays.allOutputs && displays.policy.appDisplayScopeVisible
            pageType: DccObject.Editor
            page: CustomComBobox {
                accessibleId: "DockAppDisplayScopeBox"
                enabled: displays.ready && (displays.policy.appDisplayScopeEnabled ?? false)
                implicitWidth: 320
                currentIndex: displays.policy.appDisplayScope ?? 0
                model: ListModel {
                    ListElement { text: qsTr("All taskbars"); value: 0 }
                    ListElement { text: qsTr("Main display and display with the window"); value: 1 }
                    ListElement { text: qsTr("Display with the window"); value: 2 }
                }
                onActivated: function(index) {
                    dccData.dockInter.setDisplayPolicy("appDisplayScope", index)
                    currentIndex = Qt.binding(() => displays.policy.appDisplayScope ?? 0)
                }
            }
        }

        DccObject {
            name: "showRightPluginsOnAll"
            accessibleId: "DockRightPluginsOnAll"
            parentName: "personalization/dock/multiscreenGroup"
            weight: 30
            displayName: qsTr("Show tray icons on all taskbars")
            visible: displays.allOutputs && displays.policy.showRightPluginsOnAllVisible
            pageType: DccObject.Editor
            page: Switch {
                enabled: displays.ready && (displays.policy.showRightPluginsOnAllEnabled ?? false)
                checked: displays.policy.showRightPluginsOnAll ?? true
                onClicked: {
                    dccData.dockInter.setDisplayPolicy("showRightPluginsOnAll", checked ? 1 : 0)
                    checked = Qt.binding(() => displays.policy.showRightPluginsOnAll ?? true)
                }
            }
        }
    }

    DccObject {
        name: "pluginArea"
        weight:900
        icon: "plugin"
        parentName: "personalization/dock"
        displayName: qsTr("Plugin Area")
        description: qsTr("Select which icons appear in the Dock")

        PluginArea {}
    }
}
