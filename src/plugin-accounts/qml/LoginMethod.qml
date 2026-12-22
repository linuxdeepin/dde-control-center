// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Window 2.15
import QtQuick.Controls 2.3
import QtQuick.Layouts 1.15

import org.deepin.dcc 1.0
import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS

DccTitleObject {
    id: loginMethodTitle
    property string userId
    property bool sqAuthPending: false
    property bool isDomainUser: false
    name: "loginMethodTitle"
    // parentName: ""
    displayName: qsTr("Login method")
    weight: 38

    function refreshDomainUserState() {
        isDomainUser = userId ? dccData.isDomainUser(userId) : false
    }

    Component.onCompleted: refreshDomainUserState()
    onUserIdChanged: refreshDomainUserState()

    DccObject {
        name: loginMethodTitle.parentName + "loginMethod"
        parentName: loginMethodTitle.parentName
        description: qsTr("Password, wechat, biometric authentication, security key")
        canSearch: loginMethodTitle.canSearch
        weight: 40
        pageType: DccObject.Item
        page: DccGroupView {}

        // DccObject {
        //     name: loginMethodTitle.parentName + "WeChatScanQR"
        //     parentName: loginMethodTitle.parentName + "loginMethod"
        //     displayName: qsTr("WeChat scan QR code")
        //     weight: 12
        //     pageType: DccObject.Editor
        //     page: Switch {
        //     }
        // }

        DccObject {
            name: loginMethodTitle.parentName + "loginMethodItem" + "password"
            parentName: loginMethodTitle.parentName + "loginMethod"
            displayName: qsTr("Password")
            canSearch: loginMethodTitle.canSearch
            weight: 20
            DccObject {
                accessibleId: "AccountsItem_2"
                name: loginMethodTitle.parentName + "PasswordLoginTitle"
                parentName: loginMethodTitle.parentName + "loginMethodItem" + "password"
                displayName: qsTr("Password")
                canSearch: loginMethodTitle.canSearch
                weight: 12
                pageType: DccObject.Item
                page: RowLayout {
                    D.Label {
                        Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                        Layout.leftMargin: 10
                        font.bold: true
                        font.pointSize: 14
                        text: dccObj.displayName
                    }
                }
                onParentItemChanged: item => { if (item) item.topPadding = 10 }
            }

            DccObject {
                id: passwordGroupView
                name: loginMethodTitle.parentName + "PasswordGroupView"
                parentName: loginMethodTitle.parentName + "loginMethodItem" + "password"
                description: qsTr("Password, wechat, biometric authentication, security key")
                canSearch: loginMethodTitle.canSearch
                weight: 20
                pageType: DccObject.Item
                page: DccGroupView {}

                DccObject {
                    id: passwordModify
                    accessibleId: "AccountsArrowOrdinaryRight"
                    name: loginMethodTitle.parentName + "PasswordModify"
                    parentName: passwordGroupView.name
                    displayName: dccData.currentUserId() === loginMethodTitle.userId ? qsTr("Modify password") : qsTr("Reset password")
                    canSearch: loginMethodTitle.canSearch
                    backgroundType: DccObject.ClickStyle
                    weight: 12
                    // 域账号在未开启"允许修改本地密码"配置时不显示入口
                    visible: !(loginMethodTitle.isDomainUser && !dccData.domainUserModifyPasswordEnable)
                    // 域账号仅支持当前登录账户修改密码
                    enabled: (dccData.currentUserId() === loginMethodTitle.userId || (dccData.curUserIsSysAdmin() && !dccData.isOnline(loginMethodTitle.userId)))
                             && (!loginMethodTitle.isDomainUser
                                 || (dccData.domainUserModifyPasswordEnable && dccData.currentUserId() === loginMethodTitle.userId))
                    pageType: DccObject.Editor
                    page: D.IconLabel {
                        icon {
                            name: "arrow_ordinary_right"
                            palette: D.DTK.makeIconPalette(palette)
                        }
                        opacity: enabled ? 1 : 0.4
                    }
                    onActive: {
                        if (passwordModify.visibleToApp && passwordModify.enabledToApp)
                            pmdLoader.active = true
                    }

                    Loader {
                        id: pmdLoader
                        active: false
                        sourceComponent: PasswordModifyDialog {
                            userId: loginMethodTitle.userId
                            modificationAllowed: passwordModify.visibleToApp && passwordModify.enabledToApp
                                                 && passwordModify.parentItem && passwordModify.parentItem.visible
                                                 && passwordModify.parentItem.enabled
                            onClosing: function (close) {
                                pmdLoader.active = false
                            }
                        }
                        onLoaded: function () {
                            pmdLoader.item.show()
                        }
                    }
                }
                DccObject {
                    id: passwordValidity
                    accessibleId: "AccountsEditor_7"
                    name: loginMethodTitle.parentName + "PasswordValidityDays" + "biometric"
                    parentName: passwordGroupView.name
                    displayName: qsTr("Validity days")
                    canSearch: loginMethodTitle.canSearch
                    weight: 12
                    pageType: DccObject.Editor
                    page: D.SpinBox {
                        id: sbAge
                        readonly property bool canModify: passwordValidity.visibleToApp
                                                         && passwordValidity.enabledToApp
                                                         && visible && enabled
                        Accessible.id: "LoginMethod_SpinBox"
                        from: 1
                        to: 99999
                        value: dccData.passwordAge(loginMethodTitle.userId)
                        editable: true
                        validator: RegularExpressionValidator {
                            regularExpression: /[\d]{1,5}/
                        }
                        textFromValue: function(value) {
                            return value > 99998 ? qsTr("Always") : value
                        }
                        valueFromText: function(text, locale) {
                            if (text === qsTr("Always"))
                                return 99999

                            return text
                        }
                        onValueChanged: function() {
                            timer.userId = loginMethodTitle.userId
                            timer.restart()
                            if (!ti.activeFocus)
                                ti.text = sbAge.textFromValue(sbAge.value, sbAge.locale)
                        }

                        onFocusChanged: {
                            if (!focus && canModify) {
                                sbAge.value = sbAge.valueFromText(ti.text, sbAge.locale)
                                dccData.setPasswordAge(loginMethodTitle.userId, value)
                            }
                        }

                        onCanModifyChanged: {
                            if (!canModify)
                                timer.stop()
                        }

                        contentItem: TextInput {
                            id: ti
                            Accessible.id: "LoginMethod_TextInput"
                            text: sbAge.textFromValue(sbAge.value, sbAge.locale)
                            color: sbAge.palette.text
                            readOnly: !sbAge.editable
                            validator: sbAge.validator
                            inputMethodHints: sbAge.inputMethodHints
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 10
                            maximumLength: 6
                            selectByMouse: true
                            renderType: Text.NativeRendering
                            onEditingFinished: sbAge.value = sbAge.valueFromText(text, sbAge.locale)
                            onTextChanged: {
                                if (text.length > 0 && text.charAt(0) === "0") {
                                    var trimmed = text.replace(/^0+/, "")
                                    text = trimmed
                                }
                            }
                            onActiveFocusChanged: {
                                if (activeFocus) {
                                    text = String(sbAge.value)
                                } else {
                                    text = sbAge.textFromValue(sbAge.value, sbAge.locale)
                                }
                            }
                        }

                        Timer {
                            id: timer
                            property string userId
                            interval: 1000
                            onTriggered: {
                                if (sbAge.canModify && userId === loginMethodTitle.userId)
                                    dccData.setPasswordAge(userId, sbAge.value)
                            }
                        }
                        Connections {
                            target: dccData
                            function onPasswordAgeChanged(userId, age) {
                                if (userId === loginMethodTitle.userId) {
                                    sbAge.value = dccData.passwordAge(loginMethodTitle.userId)
                                }
                            }
                        }
                        Connections {
                            target: loginMethodTitle
                            function onUserIdChanged() {
                                timer.stop()
                            }
                        }
                    }
                }
            }

            DccObject {
                id: securityQuestionGroupView
                name: loginMethodTitle.parentName + "SecurityQuestionGroupView"
                parentName: loginMethodTitle.parentName + "loginMethodItem" + "password"
                canSearch: loginMethodTitle.canSearch
                weight: 30
                pageType: DccObject.Item
                page: DccGroupView {}

                DccObject {
                    id: securityQuestionsEntry
                    name: loginMethodTitle.parentName + "SecurityQuestions"
                    parentName: securityQuestionGroupView.name
                    displayName: qsTr("Password Reset Settings")
                    description: qsTr("For logging in when you forget your password")
                    canSearch: loginMethodTitle.canSearch
                    weight: 10
                    // Hidden when the DConfig disables the feature, for domain
                    // users, or when the daemon does not support it.
                    visible: dccData.securityQuestionsStatus !== "Hidden"
                             && !loginMethodTitle.isDomainUser
                             && dccData.hasSecretKeyInterface
                    // Greyed out when disabled; only the current user can edit.
                    enabled: dccData.securityQuestionsStatus !== "Disabled"
                             && dccData.currentUserId() === loginMethodTitle.userId
                    pageType: DccObject.Editor
                    page: D.Button {
                        text: qsTr("Settings")
                        Accessible.id: "LoginMethod_SecurityQuestionsSettingsButton"
                        onClicked: {
                            if (!securityQuestionsEntry.visibleToApp
                                    || !securityQuestionsEntry.enabledToApp)
                                return
                            if (loginMethodTitle.sqAuthPending)
                                return
                            loginMethodTitle.sqAuthPending = true
                            if (!dccData.requestSecurityQuestionsAuth())
                                loginMethodTitle.sqAuthPending = false
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: dccData
        function onGroupsChanged(changedUserId) {
            if (changedUserId === loginMethodTitle.userId)
                loginMethodTitle.refreshDomainUserState()
        }
        function onSecurityQuestionsAuthFinished(success, error) {
            if (!loginMethodTitle.sqAuthPending)
                return
            loginMethodTitle.sqAuthPending = false
            if (success) {
                sqDialogLoader.active = true
            } else {
                console.warn("Security questions auth failed:", error)
            }
        }
    }

    Loader {
        id: sqDialogLoader
        active: false
        sourceComponent: SecurityQuestionsDialog {
            userId: loginMethodTitle.userId
            onClosing: function (close) {
                dccData.cancelSecurityQuestions()
                sqDialogLoader.active = false
            }
        }
        onLoaded: function () {
            dccData.asyncSecurityQuestionsCheck(loginMethodTitle.userId)
            sqDialogLoader.item.show()
        }
    }
}
