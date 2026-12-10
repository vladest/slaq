import QtQuick
import SlackComponents 1.0
import ".."

SlackText {
    id: slaqText
    verticalAlignment: Text.AlignVCenter
    wrapMode: Text.Wrap
    selectByMouse: true
    onLinkActivated: function(link) { handleLink(link) }
    onLinkHovered: function(link, x, y) {
        const mention = /^slaq:\/\/user\/([UW][A-Z0-9]+)$/.exec(link)
        if (mention && chat) {
            msgToolTip.close()
            mentionProfileCard.requestFor(slaqText, chat.mentionUser(mention[1]), x, y)
            return
        }
        mentionProfileCard.leave(slaqText)
        if (link !== "") {
            msgToolTip.text = link
            var coord = mapToItem(teamsSwipe, x, y)
            msgToolTip.x = coord.x - msgToolTip.width/2
            msgToolTip.y = coord.y - (msgToolTip.height + Theme.paddingLarge)
            msgToolTip.open()
        } else {
            msgToolTip.close()
        }
    }
    onImageHovered: function(imagelink, x, y) {
        if (imagelink.length <= 0) {
            msgToolTip.close()
            return
        }

        msgToolTip.text = imagelink.replace("image://emoji/", "")
        var coord = mapToItem(teamsSwipe, x, y)
        msgToolTip.x = coord.x - msgToolTip.width/2
        msgToolTip.y = coord.y - (slaqText.emojiHeight + msgToolTip.height + Theme.paddingSmall)
        msgToolTip.open()
    }
    itemFocusOnUnselect: messageInput
}

