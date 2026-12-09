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

        property bool showOAuthConfig: slackOAuth.clientId.length === 0
        property bool showManualSession: !slackOAuth.embeddedLoginAvailable
        property bool showTokenHelp: false
        readonly property string devToolsSnippet:
            "(() => { const m = Object.values(localStorage).join('\\n').match(/xoxc-[a-zA-Z0-9-]+/); return m ? m[0] : (window.boot_data?.api_token || 'Not in localStorage on this page: open https://app.slack.com/client or use DevTools -> Network -> filter api/ -> Payload -> token'); })()"

        function syncConfigToManager() {
            slackOAuth.clientId = clientIdField.text
            slackOAuth.clientSecret = clientSecretField.text
            slackOAuth.redirectMode = redirectModeBox.currentIndex === 1
                ? SlackOAuthManager.CustomUriScheme
                : SlackOAuthManager.LoopbackServer
            slackOAuth.loopbackHost = loopbackHostField.text
            slackOAuth.loopbackPort = parseInt(loopbackPortField.text) || 8484
            slackOAuth.loopbackPath = loopbackPathField.text
            slackOAuth.customSchemeUri = customSchemeField.text
            slackOAuth.usePkce = pkceCheckBox.checked
            slackOAuth.saveSettings()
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
            target: slackClient
            function onAccessTokenSuccess(userId, teamId, team) {
                sessionTokenField.text = ""
                sessionCookieField.text = ""
                loginDialog.close()
            }
        }

        Connections {
            target: slackOAuth
            function onBrowserOAuthRequested() {
                loginTabs.currentIndex = 1
                if (clientIdField.text.trim().length > 0) {
                    loginDialog.syncConfigToManager()
                    slackClient.startOAuthLogin(workspaceDomainField.text)
                } else {
                    loginDialog.showOAuthConfig = true
                    clientIdField.forceActiveFocus()
                }
            }
        }

        onClosed: {
            if (slackOAuth.authenticating) {
                slackClient.cancelOAuthLogin()
            }
        }

        footer: DialogButtonBox {
            Button {
                visible: loginTabs.currentIndex === 0 && slackOAuth.embeddedLoginAvailable && !loginDialog.showManualSession
                text: slackOAuth.authenticating ? qsTr("Signing in...") : qsTr("Sign in with Slack")
                highlighted: true
                enabled: !slackOAuth.authenticating
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: {
                    slackOAuth.startEmbeddedLogin(workspaceDomainField.text)
                }
            }

            Button {
                visible: loginTabs.currentIndex === 0 && (!slackOAuth.embeddedLoginAvailable || loginDialog.showManualSession)
                text: slackOAuth.authenticating ? qsTr("Verifying session...") : qsTr("Sign In")
                enabled: !slackOAuth.authenticating && sessionTokenField.text.trim().length > 0
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: {
                    slackClient.signInWithSessionToken(
                        sessionTokenField.text,
                        sessionCookieField.text,
                        workspaceDomainField.text)
                }
            }

            Button {
                visible: loginTabs.currentIndex === 1
                text: slackOAuth.authenticating ? qsTr("Waiting for browser...") : qsTr("Sign in with OAuth 2.0")
                enabled: !slackOAuth.authenticating && clientIdField.text.trim().length > 0
                DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
                onClicked: {
                    loginDialog.syncConfigToManager()
                    slackClient.startOAuthLogin(workspaceDomainField.text)
                }
            }

            Button {
                text: slackOAuth.authenticating ? qsTr("Cancel Sign-In") : qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
                onClicked: {
                    if (slackOAuth.authenticating) {
                        slackClient.cancelOAuthLogin()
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
                    enabled: !slackOAuth.authenticating
                    text: slackOAuth.lastWorkspaceDomain
                    placeholderText: qsTr("e.g. myteam, myteam.slack.com, corp.enterprise.slack.com")
                    onAccepted: slackOAuth.lookupWorkspaceDomain(text)
                }

                Button {
                    text: slackOAuth.resolvingDomain ? qsTr("...") : qsTr("Lookup")
                    enabled: !slackOAuth.resolvingDomain && workspaceDomainField.text.trim().length > 0
                    onClicked: slackOAuth.lookupWorkspaceDomain(workspaceDomainField.text)
                }

                Button {
                    text: qsTr("Open in Browser")
                    onClicked: slackOAuth.openWorkspaceInBrowser(workspaceDomainField.text)
                }
            }

            Label {
                Layout.fillWidth: true
                visible: slackOAuth.resolvedTeamId.length > 0 || slackOAuth.resolvedTeamName.length > 0
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                text: qsTr("Workspace: %1 (%2)%3")
                          .arg(slackOAuth.resolvedTeamName.length > 0 ? slackOAuth.resolvedTeamName : slackOAuth.resolvedWorkspaceUrl)
                          .arg(slackOAuth.resolvedTeamId)
                          .arg(slackOAuth.resolvedSsoInfo.length > 0 ? " • " + slackOAuth.resolvedSsoInfo : "")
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
                visible: slackOAuth.authenticating || slackOAuth.statusMessage.length > 0

                ColumnLayout {
                    anchors.fill: parent
                    spacing: Theme.paddingSmall

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.paddingMedium

                        BusyIndicator {
                            running: loginDialog.opened && (slackOAuth.authenticating || slackOAuth.resolvingDomain)
                            visible: running
                            implicitWidth: 24
                            implicitHeight: 24
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: slackOAuth.statusMessage
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: loginTabs.currentIndex === 1
                                 && slackOAuth.authenticating
                                 && slackOAuth.authorizationUrl.toString().length > 0
                        spacing: Theme.paddingSmall

                        Button {
                            text: qsTr("Open Browser Again")
                            onClicked: slackOAuth.openAuthorizationUrlInBrowser()
                        }

                        Button {
                            text: qsTr("Copy Auth URL")
                            onClicked: loginDialog.copyToClipboard(slackOAuth.authorizationUrl.toString())
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: loginTabs.currentIndex === 1 && slackOAuth.authenticating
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
                                if (slackOAuth.handleRedirectUrlString(manualRedirectField.text)) {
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

                        // Embedded Browser 1-Click Sign-In Card
                        GroupBox {
                            Layout.fillWidth: true
                            visible: slackOAuth.embeddedLoginAvailable
                            title: qsTr("Embedded Browser Sign-In (%1)").arg(slackOAuth.embeddedLoginBackend)

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: Theme.paddingMedium

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    text: qsTr("Sign in inside Slaq using your workspace domain, or leave it blank to choose a workspace. If Slack or your SSO provider requires a supported browser, use the Slack App OAuth tab.")
                                }

                                Button {
                                    Layout.fillWidth: true
                                    implicitHeight: 40
                                    highlighted: true
                                    enabled: !slackOAuth.authenticating
                                    text: slackOAuth.authenticating
                                          ? qsTr("Waiting for embedded sign-in...")
                                          : qsTr("Sign in with Slack")
                                    onClicked: {
                                        slackOAuth.startEmbeddedLogin(workspaceDomainField.text)
                                    }
                                }
                            }
                        }

                        ToolButton {
                            Layout.fillWidth: true
                            visible: slackOAuth.embeddedLoginAvailable
                            text: (loginDialog.showManualSession ? "▾ " : "▸ ") + qsTr("Advanced: manual token / cURL sign-in")
                            onClicked: loginDialog.showManualSession = !loginDialog.showManualSession
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: loginDialog.showManualSession
                            spacing: Theme.paddingMedium

                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                font.pixelSize: Theme.fontSizeSmall
                                text: qsTr("Fallback if you prefer signing in via your external browser: paste a \"Copy as cURL\" request from DevTools Network tab, or paste your xoxc- token and 'd' cookie below.")
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.paddingSmall

                                TextField {
                                    id: curlPasteField
                                    Layout.fillWidth: true
                                    enabled: !slackOAuth.authenticating
                                    placeholderText: qsTr("Paste \"Copy as cURL\" from DevTools Network tab...")
                                }

                                Button {
                                    text: qsTr("Import cURL")
                                    enabled: !slackOAuth.authenticating && curlPasteField.text.trim().length > 0
                                    onClicked: {
                                        if (slackOAuth.signInWithCurl(curlPasteField.text, workspaceDomainField.text)) {
                                            curlPasteField.text = ""
                                        }
                                    }
                                }
                            }

                            Label {
                                text: qsTr("Slack Token (xoxc-... or xoxp-...):")
                                font.bold: true
                            }

                            TextField {
                                id: sessionTokenField
                                Layout.fillWidth: true
                                enabled: !slackOAuth.authenticating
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
                                enabled: !slackOAuth.authenticating
                                echoMode: TextInput.Password
                                placeholderText: qsTr("xoxd-... (from browser cookies for .slack.com)")
                                onAccepted: {
                                    if (!slackOAuth.authenticating && sessionTokenField.text.trim().length > 0) {
                                        slackClient.signInWithSessionToken(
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
                                                   "• Easiest: In the Network tab, right-click any api/ request → Copy as cURL, and paste it into \"Import cURL\" above.\n" +
                                                   "• Or manually copy 'token' (xoxc-...) and cookie 'd' (xoxd-...) from Application/Storage → Cookies.")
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
                            enabled: !slackOAuth.authenticating

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: Theme.paddingSmall

                                Label {
                                    Layout.fillWidth: true
                                    visible: slackOAuth.envCredentialsActive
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
                                        text: slackOAuth.clientId
                                        placeholderText: qsTr("Slack App Client ID (e.g. 1234567890.1234567890)")
                                        onEditingFinished: slackOAuth.clientId = text
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: qsTr("Client Secret:"); Layout.preferredWidth: 120 }
                                    TextField {
                                        id: clientSecretField
                                        Layout.fillWidth: true
                                        text: slackOAuth.clientSecret
                                        echoMode: TextInput.Password
                                        placeholderText: qsTr("Optional with PKCE, or Slack App Client Secret")
                                        onEditingFinished: slackOAuth.clientSecret = text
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
                                        currentIndex: slackOAuth.redirectMode === SlackOAuthManager.CustomUriScheme ? 1 : 0
                                        onActivated: function(index) {
                                            slackOAuth.redirectMode = index === 1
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
                                        text: slackOAuth.loopbackHost
                                        placeholderText: "localhost"
                                        onTextChanged: slackOAuth.loopbackHost = text
                                    }
                                    TextField {
                                        id: loopbackPortField
                                        Layout.preferredWidth: 80
                                        text: slackOAuth.loopbackPort.toString()
                                        validator: IntValidator { bottom: 1024; top: 65535 }
                                        onTextChanged: {
                                            var p = parseInt(text)
                                            if (!isNaN(p)) slackOAuth.loopbackPort = p
                                        }
                                    }
                                    TextField {
                                        id: loopbackPathField
                                        Layout.fillWidth: true
                                        text: slackOAuth.loopbackPath
                                        placeholderText: "/oauth/callback"
                                        onTextChanged: slackOAuth.loopbackPath = text
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: redirectModeBox.currentIndex === 1
                                    Label { text: qsTr("Redirect URI:"); Layout.preferredWidth: 120 }
                                    TextField {
                                        id: customSchemeField
                                        Layout.fillWidth: true
                                        text: slackOAuth.customSchemeUri
                                        placeholderText: "slaq://oauth/callback"
                                        onTextChanged: slackOAuth.customSchemeUri = text
                                    }
                                }

                                CheckBox {
                                    id: pkceCheckBox
                                    text: qsTr("Use PKCE (S256) — required for Custom URI Scheme")
                                    checked: redirectModeBox.currentIndex === 1 ? true : slackOAuth.usePkce
                                    enabled: redirectModeBox.currentIndex === 0
                                    onCheckedChanged: slackOAuth.usePkce = checked
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: qsTr("Redirect URL:"); Layout.preferredWidth: 120 }
                                    TextField {
                                        Layout.fillWidth: true
                                        readOnly: true
                                        selectByMouse: true
                                        text: slackOAuth.computedRedirectUri
                                    }
                                    Button {
                                        text: qsTr("Copy")
                                        onClicked: loginDialog.copyToClipboard(slackOAuth.computedRedirectUri)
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
