import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtCore
import com.iskrembilen 1.0
import "../components"

LazyLoadDialog {
    sourceComponent: Dialog {
        id: settingsDialog
        x: Math.round((window.width - width) / 2)
        y: Math.round(window.height / 10)
        width: Math.round(Math.min(Math.max(window.width,footerLayout.width), window.height) / 3 * 2)
        height: Math.min(720, Math.round(window.height * 0.8))
        modal: true
        focus: true
        title: qsTr("Settings")

        property bool restart: styleBox.currentIndex !== styleBox.styleIndex ||
                               setsBox.currentIndex !== setsBox.setIndex ||
                               unloadCb.initialState != unloadCb.checked ||
                               loadLastCb.initialState != loadLastCb.checked ||
                               imagesCacheCb.initialState != imagesCacheCb.checked ||
                               themeCB.currentIndex !== themeCB.themeIndex

        property var spellingSelection: []
        onAboutToShow: {
            spellingSelection = Array.from(spellChecker.selectedLanguages)
            spellChecker.refresh()
            notificationsCheck.checked = settings.desktopNotificationsEnabled
            notificationDelay.value = settings.notificationDelaySeconds
            inactivityDays.value = settings.sidebarInactivityDays
            profileHoverDelay.value = settings.profileHoverDelaySeconds
        }

        footer: RowLayout {
            id: footerLayout

            DialogButtonBox {
                Button {
                    text: qsTr("Clear settings and restart")
                    DialogButtonBox.buttonRole: DialogButtonBox.ResetRole
                }
                Button {
                    text: qsTr("Cancel")
                    DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
                }
                Button {
                    text: qsTr("Ok")
                    DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                }

                onReset: {
                    slackClient.clearSettingsAndRestartApp(true);
                }

                onAccepted: {
                    if (spellChecker.available && !spellChecker.refreshing)
                        spellChecker.selectedLanguages = settingsDialog.spellingSelection
                    settings.style = styleBox.displayText
                    settings.youtubePlaybackMode = youtubePlaybackBox.currentIndex
                    settings.desktopNotificationsEnabled = notificationsCheck.checked
                    settings.notificationDelaySeconds = notificationDelay.value
                    settings.sidebarInactivityDays = inactivityDays.value
                    settings.profileHoverDelaySeconds = profileHoverDelay.value
                    settings.sync()
                    slackOAuth.clientId = oauthClientIdField.text
                    slackOAuth.clientSecret = oauthClientSecretField.text
                    slackOAuth.redirectMode = oauthRedirectModeBox.currentIndex === 1
                        ? SlackOAuthManager.CustomUriScheme
                        : SlackOAuthManager.LoopbackServer
                    slackOAuth.loopbackHost = oauthLoopbackHostField.text
                    slackOAuth.loopbackPort = parseInt(oauthLoopbackPortField.text) || 8484
                    slackOAuth.loopbackPath = oauthLoopbackPathField.text
                    slackOAuth.loopbackCertPath = oauthCertPathField.text
                    slackOAuth.loopbackKeyPath = oauthKeyPathField.text
                    slackOAuth.customSchemeUri = oauthCustomSchemeField.text
                    slackOAuth.usePkce = oauthPkceCb.checked
                    slackOAuth.userScopes = oauthScopesField.text
                    slackOAuth.saveSettings()
                    settingsDialog.close()
                    if (settingsDialog.restart) {
                        slackClient.clearSettingsAndRestartApp(false);
                    }
                }

                onRejected: {
                    settingsDialog.close()
                }
            }
        }

        Flickable {
            anchors.fill: parent
            contentWidth: width
            contentHeight: settingsColumn.implicitHeight
            clip: true
            ScrollBar.vertical: ModernScrollBar {}

            ColumnLayout {
                id: settingsColumn
                spacing: 16
                width: parent.width - 12

            RowLayout {
                spacing: 10

                Label {
                    text: "Style:"
                }

                ComboBox {
                    id: styleBox
                    property int styleIndex: -1
                    model: availableStyles
                    Component.onCompleted: {
                        styleIndex = find(settings.style, Qt.MatchFixedString)
                        if (styleIndex !== -1)
                            currentIndex = styleIndex
                    }
                    Layout.fillWidth: true
                }
            }

            RowLayout {
                spacing: 10

                Label {
                    text: qsTr("Theme") + ":"
                }

                ComboBox {
                    id: themeCB
                    property int themeIndex: -1
                    model: [qsTr("Light"), qsTr("Dark"), qsTr("System Default")]
                    onActivated: function(index) { settings.theme = index }
                    Layout.fillWidth: true
                    Component.onCompleted: {
                        themeIndex = settings.theme
                        if (themeIndex !== -1)
                            currentIndex = themeIndex
                    }
                }
            }
            RowLayout {
                Label { text: qsTr("User info card hover delay (seconds)") }
                SpinBox {
                    id: profileHoverDelay
                    from: 0
                    to: 60
                    editable: true
                    Accessible.name: qsTr("User info card hover delay in seconds")
                }
            }
            GroupBox {
                title: qsTr("Conversation sidebar")
                ColumnLayout {
                    Label { text: qsTr("Hide after this many days of inactivity") }
                    SpinBox {
                        id: inactivityDays
                        from: 0
                        to: 3650
                        editable: true
                        Accessible.name: qsTr("Days of inactivity")
                    }
                    Label { text: qsTr("Set to 0 to show all conversations.") }
                }
            }
            GroupBox {
                visible: Qt.platform.os === "linux"
                title: qsTr("Desktop notifications")
                ColumnLayout {
                    CheckBox {
                        id: notificationsCheck
                        text: qsTr("Show Slack notifications")
                    }
                    RowLayout {
                        enabled: notificationsCheck.checked
                        Label { text: qsTr("Delay (seconds)") }
                        SpinBox { id: notificationDelay; from: 0; to: 60 }
                    }
                }
            }
            GroupBox {
                visible: Qt.platform.os === "linux"
                title: qsTr("Spelling languages")
                Layout.fillWidth: true
                ColumnLayout {
                    width: parent.width
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: spellChecker.refreshing ? qsTr("Finding installed dictionaries…")
                              : !spellChecker.available ? qsTr("Install Enchant 2 and a spelling dictionary, then reopen Settings.")
                              : !spellChecker.languages.length ? qsTr("Install a Hunspell or Aspell dictionary for your language, then reopen Settings.")
                              : qsTr("A word is accepted in any selected language. Clear all languages to turn spelling suggestions off.")
                    }
                    ListView {
                        id: spellingList
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(contentHeight, 160)
                        clip: true
                        enabled: !spellChecker.refreshing
                        model: spellChecker.languages
                        ScrollBar.vertical: ModernScrollBar {}
                        delegate: CheckBox {
                            required property string modelData
                            width: spellingList.width - 14
                            text: spellChecker.languageName(modelData)
                            checked: settingsDialog.spellingSelection.includes(modelData)
                            onClicked: {
                                const tags = settingsDialog.spellingSelection
                                settingsDialog.spellingSelection = checked ? tags.concat([modelData])
                                                                           : tags.filter(tag => tag !== modelData)
                            }
                        }
                    }
                    Connections {
                        target: spellChecker
                        function onLanguagesChanged() {
                            settingsDialog.spellingSelection = Array.from(spellChecker.selectedLanguages)
                        }
                    }
                }
            }
            GroupBox {
                title: qsTr("Performance")
                ColumnLayout {
                    clip: true

                    CheckBox {
                        id: unloadCb
                        property bool initialState
                        Component.onCompleted: initialState = checked
                        text: qsTr("Unload view on teams switch \n(Reduce memory usage but slow down switching)")
                        checked: settings.unloadViewOnTeamSwitch
                        onClicked: {
                            settings.unloadViewOnTeamSwitch = checked
                        }
                        Layout.fillWidth: true
                    }

                    CheckBox {
                        id: loadLastCb
                        text: qsTr("Load only last team on startup (faster startup)")
                        property bool initialState
                        Component.onCompleted: initialState = checked
                        enabled: !unloadCb.checked
                        checked: settings.loadOnlyLastTeam || unloadCb.checked
                        onCheckedChanged: {
                            settings.loadOnlyLastTeam = checked
                        }
                        Layout.fillWidth: true
                    }

                    CheckBox {
                        id: imagesCacheCb
                        text: qsTr("Cache images from Slack")
                        property bool initialState
                        Component.onCompleted: initialState = checked
                        checked: settings.cacheSlackImages
                        onCheckedChanged: {
                            settings.cacheSlackImages = checked
                        }

                        Layout.fillWidth: true
                    }
                }
            }
            GroupBox {
                title: qsTr("Media Playback")
                Layout.fillWidth: true
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Label {
                            text: qsTr("YouTube videos:")
                            Layout.preferredWidth: 110
                        }
                        ComboBox {
                            id: youtubePlaybackBox
                            Layout.fillWidth: true
                            model: [
                                qsTr("Inline in message (QtMultimedia + yt-dlp)"),
                                qsTr("Floating player window (WebView)")
                            ]
                            currentIndex: settings.youtubePlaybackMode === 1 ? 1 : 0
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                        opacity: 0.72
                        text: {
                            var parts = []
                            parts.push(youtubeParser.ytDlpAvailable
                                       ? qsTr("yt-dlp detected")
                                       : qsTr("yt-dlp not found (inline playback will fall back to floating player)"))
                            parts.push(youtubeParser.webPlayerAvailable
                                       ? qsTr("WebView player available")
                                       : qsTr("WebView player unavailable (will open in browser)"))
                            return parts.join(" · ")
                        }
                    }
                }
            }

            GroupBox {
                title: qsTr("Slack OAuth (QNetworkAuth)")
                Layout.fillWidth: true
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Client ID:"); Layout.preferredWidth: 110 }
                        TextField {
                            id: oauthClientIdField
                            Layout.fillWidth: true
                            text: slackOAuth.clientId
                            placeholderText: qsTr("Slack App Client ID")
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Client Secret:"); Layout.preferredWidth: 110 }
                        TextField {
                            id: oauthClientSecretField
                            Layout.fillWidth: true
                            echoMode: TextInput.Password
                            text: slackOAuth.clientSecret
                            placeholderText: qsTr("Optional with PKCE")
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Redirect Mode:"); Layout.preferredWidth: 110 }
                        ComboBox {
                            id: oauthRedirectModeBox
                            Layout.fillWidth: true
                            model: [
                                qsTr("Local Loopback Server (HTTP/HTTPS)"),
                                qsTr("Custom URI Scheme (PKCE)")
                            ]
                            currentIndex: slackOAuth.redirectMode === SlackOAuthManager.CustomUriScheme ? 1 : 0
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: oauthRedirectModeBox.currentIndex === 0
                        Label { text: qsTr("Loopback:"); Layout.preferredWidth: 110 }
                        TextField {
                            id: oauthLoopbackHostField
                            Layout.fillWidth: true
                            text: slackOAuth.loopbackHost
                            placeholderText: "localhost"
                        }
                        TextField {
                            id: oauthLoopbackPortField
                            Layout.preferredWidth: 75
                            text: slackOAuth.loopbackPort.toString()
                            validator: IntValidator { bottom: 1024; top: 65535 }
                        }
                        TextField {
                            id: oauthLoopbackPathField
                            Layout.fillWidth: true
                            text: slackOAuth.loopbackPath
                            placeholderText: "/oauth/callback"
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: oauthRedirectModeBox.currentIndex === 0
                        Label { text: qsTr("TLS Cert/Key:"); Layout.preferredWidth: 110 }
                        TextField {
                            id: oauthCertPathField
                            Layout.fillWidth: true
                            text: slackOAuth.loopbackCertPath
                            placeholderText: qsTr("Optional PEM cert for HTTPS loopback")
                        }
                        TextField {
                            id: oauthKeyPathField
                            Layout.fillWidth: true
                            text: slackOAuth.loopbackKeyPath
                            placeholderText: qsTr("Optional PEM key")
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: oauthRedirectModeBox.currentIndex === 1
                        Label { text: qsTr("Custom URI:"); Layout.preferredWidth: 110 }
                        TextField {
                            id: oauthCustomSchemeField
                            Layout.fillWidth: true
                            text: slackOAuth.customSchemeUri
                            placeholderText: "slaq://oauth/callback"
                        }
                    }

                    CheckBox {
                        id: oauthPkceCb
                        text: qsTr("Enable PKCE (S256)")
                        checked: oauthRedirectModeBox.currentIndex === 1 ? true : slackOAuth.usePkce
                        enabled: oauthRedirectModeBox.currentIndex === 0
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("User Scopes:"); Layout.preferredWidth: 110 }
                        TextField {
                            id: oauthScopesField
                            Layout.fillWidth: true
                            text: slackOAuth.userScopes
                        }
                        Button {
                            text: qsTr("Reset")
                            onClicked: {
                                slackOAuth.resetDefaultScopes()
                                oauthScopesField.text = slackOAuth.userScopes
                            }
                        }
                    }
                }
            }

            Label {
                text: "Restart required"
                color: "#e41e25"
                visible: settingsDialog.restart ? true : false
                horizontalAlignment: Label.AlignHCenter
                verticalAlignment: Label.AlignVCenter
                Layout.fillHeight: true
            }
            }
        }
    }
}
