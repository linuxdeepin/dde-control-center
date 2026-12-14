// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt.labs.qmlmodels
import org.deepin.dcc 1.0
import org.deepin.dtk 1.0
import org.deepin.dtk.style 1.0 as DS

DccObject {
    id: settings
    property string userId
    property string papaName
    property string accountPath
    property bool autoLoginChecked: true
    property bool nopasswdLoginChecked: true
    property bool noQuickLoginChecked: true
    property bool isDomainUser: false

    Component.onCompleted: {
        updateLoginSettings()
    }
    
    onUserIdChanged: {
        updateLoginSettings()
    }
    
    function updateLoginSettings() {
        settings.isDomainUser = dccData.isDomainUser(settings.userId)
        settings.autoLoginChecked = dccData.autoLogin(settings.userId)
        settings.nopasswdLoginChecked = dccData.nopasswdLogin(settings.userId)
        settings.noQuickLoginChecked = dccData.quickLogin(settings.userId)
    }

    Connections {
        target: dccData
        // 域判断依赖用户组，组信息晚到时需重新计算，避免偶现未屏蔽
        function onGroupsChanged(userId) {
            if (userId === settings.userId)
                settings.isDomainUser = dccData.isDomainUser(userId)
        }
    }

    FontMetrics {
        id: fm
    }

    // 账户头像
    DccObject {
        accessibleId: "AccountsUserAvatars"
        id: userAvatars
        name: "userAvatars"
        parentName: settings.papaName
        weight: 10
        canSearch: settings.canSearch
        pageType: DccObject.Item
        page: DccRowView {}
        DccObject {
            name: "accountInfo"
            parentName: settings.accountPath + "/userAvatars"
            weight: 10
            pageType: DccObject.Item
            canSearch: false
            page: Rectangle {
                id: item
                color: "transparent"
                implicitHeight: 100
                implicitWidth: 300
                Layout.fillWidth: true

                Control {
                    Accessible.id: "AccountSettings_Control"
                    id: control
                    implicitWidth: 100
                    implicitHeight: 100
                    antialiasing: true
                    hoverEnabled: true
                    MouseArea {
                        anchors.fill: parent
                        Loader {
                            id: dilogLoader
                            active: false
                            sourceComponent: AvatarSettingsDialog {
                                id: dialog
                                userId: settings.userId
                                currentAvatar: dccData.avatar(settings.userId)
                                onAccepted: {
                                    if (currentAvatar.length > 0)
                                        dccData.setAvatar(settings.userId, currentAvatar)
                                }

                                onClosing: function (close) {
                                    dilogLoader.active = false
                                }
                            }
                            onLoaded: function () {
                                dilogLoader.item.show()
                            }
                        }

                        Connections {
                            target: dccData
                            function onAvatarChanged(userId, avatar) {
                                if (userId === settings.userId) {
                                    image.source = dccData.avatar(userId)
                                }
                            }
                            function onAutoLoginChanged(userId, enable) {
                                if (userId === settings.userId) {
                                    settings.autoLoginChecked = enable
                                }
                            }
                            function onNopasswdLoginChanged(userId, enable) {
                                if (userId === settings.userId) {
                                    settings.nopasswdLoginChecked = enable
                                }
                            }
                            function onQuickLoginChanged(userId, enable) {
                                if (userId === settings.userId) {
                                    settings.noQuickLoginChecked = enable
                                }
                            }
                            function onUserRemoved(userId) {
                                if (userId === settings.userId) {
                                    DccApp.showPage("accounts")
                                }
                            }
                        }

                        onClicked: {
                            dilogLoader.active = true
                        }
                    }

                    // crashed https://github.com/linuxdeepin/dtkdeclarative/pull/385
                    // ToolTip.text: qsTr("Clicked to changed avatar")
                    // ToolTip.visible: control.hovered
                    Image {
                        id: image
                        source: dccData.avatar(settings.userId)
                        asynchronous: true
                        visible: false
                        anchors.fill: parent
                        width: 100
                        height: 100
                        fillMode: Image.PreserveAspectCrop
                        clip: true
                    }

                    Rectangle {
                        id: mask
                        radius: width / 2
                        visible: false
                        anchors.fill: parent
                    }

                    OpacityMask {
                        id: opMask
                        source:image
                        maskSource: mask
                        anchors.fill: image
                    }

                    Rectangle {
                        id: shadow
                        visible: false
                        anchors.fill: parent
                        // color: Qt.rgba(0, 0, 0, 0.5)
                        gradient: Gradient {
                            GradientStop {  position: 0.0; color: Qt.rgba(0, 0, 0, 0) }
                            GradientStop {  position: 0.7; color: Qt.rgba(0, 0, 0, 0) }
                            GradientStop {  position: 1.0; color: Qt.rgba(0, 0, 0, 1) }
                        }
                    }

                    OpacityMask {
                        id: shadowOpMask
                        source:shadow
                        maskSource: mask
                        visible: control.hovered
                        anchors.fill: shadow
                    }

                    Text {
                        id: editText
                        text: qsTr("edit")
                        color: "white"
                        visible: control.hovered
                        anchors {
                            horizontalCenter: control.horizontalCenter
                            bottom: control.bottom
                            bottomMargin: 2
                        }
                    }
                }

                ColumnLayout {
                    id: columLayout
                    anchors.left: control.right
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.verticalCenter: item.verticalCenter
                    RowLayout {
                        id: accountNameRow
                        Layout.fillWidth: true
                        spacing: 4

                        Text {
                            Layout.maximumWidth: Math.max(0, accountNameRow.width
                                                          - (remoteIcon.visible ? remoteIcon.implicitWidth + accountNameRow.spacing : 0))
                            text: dccData.userName(settings.userId)
                            font.pointSize: 16
                            font.bold: true
                            color: palette.text
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }

                        DciIcon {
                            id: remoteIcon
                            visible: dccData.remoteUserIds.includes(settings.userId)
                            name: "dcc_remote_login"
                            sourceSize: Qt.size(16, 16)
                            fallbackToQIcon: true
                            theme: DTK.themeType
                        }

                        Item {
                            Layout.fillWidth: true
                        }
                    }
                    Text {
                        id: userTypeName
                        text: dccData.userTypeName(settings.userId)
                        color: palette.text

                        Connections {
                            target: dccData
                            function onUserTypeChanged(userId, type) {
                                if (userId === settings.userId) {
                                    userTypeName.text = dccData.userTypeName(settings.userId)
                                }
                            }
                        }
                    }
                }

            }
        }
        DccObject {
            id: addAccount
            name: "addAccount"
            parentName: settings.accountPath + "/userAvatars"
            weight: 20
            pageType: DccObject.Item
            canSearch: false
            page: Button {
                id: addAccountButton
                Accessible.id: "AccountSettings_Button"
                text: qsTr("Add new user")
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                Layout.rightMargin: 10
                implicitWidth: implicitContentWidth + 20
                implicitHeight: 30
                onClicked: {
                    if (visible && enabled && addAccount.visibleToApp && addAccount.enabledToApp)
                        cadLoader.active = true
                }

                Loader {
                    id: cadLoader
                    active: false
                    sourceComponent: CreateAccountDialog {
                        creationAllowed: addAccount.visibleToApp && addAccount.enabledToApp
                                         && addAccountButton.visible && addAccountButton.enabled
                        onClosing: function (close) {
                            cadLoader.active = false
                        }
                    }
                    onLoaded: function () {
                        cadLoader.item.show()
                    }
                }
            }
        }
    }

    // 账户信息
    DccTitleObject {
        name: "acountInfosTitle"
        parentName: settings.papaName
        displayName: qsTr("Account Information")
        canSearch: settings.canSearch
        weight: 18
    }
    DccObject {
        name: settings.papaName + "acountInfos"
        parentName: settings.papaName
        description: qsTr("Account name, account fullname, account type")
        canSearch: settings.canSearch
        weight: 20
        pageType: DccObject.Item
        page: DccGroupView {}

        DccObject {
            accessibleId: "AccountsEditor"
            name: settings.papaName + "acountName"
            parentName: settings.papaName + "acountInfos"
            displayName: qsTr("Account name")
            canSearch: settings.canSearch
            weight: 10
            pageType: DccObject.Editor
            page: Label {
                text: dccData.userName(settings.userId)
            }
        }
        DccObject {
            accessibleId: "AccountsEditor_2"
            name: settings.papaName + "acountFullname"
            parentName: settings.papaName + "acountInfos"
            displayName: qsTr("Account fullname")
            canSearch: settings.canSearch
            weight: 20
            pageType: DccObject.Editor
            page: Item {
                implicitWidth: 200
                implicitHeight: valueLoader.implicitHeight

                DccLoader {
                    id: valueLoader
                    anchors.fill: parent
                    dccObj: fullnameValue
                    dccObjItem: this
                    visible: fullnameValue.visibleToApp
                    active: visible
                }
                // Keep the separate action inside the editor's reserved button area.
                DccLoader {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    dccObj: editFullname
                    dccObjItem: this
                    visible: editFullname.visibleToApp && valueLoader.item && valueLoader.item.readOnly
                    active: editFullname.visibleToApp
                }
            }
            DccObject {
                id: fullnameValue
                name: "value"
                parentName: settings.accountPath + "/" + settings.papaName + "acountInfos/" + settings.papaName + "acountFullname"
                weight: 10
                pageType: DccObject.Item
                canSearch: false
                page: RowLayout {
                    property alias readOnly: fullNameEdit.readOnly
                    property string originalFullName: "" // Store original name here

                    EditActionLabel {
                        accessibleId: "AccountSettings_FullNameEdit"
                        id: fullNameEdit
                        // This page handles context-menu/focus transitions before committing.
                        finishOnEditingFinished: false
                        property bool rightClickPressed: false
                        property bool contextMenuVisible: false
                        property int savedSelectionStart: -1
                        property int savedSelectionEnd: -1
                        property string savedSelectedText: ""
                        implicitWidth: 200
                        Layout.fillWidth: true
                        text: dccData.fullName(settings.userId)
                        placeholderText: qsTr("Set fullname")
                        horizontalAlignment: TextInput.AlignRight
                        editBtn.visible: false
                        rightPadding: readOnly && !editFullname.visibleToApp
                                      ? leftPadding : clearButton.width + clearButton.anchors.rightMargin
                        onRightPaddingChanged: {
                            if (readOnly && completeText.length > 0)
                                text = metrics.elidedText(completeText, Text.ElideRight, width - rightPadding - 10)
                        }
                        readonly property bool canEdit: editFullname.visibleToApp && editFullname.enabledToApp
                                                        && visible && enabled
                        onCanEditChanged: {
                            if (!canEdit) {
                                readOnly = true
                                contextMenu.close()
                                completeText = dccData.fullName(settings.userId)
                                text = metrics.elidedText(completeText, Text.ElideRight, width - rightPadding - 10)
                            }
                        }
                        Connections {
                            target: editFullname
                            function onEditRequested() {
                                if (!fullNameEdit.canEdit)
                                    return
                                fullNameEdit.readOnly = false
                                fullNameEdit.selectAll()
                                fullNameEdit.forceActiveFocus()
                            }
                        }
                        
                        onEditingFinished: {
                            if (readOnly)
                                return

                            if (contextMenuVisible) {
                                return
                            }
                            if (rightClickPressed) {
                                rightClickPressed = false
                                return
                            }

                            if (showAlert)
                                showAlert = false

                            readOnly = true
                            finished()
                        }
                        ToolTip {
                            visible: parent.hovered && parent.readOnly && parent.completeText != "" && (parent.metrics.advanceWidth(parent.completeText) > (parent.width - parent.rightPadding - 10))
                            text: parent.completeText
                        }

                        Component.onCompleted: {
                            completeText = text
                            var elidedText = metrics.elidedText(completeText, Text.ElideRight, width - rightPadding - 10)
                            text = elidedText
                        }

                        Menu {
                            id: contextMenu

                            onAboutToShow: {
                                fullNameEdit.contextMenuVisible = true
                                if (fullNameEdit.savedSelectionStart >= 0 && fullNameEdit.savedSelectionEnd >= 0) {
                                    Qt.callLater(function() {
                                        fullNameEdit.select(fullNameEdit.savedSelectionStart, fullNameEdit.savedSelectionEnd)
                                    })
                                }
                            }

                            onAboutToHide: {
                                fullNameEdit.contextMenuVisible = false
                                Qt.callLater(function() {
                                    fullNameEdit.rightClickPressed = false
                                    fullNameEdit.forceActiveFocus()
                                    fullNameEdit.savedSelectionStart = -1
                                    fullNameEdit.savedSelectionEnd = -1
                                    fullNameEdit.savedSelectedText = ""
                                })
                            }

                            Action {
                                text: qsTr("Undo")
                                enabled: fullNameEdit.canUndo && !fullNameEdit.readOnly
                                onTriggered: {
                                    fullNameEdit.undo()
                                    Qt.callLater(function() {
                                        fullNameEdit.forceActiveFocus()
                                    })
                                }
                            }

                            Action {
                                text: qsTr("Redo")
                                enabled: fullNameEdit.canRedo && !fullNameEdit.readOnly
                                onTriggered: {
                                    fullNameEdit.redo()
                                    Qt.callLater(function() {
                                        fullNameEdit.forceActiveFocus()
                                    })
                                }
                            }

                            MenuSeparator {}

                            Action {
                                text: qsTr("Cut")
                                enabled: fullNameEdit.savedSelectedText.length > 0 && !fullNameEdit.readOnly
                                onTriggered: {
                                    fullNameEdit.cut()
                                    Qt.callLater(function() {
                                        fullNameEdit.forceActiveFocus()
                                    })
                                }
                            }

                            Action {
                                text: qsTr("Copy")
                                enabled: fullNameEdit.savedSelectedText.length > 0
                                onTriggered: {
                                    fullNameEdit.copy()
                                    Qt.callLater(function() {
                                        fullNameEdit.forceActiveFocus()
                                    })
                                }
                            }

                            Action {
                                text: qsTr("Paste")
                                enabled: !fullNameEdit.readOnly
                                onTriggered: {
                                    fullNameEdit.paste()
                                    Qt.callLater(function() {
                                        fullNameEdit.forceActiveFocus()
                                    })
                                }
                            }

                            MenuSeparator {}

                            Action {
                                text: qsTr("Select All")
                                enabled: fullNameEdit.text.length > 0
                                onTriggered: {
                                    fullNameEdit.selectAll()
                                    Qt.callLater(function() {
                                        fullNameEdit.forceActiveFocus()
                                    })
                                }
                            }
                        }

                        // 右键菜单处理
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.RightButton
                            onPressed: function(mouse) {
                                if (mouse.button === Qt.RightButton && parent.text.length > 0) {
                                    parent.savedSelectionStart = parent.selectionStart
                                    parent.savedSelectionEnd = parent.selectionEnd
                                    parent.savedSelectedText = parent.selectedText
                                    parent.rightClickPressed = true
                                }
                            }
                            onClicked: function(mouse) {
                                if (mouse.button === Qt.RightButton && parent.text.length > 0) {
                                    contextMenu.popup()
                                    mouse.accepted = true
                                }
                            }
                        }

                        onReadOnlyChanged: {
                            if (!canEdit) {
                                readOnly = true
                                return
                            }
                            if (rightClickPressed) {
                                return
                            }
                            // Store the original text when editing starts
                            if (!readOnly) {
                                text = completeText
                                originalFullName = completeText
                                rightClickPressed = false
                            }
                        }
                        onTextEdited: {
                            rightClickPressed = false
                            if (showAlert)
                                showAlert = false
                            // validtor can not paste invalid text..
                            var regex = /^[^:]{0,32}$/
                            if (!regex.test(text)) {
                                var filteredText = text
                                filteredText = filteredText.replace(":", "")

                                if (filteredText.length > 32) {
                                    showAlert = true
                                    alertText = qsTr("The full name is too long")
                                    dccData.playSystemSound(14)
                                }

                                // 长度 32
                                filteredText = filteredText.slice(0, 32)
                                text = filteredText
                            }
                        }

                        onFinished: function () {
                            if (!canEdit)
                                return
                            if (rightClickPressed) {
                                fullNameEdit.readOnly = false
                                return
                            }
                            // If text hasn't changed, do nothing
                            if (text === originalFullName) {
                                var elidedText = fullNameEdit.metrics.elidedText(fullNameEdit.completeText, Text.ElideRight, 
                                fullNameEdit.width - fullNameEdit.rightPadding - 10)
                                fullNameEdit.text = elidedText
                                return;
                            }

                            // --- Original validation and saving logic ---
                            let alertMsg = dccData.checkFullname(text)
                            if (alertMsg.length > 0) {
                                showAlert = false
                                showAlert = true
                                alertText = alertMsg
                                readOnly = false
                                return
                            }

                            if (text.trim().length === 0) {
                                dccData.setFullname(settings.userId, "");
                                fullNameEdit.text = "";
                                return;
                            }

                            dccData.setFullname(settings.userId, text)
                        }
                        Connections {
                            target: dccData
                            function onFullnameChanged(userId, fullname) {
                                if (userId === settings.userId) {
                                    fullNameEdit.completeText = dccData.fullName(settings.userId)
                                    var elidedText = fullNameEdit.metrics.elidedText(fullNameEdit.completeText, Text.ElideRight,
                                    fullNameEdit.width - fullNameEdit.rightPadding - 10)
                                    fullNameEdit.text = elidedText
                                }
                            }
                        }
                    }
                }
            }
            DccObject {
                id: editFullname
                name: "editFullname"
                parentName: settings.accountPath + "/" + settings.papaName + "acountInfos/" + settings.papaName + "acountFullname"
                weight: 20
                pageType: DccObject.Item
                canSearch: false
                signal editRequested()
                page: ActionButton {
                    Accessible.id: "AccountSettings_FullNameEditButton"
                    focusPolicy: Qt.StrongFocus
                    icon.name: "dcc-edit"
                    icon.width: DS.Style.edit.actionIconSize
                    icon.height: DS.Style.edit.actionIconSize
                    implicitWidth: 30
                    implicitHeight: 30
                    hoverEnabled: true
                    background: Rectangle {
                        anchors.fill: parent
                        property Palette pressedColor: Palette {
                            normal: Qt.rgba(0, 0, 0, 0.2)
                            normalDark: Qt.rgba(1, 1, 1, 0.25)
                        }
                        property Palette hoveredColor: Palette {
                            normal: Qt.rgba(0, 0, 0, 0.1)
                            normalDark: Qt.rgba(1, 1, 1, 0.1)
                        }
                        radius: DS.Style.control.radius
                        color: parent.pressed ? ColorSelector.pressedColor : (parent.hovered ? ColorSelector.hoveredColor : "transparent")
                        border {
                            color: parent.palette.highlight
                            width: parent.visualFocus ? DS.Style.control.focusBorderWidth : 0
                        }
                    }
                    onClicked: {
                        if (visible && enabled && editFullname.visibleToApp && editFullname.enabledToApp)
                            editFullname.editRequested()
                    }
                }
            }
        }
        DccObject {
            accessibleId: "AccountsEditor_3"
            name: settings.papaName + "acountType"
            parentName: settings.papaName + "acountInfos"
            displayName: qsTr("Account type")
            canSearch: settings.canSearch
            weight: 30
            pageType: DccObject.Editor
            enabled: dccData.isDeleteAble(settings.userId)
            page: ComboBox {
                Accessible.id: "AccountSettings_ComboBox"
                flat: true
                model: dccData.userTypes()
                currentIndex: dccData.userType(settings.userId)
                onActivated: function (index) {
                    dccData.setUserType(settings.userId, index)
                }

                Connections {
                    target: dccData
                    function onUserTypeChanged(userId, type) {
                        if (userId === settings.userId) {
                            currentIndex = type
                        }
                    }
                }
            }
        }
    }

    // 登陆设置
    DccTitleObject {
        name: settings.papaName + "acountSettingsTitle"
        parentName: settings.papaName
        displayName: qsTr("Login settings")
        canSearch: settings.canSearch
        weight: 28
        visible: acountSettings.visible
    }
    DccObject {
        id: acountSettings
        name: settings.papaName + "acountSettings"
        parentName: settings.papaName
        description: qsTr("quick login, Auto login, login without password")
        canSearch: settings.canSearch
        weight: 30
        pageType: DccObject.Item
        page: DccGroupView {}
        // 域账户整组隐藏（对齐旧版 accountsdetailwidget 的 !isDomainUser 行为）
        visible: !settings.isDomainUser && (autoLongin.visible || noPassword.visible || quickLogin.visible)

        DccObject {
            accessibleId: "AccountsEditor_4"
            id: quickLogin
            name: settings.papaName + "quickLogin"
            parentName: settings.papaName + "acountSettings"
            displayName: qsTr("Quick login")
            canSearch: settings.canSearch
            weight: 20
            pageType: DccObject.Editor
            visible: dccData.isQuickLoginVisible && !DccApp.isTreeland()
            enabled: dccData.currentUserId() === settings.userId && dccData.loginSettingsEnabled
            page: Switch {
                Accessible.id: "AccountSettings_Switch"
                checked: settings.noQuickLoginChecked
                onCheckedChanged: {
                    if (settings.noQuickLoginChecked != checked)
                        settings.noQuickLoginChecked = checked

                    dccData.setQuickLogin(settings.userId, checked)
                }
            }
        }
        
        DccObject {
            accessibleId: "AccountsEditor_5"
            id: autoLongin
            name: settings.papaName + "autoLongin"
            parentName: settings.papaName + "acountSettings"
            displayName: qsTr("Auto login")
            canSearch: settings.canSearch
            weight: 10
            pageType: DccObject.Editor
            visible: dccData.isAutoLoginVisable()
            enabled: dccData.currentUserId() === settings.userId && dccData.loginSettingsEnabled
            page: Switch {
                Accessible.id: "AccountSettings_Switch_2"
                checked: settings.autoLoginChecked
                onCheckedChanged: {
                    if (settings.autoLoginChecked != checked)
                        settings.autoLoginChecked = checked

                    if (checked) {
                        var userName = dccData.getOtherUserAutoLogin()
                        if (userName.length > 0) {
                            awdLoader.active = true
                            awdLoader.item.userName = userName
                            return
                        }
                    }

                    dccData.setAutoLogin(settings.userId, checked)
                }

                Loader {
                    id: awdLoader
                    active: false
                    sourceComponent: AutoLoginWarningDialog {
                        onClosing: function (close) {
                            awdLoader.active = false
                            settings.autoLoginChecked = false
                        }
                    }
                    onLoaded: function () {
                        awdLoader.item.show()
                    }
                }
            }
        }

        DccObject {
            accessibleId: "AccountsEditor_6"
            id: noPassword
            name: settings.papaName + "noPassword"
            parentName: settings.papaName + "acountSettings"
            displayName: qsTr("Login without password")
            canSearch: settings.canSearch
            weight: 30
            pageType: DccObject.Editor
            visible: dccData.isNoPassWordLoginVisable()
            enabled: dccData.currentUserId() === settings.userId && dccData.loginSettingsEnabled
            page: Switch {
                Accessible.id: "AccountSettings_Switch_3"
                checked: settings.nopasswdLoginChecked
                onCheckedChanged: {
                    if (settings.nopasswdLoginChecked != checked)
                        settings.nopasswdLoginChecked = checked

                    dccData.setNopasswdLogin(settings.userId, checked)
                }
            }
        }
    }

    // 登陆方式
    LoginMethod {
        name: settings.papaName + "loginMethodTitle"
        parentName: settings.papaName
        userId: settings.userId
        canSearch: settings.canSearch
    }

    // 动态锁
    // DccObject {
    //     name: settings.papaName + "dynamicLockTitle"
    //     parentName: settings.papaName
    //     displayName: qsTr("Dynamic lock screen")
    //     weight: 48
    //     pageType: DccObject.Item
    //     page: Label {
    //         leftPadding: 5
    //         text: dccObj.displayName
    //         font {
    //             pointSize: 13
    //             bold: true
    //         }
    //     }
    //     onParentItemChanged: item => { if (item) item.topPadding = 10 }
    // }
    // DccObject {
    //     name: settings.papaName + "dynamicLockGroups"
    //     parentName: settings.papaName
    //     displayName: qsTr("Dynamic lock screen groups")
    //     weight: 50
    //     pageType: DccObject.Item
    //     page: DccGroupView {}

    //     DccObject {
    //         name: settings.papaName + "dynamicLockItem"
    //         parentName: settings.papaName + "dynamicLockGroups"
    //         displayName: qsTr("Lock screen when device is disconnected")
    //         description: qsTr("Lock screen when the bound Bluetooth device is disconnected")
    //         weight: 10
    //         pageType: DccObject.Editor
    //         page: Switch {}
    //     }
    // }
    DccObject {
        accessibleId: "AccountsItem"
        id: bottomButtons
        name: settings.papaName + "BottomButtons"
        parentName: settings.papaName
        canSearch: settings.canSearch
        weight: 0xFFFF
        pageType: DccObject.Item
        page: RowLayout {
            // Policy hiding must not move the delete button to the opposite side.
            Item { Layout.fillWidth: true; visible: !dccData.needShowGroups() }
            DccLoader {
                dccObj: deleteAccount
                dccObjItem: this
                visible: deleteAccount.visibleToApp
                active: visible
            }
            Item { Layout.fillWidth: true; visible: dccData.needShowGroups() }
            DccLoader {
                dccObj: groupSettingsEntry
                dccObjItem: this
                visible: groupSettingsEntry.visibleToApp
                active: visible
            }
        }
        DccObject {
            id: deleteAccount
            name: "deleteAccount"
            parentName: settings.accountPath + "/" + bottomButtons.name
            pageType: DccObject.Item
            canSearch: false
            page: Button {
                id: deleteBtn
                Accessible.id: "AccountSettings_Button_2"
                Layout.alignment: Qt.AlignRight
                text: qsTr("Delete current account")
                property bool deletable: dccData.isDeleteAble(settings.userId)
                enabled: deletable
                implicitWidth: implicitContentWidth + 20
                implicitHeight: 30
                contentItem: Text {
                    text: deleteBtn.text
                    color: deleteBtn.ColorSelector.controlState === DTK.InactiveState ? "#66FF5736" : "#FF5736"
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                }
                Loader {
                    id: cfdLoader
                    active: false
                    sourceComponent: ComfirmDeleteDialog {
                        onClosing: function (close) {
                            cfdLoader.active = false
                        }
                        onRequestDelete: function (deleteHome) {
                            if (deleteAccount.visibleToApp && deleteAccount.enabledToApp
                                    && deleteBtn.visible && deleteBtn.enabled && dccData.isDeleteAble(settings.userId))
                                dccData.removeUser(settings.userId, deleteHome)
                        }
                    }
                    onLoaded: function () {
                        cfdLoader.item.show()
                    }
                }
                onClicked: {
                    if (visible && enabled && deleteAccount.visibleToApp && deleteAccount.enabledToApp)
                        cfdLoader.active = true
                }
                Connections {
                    target: dccData
                    function onOnlineUserListChanged() {
                        deleteBtn.deletable = dccData.isDeleteAble(settings.userId)
                    }
                }
            }
        }
        DccObject {
            id: groupSettingsEntry
            name: "groupSettingsEntry"
            parentName: settings.accountPath + "/" + bottomButtons.name
            pageType: DccObject.Item
            canSearch: false
            // The existing subpath controls the group page and its separate entry.
            visible: dccData.needShowGroups() && groupSettings.visibleToApp
            enabled: groupSettings.enabledToApp
            page: Button {
                id: groupSettingsBtn
                Accessible.id: "AccountSettings_Button_3"
                Layout.alignment: Qt.AlignRight
                text: qsTr("Group setting")
                implicitWidth: implicitContentWidth + 20
                implicitHeight: 30
                onClicked: {
                    if (visible && enabled && groupSettings.visibleToApp && groupSettings.enabledToApp)
                        DccApp.showPage(groupSettings)
                }
            }
        }
        DccObject {
            id: groupSettings
            property bool isEditing
            name: settings.papaName + "GroupSettings"
            parentName: bottomButtons.name
            displayName: qsTr("Account groups")
            canSearch: settings.canSearch
            weight: 10
            pageType: DccObject.Menu
            page: ListView {
                id: groupview
                Accessible.id: "AccountSettings_ListView"
                property int lrMargin: DccUtils.getMargin(width)
                property int conY: 0
                property bool resetActive: false
                property int focusIndex: 1
                spacing: 0
                currentIndex: -1
                keyNavigationEnabled: true
                clip: false

                cacheBuffer: height * 6
                displayMarginBeginning: height * 2
                displayMarginEnd: height * 2

                function qmlListModelUpdate() {
                    if (model && model.isCreatingGroup) {
                        model.setCreatingGroup(false)
                        Qt.callLater(function () {
                            groupview.positionViewAtEnd()
                        })
                    } else {
                        groupview.contentY = conY
                    }
                }

                Connections {
                    target: groupview.model
                    function onGroupsUpdated() {
                        qmlListModelUpdate()
                    }
                }

                Connections {
                    target: groupview.model
                    function onModelAboutToBeReset() {
                        conY = groupview.contentY
                        resetActive = true
                    }
                    function onModelReset() {
                        Qt.callLater(function() {
                            groupview.contentY = conY
                            resetActive = false
                        })
                    }
                }

                onContentYChanged: {
                    if (!resetActive && contentY != -50) {
                        conY = contentY
                    }
                }

                ScrollBar.vertical: ScrollBar {
                    Accessible.id: "AccountSettings_ScrollBar"
                }

                model: settings.userId.length > 0 ? dccData.groupsModel(settings.userId)  : null

                delegate: DelegateChooser {
                    role: "type"

                    DelegateChoice {
                        roleValue: "header"
                        delegate: FocusScope {
                            implicitHeight: 50
                            anchors {
                                left: parent ? parent.left : undefined
                                right: parent ? parent.right : undefined
                                leftMargin: groupview.lrMargin
                                rightMargin: groupview.lrMargin
                            }
                            RowLayout {
                                anchors.fill: parent
                                DccLabel {
                                    Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                                    Layout.leftMargin: 10
                                    font.pixelSize: DTK.fontManager.t5.pixelSize
                                    font.weight: 700
                                    text: groupSettings.displayName
                                }

                                Button {
                                    id: headerEditButton
                                    Accessible.id: "AccountSettings_Button_4_" + index
                                    checkable: true
                                    checked: groupSettings.isEditing
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    Layout.rightMargin: 10
                                    text: groupSettings.isEditing ? qsTr("done") : qsTr("edit")
                                    font: DTK.fontManager.t8
                                    focusPolicy: Qt.TabFocus
                                    activeFocusOnTab: true
                                    background: Rectangle {
                                        radius: 8
                                        color: "transparent"
                                        border.color: parent.palette.highlight
                                        border.width: headerEditButton.activeFocus ? 2 : 0
                                    }
                                    textColor: Palette {
                                        normal {
                                            common: DTK.makeColor(Color.Highlight)
                                            crystal: DTK.makeColor(Color.Highlight)
                                        }
                                    }
                                    onCheckedChanged: {
                                        groupSettings.isEditing = headerEditButton.checked
                                    }
                                    onActiveFocusChanged: {
                                        if (activeFocus) {
                                            groupview.currentIndex = 0
                                            groupview.positionViewAtBeginning()
                                        }
                                    }
                                }
                            }
                        }
                    }

                    DelegateChoice {
                        roleValue: "footer"
                        delegate: FocusScope {
                            implicitHeight: 50
                            anchors {
                                left: parent ? parent.left : undefined
                                right: parent ? parent.right : undefined
                                leftMargin: groupview.lrMargin
                                rightMargin: groupview.lrMargin
                            }
                            RowLayout {
                                anchors.fill: parent
                                Button {
                                    id: addGroupButton
                                    Accessible.id: "AccountSettings_Button_5_" + index
                                    Layout.alignment: Qt.AlignRight
                                    text: qsTr("Add group")
                                    implicitWidth: implicitContentWidth + 20
                                    implicitHeight: 30
                                    focusPolicy: Qt.StrongFocus
                                    activeFocusOnTab: true
                                    onActiveFocusChanged: {
                                        if (activeFocus) {
                                            groupview.currentIndex = groupview.count - 1
                                            groupview.positionViewAtEnd()
                                        }
                                    }
                                    onClicked: {
                                        dccData.requestCreateGroup(settings.userId)
                                        groupview.positionViewAtEnd()
                                    }
                                }
                            }
                        }
                    }

                    DelegateChoice {
                        roleValue: "group"
                        delegate: ItemDelegate {
                            id: itemDelegate
                            Accessible.id: "AccountSettings_ItemDelegate_" + index
                            implicitHeight: 36
                            padding: 0
                            checkable: false
                            clip: false
                            z: editLabel.showAlert ? 100 : 1

                            focusPolicy: Qt.StrongFocus
                            activeFocusOnTab: index === focusIndex

                            onActiveFocusChanged: {
                                if (activeFocus) {
                                    groupview.currentIndex = index
                                    groupview.focusIndex = index
                                    groupview.positionViewAtIndex(index, ListView.Visible)
                                }
                            }

                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_Up && index === 1) {
                                    event.accepted = true
                                    return
                                }
                                if (event.key === Qt.Key_Down && index === groupview.count - 2) {
                                    event.accepted = true
                                    return
                                }
                                if (!model.groupEnabled) {
                                    return
                                }
                                if (!editLabel.readOnly) {
                                    return
                                }
                                if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                    if (!groupSettings.isEditing && model.groupEnabled) {
                                        dccData.setGroup(settings.userId, editLabel.groupName, !editButton.checked)
                                        groupview.currentIndex = -1
                                        groupview.focus = false
                                    }
                                    event.accepted = true
                                }
                            }

                            property var editTextWidth: itemDelegate.width - editButton.width - rightPadding - 80
                            background: DccItemBackground {
                                backgroundType: DccObject.Normal
                                separatorVisible: true
                                externalFocus: itemDelegate.activeFocus
                            }
                            anchors {
                                left: parent ? parent.left : undefined
                                right: parent ? parent.right : undefined
                                leftMargin: groupview.lrMargin
                                rightMargin: groupview.lrMargin
                            }

                            onWidthChanged: {
                                if (editLabel.readOnly) {
                                    var elidedText = editLabel.metrics.elidedText(editLabel.completeText, Text.ElideRight, editTextWidth)
                                    editLabel.text = elidedText
                                    return
                                }
                            }

                            contentItem: RowLayout {
                                spacing: 0
                                Item {
                                    id: editContainer
                                    Layout.fillWidth: !editLabel.readOnly
                                    Layout.alignment: Qt.AlignVCenter
                                    Layout.leftMargin: 14
                                    Layout.rightMargin: 2
                                    implicitHeight: 36
                                    implicitWidth: !editLabel.readOnly 
                                                ? groupview.width
                                                : Math.min(editLabel.metrics.advanceWidth(editLabel.text) + editButton.width + 20,
                                                        groupview.width - editButton.width - 30)

                                    EditActionLabel {
                                        accessibleId: "AccountSettings_EditLabel_" + index
                                        id: editLabel
                                        property bool editAble: model.groupEditAble
                                        property string lastValidText: ""
                                        property bool isRestoring: false
                                        property string originalGroupName: ""
                                        // Normalized group name: undefined → "" for safe access everywhere.
                                        // Guards still check `model.display == null` to distinguish model
                                        // transition (undefined) from a genuinely new empty group ("").
                                        property string groupName: model.display || ""
                                        anchors.fill: parent
                                        text: groupName
                                        completeText: groupName
                                        rightPadding: editButton.width + 10
                                        placeholderText: qsTr("Group name")
                                        background: Item{}
                                        horizontalAlignment: TextInput.AlignLeft
                                        verticalAlignment: TextInput.AlignVCenter
                                        editBtn.visible: readOnly && editAble
                                                        && !groupSettings.isEditing
                                        editBtn.activeFocusOnTab: false
                                        activeFocusOnTab: false
                                        readOnly: groupName.length > 0
                                        ToolTip {
                                            visible: parent.hovered && parent.readOnly && parent.completeText != "" && (parent.metrics.advanceWidth(parent.completeText) > (parent.width - parent.rightPadding - 10))
                                            text: parent.completeText
                                        }

                                        // Monitor model.display changes to update elided text
                                        onCompleteTextChanged: {
                                            if (readOnly && completeText.length > 0) {
                                                var elidedText = metrics.elidedText(completeText, Text.ElideRight, editTextWidth)
                                                text = elidedText
                                            }
                                        }

                                    onReadOnlyChanged: {
                                        if (model.display == null) {
                                            return
                                        }
                                        if (!readOnly) {
                                            text = completeText
                                            lastValidText = groupName
                                            originalGroupName = groupName
                                        }
                                    }

                                    Connections {
                                        target: dccData
                                        function onGroupsUpdateFailed(groupName) {
                                            if (groupName === editLabel.originalGroupName) {
                                                editLabel.completeText = editLabel.originalGroupName
                                                var elidedText = editLabel.metrics.elidedText(editLabel.originalGroupName, Text.ElideRight, editTextWidth)
                                                editLabel.text = elidedText
                                            }
                                        }
                                    }

                                    onTextChanged: {
                                        if (readOnly) {
                                            return
                                        }
                                        if (model.display == null) {
                                            return
                                        }
                                        if (isRestoring) {
                                            isRestoring = false
                                            return
                                        }

                                        if (showAlert)
                                            showAlert = false

                                        if (text.length < 1 && lastValidText.length > 0 && !readOnly) {
                                            Qt.callLater(function() {
                                                editLabel.forceActiveFocus()
                                            })
                                        }

                                        var isNewGroup = (groupName.length === 0)

                                        if (text.length > 32) {
                                            showAlert = true
                                            alertText = qsTr("Group names should be no more than 32 characters")
                                            dccData.playSystemSound(14)
                                            isRestoring = true
                                            text = lastValidText
                                            return
                                        }

                                        var numbersOnlyRegex = /^[0-9]+$/
                                        if (text.length > 0 && numbersOnlyRegex.test(text)) {
                                            showAlert = true
                                            alertText = qsTr("Group names cannot only have numbers")
                                            dccData.playSystemSound(14)
                                            isRestoring = true
                                            text = lastValidText
                                            return
                                        }

                                        var validFormatRegex = /^[a-zA-Z][a-zA-Z0-9-_]*$/
                                        if (text.length > 0 && !validFormatRegex.test(text) && groupName != "_ssh") {
                                            showAlert = true
                                            alertText = qsTr("Use letters,numbers,underscores and dashes only, and must start with a letter")
                                            dccData.playSystemSound(14)
                                            isRestoring = true
                                            text = lastValidText
                                            return
                                        }

                                        lastValidText = text
                                    }

                                    onFinished: function () {
                                        if (model.display == null) {
                                            return
                                        }
                                        var wasNewGroup = (groupName.length < 1)
                                        if (text.length < 1) {
                                            if (groupName.length < 1) {
                                                dccData.requestClearEmptyGroup(settings.userId)
                                            } else {
                                                var elidedText = metrics.elidedText(groupName, Text.ElideRight, editTextWidth)
                                                text = elidedText
                                                readOnly = true
                                            }
                                            return
                                        }

                                        if (dccData.groupExists(text) && text !== groupName) {
                                            showAlert = true
                                            alertText = qsTr("The group name has been used")
                                            return
                                        }

                                        if (text === groupName) {
                                            completeText = text
                                            var elidedText = metrics.elidedText(completeText, Text.ElideRight, editTextWidth)
                                            text = elidedText
                                            readOnly = true
                                            return
                                        }

                                        if (groupName.length < 1)
                                            dccData.createGroup(text)
                                        else
                                            dccData.modifyGroup(groupName, text)

                                        completeText = text
                                        var elidedText = metrics.elidedText(completeText, Text.ElideRight, editTextWidth)
                                        text = elidedText
                                        readOnly = true

                                        // 当通过回车结束新建分组的编辑时，清空 ListView 的焦点与选中
                                        if (wasNewGroup) {
                                            groupview.currentIndex = -1
                                            groupview.focus = false
                                        }
                                    }
                                    onFocusChanged: {
                                        if (focus || text.length > 0 || editLabel.readOnly)
                                            return
                                        if (model.display == null) {
                                            return
                                        }

                                        if (groupName.length < 1) {
                                            dccData.requestClearEmptyGroup(settings.userId)
                                            return
                                        }

                                        text = groupName
                                    }
                                    Component.onCompleted: {
                                        completeText = groupName
                                        lastValidText = groupName
                                        originalGroupName = groupName  // Initialize original name

                                        if (editLabel.readOnly) {
                                            var elidedText = metrics.elidedText(completeText, Text.ElideRight, editTextWidth)
                                            text = elidedText
                                            return
                                        }

                                        Qt.callLater(function () {
                                            editLabel.focus = true
                                        })
                                    }
                                }
                                }

                                Item {
                                    Accessible.id: "AccountSettings_Item"
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignVCenter
                                    implicitHeight: 36

                                    MouseArea {
                                        anchors.fill: parent
                                        visible: !groupSettings.isEditing
                                        enabled: model.groupEnabled
                                        acceptedButtons: Qt.AllButtons
                                        onClicked: {
                                            dccData.setGroup(settings.userId, editLabel.groupName, !editButton.checked)
                                        }
                                    }
                                }

                                ActionButton {
                                    Accessible.id: "AccountSettings_ActionButton"
                                    id: editButton
                                    focusPolicy: Qt.NoFocus
                                    icon.width: 16
                                    icon.height: 16
                                    visible: groupSettings.isEditing ? editLabel.editAble : editLabel.readOnly
                                    enabled: model.groupEnabled
                                    icon.name: {
                                        if (groupSettings.isEditing) {
                                            return "list_delete"
                                        }

                                        return editButton.checked ? "item_checked" : "radio_unchecked"
                                    }

                                    background: null
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    // list_delete.dci icon has padding 10 (1.10p)
                                    Layout.rightMargin: groupSettings.isEditing ? 0 : 10
                                    // only checked from groupsChanged
                                    checkable: false
                                    checked: dccData.groupContains(settings.userId, editLabel.groupName)
                                    onClicked: {
                                        if (groupSettings.isEditing) {
                                            // delete group
                                            dccData.deleteGroup(editLabel.groupName)
                                            groupSettings.isEditing = false
                                            return
                                        }

                                        dccData.setGroup(settings.userId, editLabel.groupName, !editButton.checked)
                                    }
                                }
                            }

                            Item {
                                anchors.fill: parent
                                visible: !model.groupEnabled
                                z: 10000
                                focus: true
                                Keys.onPressed: function(event) {
                                    event.accepted = true
                                }
                                Keys.onReleased: function(event) { event.accepted = true }
                                Keys.onShortcutOverride: function(event) { event.accepted = true }

                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.AllButtons
                                    hoverEnabled: true
                                    preventStealing: true
                                    onPressed: function(mouse) { mouse.accepted = true }
                                    onReleased: function(mouse) { mouse.accepted = true }
                                    onClicked: function(mouse) { mouse.accepted = true }
                                    onWheel: function(wheel) { wheel.accepted = true }
                                }
                            }

                            corners: getCornersForBackground(index - 1, groupview.count - 2)
                        }
                    }
                }
            }
        }
    }
}
