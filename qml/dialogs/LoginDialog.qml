import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtCore
import com.iskrembilen 1.0

import ".."
import "../components"

LazyLoadDialog {
    sourceComponent: Dialog {
        id: loginDialog
        x: Math.round((window.width - width) / 2)
        y: Math.round(window.height / 10)
        width: Math.min(680, Math.round(window.width * 0.88))
        height: Math.min(720, Math.round(window.height * 0.84))
        modal: true
        focus: true
        title: qsTr("Sign in to Slack")

        property bool showOAuthConfig: SlackOAuth.clientId.length === 0
        property bool showTokenHelp: false
        readonly property string devToolsSnippet:
            "(() => { const m = Object.values(localStorage).join('\\n').match(/xoxc-[a-zA-Z0-9-]+/); return m ? m[0] : (window.boot_data?.api_token || 'Not in localStorage on this page: open https://app.slack.com/client or use DevTools -> Network -> filter api/ -> Payload -> token'); })()"

        function syncConfigToManager() {
            SlackOAuth.clientId = clientIdField.text
            SlackOAuth.clientSecret = clientSecretField.text
            SlackOAuth.redirectMode = redirectModeBox.currentIndex === 1
                ? SlackOAuthManager.CustomUriScheme
                : SlackOAuthManager.LoopbackServer
            SlackOAuth.loopbackHost = loopbackHostField.text
            SlackOAuth.loopbackPort = parseInt(loopbackPortField.text) || 8484
            SlackOAuth.loopbackPath = loopbackPathField.text
            SlackOAuth.customSchemeUri = customSchemeField.text
            SlackOAuth.usePkce = pkceCheckBox.checked
            SlackOAuth.saveSettings()
        }

        function copyToClipboard(textToCopy) {
            clipboardHelper.text = textToCopy
            clipboardHelper.selectAll()
            clipboardHelper.copy()
        }

        TextEdit {
            id: clipboardHelper
            visible: false
        }

        Connections {
            target: SlackClient
            function onAccessTokenSuccess(userId, teamId, team) {
                sessionTokenField.text = ""
                sessionCookieField.text = ""
                loginDialog.close()
            }
        }

        onClosed: {
            if (SlackOAuth.authenticating) {
                SlackClient.cancelOAuthLogin()
            }
        }

        footer: DialogButtonBox {
            Button {
                visible: loginTabs.currentIndex === 0
                text: SlackOAuth.authenticating ? qsTr("Verifying session...") : qsTr("Sign In")
                enabled: !SlackOAuth.authenticating && sessionTokenField.text.trim().length > 0
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: {
                    SlackClient.signInWithSessionToken(
                        sessionTokenField.text,
                        sessionCookieField.text,
                        workspaceDomainField.text)
                }
            }

            Button {
                visible: loginTabs.currentIndex === 1
                text: SlackOAuth.authenticating ? qsTr("Waiting for browser...") : qsTr("Sign in with OAuth 2.0")
                enabled: !SlackOAuth.authenticating && clientIdField.text.trim().length > 0
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: {
                    loginDialog.syncConfigToManager()
                    SlackClient.startOAuthLogin(workspaceDomainField.text)
                }
            }

            Button {
                text: SlackOAuth.authenticating ? qsTr("Cancel Sign-In") : qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
                onClicked: {
                    if (SlackOAuth.authenticating) {
                        SlackClient.cancelOAuthLogin()
                    } else {
                        loginDialog.close()
                    }
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: Theme.paddingMedium

            // Shared Workspace Domain Bar
            Label {
                Layout.fillWidth: true
                text: qsTr("Slack Workspace Domain:")
                font.bold: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.paddingSmall

                TextField {
                    id: workspaceDomainField
                    Layout.fillWidth: true
                    enabled: !SlackOAuth.authenticating
                    text: SlackOAuth.lastWorkspaceDomain
                    placeholderText: qsTr("e.g. myteam, myteam.slack.com, corp.enterprise.slack.com")
                    onAccepted: SlackOAuth.lookupWorkspaceDomain(text)
                }

                Button {
                    text: SlackOAuth.resolvingDomain ? qsTr("...") : qsTr("Lookup")
                    enabled: !SlackOAuth.resolvingDomain && workspaceDomainField.text.trim().length > 0
                    onClicked: SlackOAuth.lookupWorkspaceDomain(workspaceDomainField.text)
                }

                Button {
                    text: qsTr("Open in Browser")
                    onClicked: SlackOAuth.openWorkspaceInBrowser(workspaceDomainField.text)
                }
            }

            Label {
                Layout.fillWidth: true
                visible: SlackOAuth.resolvedTeamId.length > 0 || SlackOAuth.resolvedTeamName.length > 0
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                text: qsTr("Workspace: %1 (%2)%3")
                          .arg(SlackOAuth.resolvedTeamName.length > 0 ? SlackOAuth.resolvedTeamName : SlackOAuth.resolvedWorkspaceUrl)
                          .arg(SlackOAuth.resolvedTeamId)
                          .arg(SlackOAuth.resolvedSsoInfo.length > 0 ? " • " + SlackOAuth.resolvedSsoInfo : "")
            }

            TabBar {
                id: loginTabs
                Layout.fillWidth: true
                currentIndex: 0

                TabButton {
                    text: qsTr("Workspace Domain Login")
                }
                TabButton {
                    text: qsTr("Slack App OAuth 2.0 (QNetworkAuth)")
                }
            }

            // Status / Feedback banner
            Frame {
                Layout.fillWidth: true
                visible: SlackOAuth.authenticating || SlackOAuth.statusMessage.length > 0

                ColumnLayout {
                    anchors.fill: parent
                    spacing: Theme.paddingSmall

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.paddingMedium

                        BusyIndicator {
                            running: loginDialog.opened && (SlackOAuth.authenticating || SlackOAuth.resolvingDomain)
                            visible: running
                            implicitWidth: 24
                            implicitHeight: 24
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: SlackOAuth.statusMessage
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: loginTabs.currentIndex === 1
                                 && SlackOAuth.authenticating
                                 && SlackOAuth.authorizationUrl.toString().length > 0
                        spacing: Theme.paddingSmall

                        Button {
                            text: qsTr("Open Browser Again")
                            onClicked: SlackOAuth.openAuthorizationUrlInBrowser()
                        }

                        Button {
                            text: qsTr("Copy Auth URL")
                            onClicked: loginDialog.copyToClipboard(SlackOAuth.authorizationUrl.toString())
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: loginTabs.currentIndex === 1 && SlackOAuth.authenticating
                        spacing: Theme.paddingSmall

                        TextField {
                            id: manualRedirectField
                            Layout.fillWidth: true
                            placeholderText: qsTr("Manual fallback: paste redirect callback URL here...")
                        }

                        Button {
                            text: qsTr("Complete")
                            enabled: manualRedirectField.text.trim().length > 0
                            onClicked: {
                                if (SlackOAuth.handleRedirectUrlString(manualRedirectField.text)) {
                                    manualRedirectField.text = ""
                                }
                            }
                        }
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: loginTabs.currentIndex

                // TAB 0: Direct Workspace Domain Session Login (no Slack App / OpenID required)
                Flickable {
                    contentWidth: width
                    contentHeight: domainSessionColumn.implicitHeight
                    clip: true
                    ScrollBar.vertical: ModernScrollBar {}

                    ColumnLayout {
                        id: domainSessionColumn
                        width: parent.width - Theme.paddingMedium
                        spacing: Theme.paddingMedium

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: qsTr("Works with any Slack workspace domain (including SSO/SAML, Okta, Google/Apple login, 2FA, and Enterprise Grid) without needing OpenID or a custom Slack App.\n" +
                                       "1. Enter your workspace domain above and click \"Open in Browser\" to sign in.\n" +
                                       "2. Paste your workspace session token (xoxc-...) and 'd' cookie (xoxd-...) below, or paste a user token (xoxp-...).")
                        }

                        Label {
                            text: qsTr("Slack Token (xoxc-... or xoxp-...):")
                            font.bold: true
                        }

                        TextField {
                            id: sessionTokenField
                            Layout.fillWidth: true
                            enabled: !SlackOAuth.authenticating
                            echoMode: TextInput.Password
                            placeholderText: qsTr("xoxc-... (browser session token) or xoxp-... (user token)")
                        }

                        Label {
                            text: qsTr("Session 'd' Cookie (required for xoxc-... tokens):")
                            font.bold: true
                        }

                        TextField {
                            id: sessionCookieField
                            Layout.fillWidth: true
                            enabled: !SlackOAuth.authenticating
                            echoMode: TextInput.Password
                            placeholderText: qsTr("xoxd-... (from browser cookies for .slack.com)")
                            onAccepted: {
                                if (!SlackOAuth.authenticating && sessionTokenField.text.trim().length > 0) {
                                    SlackClient.signInWithSessionToken(
                                        sessionTokenField.text,
                                        sessionCookieField.text,
                                        workspaceDomainField.text)
                                }
                            }
                        }

                        ToolButton {
                            Layout.fillWidth: true
                            text: (loginDialog.showTokenHelp ? "▾ " : "▸ ") + qsTr("How to get xoxc- token & 'd' cookie from your browser")
                            onClicked: loginDialog.showTokenHelp = !loginDialog.showTokenHelp
                        }

                        GroupBox {
                            Layout.fillWidth: true
                            visible: loginDialog.showTokenHelp

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: Theme.paddingSmall

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    font.pixelSize: Theme.fontSizeSmall
                                    text: qsTr("Make sure Slack is open in the browser on https://app.slack.com/client/... (click \"Use Slack in your browser\" if prompted), then open DevTools (F12):\n" +
                                               "• Token (xoxc-...): In the Network tab, filter by \"api/\", reload (Ctrl+R), click any request (e.g. client.boot), and copy \"token\" from Payload (Form Data) or Authorization header. Or run the safe Console snippet below:\n" +
                                               "• Cookie (xoxd-...): In Application (Chrome) or Storage (Firefox) → Cookies → https://app.slack.com, copy the value of cookie 'd'.")
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    TextField {
                                        Layout.fillWidth: true
                                        readOnly: true
                                        selectByMouse: true
                                        font.pixelSize: Theme.fontSizeSmall
                                        text: loginDialog.devToolsSnippet
                                    }
                                    Button {
                                        text: qsTr("Copy")
                                        onClicked: loginDialog.copyToClipboard(loginDialog.devToolsSnippet)
                                    }
                                }
                            }
                        }
                    }
                }

                // TAB 1: Slack App OAuth 2.0 (QNetworkAuth)
                Flickable {
                    contentWidth: width
                    contentHeight: oauthColumn.implicitHeight
                    clip: true
                    ScrollBar.vertical: ModernScrollBar {}

                    ColumnLayout {
                        id: oauthColumn
                        width: parent.width - Theme.paddingMedium
                        spacing: Theme.paddingMedium

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: qsTr("Sign in using Qt Network Auth (QOAuth2AuthorizationCodeFlow) with a Slack App Client ID. " +
                                       "Supports local loopback HTTP/HTTPS server and custom URI scheme callbacks with PKCE.")
                        }

                        ToolButton {
                            Layout.fillWidth: true
                            text: (loginDialog.showOAuthConfig ? "▾ " : "▸ ") + qsTr("Slack OAuth App Configuration")
                            onClicked: loginDialog.showOAuthConfig = !loginDialog.showOAuthConfig
                        }

                        GroupBox {
                            Layout.fillWidth: true
                            visible: loginDialog.showOAuthConfig
                            enabled: !SlackOAuth.authenticating

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: Theme.paddingSmall

                                Label {
                                    Layout.fillWidth: true
                                    visible: SlackOAuth.envCredentialsActive
                                    wrapMode: Text.Wrap
                                    font.pixelSize: Theme.fontSizeSmall
                                    text: qsTr("Note: Credentials were initialized from environment variables (SLAQ_CLIENT_ID / SLAQ_CLIENT_SECRET).")
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: qsTr("Client ID:"); Layout.preferredWidth: 120 }
                                    TextField {
                                        id: clientIdField
                                        Layout.fillWidth: true
                                        text: SlackOAuth.clientId
                                        placeholderText: qsTr("Slack App Client ID (e.g. 1234567890.1234567890)")
                                        onEditingFinished: SlackOAuth.clientId = text
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: qsTr("Client Secret:"); Layout.preferredWidth: 120 }
                                    TextField {
                                        id: clientSecretField
                                        Layout.fillWidth: true
                                        text: SlackOAuth.clientSecret
                                        echoMode: TextInput.Password
                                        placeholderText: qsTr("Optional with PKCE, or Slack App Client Secret")
                                        onEditingFinished: SlackOAuth.clientSecret = text
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: qsTr("Redirect Handler:"); Layout.preferredWidth: 120 }
                                    ComboBox {
                                        id: redirectModeBox
                                        Layout.fillWidth: true
                                        model: [
                                            qsTr("Local Loopback Server (HTTP/HTTPS)"),
                                            qsTr("Custom URI Scheme (PKCE)")
                                        ]
                                        currentIndex: SlackOAuth.redirectMode === SlackOAuthManager.CustomUriScheme ? 1 : 0
                                        onActivated: function(index) {
                                            SlackOAuth.redirectMode = index === 1
                                                ? SlackOAuthManager.CustomUriScheme
                                                : SlackOAuthManager.LoopbackServer
                                            if (index === 1) {
                                                pkceCheckBox.checked = true
                                            }
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: redirectModeBox.currentIndex === 0
                                    Label { text: qsTr("Loopback:"); Layout.preferredWidth: 120 }
                                    TextField {
                                        id: loopbackHostField
                                        Layout.fillWidth: true
                                        text: SlackOAuth.loopbackHost
                                        placeholderText: "localhost"
                                        onTextChanged: SlackOAuth.loopbackHost = text
                                    }
                                    TextField {
                                        id: loopbackPortField
                                        Layout.preferredWidth: 80
                                        text: SlackOAuth.loopbackPort.toString()
                                        validator: IntValidator { bottom: 1024; top: 65535 }
                                        onTextChanged: {
                                            var p = parseInt(text)
                                            if (!isNaN(p)) SlackOAuth.loopbackPort = p
                                        }
                                    }
                                    TextField {
                                        id: loopbackPathField
                                        Layout.fillWidth: true
                                        text: SlackOAuth.loopbackPath
                                        placeholderText: "/oauth/callback"
                                        onTextChanged: SlackOAuth.loopbackPath = text
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: redirectModeBox.currentIndex === 1
                                    Label { text: qsTr("Redirect URI:"); Layout.preferredWidth: 120 }
                                    TextField {
                                        id: customSchemeField
                                        Layout.fillWidth: true
                                        text: SlackOAuth.customSchemeUri
                                        placeholderText: "slaq://oauth/callback"
                                        onTextChanged: SlackOAuth.customSchemeUri = text
                                    }
                                }

                                CheckBox {
                                    id: pkceCheckBox
                                    text: qsTr("Use PKCE (S256) — required for Custom URI Scheme")
                                    checked: redirectModeBox.currentIndex === 1 ? true : SlackOAuth.usePkce
                                    enabled: redirectModeBox.currentIndex === 0
                                    onCheckedChanged: SlackOAuth.usePkce = checked
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: qsTr("Redirect URL:"); Layout.preferredWidth: 120 }
                                    TextField {
                                        Layout.fillWidth: true
                                        readOnly: true
                                        selectByMouse: true
                                        text: SlackOAuth.computedRedirectUri
                                    }
                                    Button {
                                        text: qsTr("Copy")
                                        onClicked: loginDialog.copyToClipboard(SlackOAuth.computedRedirectUri)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
