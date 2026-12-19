import QtQuick
import QtQuick.Controls
import QtMultimedia
import QtQuick.Layouts
import ".."
import "../components"

import com.iskrembilen 1.0

Column {
    id: attachRoot
    required property Attachment attachment
    visible: !!attachment
    required property var chatModel
    property bool selectionEnabled: false
    signal openInSlack()

    readonly property bool hasCardLink: !!attachment && attachment.titleLink.toString().length > 0
    readonly property bool isLinkCard: !!attachment && attachment.isLinkUnfurl
    readonly property real cardWidth: Math.min(Math.max(1, attachRoot.width), Theme.maxAttachmentCardWidth)
    readonly property string siteFooterLabel: {
        if (!attachment) return ""
        if (attachment.service_name.length > 0) return attachment.service_name
        const rawUrl = attachment.titleLink.toString()
        const match = /^https?:\/\/(?:www\.)?([^\/?#]+)/i.exec(rawUrl)
        return match ? match[1] : ""
    }

    spacing: Theme.paddingSmall

    SlaqTextTooltips {
        id: pretextLabel
        width: Math.min(attachRoot.width, Theme.maxMessageTextWidth)
        wrapMode: Text.Wrap
        chat: attachRoot.chatModel
        font.pixelSize: 13
        selectByMouse: attachRoot.selectionEnabled
        visible: text.length > 0
        text: attachment?.pretext ?? ""
        height: visible ? implicitHeight : 0
        itemFocusOnUnselect: messageInput
    }

    Rectangle {
        id: card
        width: attachRoot.cardWidth
        implicitHeight: cardRow.implicitHeight
        height: implicitHeight
        radius: 10
        clip: true
        readonly property bool clickableCard: !attachRoot.selectionEnabled && attachRoot.isLinkCard && attachRoot.hasCardLink && !imgRoot.isVideo
        color: (clickableCard && cardHover.hovered)
               ? Theme.cardSurfaceHover(palette)
               : Theme.cardSurface(palette)
        border.width: 1
        border.color: (clickableCard && cardHover.hovered)
                      ? Theme.cardBorderHover(palette)
                      : Theme.cardBorder(palette)

        HoverHandler {
            id: cardHover
            enabled: card.clickableCard
            cursorShape: card.clickableCard ? Qt.PointingHandCursor : Qt.ArrowCursor
        }

        TapHandler {
            enabled: card.clickableCard
            onTapped: slackClient.openExternalUrl(attachRoot.attachment.titleLink)
        }

        RowLayout {
            id: cardRow
            width: card.width
            spacing: 0

            // Left accent bar only for explicit colored bot/alert attachments
            Rectangle {
                id: colorBar
                visible: !!attachRoot.attachment && attachRoot.attachment.hasCustomColor
                Layout.preferredWidth: 4
                Layout.fillHeight: true
                Layout.topMargin: 1
                Layout.bottomMargin: 1
                Layout.leftMargin: 1
                radius: 2
                color: !attachRoot.attachment || attachRoot.attachment.color === "theme"
                       ? palette.highlight
                       : attachRoot.attachment.color
            }

            ColumnLayout {
                id: attachmentColumn
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.minimumWidth: 0
                Layout.margins: 12
                Layout.leftMargin: colorBar.visible ? 10 : 12
                spacing: 5

                // Author header (shown for explicit authors or non-unfurl attachments)
                RowLayout {
                    id: authorRow
                    Layout.fillWidth: true
                    visible: !!attachRoot.attachment
                             && (attachRoot.attachment.hasExplicitAuthor
                                 || (!attachRoot.isLinkCard && attachRoot.attachment.author_name.length > 0))
                    spacing: 6

                    Image {
                        visible: !!attachRoot.attachment && attachRoot.attachment.author_icon.toString().length > 0
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                        Layout.alignment: Qt.AlignVCenter
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        source: visible ? "image://emoji/slack/" + attachRoot.attachment.author_icon : ""
                        sourceSize: Qt.size(16, 16)
                    }

                    SlaqTextTooltips {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: Theme.secondary(palette)
                        selectByMouse: attachRoot.selectionEnabled
                        text: attachRoot.attachment?.author_name ?? ""
                        wrapMode: Text.Wrap
                        itemFocusOnUnselect: messageInput
                    }
                }

                // Bold card title (crisp primary text matching modern Slack unfurl cards)
                Label {
                    id: plainTitleLabel
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    visible: !!attachRoot.attachment && attachRoot.attachment.plainTitle.length > 0
                    text: attachRoot.attachment?.plainTitle ?? ""
                    color: Theme.primary(palette)
                    font.pixelSize: 14
                    font.bold: true
                    font.underline: titleHover.hovered && attachRoot.hasCardLink
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    lineHeight: 1.3

                    HoverHandler {
                        id: titleHover
                        enabled: attachRoot.hasCardLink
                        cursorShape: attachRoot.hasCardLink ? Qt.PointingHandCursor : Qt.ArrowCursor
                    }

                    TapHandler {
                        enabled: attachRoot.hasCardLink
                        onTapped: slackClient.openExternalUrl(attachRoot.attachment.titleLink)
                    }
                }

                // Attachment description / body text
                SlaqTextTooltips {
                    id: valueId
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    chat: attachRoot.chatModel
                    font.pixelSize: 13
                    lineHeight: 1.35
                    color: Theme.dark(palette) ? "#c9cbcf" : "#3d4045"
                    selectByMouse: attachRoot.selectionEnabled
                    visible: text.length > 0
                    text: attachRoot.attachment?.text ?? ""
                    itemFocusOnUnselect: messageInput
                    wrapMode: Text.Wrap
                }

                AttachmentFieldGrid {
                    Layout.fillWidth: true
                    visible: (attachRoot.attachment?.fields?.length ?? 0) > 0
                    fieldList: attachRoot.attachment?.fields ?? []
                    chatModel: attachRoot.chatModel
                    selectionEnabled: attachRoot.selectionEnabled
                }

                AppMessageContent {
                    Layout.fillWidth: true
                    parts: attachRoot.attachment ? attachRoot.attachment.appParts : []
                    chatModel: attachRoot.chatModel
                    focusTarget: messageInput || null
                    selectionEnabled: attachRoot.selectionEnabled
                    onOpenInSlack: attachRoot.openInSlack()
                }

                // Large inline image or embedded YouTube preview card
                Item {
                    id: imgRoot
                    readonly property string youtubeId: {
                        if (attachRoot.attachment == null) return ""
                        var id = youtubeParser.parseVideoId(attachRoot.attachment.from_url.toString())
                        if (id.length === 0) id = youtubeParser.parseVideoId(attachRoot.attachment.original_url.toString())
                        if (id.length === 0) id = youtubeParser.parseVideoId(attachRoot.attachment.titleLink.toString())
                        return id
                    }
                    readonly property url youtubeWatchUrl: {
                        if (attachRoot.attachment != null && attachRoot.attachment.from_url.toString().length > 0)
                            return attachRoot.attachment.from_url
                        if (attachRoot.attachment != null && attachRoot.attachment.original_url.toString().length > 0)
                            return attachRoot.attachment.original_url
                        return youtubeId.length > 0 ? ("https://www.youtube.com/watch?v=" + youtubeId) : ""
                    }
                    readonly property url youtubeThumbUrl: {
                        if (attachRoot.attachment != null && attachRoot.attachment.thumb_url.toString().length > 0)
                            return attachRoot.attachment.thumb_url
                        return youtubeId.length > 0 ? youtubeParser.thumbnailUrl(youtubeId) : ""
                    }
                    readonly property bool isThumb: attachRoot.attachment != null && attachRoot.attachment.thumb_url.toString().length > 0
                    readonly property bool isImage: attachRoot.attachment != null && attachRoot.attachment.imageUrl.toString().length > 0
                    readonly property bool isVideo: youtubeId.length > 0
                    readonly property real src_width: isVideo
                                                      ? (isThumb && attachRoot.attachment && attachRoot.attachment.thumb_size.width > 0 ? attachRoot.attachment.thumb_size.width : 480)
                                                      : (attachRoot.attachment != null ? attachRoot.attachment.imageSize.width : 0)
                    readonly property real src_height: isVideo
                                                       ? (isThumb && attachRoot.attachment && attachRoot.attachment.thumb_size.height > 0 ? attachRoot.attachment.thumb_size.height : 270)
                                                       : (attachRoot.attachment != null ? attachRoot.attachment.imageSize.height : 0)
                    readonly property real availableMediaWidth: Math.max(160, attachmentColumn.width)
                    readonly property real targetWidth: isVideo
                                                        ? Math.min(480, availableMediaWidth)
                                                        : (src_width > 0 ? Math.min(src_width, availableMediaWidth) : availableMediaWidth)
                    readonly property real targetHeight: (src_width > 0 && src_height > 0)
                                                         ? Math.round(targetWidth / (src_width / src_height))
                                                         : (isVideo
                                                            ? Math.round(targetWidth * 9 / 16)
                                                            : (animatedImg.sourceSize.width > 0 && animatedImg.sourceSize.height > 0
                                                               ? Math.round(targetWidth / (animatedImg.sourceSize.width / animatedImg.sourceSize.height))
                                                               : 0))

                    visible: isVideo || isImage
                    Layout.preferredWidth: visible ? targetWidth : 0
                    Layout.preferredHeight: visible ? targetHeight : 0
                    Layout.topMargin: visible ? 4 : 0

                    AnimatedImage {
                        id: animatedImg
                        anchors.fill: parent
                        visible: !imgRoot.isVideo && attachRoot.attachment !== null && imgRoot.isImage
                        playing: visible && frameCount > 1 && Qt.application.state === Qt.ApplicationActive

                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                        source: visible && attachRoot.attachment ? attachRoot.attachment.imageUrl : ""
                        onStatusChanged: {
                            if (status == Image.Error) {
                                console.warn("image load error:", source)
                                source = "qrc:/icons/no-image.png"
                            }
                        }
                    }

                    YoutubePreviewCard {
                        anchors.fill: parent
                        visible: imgRoot.isVideo
                        youtubeId: imgRoot.youtubeId
                        videoTitle: attachRoot.attachment != null ? attachRoot.attachment.title : ""
                        watchUrl: imgRoot.youtubeWatchUrl
                        thumbUrl: imgRoot.youtubeThumbUrl
                        activeChannel: (typeof teamRoot === "undefined" || typeof channel === "undefined")
                                       ? true
                                       : (teamRoot != null && channel != null
                                          && navigationState.currentChannelId === channel.id
                                          && teamRoot.workspaceId === navigationState.teamId)
                    }
                }

                // Site name footer for link unfurl cards (e.g. "The Disk King")
                RowLayout {
                    id: siteFooterRow
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    spacing: 6
                    visible: attachRoot.isLinkCard && attachRoot.siteFooterLabel.length > 0

                    Image {
                        visible: !!attachRoot.attachment && attachRoot.attachment.serviceIcon.toString().length > 0
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                        Layout.alignment: Qt.AlignVCenter
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        source: visible ? "image://emoji/slack/" + attachRoot.attachment.serviceIcon : ""
                        sourceSize: Qt.size(14, 14)
                    }

                    Label {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        text: attachRoot.siteFooterLabel
                        color: Theme.secondary(palette)
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }

                // Standard footer / timestamp row for non-unfurl attachments
                RowLayout {
                    id: footerRow
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    spacing: 6
                    visible: !!attachRoot.attachment && (attachRoot.attachment.footer.length > 0 || attachRoot.attachment.ts > 0)

                    Image {
                        id: footerImage
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                        Layout.alignment: Qt.AlignVCenter
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        visible: !!attachRoot.attachment && attachRoot.attachment.footer_icon.toString().length > 0
                        source: visible ? "image://emoji/slack/" + attachRoot.attachment.footer_icon : ""
                        sourceSize: Qt.size(14, 14)
                    }

                    SlaqTextTooltips {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        font.pixelSize: 12
                        color: Theme.secondary(palette)
                        selectByMouse: attachRoot.selectionEnabled
                        chat: attachRoot.chatModel
                        text: attachRoot.attachment?.footer ?? ""
                        visible: text.length > 0
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.alignment: Qt.AlignVCenter
                        font.pixelSize: 12
                        color: Theme.secondary(palette)
                        text: attachRoot.attachment ? Qt.formatDateTime(attachRoot.attachment.ts, "dd MMM yyyy hh:mm") : ""
                        visible: !!attachRoot.attachment && attachRoot.attachment.ts > 0
                    }
                }
            }

            // Right-side square cover thumbnail (stays right next to the text within <= 600px card)
            Rectangle {
                id: thumbFrame
                visible: !imgRoot.isVideo && !imgRoot.isImage
                         && !!attachRoot.attachment && attachRoot.attachment.thumb_url.toString().length > 0
                Layout.preferredWidth: 104
                Layout.preferredHeight: 104
                Layout.margins: 8
                Layout.leftMargin: 0
                Layout.alignment: Qt.AlignVCenter
                radius: 6
                clip: true
                color: Theme.dark(palette) ? "#16181b" : "#e9ecf0"
                border.width: 1
                border.color: Theme.cardBorder(palette)

                Image {
                    id: thumbnail
                    anchors.fill: parent
                    anchors.margins: 1
                    asynchronous: true
                    fillMode: Image.PreserveAspectCrop
                    source: thumbFrame.visible && attachRoot.attachment
                            ? "image://emoji/slack/" + attachRoot.attachment.thumb_url
                            : ""
                    sourceSize: Qt.size(208, 208)
                }
            }
        }
    }
}
