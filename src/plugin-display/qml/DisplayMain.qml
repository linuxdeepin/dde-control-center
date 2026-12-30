// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.15
import QtQuick.Controls 2.0
import QtQuick.Layouts 1.15

import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS
import org.deepin.dcc 1.0

DccObject {
    id: root
    property var screenModel: (!dccData.isX11 && dccData.displayMode === "MERGE") ? dccData.screens : dccData.virtualScreens
    property var screen: screenModel[0]
    property var activeDialogs: []
    property bool screensFormRect: dccData.screensFormRect
    property bool isExtendMode: dccData.displayMode === "EXTEND"
    property var indicatorScreen: null // 用于显示屏幕边框指示器的属性
    property var scaleModelConst: [{
            "text": qsTr("100%"),
            "value": 1.0
        }, {
            "text": qsTr("125%"),
            "value": 1.25
        }, {
            "text": qsTr("150%"),
            "value": 1.50
        }, {
            "text": qsTr("175%"),
            "value": 1.75
        }, {
            "text": qsTr("200%"),
            "value": 2.0
        }, {
            "text": qsTr("225%"),
            "value": 2.25
        }, {
            "text": qsTr("250%"),
            "value": 2.50
        }, {
            "text": qsTr("275%"),
            "value": 2.75
        }, {
            "text": qsTr("300%"),
            "value": 3.0
        }]

    function getResolutionModel(resolutionList, bestResolution) {
        var resolutionModel = []
        for (let resolution of resolutionList) {
            if (resolution.width === bestResolution.width && resolution.height === bestResolution.height) {
                resolutionModel.unshift({
                                            "text": qsTr("%1x%2 (Recommended)").arg(resolution.width).arg(resolution.height),
                                            "value": resolution
                                        })
            } else {
                resolutionModel.push({
                                         "text": qsTr("%1x%2").arg(resolution.width).arg(resolution.height),
                                         "value": resolution
                                     })
            }
        }
        return resolutionModel
    }
    function getRateModel(rateList, bestRate) {
        var rateModel = []
        for (let rate of rateList) {
            if (rate === bestRate) {
                rateModel.push({
                                   "text": qsTr("%1Hz (Recommended)").arg((Math.round(rate * 100) / 100)),
                                   "value": rate
                               })
            } else {
                rateModel.push({
                                   "text": qsTr("%1Hz").arg((Math.round(rate * 100) / 100)),
                                   "value": rate
                               })
            }
        }
        return rateModel
    }
    function getScaleModel(maxScale, scale) {
        var scaleModel = []
        for (let scaleItem of scaleModelConst) {
            if (scaleItem.value <= maxScale) {
                scaleModel.push(scaleItem)
            }
        }
        return scaleModel
    }
    function indexOfScale(model, scale) {
        for (var i = 0; i < model.length; i++) {
            let v = model[i]
            if (v.value === scale) {
                return i
            }
        }
        return model.length - 1
    }
    function getQtScreen(screen) {
        // Prefer the connector name. The geometry test below compares
        // logical size * integer devicePixelRatio with the mode size, which
        // never matches an output using a fractional scale (2560x1440 at
        // 150% is 1706x960 with devicePixelRatio 2).
        for (var named of Qt.application.screens) {
            if (screen.name && named.name === screen.name) {
                return named
            }
        }
        for (var s of Qt.application.screens) {
            if (s.virtualX === screen.x && s.virtualY === screen.y && (Math.abs(s.width * s.devicePixelRatio - screen.width) < 1) && (Math.abs(s.height * s.devicePixelRatio - screen.height) < 1)) {
                return s
            }
        }
        return null
    }
    function getControlCenterScreen() {
        var mainWindow = DccApp.mainWindow()
        if (mainWindow && mainWindow.screen) {
            return mainWindow.screen
        }
        return getQtScreen(dccData.primaryScreen)
    }
    function closeInvalidDialogs() {
        var validScreens = dccData.virtualScreens
        var validDialogs = []
        for (var i = 0; i < activeDialogs.length; i++) {
            var dialog = activeDialogs[i]
            var screenExists = false
            for (var j = 0; j < validScreens.length; j++) {
                if (dialog.screen === validScreens[j]) {
                    screenExists = true
                    break
                }
            }
            if (screenExists) {
                validDialogs.push(dialog)
            } else {
                // Ensure save is false so that onClosing will reset the settings
                dialog.save = false
                dialog.close()
            }
        }
        activeDialogs = validDialogs
    }
    onScreenModelChanged: {
        if (!root.screenModel.includes(screen)) {
            screen = root.screenModel[0]
        }
        closeInvalidDialogs()
    }
    DccTitleObject {
        name: "multipleDisplays"
        parentName: "display"
        displayName: qsTr("Multiple Displays Settings")
        weight: 10
        visible: dccData.screens.length > 1
    }
    DccObject {
        id: monitorControl
        property bool effective: false

        name: "monitorControl"
        parentName: "display"
        weight: 20
        visible: dccData.screens.length > 1
        backgroundType: DccObject.Normal
        pageType: DccObject.Item
        onParentItemChanged: item => { if (item) item.topPadding = 5 }
        page: DccGroupView {
            isGroup: false
        }
        DccObject {
            accessibleId: "DisplayMonitorsGround"
            id: groundObj
            function cacheImage() {
                for (var i = 0; i < dccData.virtualScreens.length; i++) {
                    var screen = dccData.virtualScreens[i]
                    DccApp.cacheImage(screen.wallpaper)
                }
            }
            Connections {
                target: dccData
                function onVirtualScreensChanged() {
                    groundObj.cacheImage()
                }
                function onWallpaperChanged() {
                    groundObj.cacheImage()
                }
            }
            name: "monitorsGround"
            parentName: "monitorControl"
            weight: 10
            enabled: dccData.virtualScreens.length > 1 && !(root.isExtendMode && dccData.isConcatScreenMode)
            Component.onCompleted: cacheImage()
            pageType: DccObject.Item
            onParentItemChanged: item => { if (item) { item.topInset = 0; item.bottomInset = 0 } }
            page: Item {
                id: monitorsGround
                property real translationX: 100
                property real translationY: 20
                property real scale: 0.1

                implicitHeight: 240
                clip: true
                onWidthChanged: monitorRepeater.adjustAll()
                Timer {
                    interval: 2000
                    running: monitorControl.effective
                    repeat: false
                    onTriggered: {
                        var listItems = []
                        for (var i = 0; i < monitorRepeater.count; i++) {
                            var otherItem = monitorRepeater.itemAt(i)
                            listItems.push(otherItem)
                        }
                        dccData.applySettings(listItems, monitorsGround.scale)
                        monitorControl.effective = false
                    }
                }
                Repeater {
                    id: monitorRepeater
                    property bool hasMove: false
                    model: dccData.virtualScreens
                    delegate: ScreenItem {
                        z: selected ? 2 : 1
                        screen: model.modelData
                        translationX: monitorsGround.translationX
                        translationY: monitorsGround.translationY
                        scale: monitorsGround.scale
                        selected: root.screen === screen
                        onPressed: monitorRepeater.pressedItem(this)
                        onPositionChanged: monitorRepeater.positionChangedItem(this)
                        onReleased: monitorRepeater.releasedItem(this)
                        onUpdatePosition: {
                            if (dccData.switching) {
                                return
                            }
                            x = screen.x * scale + translationX
                            y = screen.y * scale + translationY
                            width = screen.width * scale
                            height = screen.height * scale
                            monitorRepeater.adjustAll()
                        }
                    }
                    onCountChanged: adjustAll()
                    Component.onCompleted: adjustAll()

                    function pressedItem(item) {
                        hasMove = false
                        root.screen = item.screen
                    }
                    function positionChangedItem(item) {
                        monitorControl.effective = false
                        hasMove = true
                        var listItems = []
                        // 吸附距离
                        for (var i = 0; i < monitorRepeater.count; i++) {
                            var otherItem = monitorRepeater.itemAt(i)
                            listItems.push(otherItem)
                        }
                        dccData.adsorptionScreen(listItems, item, monitorsGround.scale)
                    }
                    function releasedItem(item) {
                        if (!hasMove) {
                            // 未发生拖拽，视为点击选中：仅此时显示屏幕边框指示器，
                            // 避免拖拽按下即弹出全屏覆盖层导致的高分辨率下拖拽卡顿
                            root.indicatorScreen = null
                            root.indicatorScreen = getQtScreen(item.screen)
                            return
                        }
                        hasMove = false

                        var listItems = []
                        for (var i = 0; i < monitorRepeater.count; i++) {
                            var otherItem = monitorRepeater.itemAt(i)
                            listItems.push(otherItem)
                        }
                        dccData.executemultiScreenAlgo(listItems, item, monitorsGround.scale)
                        adjustAll()
                        monitorControl.effective = false // 重置下定时器
                        monitorControl.effective = true
                    }
                    function adjustAll() {
                        if (dccData.switching) {
                            return
                        }
                        if (monitorRepeater.count === 0 || monitorsGround.scale === 0 || monitorsGround.width === 0 || monitorsGround.height === 0) {
                            return
                        }
                        var firstItem = monitorRepeater.itemAt(0)

                        var gx = (firstItem.x - monitorsGround.translationX) / monitorsGround.scale
                        var gy = (firstItem.y - monitorsGround.translationY) / monitorsGround.scale
                        var gx2 = firstItem.width / monitorsGround.scale + gx
                        var gy2 = firstItem.height / monitorsGround.scale + gy
                        var itemMaxH = gy2 - gy
                        for (var i = 1; i < monitorRepeater.count; i++) {
                            let otherItem = monitorRepeater.itemAt(i)
                            if (!otherItem) {
                                return
                            }
                            var ox = (otherItem.x - monitorsGround.translationX) / monitorsGround.scale
                            var oy = (otherItem.y - monitorsGround.translationY) / monitorsGround.scale
                            var ox2 = otherItem.width / monitorsGround.scale + ox
                            var oy2 = otherItem.height / monitorsGround.scale + oy
                            if (gx > ox) {
                                gx = ox
                            }
                            if (gy > oy) {
                                gy = oy
                            }
                            if (gx2 < ox2) {
                                gx2 = ox2
                            }
                            if (gy2 < oy2) {
                                gy2 = oy2
                            }
                            if (itemMaxH < oy2 - oy) {
                                itemMaxH = oy2 - oy
                            }
                        }
                        if (gx2 === gx || gy2 === gy) {
                            return
                        }
                        var xScale = (monitorsGround.width) / ((gx2 - gx) * 1.2)
                        var yScale = (monitorsGround.height) / ((gy2 - gy) * 1.2)
                        var gScale = xScale < yScale ? xScale : yScale
                        let tX = (monitorsGround.width - (gx2 - gx) * gScale) * 0.5
                        let tY = (monitorsGround.height - (gy2 - gy) * gScale) * 0.5 // +((gy2-gy)*0.1)*gScale
                        for (var j = 0; j < monitorRepeater.count; j++) {
                            let item = monitorRepeater.itemAt(j)
                            item.x = ((item.x - monitorsGround.translationX) / monitorsGround.scale - gx) * gScale + tX
                            item.y = ((item.y - monitorsGround.translationY) / monitorsGround.scale - gy) * gScale + tY
                            item.width = item.width / monitorsGround.scale * gScale
                            item.height = item.height / monitorsGround.scale * gScale
                        }
                        monitorsGround.scale = gScale
                        monitorsGround.translationX = tX - gx * gScale
                        monitorsGround.translationY = tY - gy * gScale
                    }
                }
            }
        }
        DccObject {
            accessibleId: "DisplayIdentify"
            name: "identify"
            parentName: "monitorControl"
            displayName: qsTr("Identify")
            weight: 20
            visible: dccData.virtualScreens.length > 1 || (dccData.virtualScreens.length === 1 && dccData.virtualScreens[0].screenItems.length > 1)
            enabled: !(root.isExtendMode && dccData.isConcatScreenMode)
            pageType: DccObject.Item
            onParentItemChanged: item => { if (item) item.topInset = 6 }
            page: Item {
                implicitHeight: identifyBut.implicitHeight + 4
                DccLabel {
                    anchors.fill: parent
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    anchors.rightMargin: identifyBut.width + 5
                    anchors.leftMargin: identifyBut.width + 5
                    visible: monitorControl.effective
                    text: qsTr("Screen rearrangement will take effect in %1s after changes").arg(2)
                    clip: true
                }
                D.Button {
                    id: identifyBut
                    Accessible.id: "DisplayMain_Button"
                    property bool identifyActive: false
                    implicitHeight: 24
                    implicitWidth: 72
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.rightMargin: 7
                    text: dccObj.displayName
                    Timer {
                        id: recognizeTimer
                        repeat: false
                        interval: 5000
                        onTriggered: identifyBut.identifyActive = false
                    }
                    onClicked: {
                        identifyBut.identifyActive = true
                        recognizeTimer.restart()
                    }
                    // 使用 Repeater + Loader 创建多个 ScreenRecognize 窗口
                    Repeater {
                        id: recognizeRepeater
                        model: identifyBut.identifyActive ? dccData.virtualScreens : []
                        Loader {
                            sourceComponent: ScreenRecognize {
                                onEscPressed: identifyBut.identifyActive = false
                            }
                            onLoaded: {
                                item.screen = getQtScreen(modelData)
                                item.name = modelData.name
                                item.show()
                            }
                        }
                    }
                }
            }
        }
    }
    DccObject {
        name: "displayMultipleDisplays"
        parentName: "display"
        weight: 30
        visible: dccData.screens.length > 1
        pageType: DccObject.Item
        onParentItemChanged: item => { if (item) item.topInset = 2 }
        page: DccGroupView {}
        DccObject {
            accessibleId: "DisplayMode"
            name: "mode"
            parentName: "display/displayMultipleDisplays"
            displayName: qsTr("Mode")
            weight: 10
            visible: dccData.screens.length > 1
            pageType: DccObject.Editor
            page: D.ComboBox {
                Accessible.id: "DisplayMain_ModeComboBox"
                ListModel {
                    id: modeModel
                }
                function getModeModel(screens) {
                    modeModel.clear()
                    modeModel.append({
                                         "text": qsTr("Duplicate"),
                                         "value": "MERGE" // 1
                                     })
                    modeModel.append({
                                         "text": qsTr("Extend"),
                                         "value": "EXTEND" // 2
                                     })
                    for (let screen of screens) {
                        modeModel.append({
                                             "text": qsTr("Only on %1").arg(screen.name),
                                             "value": screen.name
                                         })
                    }
                    return modeModel
                }
                function indexOfMode(mode) {
                    for (var i = 0; i < model.count; i++) {
                        if (model.get(i).value === mode) {
                            return i
                        }
                    }
                    return -1
                }
                flat: true
                textRole: "text"
                valueRole: "value"
                model: getModeModel(dccData.screens)
                currentIndex: indexOfMode(dccData.displayMode)
                onActivated: {
                    if (dccData.displayMode !== currentValue) {
                        dccData.displayMode = currentValue
                    }
                }
            }
        }
        DccObject {
            accessibleId: "DisplayMainScreen"
            name: "mainScreen"
            parentName: "display/displayMultipleDisplays"
            displayName: qsTr("Main Screen")
            weight: 20
            pageType: DccObject.Editor
            visible: dccData.virtualScreens.length > 1
            page: ComboBox {
                Accessible.id: "DisplayMain_ComboBox"
                flat: true
                enabled: !(root.isExtendMode && dccData.isConcatScreenMode)
                textRole: "name"
                model: dccData.virtualScreens
                function indexOfScreen(primary) {
                    for (var i = 0; i < model.length; i++) {
                        if (model[i].name === primary.name) {
                            return i
                        }
                    }
                    return -1
                }

                currentIndex: dccData.primaryScreen ? indexOfScreen(dccData.primaryScreen) : -1
                onActivated: function (index) {
                    // No valueRole is set, so currentValue is undefined on
                    // recent Qt and the assignment below used to throw.
                    // Take the screen object from the model instead.
                    var screen = model[index]
                    if (screen && dccData.primaryScreen !== screen) {
                        dccData.primaryScreen = screen
                    }
                }
            }
        }
        DccObject {
            accessibleId: "DisplayMergeToConcatScreen"
            name: "mergeToConcatScreen"
            parentName: "display/displayMultipleDisplays"
            displayName: qsTr("Concat Screen")
            weight: 40
            visible: root.isExtendMode && dccData.isX11 && dccData.screens.length > 1
            pageType: DccObject.Item
            page: Item {
                implicitHeight: 40
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 0

                    D.Label {
                        text: dccObj.displayName
                        Layout.rightMargin: 6
                        Layout.bottomMargin: 1
                    }
                    D.ActionButton {
                        Accessible.id: "DisplayMain_ActionButton"
                        id: helpBtn
                        implicitWidth: 16
                        implicitHeight: 16
                        icon {
                            name: "dcc_help"
                            width: 16
                            height: 16
                        }
                        hoverEnabled: false
                        ToolTip {
                            x: 0
                            implicitWidth: 400
                            visible: helpBtn.checked
                            contentItem: D.Label {
                                text: qsTr("Drag the display layout first to form a rectangle. If a rectangular layout is not possible, set all displays to the same resolution first.")
                                wrapMode: Text.Wrap
                                padding: 8
                            }
                        }
                        onClicked: checked = !checked
                        onActiveFocusChanged: if (!activeFocus) checked = false
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    Switch {
                        Accessible.id: "DisplayMain_Switch"
                        checked: dccData.isConcatScreenMode
                        enabled: root.screensFormRect || dccData.isConcatScreenMode
                        onCheckedChanged: {
                            dccData.setConcatScreenMode(checked)
                        }
                    }
                }
            }
        }
    }
    DccTitleObject {
        name: "screenTitle"
        parentName: "display"
        displayName: qsTr("Display And Layout")
        weight: 40
        onParentItemChanged: item => { if (item) item.topInset = 12 }
    }
    DccObject {
        accessibleId: "DisplayScreenTab"
        name: "screenTab"
        parentName: "display"
        weight: 50
        visible: root.screenModel.length > 1
        pageType: DccObject.Item
        Component {
            id: timeoutDialog
            TimeoutDialog {}
        }

        Timer {
            id: dialogDelayTimer
            interval: 300
            repeat: false
            property var targetScreen: null
            property var parentItem: null

            function showDelayed(parentItemArg, screenArg) {
                targetScreen = screenArg
                parentItem = parentItemArg
                restart()
            }

            onTriggered: {
                // Check if parentItem is still valid and visible before creating dialog
                if (targetScreen && parentItem && parentItem.visible) {
                    // 以常驻的主窗口作为 QObject 父对象，避免切换到其它页面视图被销毁，从而
                    // 连带销毁该确认弹窗。弹窗需保持显示
                    var dialogParent = DccApp.mainWindow() || parentItem
                    var dialog = timeoutDialog.createObject(dialogParent, {
                        "screen": targetScreen
                    })
                    dialog.show()
                    root.activeDialogs.push(dialog)
                }
                // Clear references to avoid stale object reuse
                targetScreen = null
                parentItem = null
            }
        }

        page: ScreenTab {
            model: root.screenModel
            screen: root.screen
            onScreenClicked: function (screen) {
                if (screen && screen !== root.screen) {
                    root.screen = screen
                    // 设置 indicatorScreen 属性显示边框指示器
                    root.indicatorScreen = null
                    root.indicatorScreen = getQtScreen(root.screen)
                }
            }
        }
        ScreenIndicator{
            screen: root.indicatorScreen
            onClosed: root.indicatorScreen = null
        }
    }
    component BrightnessComponent: RowLayout {
        property var screenItem
        property int itemIndex: 0
        Label {
            Layout.alignment: Qt.AlignVCenter
            text: Math.round(brightnessSlider.value * 100) + "%"
            font: D.DTK.fontManager.t10
            opacity: 0.5
        }
        D.DciIcon {
            Layout.alignment: Qt.AlignVCenter
            name: "dcc_brightnesslow"
            palette: D.DTK.makeIconPalette(parent.palette)
        }
        Slider {
            id: brightnessSlider
            Accessible.id: "DisplayMain_Slider_" + itemIndex
            implicitHeight: 24
            Layout.alignment: Qt.AlignVCenter
            highlightedPassedGroove: true
            from: dccData.minimumBrightness
            to: 1
            stepSize: 0.01
            value: screenItem.brightness
            onMoved: {
                screenItem.brightness = value
            }
        }
        D.DciIcon {
            Layout.alignment: Qt.AlignVCenter
            name: "dcc_brightnesshigh"
            palette: D.DTK.makeIconPalette(parent.palette)
        }
    }
    DccObject {
        id: brightnessGroup
        name: "brightnessGroup"
        parentName: "display"
        displayName: qsTr("Brightness")
        weight: 60
        visible: screen.screenItems.length > 1
        pageType: DccObject.Item
        page: DccGroupView {}

        function getBuiltinScreenIndex() {
            for (var i = 0; i < screen.screenItems.length; i++) {
                if (screen.screenItems[i].name === dccData.builtinMonitorName) {
                    return i
                }
            }
            return -1
        }

        DccRepeater {
            model: screen.screenItems
            delegate: DccObject {
                name: "brightness" + index
                parentName: "display/brightnessGroup"
                weight: 200 + index * 5
                displayName: screen.screenItems[index].name
                pageType: DccObject.Editor
                page: BrightnessComponent {
                    screenItem: screen.screenItems[index]
                    itemIndex: index + 1
                }
            }
        }
        DccObject {
            accessibleId: "DisplayAutoBrightness"
            name: "autoBrightness"
            parentName: "display/brightnessGroup"
            displayName: qsTr("Auto Brightness")
            weight: 200 + brightnessGroup.getBuiltinScreenIndex() * 5 + 1
            visible: dccData.autoBacklightSupported && brightnessGroup.getBuiltinScreenIndex() >= 0
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor
            onParentItemChanged: item => { if (item) { item.rightItemTopMargin = 6; item.rightItemBottomMargin = 6 } }
            page: Switch {
                Accessible.id: "DisplayMain_Switch_2"
                checked: dccData.autoBacklightEnabled
                onClicked: dccData.autoBacklightEnabled = checked
            }
        }
    }
    DccObject {
        name: "screenGroup"
        parentName: "display"
        weight: 70
        pageType: DccObject.Item
        page: DccGroupView {}
        onParentItemChanged: item => { if (item) item.topInset = 3 }
        DccObject {
            accessibleId: "DisplayBrightness"
            name: "brightness"
            parentName: "display/screenGroup"
            displayName: qsTr("Brightness")
            weight: 10
            visible: screen.screenItems.length === 1
            pageType: DccObject.Editor
            page: BrightnessComponent {
                screenItem: screen.screenItems[0]
            }
        }
        DccObject {
            accessibleId: "DisplayAutoBrightness_2"
            name: "autoBrightness"
            parentName: "display/screenGroup"
            displayName: qsTr("Auto Brightness")
            weight: 15
            visible: dccData.autoBacklightSupported && screen.screenItems.length === 1 && screen.screenItems[0].name === dccData.builtinMonitorName
            backgroundType: DccObject.Normal
            pageType: DccObject.Editor
            onParentItemChanged: item => { if (item) { item.rightItemTopMargin = 6; item.rightItemBottomMargin = 6 } }
            page: Switch {
                Accessible.id: "DisplayMain_Switch_3"
                checked: dccData.autoBacklightEnabled
                onClicked: dccData.autoBacklightEnabled = checked
            }
        }

        DccObject {
            accessibleId: "DisplayDisplayResolution"
            name: "displayResolution"
            parentName: "display/screenGroup"
            displayName: qsTr("Resolution") // 分辨率
            weight: 20
            pageType: DccObject.Editor
            page: AutoSizingComboBox {
                accessibleId: "DisplayDisplayResolutionBox"
                id: resolutionComboBox
                flat: true
                enabled: !(root.isExtendMode && dccData.isConcatScreenMode)
                model: root.getResolutionModel(screen.resolutionList, screen.bestResolution)
                textRole: "text"
                valueRole: "value"

                function indexOfSize(model, currentSize) {
                    for (var i = 0; i < model.length; i++) {
                        let v = model[i]
                        if (v.value.width === currentSize.width && v.value.height === currentSize.height) {
                            return i
                        }
                    }
                    return -1
                }

                currentIndex: indexOfSize(model, screen.currentResolution)
                onActivated: {
                    if (screen.currentResolution === currentValue) {
                        return
                    }
                    screen.currentResolution = currentValue
                    dialogDelayTimer.showDelayed(this, getControlCenterScreen())
                }
            }
        }
        DccObject {
            accessibleId: "DisplayResizeDesktop"
            name: "resizeDesktop"
            parentName: "display/screenGroup"
            displayName: qsTr("Resize Desktop") // 屏幕显示
            weight: 30
            visible: screen.availableFillModes.length > 0
            pageType: DccObject.Editor
            page: D.ComboBox {
                id: control
                Accessible.id: "DisplayMain_ComboBox_2"
                ListModel {
                    id: fillmodellist
                    ListElement {
                        text: qsTr("Default")
                        icon: "DisplayDefault"
                        value: "None"
                    }
                    ListElement {
                        text: qsTr("Stretch")
                        icon: "DisplayStretch"
                        value: "Full"
                    }
                    ListElement {
                        text: qsTr("Center")
                        icon: "DisplayCenter"
                        value: "Center"
                    }
                    ListElement {
                        text: qsTr("Fit")
                        icon: "DisplayFit"
                        value: "Full aspect"
                    }
                }
                ListModel {
                    id: fillModel
                }
                function getFillModel(availableFillModes, currentFillMode) {
                    fillModel.clear()
                    for (var i = 0; i < fillmodellist.count; i++) {
                        let fillmode = fillmodellist.get(i)
                        let value = fillmode.value
                        if (value === currentFillMode || availableFillModes.indexOf(value) >= 0) {
                            fillModel.append(fillmode)
                        }
                    }
                    return fillModel
                }
                function indexOfFill(model, currentFill) {
                    for (var i = 0; i < model.count; i++) {
                        let v = model.get(i)
                        if (v.value === currentFill) {
                            return i
                        }
                    }
                    return -1
                }
                flat: true
                textRole: "text"
                valueRole: "value"
                iconNameRole: "icon"
                contentItem: D.IconLabel {
                    rightPadding: DS.Style.comboBox.spacing
                    alignment: control.horizontalAlignment
                    icon {
                        name: (control.currentIndex >= 0 && control.iconNameRole && model.get(control.currentIndex)[control.iconNameRole] !== undefined) ? model.get(control.currentIndex)[control.iconNameRole] : null
                        height: DS.Style.comboBox.iconSize
                        width: DS.Style.comboBox.iconSize
                        palette: D.DTK.makeIconPalette(control.palette)
                    }
                    text: control.editable ? control.editText : control.displayText
                    font: control.font
                    color: control.palette.windowText
                    spacing: DS.Style.comboBox.spacing
                }
                model: getFillModel(screen.availableFillModes, screen.currentFillMode)
                currentIndex: indexOfFill(this.model, screen.currentFillMode)
                onActivated: {
                    if (screen.currentFillMode === currentValue) {
                        return
                    }
                    screen.currentFillMode = currentValue
                    dialogDelayTimer.showDelayed(this, getControlCenterScreen())
                }
            }
        }
        DccObject {
            accessibleId: "DisplayDisplayRefreshRate"
            name: "displayRefreshRate"
            parentName: "display/screenGroup"
            displayName: qsTr("Refresh Rate") // 刷新率
            weight: 40
            pageType: DccObject.Editor
            page: AutoSizingComboBox {
                accessibleId: "DisplayDisplayRefreshRateBox"
                flat: true
                enabled: !(root.isExtendMode && dccData.isConcatScreenMode)
                textRole: "text"
                valueRole: "value"
                model: root.getRateModel(screen.rateList, screen.bestRate)
                function indexOfRate(model, currentRate) {
                    for (var i = 0; i < model.length; i++) {
                        let v = model[i]
                        if (v.value === currentRate) {
                            return i
                        }
                    }
                    return -1
                }
                currentIndex: indexOfRate(model, screen.currentRate)
                onActivated: {
                    if (screen.currentRate === currentValue) {
                        return
                    }
                    screen.currentRate = currentValue
                    dialogDelayTimer.showDelayed(this, getControlCenterScreen())
                }
            }
        }
        DccObject {
            accessibleId: "DisplayDisplayRotate"
            name: "displayRotate"
            parentName: "display/screenGroup"
            displayName: qsTr("Rotation") // 方向
            weight: 50
            pageType: DccObject.Editor
            page: ComboBox {
                Accessible.id: "DisplayMain_ComboBox_3"
                flat: true
                enabled: !(root.isExtendMode && dccData.isConcatScreenMode)
                textRole: "text"
                valueRole: "value"
                model: [{
                        "text": qsTr("Standard"),
                        "value": 1
                    }, {
                        "text": qsTr("90°"),
                        "value": 2
                    }, {
                        "text": qsTr("180°"),
                        "value": 4
                    }, {
                        "text": qsTr("270°"),
                        "value": 8
                    }]
                function indexOfRotate(rotate) {
                    for (var i = 0; i < model.length; i++) {
                        let v = model[i]
                        if (v.value === rotate) {
                            return i
                        }
                    }
                    return -1
                }

                currentIndex: indexOfRotate(screen.rotate)
                onActivated: {
                    if (screen.rotate !== currentValue) {
                        screen.rotate = currentValue
                        dialogDelayTimer.showDelayed(this, getControlCenterScreen())
                    }
                }
            }
        }
        DccObject {
            accessibleId: "DisplayDisplayScaling"
            name: "displayScaling"
            parentName: "display/screenGroup"
            displayName: qsTr("Scaling") //"缩放"
            description: screen.maxScale >= 1.25 ? "" : qsTr("The monitor only supports 100% display scaling")
            weight: 60
            visible: !dccData.isX11 || root.screenModel.length === 1
            pageType: DccObject.Editor
            page: ComboBox {
                Accessible.id: "DisplayMain_ComboBox_4"
                flat: true
                enabled: !(root.isExtendMode && dccData.isConcatScreenMode)
                textRole: "text"
                valueRole: "value"
                model: dccData.isX11 ? root.getScaleModel(dccData.maxGlobalScale, dccData.globalScale) : root.getScaleModel(screen.maxScale, screen.scale)
                currentIndex: dccData.isX11 ? root.indexOfScale(model, dccData.globalScale) : root.indexOfScale(model, screen.scale)
                onActivated: {
                    if (dccData.isX11) {
                        if (dccData.globalScale !== currentValue) {
                            dccData.globalScale = currentValue
                        }
                    } else {
                        if (screen.scale !== currentValue) {
                            screen.scale = currentValue
                        }
                    }
                }
            }
        }
    }
    DccObject {
        accessibleId: "DisplayDisplayScaling_2"
        name: "displayScaling"
        parentName: "display"
        displayName: qsTr("Scaling") //"缩放"
        description: dccData.maxGlobalScale >= 1.25 ? "" : qsTr("The monitor only supports 100% display scaling")
        weight: 80
        visible: dccData.isX11 && root.screenModel.length > 1
        backgroundType: DccObject.Normal
        pageType: DccObject.Editor
        onParentItemChanged: item => { if (item) item.topInset = 6 }
        page: ComboBox {
            Accessible.id: "DisplayMain_ComboBox_5"
            flat: true
            enabled: !(root.isExtendMode && dccData.isConcatScreenMode)
            textRole: "text"
            valueRole: "value"
            model: root.getScaleModel(dccData.maxGlobalScale, dccData.globalScale)
            currentIndex: root.indexOfScale(model, dccData.globalScale)
            onActivated: {
                if (dccData.globalScale !== currentValue) {
                    dccData.globalScale = currentValue
                }
            }
        }
    }

    DccTitleObject {
        id: colorTemperatureTitle
        name: "displayColorTemperature"
        parentName: "display"
        displayName: qsTr("Eye Comfort")
        visible: dccData.colorTemperatureSupported
        onParentItemChanged: item => { if (item) { item.topInset = 12; item.leftPadding = 14 } }
        weight: 90
    }
    DccObject {
        accessibleId: "DisplayEyeComfort"
        name: "eyeComfort"
        parentName: "display"
        displayName: qsTr("Enable eye comfort")
        description: qsTr("Adjust screen display to warmer colors, reducing screen blue light")
        weight: 100
        visible: dccData.isX11 && colorTemperatureTitle.visibleToApp
        enabled: colorTemperatureTitle.enabledToApp
        backgroundType: DccObject.Normal
        pageType: DccObject.Editor
        onParentItemChanged: item => { if (item) { item.rightItemTopMargin = 6; item.rightItemBottomMargin = 6 } }
        page: Switch {
            Accessible.id: "DisplayMain_Switch_4"
            checked: dccData.colorTemperatureEnabled
            onClicked: dccData.colorTemperatureEnabled = checked
        }
    }
    DccObject {
        name: "eyeComfortGroup"
        parentName: "display"
        weight: 110
        visible: colorTemperatureTitle.visibleToApp
        enabled: colorTemperatureTitle.enabledToApp
        pageType: DccObject.Item
        onParentItemChanged: item => { if (item) item.topInset = 6 }
        page: DccGroupView {}
        DccObject {
            accessibleId: "DisplayTime"
            name: "time"
            parentName: "display/eyeComfortGroup"
            displayName: qsTr("Time")
            weight: 10
            visible: dccData.colorTemperatureEnabled && dccData.isX11
            pageType: DccObject.Editor
            page: ComboBox {
                Accessible.id: "DisplayMain_ComboBox_6"
                flat: true
                model: [qsTr("All day"), qsTr("Sunset to Sunrise"), qsTr("Custom Time")]
                currentIndex: dccData.colorTemperatureMode
                onActivated: dccData.colorTemperatureMode = currentIndex
            }
        }
        DccObject {
            accessibleId: "DisplayTimeFrame"
            name: "timeFrame"
            parentName: "display/eyeComfortGroup"
            weight: 20
            visible: dccData.colorTemperatureMode === 2 && dccData.colorTemperatureEnabled
            pageType: DccObject.Editor
            page: RowLayout {
                Label {
                    text: qsTr("from")
                }
                DccTimeRange {
                    accessibleId: "DisplayMain_StartTimeRange"
                    id: startTimeRange
                    hour: dccData.customColorTempTimePeriod.split("-")[0].split(":")[0]
                    minute: dccData.customColorTempTimePeriod.split("-")[0].split(":")[1]
                    onTimeChanged: dccData.customColorTempTimePeriod = startTimeRange.timeString + "-" + endTimeRange.timeString
                }
                Label {
                    text: qsTr("to")
                }
                DccTimeRange {
                    accessibleId: "DisplayMain_EndTimeRange"
                    id: endTimeRange
                    hour: dccData.customColorTempTimePeriod.split("-")[1].split(":")[0]
                    minute: dccData.customColorTempTimePeriod.split("-")[1].split(":")[1]
                    onTimeChanged: dccData.customColorTempTimePeriod = startTimeRange.timeString + "-" + endTimeRange.timeString
                }
                Connections {
                    target: dccData
                    function onCustomColorTempTimePeriodChanged() {
                        var period = dccData.customColorTempTimePeriod.split("-")
                        startTimeRange.hour = period[0].split(":")[0]
                        startTimeRange.minute = period[0].split(":")[1]
                        endTimeRange.hour = period[1].split(":")[0]
                        endTimeRange.minute = period[1].split(":")[1]
                    }
                }
            }
        }
        DccObject {
            accessibleId: "DisplayColorTemperature"
            name: "colorTemperature"
            parentName: "display/eyeComfortGroup"
            displayName: qsTr("Color Temperature")
            weight: 30
            visible: dccData.colorTemperatureEnabled
            pageType: DccObject.Editor
            page: RowLayout {
                property var screenItem
                Label {
                    Layout.alignment: Qt.AlignVCenter
                    text: colorTemperatureSlider.value + "%"
                    font: D.DTK.fontManager.t10
                    opacity: 0.5
                }
                D.DciIcon {
                    Layout.alignment: Qt.AlignVCenter
                    name: "cool_colour"
                }
                Slider {
                    id: colorTemperatureSlider
                    Accessible.id: "DisplayMain_Slider_2"
                    implicitHeight: 24
                    Layout.alignment: Qt.AlignVCenter
                    from: 0
                    to: 100
                    stepSize: 1
                    value: dccData.colorTemperature
                    onValueChanged: {
                        if (dccData.colorTemperature !== value)
                            dccData.colorTemperature = value
                    }
                }
                D.DciIcon {
                    Layout.alignment: Qt.AlignVCenter
                    name: "warm_colour"
                }
            }
        }
    }
}
