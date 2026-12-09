import QtQuick
import QtQuick.Controls
import ".."

Page {
    id: page

    property bool firstView: true
    property bool loading: true
    property string errorMessage: ""
    property string loadMessage: "Loading"

    title: "Connecting"

    Flickable {
        anchors.fill: parent

        Menu {
            enabled: !page.loading

            MenuItem {
                text: qsTr("Login")
                onClicked: pageStack.setSource(Qt.resolvedUrl("LoginPage.qml"))
            }
        }

        Label {
            visible: loader.visible
            anchors.bottom: loader.top
            anchors.horizontalCenter: loader.horizontalCenter
            anchors.bottomMargin: Theme.paddingLarge
            text: page.loadMessage
            font.pointSize: Theme.fontSizeLarge
        }

        BusyIndicator {
            id: loader
            visible: loading && !errorMessageLabel.visible
            running: visible
            anchors.centerIn: parent
        }

        Label {
            id: errorMessageLabel
            anchors.centerIn: parent
            visible: text.length > 0
            text: page.errorMessage
        }

        Button {
            id: initButton
            visible: false
            anchors.top: errorMessageLabel.bottom
            anchors.horizontalCenter: errorMessageLabel.horizontalCenter
            anchors.topMargin: Theme.paddingLarge
            text: qsTr("Retry")
            onClicked: {
                initButton.visible = false
                errorMessage = ""
                initLoading()
            }
        }
    }

    Component.onCompleted: {
        slackClient.onTestLoginSuccess.connect(handleLoginTestSuccess)
        slackClient.onTestLoginFail.connect(handleLoginTestFail)
        slackClient.onInitSuccess.connect(handleInitSuccess)
        slackClient.onInitFail.connect(handleInitFail)
        slackClient.onTestConnectionFail.connect(handleConnectionFail)

        errorMessage = ""
        if (firstView || slackConfig.hasUserInfo()) {
            firstView = false
        } else {
            loading = false
            errorMessage = qsTr("Not logged in")
        }
    }

    Component.onDestruction: {
        slackClient.onTestLoginSuccess.disconnect(handleLoginTestSuccess)
        slackClient.onTestLoginFail.disconnect(handleLoginTestFail)
        slackClient.onInitSuccess.disconnect(handleInitSuccess)
        slackClient.onInitFail.disconnect(handleInitFail)
        slackClient.onTestConnectionFail.disconnect(handleConnectionFail)
    }

    StackView.onActivating: {
        console.log("activating")
        initLoading()
    }

    function initLoading() {
        console.log("init loading")
        loading = true

        if (slackConfig.hasUserInfo()) {
            loadMessage = qsTr("Loading")
        } else {
            //slackClient.testLogin()
        }
    }

    function handleLoginTestSuccess(userId, teamId, teamName) {
        slackClient.startClient()
        loadMessage = qsTr("Loading")
    }

    function handleLoginTestFail() {
        console.log("login test fail")
        pageStack.setSource(Qt.resolvedUrl("LoginPage.qml"))
    }

    function handleInitSuccess() {
    }

    function handleInitFail(why) {
        console.log("init fail")
        loading = false
        errorMessage = qsTr("Error connecting: ") + why
        initButton.visible = true
    }

    function handleConnectionFail() {
        console.log("connect fail")
        loading = false
        errorMessage = qsTr("No network connection")
        initButton.visible = true
    }
}
