// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import org.deepin.dcc 1.0
import org.deepin.dtk 1.0 as D
import org.deepin.dtk.style 1.0 as DS

DccObject {
    AccountSettings {
        id: currentAccount
        name: "currentAccount"
        papaName: "accounts"
        accountPath: "root/accounts"
        userId: dccData.currentUserId()
    }

    // 其他账户
    DccTitleObject {
        id: otherAcountsTitle
        name: "otherAcountsTitle"
        parentName: "accounts"
        displayName: qsTr("Other accounts")
        canSearch: currentAccount.canSearch
        weight: 58
    }

    DccObject {
        name: "otherAcounts"
        parentName: "accounts"
        weight: 60
        pageType: DccObject.Item
        page: DccGroupView {}

        DccObject {
            accessibleId: "AccountsOtherAccountsItemView"
           name: "otherAccountsItemView"
           parentName: "otherAcounts"
           weight: 10
           pageType: DccObject.Item
           page: ListView {
               id: accountView
               Accessible.id: "AccountsMain_ListView"
               implicitHeight: contentHeight
               implicitWidth: 400
               clip: true
               boundsBehavior: Flickable.StopAtBounds
               snapMode: ListView.SnapOneItem
               activeFocusOnTab: true
               keyNavigationEnabled: true
               model: dccData.accountsModel()
               
               onActiveFocusChanged: {
                   if (activeFocus && count > 0) {
                       currentIndex = 0
                   }
               }
               
               onCurrentIndexChanged: {
                   if (activeFocus && currentItem) {
                       currentItem.forceActiveFocus()
                   }
               }
               delegate: D.ItemDelegate {
                   id: menuItemDelegate
                   Accessible.id: "AccountsMain_ItemDelegate_" + index
                   implicitWidth: accountView.width
                   implicitHeight: Math.max(50, contentItem.implicitHeight + topPadding + bottomPadding)
                   property alias separatorVisible: background.separatorVisible
                   property real iconRadius: 8
                   property real iconSize: 32

                   corners: getCornersForBackground(index, accountView.count)
                   backgroundVisible: false
                   checkable: false
                   focusPolicy: Qt.TabFocus
                   activeFocusOnTab: true
                   topPadding: topInset
                   bottomPadding: bottomInset
                   leftPadding: 10
                   rightPadding: 8
                   hoverEnabled: true
                   icon {
                       name: model.avatar
                       width: menuItemDelegate.iconSize
                       height: menuItemDelegate.iconSize
                   }
                   contentItem: RowLayout {
                       Item {
                           implicitWidth: icon.width + 10
                           implicitHeight: icon.height + 10
                           
                           D.IconLabel {
                               id: iconLabel
                               anchors.centerIn: parent
                               spacing: menuItemDelegate.spacing
                               mirrored: menuItemDelegate.mirrored
                               display: menuItemDelegate.display
                               alignment: Qt.AlignLeft | Qt.AlignVCenter
                               icon: D.DTK.makeIcon(menuItemDelegate.icon, menuItemDelegate.D.DciIcon)
                               visible: false
                           }

                           Rectangle {
                               id: mask
                               width: menuItemDelegate.iconSize
                               height: menuItemDelegate.iconSize
                               radius: menuItemDelegate.iconRadius
                               visible: false
                               anchors.centerIn: parent
                           }

                           OpacityMask {
                               anchors.centerIn: parent
                               width: menuItemDelegate.iconSize
                               height: menuItemDelegate.iconSize
                               source: iconLabel
                               maskSource: mask
                           }

                           Rectangle {
                               id: onlineIndicator
                               visible: model.online
                               width: 10
                               height: 10
                               radius: 6
                               z: 10
                               color: "#67EF4A"
                               border.color: "white"
                               anchors {
                                   right: parent.right
                                   bottom: parent.bottom
                                   rightMargin: 3
                                   bottomMargin: 3
                               }
                           }
                       }

                       Loader {
                           Layout.fillWidth: true
                           Layout.alignment: Qt.AlignRight
                           sourceComponent: RowLayout {
                               Layout.fillWidth: true
                               Layout.fillHeight: true
                               ColumnLayout {
                                   Layout.leftMargin: 8
                                   Layout.fillWidth: true
                                   Layout.alignment: Qt.AlignVCenter
                                   spacing: 0
                                   RowLayout {
                                       id: nameRow
                                       Layout.fillWidth: true
                                       spacing: 4

                                       DccLabel {
                                           Layout.maximumWidth: Math.max(0, nameRow.width
                                                                         - (remoteIcon.visible ? remoteIcon.implicitWidth + nameRow.spacing : 0))
                                           text: model.display
                                           elide: Text.ElideRight
                                       }

                                       D.DciIcon {
                                           id: remoteIcon
                                           visible: dccData.remoteUserIds.includes(model.userId)
                                           name: "dcc_remote_login"
                                           sourceSize: Qt.size(16, 16)
                                           fallbackToQIcon: true
                                           theme: menuItemDelegate.D.ColorSelector.controlTheme
                                       }

                                       Item {
                                           Layout.fillWidth: true
                                       }
                                   }
                                   DccLabel {
                                       Layout.fillWidth: true
                                       visible: text !== ""
                                       font: D.DTK.fontManager.t8
                                       text: model.userType
                                       opacity: 0.5
                                   }
                               }
                               // rightItem
                               Control {
                                   id: control
                                   Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                   Layout.topMargin: 5
                                   Layout.bottomMargin: 5
                                   contentItem: D.DciIcon {
                                        palette: D.DTK.makeIconPalette(control.palette)
                                        mode: control.D.ColorSelector.controlState
                                        theme: control.D.ColorSelector.controlTheme
                                        name: "arrow_ordinary_right"
                                    }
                               }
                           }
                       }
                   }

                   background: DccItemBackground {
                       id: background
                       separatorVisible: true
                       backgroundType: DccObject.ClickStyle
                   }
                   onClicked: {
                       otherSettings.displayName = model.display
                       otherSettings.userId = model.userId
                       DccApp.showPage(otherSettings)
                   }
               }
               onCountChanged: {
                   otherAcountsTitle.visible = count > 0;
               }
           }
        }

        DccObject {
            accessibleId: "AccountsOtherSettingsHolder"
            name: "otherSettingsHolder"
            parentName: "accounts"
            pageType: DccObject.Item
            page: Item { }

            AccountSettings {
                id: otherSettings
                name: "otherAccountSettings"
                parentName: "otherSettingsHolder"
                papaName: name
                accountPath: "root/accounts/otherSettingsHolder/otherAccountSettings"
                canSearch: false
            }
        }
    }
}
