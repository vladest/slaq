#include "richtextcomposer.h"
#include "slacksecurity.h"
#include "imagescache.h"
#include "spellchecker.h"
#include <QtConcurrentRun>

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextFragment>
#include <QTextList>
#include <QTextListFormat>
#include <QUrl>

namespace {

constexpr int InlineCodeProp = QTextFormat::UserProperty + 10;
constexpr int CodeBlockProp = QTextFormat::UserProperty + 11;
constexpr int BlockquoteProp = QTextFormat::UserProperty + 12;
constexpr int HeadingLevelProp = QTextFormat::UserProperty + 13;
constexpr int LinkUrlProp = QTextFormat::UserProperty + 14;
constexpr int CustomFontProp = QTextFormat::UserProperty + 15;
constexpr int CustomTextColorProp = QTextFormat::UserProperty + 16;
constexpr int CustomHighlightProp = QTextFormat::UserProperty + 17;

QString monospaceFontFamily()
{
    return QStringLiteral("monospace");
}

QColor codeBackgroundColor()
{
    const QPalette pal = QGuiApplication::palette();
    const bool dark = pal.color(QPalette::Window).lightness() < 128;
    return dark ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 18);
}

QColor codeForegroundColor()
{
    const QPalette pal = QGuiApplication::palette();
    const bool dark = pal.color(QPalette::Window).lightness() < 128;
    return dark ? QColor(QStringLiteral("#e8912d")) : QColor(QStringLiteral("#c7254e"));
}

QColor quoteBackgroundColor()
{
    const QPalette pal = QGuiApplication::palette();
    const bool dark = pal.color(QPalette::Window).lightness() < 128;
    return dark ? QColor(255, 255, 255, 14) : QColor(0, 0, 0, 10);
}

QColor linkColor()
{
    return QColor(QStringLiteral("#1d9bd1"));
}

QString wrapSlackSpan(const QString &text, const QString &marker)
{
    if (text.isEmpty()) {
        return text;
    }
    qsizetype lead = 0;
    while (lead < text.size() && text.at(lead).isSpace()) {
        ++lead;
    }
    qsizetype trail = text.size();
    while (trail > lead && text.at(trail - 1).isSpace()) {
        --trail;
    }
    if (lead >= trail) {
        return text;
    }
    return text.left(lead) + marker + text.mid(lead, trail - lead) + marker + text.mid(trail);
}

} // namespace

RichTextComposer::RichTextComposer(QObject *parent)
    : QObject(parent)
{
    m_writingTimer.setSingleShot(true);
    m_writingTimer.setInterval(450);
    connect(&m_writingTimer, &QTimer::timeout, this, &RichTextComposer::checkWriting);
    connect(this, &RichTextComposer::contentChanged, this, &RichTextComposer::scheduleWritingCheck);
    connect(SpellChecker::instance(), &SpellChecker::selectionChanged, this, &RichTextComposer::scheduleWritingCheck);
    connect(&m_spellingResult, &QFutureWatcherBase::finished, this, [this] {
        m_spellingPending = false;
        if (m_checkGeneration != m_draftGeneration) {
            if (!m_writingTimer.isActive() && !isEmpty())
                m_writingTimer.start();
            return;
        }
        m_writingIssue = m_spellingResult.result();
        emit writingIssueChanged();
    });
}

void RichTextComposer::setDocument(QQuickTextDocument *doc)
{
    if (m_quickDoc == doc) {
        return;
    }
    if (QTextDocument *oldDoc = textDocument()) {
        disconnect(oldDoc, nullptr, this, nullptr);
    }
    m_quickDoc = doc;
    if (QTextDocument *td = textDocument()) {
        connect(td, &QTextDocument::contentsChange, this, &RichTextComposer::onContentsChange);
        connect(td, &QTextDocument::contentsChanged, this, &RichTextComposer::onContentsChanged);
    }
    emit documentChanged();
    refreshStateFromCursor();
    emit contentChanged();
}

void RichTextComposer::setCursorPosition(int pos)
{
    if (m_cursorPosition == pos) {
        return;
    }
    m_cursorPosition = pos;
    if (m_hasPendingFormat && m_pendingPosition != pos) {
        m_hasPendingFormat = false;
        m_pendingFormat = QTextCharFormat();
    }
    emit cursorPositionChanged();
    refreshStateFromCursor();
}

void RichTextComposer::setSelectionStart(int pos)
{
    if (m_selectionStart == pos) {
        return;
    }
    m_selectionStart = pos;
    emit selectionStartChanged();
    refreshStateFromCursor();
}

void RichTextComposer::setSelectionEnd(int pos)
{
    if (m_selectionEnd == pos) {
        return;
    }
    m_selectionEnd = pos;
    emit selectionEndChanged();
    refreshStateFromCursor();
}

void RichTextComposer::setAccentColor(const QColor &color)
{
    const QColor normalized = color.isValid() ? color : QColor(Qt::transparent);
    if (m_accentColor == normalized) {
        return;
    }
    m_accentColor = normalized;
    emit accentColorChanged();
}

bool RichTextComposer::isEmpty() const
{
    QTextDocument *td = textDocument();
    return td == nullptr || td->toPlainText().trimmed().isEmpty();
}

QString RichTextComposer::plainText() const
{
    QTextDocument *td = textDocument();
    return td ? td->toPlainText() : QString();
}

QTextDocument *RichTextComposer::textDocument() const
{
    return m_quickDoc ? m_quickDoc->textDocument() : nullptr;
}

QTextCursor RichTextComposer::activeCursor() const
{
    QTextDocument *td = textDocument();
    if (!td) {
        return QTextCursor();
    }
    QTextCursor cursor(td);
    const int maxPos = qMax(0, td->characterCount() - 1);
    if (m_selectionStart != m_selectionEnd) {
        cursor.setPosition(qBound(0, m_selectionStart, maxPos));
        cursor.setPosition(qBound(0, m_selectionEnd, maxPos), QTextCursor::KeepAnchor);
    } else {
        cursor.setPosition(qBound(0, m_cursorPosition, maxPos));
    }
    return cursor;
}

void RichTextComposer::applyCharFormat(const QTextCharFormat &fmt)
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    QTextCursor cursor = activeCursor();
    if (cursor.hasSelection()) {
        m_applyingFormat = true;
        cursor.mergeCharFormat(fmt);
        m_applyingFormat = false;
        m_hasPendingFormat = false;
        refreshStateFromCursor();
    } else {
        if (!m_hasPendingFormat) {
            m_pendingFormat = cursor.charFormat();
        }
        m_pendingFormat.merge(fmt);
        m_hasPendingFormat = true;
        m_pendingPosition = m_cursorPosition;
        refreshStateFromCursor();
    }
}

void RichTextComposer::onContentsChange(int position, int charsRemoved, int charsAdded)
{
    if (m_applyingFormat) {
        return;
    }
    Q_UNUSED(charsRemoved)
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    if (m_hasPendingFormat && charsAdded > 0) {
        const int maxPos = qMax(0, td->characterCount() - 1);
        const int start = qBound(0, position, maxPos);
        const int end = qBound(start, position + charsAdded, maxPos);
        if (end > start) {
            m_applyingFormat = true;
            QTextCursor cursor(td);
            cursor.setPosition(start);
            cursor.setPosition(end, QTextCursor::KeepAnchor);
            cursor.setCharFormat(m_pendingFormat);
            m_applyingFormat = false;
        }
        m_hasPendingFormat = false;
        m_pendingFormat = QTextCharFormat();
    }
}

void RichTextComposer::onContentsChanged()
{
    emit contentChanged();
    refreshStateFromCursor();
}

void RichTextComposer::refreshStateFromCursor()
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }

    QTextCursor cursor = activeCursor();
    const QTextCharFormat cf = m_hasPendingFormat ? m_pendingFormat : cursor.charFormat();
    const QTextBlockFormat bf = cursor.blockFormat();
    QTextList *list = cursor.currentList();

    const bool newBold = cf.fontWeight() >= QFont::Bold;
    const bool newItalic = cf.fontItalic();
    const bool newUnderline = cf.fontUnderline() && !cf.isAnchor();
    const bool newStrike = cf.fontStrikeOut();
    const bool newInlineCode = cf.boolProperty(InlineCodeProp);
    const bool newCodeBlock = bf.boolProperty(CodeBlockProp);
    const bool newBlockquote = bf.boolProperty(BlockquoteProp);
    const bool newBullet = list && (list->format().style() == QTextListFormat::ListDisc
                                    || list->format().style() == QTextListFormat::ListCircle
                                    || list->format().style() == QTextListFormat::ListSquare);
    const bool newOrdered = list && list->format().style() == QTextListFormat::ListDecimal;
    const int newHeading = bf.intProperty(HeadingLevelProp);
    const QString newFont = cf.stringProperty(CustomFontProp);
    const QColor newTextColor = cf.boolProperty(CustomTextColorProp) ? cf.foreground().color() : QColor(Qt::transparent);
    const QColor newHighlight = cf.boolProperty(CustomHighlightProp) ? cf.background().color() : QColor(Qt::transparent);
    const QString linkUrl = cf.stringProperty(LinkUrlProp).isEmpty() ? cf.anchorHref() : cf.stringProperty(LinkUrlProp);
    const bool newHasLink = !linkUrl.isEmpty();
    const QString newLinkText = cursor.hasSelection() ? cursor.selectedText() : QString();

    if (m_bold != newBold || m_italic != newItalic || m_underline != newUnderline
        || m_strikeout != newStrike || m_inlineCode != newInlineCode
        || m_codeBlock != newCodeBlock || m_blockquote != newBlockquote
        || m_bulletList != newBullet || m_orderedList != newOrdered
        || m_headingLevel != newHeading || m_fontFamily != newFont
        || m_textColor != newTextColor || m_highlightColor != newHighlight
        || m_hasLink != newHasLink || m_currentLinkUrl != linkUrl
        || m_currentLinkText != newLinkText) {
        m_bold = newBold;
        m_italic = newItalic;
        m_underline = newUnderline;
        m_strikeout = newStrike;
        m_inlineCode = newInlineCode;
        m_codeBlock = newCodeBlock;
        m_blockquote = newBlockquote;
        m_bulletList = newBullet;
        m_orderedList = newOrdered;
        m_headingLevel = newHeading;
        m_fontFamily = newFont;
        m_textColor = newTextColor;
        m_highlightColor = newHighlight;
        m_hasLink = newHasLink;
        m_currentLinkUrl = linkUrl;
        m_currentLinkText = newLinkText;
        emit formattingChanged();
    }
}

void RichTextComposer::toggleBold()
{
    QTextCharFormat fmt;
    fmt.setFontWeight(m_bold ? QFont::Normal : QFont::Bold);
    applyCharFormat(fmt);
}

void RichTextComposer::toggleItalic()
{
    QTextCharFormat fmt;
    fmt.setFontItalic(!m_italic);
    applyCharFormat(fmt);
}

void RichTextComposer::toggleUnderline()
{
    QTextCharFormat fmt;
    fmt.setFontUnderline(!m_underline);
    applyCharFormat(fmt);
}

void RichTextComposer::toggleStrikeout()
{
    QTextCharFormat fmt;
    fmt.setFontStrikeOut(!m_strikeout);
    applyCharFormat(fmt);
}

void RichTextComposer::toggleInlineCode()
{
    const bool enable = !m_inlineCode;
    QTextCharFormat fmt;
    fmt.setProperty(InlineCodeProp, enable);
    if (enable) {
        fmt.setFontFamilies({monospaceFontFamily()});
        fmt.setBackground(QBrush(codeBackgroundColor()));
        fmt.setForeground(QBrush(codeForegroundColor()));
    } else {
        fmt.clearProperty(QTextFormat::FontFamilies);
        fmt.clearProperty(QTextFormat::FontFamily);
        fmt.clearBackground();
        fmt.clearForeground();
    }
    applyCharFormat(fmt);
}

void RichTextComposer::toggleCodeBlock()
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    QTextCursor cursor = activeCursor();
    const bool enable = !m_codeBlock;

    m_applyingFormat = true;
    cursor.beginEditBlock();
    if (QTextList *list = cursor.currentList()) {
        list->remove(cursor.block());
    }
    QTextBlockFormat bf = cursor.blockFormat();
    bf.setProperty(CodeBlockProp, enable);
    bf.setProperty(BlockquoteProp, false);
    bf.setProperty(HeadingLevelProp, 0);
    if (enable) {
        bf.setBackground(QBrush(codeBackgroundColor()));
        bf.setLeftMargin(12);
        bf.setRightMargin(12);
        bf.setTopMargin(4);
        bf.setBottomMargin(4);
    } else {
        bf.clearBackground();
        bf.setLeftMargin(0);
        bf.setRightMargin(0);
        bf.setTopMargin(0);
        bf.setBottomMargin(0);
    }
    cursor.setBlockFormat(bf);

    QTextCharFormat cf;
    if (enable) {
        cf.setFontFamilies({monospaceFontFamily()});
    } else {
        cf.clearProperty(QTextFormat::FontFamilies);
        cf.clearProperty(QTextFormat::FontFamily);
    }
    if (cursor.hasSelection()) {
        cursor.mergeCharFormat(cf);
    } else {
        QTextCursor blockCursor = cursor;
        blockCursor.select(QTextCursor::BlockUnderCursor);
        blockCursor.mergeCharFormat(cf);
    }
    cursor.endEditBlock();
    m_applyingFormat = false;
    refreshStateFromCursor();
}

void RichTextComposer::toggleBlockquote()
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    QTextCursor cursor = activeCursor();
    const bool enable = !m_blockquote;

    m_applyingFormat = true;
    cursor.beginEditBlock();
    if (QTextList *list = cursor.currentList()) {
        list->remove(cursor.block());
    }
    QTextBlockFormat bf = cursor.blockFormat();
    bf.setProperty(BlockquoteProp, enable);
    bf.setProperty(CodeBlockProp, false);
    if (enable) {
        bf.setLeftMargin(16);
        bf.setTopMargin(3);
        bf.setBottomMargin(3);
        bf.setBackground(QBrush(quoteBackgroundColor()));
    } else {
        bf.setLeftMargin(0);
        bf.setTopMargin(0);
        bf.setBottomMargin(0);
        bf.clearBackground();
    }
    cursor.setBlockFormat(bf);
    cursor.endEditBlock();
    m_applyingFormat = false;
    refreshStateFromCursor();
}

void RichTextComposer::toggleListStyle(int style)
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    QTextCursor cursor = activeCursor();
    const auto targetStyle = static_cast<QTextListFormat::Style>(style);

    m_applyingFormat = true;
    cursor.beginEditBlock();

    QTextList *existingList = cursor.currentList();
    if (existingList && existingList->format().style() == targetStyle) {
        // Remove block(s) from list
        const int startPos = cursor.selectionStart();
        const int endPos = cursor.selectionEnd();
        QTextBlock block = td->findBlock(startPos);
        while (block.isValid() && block.position() <= endPos) {
            if (QTextList *bl = block.textList()) {
                bl->remove(block);
            }
            QTextBlockFormat bf = block.blockFormat();
            bf.setIndent(0);
            bf.setLeftMargin(0);
            QTextCursor bc(block);
            bc.setBlockFormat(bf);
            if (block.position() + block.length() > endPos) {
                break;
            }
            block = block.next();
        }
    } else {
        QTextBlockFormat bf = cursor.blockFormat();
        bf.setProperty(CodeBlockProp, false);
        bf.setProperty(BlockquoteProp, false);
        bf.clearBackground();
        bf.setLeftMargin(0);
        cursor.setBlockFormat(bf);

        QTextListFormat listFmt;
        listFmt.setStyle(targetStyle);
        listFmt.setIndent(1);
        cursor.createList(listFmt);
    }

    cursor.endEditBlock();
    m_applyingFormat = false;
    refreshStateFromCursor();
}

void RichTextComposer::toggleBulletList()
{
    toggleListStyle(QTextListFormat::ListDisc);
}

void RichTextComposer::toggleOrderedList()
{
    toggleListStyle(QTextListFormat::ListDecimal);
}

void RichTextComposer::setHeadingLevel(int level)
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    level = qBound(0, level, 3);
    QTextCursor cursor = activeCursor();

    m_applyingFormat = true;
    cursor.beginEditBlock();
    QTextBlockFormat bf = cursor.blockFormat();
    bf.setProperty(HeadingLevelProp, level);
    bf.setTopMargin(level > 0 ? 6 : 0);
    bf.setBottomMargin(level > 0 ? 3 : 0);
    cursor.setBlockFormat(bf);

    QTextCharFormat cf;
    if (level == 1) {
        cf.setFontPointSize(17);
        cf.setFontWeight(QFont::Bold);
    } else if (level == 2) {
        cf.setFontPointSize(15);
        cf.setFontWeight(QFont::Bold);
    } else if (level == 3) {
        cf.setFontPointSize(13);
        cf.setFontWeight(QFont::DemiBold);
    } else {
        cf.clearProperty(QTextFormat::FontPointSize);
        cf.setFontWeight(QFont::Normal);
    }
    QTextCursor blockCursor = cursor;
    blockCursor.select(QTextCursor::BlockUnderCursor);
    blockCursor.mergeCharFormat(cf);
    cursor.endEditBlock();
    m_applyingFormat = false;

    if (!cursor.hasSelection()) {
        if (!m_hasPendingFormat) {
            m_pendingFormat = cursor.charFormat();
        }
        m_pendingFormat.merge(cf);
        m_hasPendingFormat = true;
        m_pendingPosition = m_cursorPosition;
    }
    refreshStateFromCursor();
}

void RichTextComposer::setFontFamily(const QString &family)
{
    QTextCharFormat fmt;
    if (family.isEmpty()) {
        fmt.clearProperty(QTextFormat::FontFamilies);
        fmt.clearProperty(QTextFormat::FontFamily);
        fmt.setProperty(CustomFontProp, QString());
    } else {
        fmt.setFontFamilies({family});
        fmt.setProperty(CustomFontProp, family);
    }
    applyCharFormat(fmt);
}

void RichTextComposer::setTextColor(const QColor &color)
{
    if (!color.isValid()) {
        clearTextColor();
        return;
    }
    QTextCharFormat fmt;
    fmt.setForeground(QBrush(color));
    fmt.setProperty(CustomTextColorProp, true);
    applyCharFormat(fmt);
}

void RichTextComposer::clearTextColor()
{
    QTextCharFormat fmt;
    fmt.clearForeground();
    fmt.setProperty(CustomTextColorProp, false);
    applyCharFormat(fmt);
}

void RichTextComposer::setHighlightColor(const QColor &color)
{
    if (!color.isValid()) {
        clearHighlightColor();
        return;
    }
    QTextCharFormat fmt;
    fmt.setBackground(QBrush(color));
    fmt.setProperty(CustomHighlightProp, true);
    applyCharFormat(fmt);
}

void RichTextComposer::clearHighlightColor()
{
    QTextCharFormat fmt;
    fmt.clearBackground();
    fmt.setProperty(CustomHighlightProp, false);
    applyCharFormat(fmt);
}

bool RichTextComposer::insertLink(const QString &url, const QString &label)
{
    QTextDocument *td = textDocument();
    if (!td) {
        return false;
    }
    QString trimmedUrl = url.trimmed();
    if (trimmedUrl.isEmpty()) {
        return false;
    }
    if (!trimmedUrl.contains(QStringLiteral("://"))
        && !trimmedUrl.startsWith(QStringLiteral("mailto:"), Qt::CaseInsensitive)) {
        trimmedUrl.prepend(QStringLiteral("https://"));
    }
    const QUrl parsed(trimmedUrl);
    if (!SlackSecurity::isSafeExternalUrl(parsed)) {
        return false;
    }

    QTextCursor cursor = activeCursor();
    const QString displayText = !label.trimmed().isEmpty()
                                    ? label.trimmed()
                                    : (cursor.hasSelection() ? cursor.selectedText() : trimmedUrl);

    QTextCharFormat linkFmt = cursor.charFormat();
    linkFmt.setAnchor(true);
    linkFmt.setAnchorHref(trimmedUrl);
    linkFmt.setProperty(LinkUrlProp, trimmedUrl);
    linkFmt.setForeground(QBrush(linkColor()));
    linkFmt.setFontUnderline(true);

    QTextCharFormat resetFmt;
    resetFmt.setAnchor(false);
    resetFmt.setAnchorHref(QString());
    resetFmt.setProperty(LinkUrlProp, QString());
    resetFmt.clearForeground();
    resetFmt.setFontUnderline(false);

    m_applyingFormat = true;
    cursor.beginEditBlock();
    cursor.insertText(displayText, linkFmt);
    const int afterLinkPos = cursor.position();
    cursor.insertText(QStringLiteral(" "), resetFmt);
    cursor.endEditBlock();
    m_applyingFormat = false;

    m_hasPendingFormat = false;
    emit cursorPositionRequested(afterLinkPos + 1);
    refreshStateFromCursor();
    return true;
}

void RichTextComposer::insertParagraphBreak()
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    QTextCursor cursor = activeCursor();
    m_applyingFormat = true;
    cursor.beginEditBlock();
    if (QTextList *list = cursor.currentList()) {
        cursor.insertBlock();
        list->remove(cursor.block());
    } else {
        cursor.insertBlock();
    }
    QTextBlockFormat bf;
    bf.setProperty(CodeBlockProp, false);
    bf.setProperty(BlockquoteProp, false);
    bf.setProperty(HeadingLevelProp, 0);
    cursor.setBlockFormat(bf);
    cursor.setCharFormat(QTextCharFormat());
    cursor.endEditBlock();
    m_applyingFormat = false;
    m_hasPendingFormat = false;
    emit cursorPositionRequested(cursor.position());
    refreshStateFromCursor();
}

void RichTextComposer::insertDivider()
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    QTextCursor cursor = activeCursor();
    m_applyingFormat = true;
    cursor.beginEditBlock();
    if (!cursor.atBlockStart()) {
        cursor.insertBlock();
    }
    cursor.insertText(QStringLiteral("──────────"));
    cursor.insertBlock();
    cursor.endEditBlock();
    m_applyingFormat = false;
    emit cursorPositionRequested(cursor.position());
    refreshStateFromCursor();
}

void RichTextComposer::clearFormatting()
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    QTextCursor cursor = activeCursor();
    m_applyingFormat = true;
    cursor.beginEditBlock();
    if (QTextList *list = cursor.currentList()) {
        list->remove(cursor.block());
    }
    QTextBlockFormat bf;
    cursor.setBlockFormat(bf);
    QTextCharFormat cf;
    if (cursor.hasSelection()) {
        cursor.setCharFormat(cf);
    } else {
        QTextCursor blockCursor = cursor;
        blockCursor.select(QTextCursor::BlockUnderCursor);
        blockCursor.setCharFormat(cf);
    }
    cursor.endEditBlock();
    m_applyingFormat = false;
    m_hasPendingFormat = false;
    m_pendingFormat = QTextCharFormat();
    setAccentColor(QColor(Qt::transparent));
    refreshStateFromCursor();
}

void RichTextComposer::insertTextAtCursor(const QString &text)
{
    QTextDocument *td = textDocument();
    if (!td || text.isEmpty()) {
        return;
    }
    QTextCursor cursor = activeCursor();
    m_applyingFormat = true;
    if (m_hasPendingFormat) {
        cursor.insertText(text, m_pendingFormat);
        m_hasPendingFormat = false;
    } else {
        cursor.insertText(text);
    }
    m_applyingFormat = false;
    emit cursorPositionRequested(cursor.position());
    refreshStateFromCursor();
}

bool RichTextComposer::completeEmoticon(const QString &typed)
{
    if (typed.size() != 1 || typed.front().isSpace() || m_inlineCode || m_codeBlock || m_hasLink)
        return false;
    QTextCursor cursor = activeCursor();
    if (cursor.isNull() || cursor.hasSelection() || cursor.atBlockStart())
        return false;

    const QString line = cursor.block().text();
    const int end = cursor.positionInBlock();
    int start = end;
    while (start > 0 && end - start < 8 && !line.at(start - 1).isSpace())
        --start;
    if (start == end || (start > 0 && !line.at(start - 1).isSpace()))
        return false;
    const auto emoji = ImagesCache::instance()->getEmojiByText(line.mid(start, end - start) + typed);
    if (!emoji)
        return false;

    cursor.setPosition(cursor.block().position() + start, QTextCursor::KeepAnchor);
    cursor.insertText(emoji->unified());
    emit cursorPositionRequested(cursor.position());
    return true;
}

void RichTextComposer::scheduleWritingCheck()
{
    ++m_draftGeneration;
    if (!m_writingIssue.isEmpty()) {
        m_writingIssue.clear();
        emit writingIssueChanged();
    }
    m_writingTimer.stop();
    if (!isEmpty())
        m_writingTimer.start();
}

void RichTextComposer::checkWriting()
{
    auto *doc = textDocument();
    if (!doc || m_spellingPending)
        return;
    m_writingIssue = firstGrammarIssue();
    if (!m_writingIssue.isEmpty()) {
        emit writingIssueChanged();
        return;
    }
    const auto languages = SpellChecker::instance()->selectedLanguages();
    if (languages.isEmpty())
        return;

    // Only capture prose words. Consume URLs, handles and identifiers as a unit.
    static const QRegularExpression tokens(QStringLiteral(
        R"(`[^`]*`|(?:\w+://|www\.|[@#])\S+|[\w.+-]+@[\w.-]+|:[\w+-]+:|\b([\p{L}\p{M}]+(?:['’][\p{L}\p{M}]+)*)\b|\w+)"),
        QRegularExpression::UseUnicodePropertiesOption);
    QStringList words;
    QHash<QString, int> positions;
    for (auto block = doc->begin(); block.isValid(); block = block.next()) {
        if (block.blockFormat().boolProperty(CodeBlockProp))
            continue;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto format = fragment.charFormat();
            if (format.isAnchor() || format.boolProperty(InlineCodeProp) || format.hasProperty(LinkUrlProp))
                continue;
            auto matches = tokens.globalMatch(fragment.text());
            while (matches.hasNext()) {
                const auto match = matches.next();
                if (!match.hasCaptured(1))
                    continue;
                const auto word = match.captured(1);
                if (!positions.contains(word)) {
                    words.append(word);
                    positions.insert(word, fragment.position() + match.capturedStart(1));
                }
            }
        }
    }
    if (words.isEmpty())
        return;
    m_spellingPending = true;
    m_checkGeneration = m_draftGeneration;
    m_spellingResult.setFuture(QtConcurrent::run([words, positions, languages, revision = doc->revision()] {
        auto issue = SpellChecker::check(words, languages);
        if (!issue.isEmpty()) {
            issue.insert("position", positions.value(issue.value("before").toString()));
            issue.insert("revision", revision);
        }
        return issue;
    }));
}

QVariantMap RichTextComposer::firstGrammarIssue() const
{
    const auto *doc = textDocument();
    if (!doc)
        return {};
    // Work within a formatting run so a correction preserves surrounding styles.
    static const QRegularExpression errors(QStringLiteral(
        R"(\b(?:(the|a|an|to|of|in|on|and|for|with|you|we|they)\h+\1|(we|they|you)\h+(is|was)|(he|she|it)\h+(are|have)|i\h+(am|have|will))\b)"),
        QRegularExpression::CaseInsensitiveOption);
    for (auto block = doc->begin(); block.isValid(); block = block.next()) {
        if (block.blockFormat().boolProperty(CodeBlockProp))
            continue;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto format = fragment.charFormat();
            if (format.isAnchor() || format.boolProperty(InlineCodeProp) || format.hasProperty(LinkUrlProp))
                continue;
            auto matches = errors.globalMatch(fragment.text());
            while (matches.hasNext()) {
                const auto match = matches.next();
                QString replacement;
                if (match.hasCaptured(1))
                    replacement = match.captured(1);
                else if (match.hasCaptured(2))
                    replacement = match.captured(2) + (match.captured(3).compare("was", Qt::CaseInsensitive) == 0 ? " were" : " are");
                else if (match.hasCaptured(4))
                    replacement = match.captured(4) + (match.captured(5).compare("are", Qt::CaseInsensitive) == 0 ? " is" : " has");
                else if (match.captured().startsWith(u'i'))
                    replacement = QStringLiteral("I") + match.captured().mid(1);
                else
                    continue;
                return {{"before", match.captured()}, {"after", replacement},
                        {"position", fragment.position() + match.capturedStart()}, {"revision", doc->revision()}};
            }
        }
    }
    return {};
}

void RichTextComposer::applyGrammarIssue(const QVariantMap &issue)
{
    auto *doc = textDocument();
    if (!doc || issue.isEmpty() || issue.value("revision").toInt() != doc->revision())
        return;
    const int start = issue.value("position").toInt();
    const QString original = issue.value("before").toString();
    if (start < 0 || original.isEmpty() || start + original.size() >= doc->characterCount())
        return;
    QTextCursor position = activeCursor();
    QTextCursor edit(doc);
    edit.setPosition(start);
    edit.setPosition(start + original.size(), QTextCursor::KeepAnchor);
    if (edit.selectedText() == original) {
        edit.insertText(issue.value("after").toString());
        emit cursorPositionRequested(position.position());
    }
}

int RichTextComposer::replaceNickAtCursor(const QString &nick)
{
    QTextDocument *td = textDocument();
    if (!td || nick.isEmpty()) {
        return m_cursorPosition;
    }
    const QString plain = td->toPlainText();
    const int curPos = qBound(0, m_cursorPosition, static_cast<int>(plain.size()));

    int tokenEnd = curPos;
    while (tokenEnd < plain.size() && !plain.at(tokenEnd).isSpace()) {
        ++tokenEnd;
    }
    int tokenStart = curPos;
    while (tokenStart > 0 && !plain.at(tokenStart - 1).isSpace()) {
        --tokenStart;
    }

    const QString replacement = QLatin1Char('@') + nick + QLatin1Char(' ');
    m_applyingFormat = true;
    QTextCursor cursor(td);
    cursor.setPosition(tokenStart);
    cursor.setPosition(tokenEnd, QTextCursor::KeepAnchor);
    cursor.insertText(replacement);
    const int newPos = cursor.position();
    m_applyingFormat = false;
    emit cursorPositionRequested(newPos);
    return newPos;
}

bool RichTextComposer::handleEnterInStructuredBlock()
{
    QTextDocument *td = textDocument();
    if (!td) {
        return false;
    }
    QTextCursor cursor = activeCursor();
    QTextList *list = cursor.currentList();
    if (list != nullptr) {
        const QString blockText = cursor.block().text();
        if (blockText.trimmed().isEmpty()) {
            // Empty list item -> exit list cleanly
            m_applyingFormat = true;
            cursor.beginEditBlock();
            list->remove(cursor.block());
            QTextBlockFormat bf = cursor.blockFormat();
            bf.setIndent(0);
            bf.setLeftMargin(0);
            cursor.setBlockFormat(bf);
            cursor.endEditBlock();
            m_applyingFormat = false;
            refreshStateFromCursor();
            return true;
        }
        // Continue list on new item
        m_applyingFormat = true;
        cursor.insertBlock();
        m_applyingFormat = false;
        emit cursorPositionRequested(cursor.position());
        refreshStateFromCursor();
        return true;
    }

    const QTextBlockFormat bf = cursor.blockFormat();
    if (bf.boolProperty(CodeBlockProp) || bf.boolProperty(BlockquoteProp)) {
        if (cursor.block().text().trimmed().isEmpty()) {
            // Empty trailing line in code block or quote -> exit block
            m_applyingFormat = true;
            cursor.beginEditBlock();
            QTextBlockFormat resetBf;
            cursor.setBlockFormat(resetBf);
            cursor.setCharFormat(QTextCharFormat());
            cursor.endEditBlock();
            m_applyingFormat = false;
            refreshStateFromCursor();
            return true;
        }
        m_applyingFormat = true;
        cursor.insertBlock();
        m_applyingFormat = false;
        emit cursorPositionRequested(cursor.position());
        refreshStateFromCursor();
        return true;
    }

    return false;
}

void RichTextComposer::loadSlackMarkdown(const QString &mrkdwn)
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    m_applyingFormat = true;
    m_hasPendingFormat = false;
    m_pendingFormat = QTextCharFormat();
    td->clear();

    QTextCursor cursor(td);
    const QStringList lines = mrkdwn.split(QLatin1Char('\n'));
    bool inCodeBlock = false;
    bool firstBlock = true;

    for (const QString &rawLine : lines) {
        if (rawLine.trimmed() == QLatin1String("```")) {
            inCodeBlock = !inCodeBlock;
            continue;
        }
        if (!firstBlock) {
            cursor.insertBlock();
        }
        firstBlock = false;

        if (inCodeBlock) {
            QTextBlockFormat bf;
            bf.setProperty(CodeBlockProp, true);
            bf.setBackground(QBrush(codeBackgroundColor()));
            bf.setLeftMargin(12);
            bf.setRightMargin(12);
            bf.setTopMargin(4);
            bf.setBottomMargin(4);
            cursor.setBlockFormat(bf);
            QTextCharFormat cf;
            cf.setFontFamilies({monospaceFontFamily()});
            cursor.insertText(rawLine, cf);
            continue;
        }

        if (rawLine.startsWith(QLatin1String("> "))) {
            QTextBlockFormat bf;
            bf.setProperty(BlockquoteProp, true);
            bf.setLeftMargin(16);
            bf.setTopMargin(3);
            bf.setBottomMargin(3);
            bf.setBackground(QBrush(quoteBackgroundColor()));
            cursor.setBlockFormat(bf);
            cursor.insertText(rawLine.mid(2), QTextCharFormat());
            continue;
        }

        cursor.setBlockFormat(QTextBlockFormat());
        cursor.insertText(rawLine, QTextCharFormat());
    }

    m_applyingFormat = false;
    emit cursorPositionRequested(cursor.position());
    emit contentChanged();
    refreshStateFromCursor();
}

void RichTextComposer::clearDocument()
{
    QTextDocument *td = textDocument();
    if (!td) {
        return;
    }
    m_applyingFormat = true;
    m_hasPendingFormat = false;
    m_pendingFormat = QTextCharFormat();
    td->clear();
    m_applyingFormat = false;
    setAccentColor(QColor(Qt::transparent));
    emit cursorPositionRequested(0);
    emit contentChanged();
    refreshStateFromCursor();
}

QString RichTextComposer::toSlackMarkdown() const
{
    QTextDocument *td = textDocument();
    if (!td) {
        return QString();
    }

    QStringList outLines;
    bool inCodeBlock = false;
    QTextList *currentOrderedList = nullptr;
    int orderedCounter = 0;

    for (QTextBlock block = td->begin(); block.isValid(); block = block.next()) {
        const QTextBlockFormat bf = block.blockFormat();
        const bool isCodeBlock = bf.boolProperty(CodeBlockProp);
        const bool isQuote = bf.boolProperty(BlockquoteProp);
        const int heading = bf.intProperty(HeadingLevelProp);
        QTextList *list = block.textList();

        if (isCodeBlock && !inCodeBlock) {
            outLines.append(QStringLiteral("```"));
            inCodeBlock = true;
        } else if (!isCodeBlock && inCodeBlock) {
            outLines.append(QStringLiteral("```"));
            inCodeBlock = false;
        }

        if (isCodeBlock) {
            outLines.append(block.text());
            continue;
        }

        QString line;
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid()) {
                continue;
            }
            QString text = frag.text();
            text.replace(QChar(QChar::LineSeparator), QLatin1Char('\n'));
            if (text.isEmpty()) {
                continue;
            }

            const QTextCharFormat cf = frag.charFormat();
            const QString url = cf.stringProperty(LinkUrlProp).isEmpty()
                                    ? cf.anchorHref()
                                    : cf.stringProperty(LinkUrlProp);
            if (!url.isEmpty()) {
                if (text.trimmed() == url) {
                    line.append(QStringLiteral("<%1>").arg(url));
                } else {
                    line.append(QStringLiteral("<%1|%2>").arg(url, text));
                }
                continue;
            }

            if (cf.boolProperty(InlineCodeProp)) {
                line.append(wrapSlackSpan(text, QStringLiteral("`")));
                continue;
            }

            QString formatted = text;
            const bool isBold = (cf.fontWeight() >= QFont::Bold) || (heading > 0);
            const bool isItalic = cf.fontItalic();
            const bool isStrike = cf.fontStrikeOut();
            if (isStrike) {
                formatted = wrapSlackSpan(formatted, QStringLiteral("~"));
            }
            if (isItalic) {
                formatted = wrapSlackSpan(formatted, QStringLiteral("_"));
            }
            if (isBold) {
                formatted = wrapSlackSpan(formatted, QStringLiteral("*"));
            }
            line.append(formatted);
        }

        if (list != nullptr) {
            const int indent = qMax(0, list->format().indent() - 1);
            const QString pad(indent * 2, QLatin1Char(' '));
            if (list->format().style() == QTextListFormat::ListDecimal) {
                if (currentOrderedList != list) {
                    currentOrderedList = list;
                    orderedCounter = 0;
                }
                ++orderedCounter;
                outLines.append(pad + QString::number(orderedCounter) + QStringLiteral(". ") + line);
            } else {
                currentOrderedList = nullptr;
                orderedCounter = 0;
                outLines.append(pad + QStringLiteral("• ") + line);
            }
        } else {
            currentOrderedList = nullptr;
            orderedCounter = 0;
            if (isQuote) {
                outLines.append(QStringLiteral("> ") + line);
            } else {
                outLines.append(line);
            }
        }
    }

    if (inCodeBlock) {
        outLines.append(QStringLiteral("```"));
    }

    // Trim trailing completely empty lines
    while (!outLines.isEmpty() && outLines.last().trimmed().isEmpty()) {
        outLines.removeLast();
    }

    return outLines.join(QLatin1Char('\n'));
}

QString RichTextComposer::toSlackBlocksJson() const
{
    QTextDocument *td = textDocument();
    if (!td) {
        return QString();
    }
    const QString plain = td->toPlainText();
    if (plain.trimmed().isEmpty() || plain.startsWith(QLatin1String("/me "))) {
        return QString();
    }

    // Slack resolves manually typed mentions, channels and labeled links in mrkdwn.
    // A rich_text text element would display these tokens literally.
    static const QRegularExpression rawMentionRe(QStringLiteral("(^|\\s)[@#][A-Za-z0-9._-]+"));
    static const QRegularExpression labeledLinkRe(
        QStringLiteral(R"(<(?:https?://|mailto:)[^<>|\s]+\|[^<>\n]+>)"),
        QRegularExpression::CaseInsensitiveOption);
    if (rawMentionRe.match(plain).hasMatch() || labeledLinkRe.match(plain).hasMatch()) {
        return QString();
    }

    bool hasRichStructure = false;
    QJsonArray richElements;

    QJsonArray pendingSectionElements;
    auto flushSection = [&]() {
        if (!pendingSectionElements.isEmpty()) {
            QJsonObject sec;
            sec.insert(QStringLiteral("type"), QStringLiteral("rich_text_section"));
            sec.insert(QStringLiteral("elements"), pendingSectionElements);
            richElements.append(sec);
            pendingSectionElements = QJsonArray();
        }
    };

    QTextList *activeList = nullptr;
    QString activeListStyle;
    int activeListIndent = 0;
    QJsonArray pendingListItems;
    auto flushList = [&]() {
        if (!pendingListItems.isEmpty()) {
            QJsonObject listObj;
            listObj.insert(QStringLiteral("type"), QStringLiteral("rich_text_list"));
            listObj.insert(QStringLiteral("style"), activeListStyle);
            if (activeListIndent > 0) {
                listObj.insert(QStringLiteral("indent"), activeListIndent);
            }
            listObj.insert(QStringLiteral("elements"), pendingListItems);
            richElements.append(listObj);
            pendingListItems = QJsonArray();
            activeList = nullptr;
        }
    };

    QStringList pendingCodeLines;
    auto flushCode = [&]() {
        if (!pendingCodeLines.isEmpty()) {
            QJsonObject textEl;
            textEl.insert(QStringLiteral("type"), QStringLiteral("text"));
            textEl.insert(QStringLiteral("text"), pendingCodeLines.join(QLatin1Char('\n')));
            QJsonObject pre;
            pre.insert(QStringLiteral("type"), QStringLiteral("rich_text_preformatted"));
            pre.insert(QStringLiteral("elements"), QJsonArray{textEl});
            richElements.append(pre);
            pendingCodeLines.clear();
        }
    };

    QJsonArray pendingQuoteElements;
    auto flushQuote = [&]() {
        if (!pendingQuoteElements.isEmpty()) {
            QJsonObject quoteObj;
            quoteObj.insert(QStringLiteral("type"), QStringLiteral("rich_text_quote"));
            quoteObj.insert(QStringLiteral("elements"), pendingQuoteElements);
            richElements.append(quoteObj);
            pendingQuoteElements = QJsonArray();
        }
    };

    auto buildBlockInlineElements = [&](const QTextBlock &block, int heading) -> QJsonArray {
        QJsonArray els;
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid()) {
                continue;
            }
            QString text = frag.text();
            text.replace(QChar(QChar::LineSeparator), QLatin1Char('\n'));
            if (text.isEmpty()) {
                continue;
            }
            const QTextCharFormat cf = frag.charFormat();
            const QString url = cf.stringProperty(LinkUrlProp).isEmpty()
                                    ? cf.anchorHref()
                                    : cf.stringProperty(LinkUrlProp);

            QJsonObject styleObj;
            if (cf.fontWeight() >= QFont::Bold || heading > 0) {
                styleObj.insert(QStringLiteral("bold"), true);
            }
            if (cf.fontItalic()) {
                styleObj.insert(QStringLiteral("italic"), true);
            }
            if (cf.fontStrikeOut()) {
                styleObj.insert(QStringLiteral("strike"), true);
            }
            if (cf.boolProperty(InlineCodeProp)) {
                styleObj.insert(QStringLiteral("code"), true);
            }
            if (!styleObj.isEmpty() || !url.isEmpty()) {
                hasRichStructure = true;
            }

            if (!url.isEmpty()) {
                QJsonObject linkEl;
                linkEl.insert(QStringLiteral("type"), QStringLiteral("link"));
                linkEl.insert(QStringLiteral("url"), url);
                if (text.trimmed() != url) {
                    linkEl.insert(QStringLiteral("text"), text);
                }
                if (!styleObj.isEmpty()) {
                    linkEl.insert(QStringLiteral("style"), styleObj);
                }
                els.append(linkEl);
            } else {
                QJsonObject textEl;
                textEl.insert(QStringLiteral("type"), QStringLiteral("text"));
                textEl.insert(QStringLiteral("text"), text);
                if (!styleObj.isEmpty()) {
                    textEl.insert(QStringLiteral("style"), styleObj);
                }
                els.append(textEl);
            }
        }
        return els;
    };

    for (QTextBlock block = td->begin(); block.isValid(); block = block.next()) {
        const QTextBlockFormat bf = block.blockFormat();
        const bool isCodeBlock = bf.boolProperty(CodeBlockProp);
        const bool isQuote = bf.boolProperty(BlockquoteProp);
        const int heading = bf.intProperty(HeadingLevelProp);
        QTextList *list = block.textList();

        if (isCodeBlock) {
            hasRichStructure = true;
            flushSection();
            flushList();
            flushQuote();
            pendingCodeLines.append(block.text());
            continue;
        }
        flushCode();

        if (list != nullptr) {
            hasRichStructure = true;
            flushSection();
            flushQuote();
            const QString style = (list->format().style() == QTextListFormat::ListDecimal)
                                      ? QStringLiteral("ordered")
                                      : QStringLiteral("bullet");
            const int indent = qMax(0, list->format().indent() - 1);
            if (activeList != list || activeListStyle != style || activeListIndent != indent) {
                flushList();
                activeList = list;
                activeListStyle = style;
                activeListIndent = indent;
            }
            QJsonArray itemEls = buildBlockInlineElements(block, heading);
            if (itemEls.isEmpty()) {
                QJsonObject sp;
                sp.insert(QStringLiteral("type"), QStringLiteral("text"));
                sp.insert(QStringLiteral("text"), QStringLiteral(" "));
                itemEls.append(sp);
            }
            QJsonObject itemSec;
            itemSec.insert(QStringLiteral("type"), QStringLiteral("rich_text_section"));
            itemSec.insert(QStringLiteral("elements"), itemEls);
            pendingListItems.append(itemSec);
            continue;
        }
        flushList();

        if (isQuote) {
            hasRichStructure = true;
            flushSection();
            QJsonArray qEls = buildBlockInlineElements(block, heading);
            if (!pendingQuoteElements.isEmpty()) {
                QJsonObject nl;
                nl.insert(QStringLiteral("type"), QStringLiteral("text"));
                nl.insert(QStringLiteral("text"), QStringLiteral("\n"));
                pendingQuoteElements.append(nl);
            }
            for (const QJsonValue &v : qEls) {
                pendingQuoteElements.append(v);
            }
            continue;
        }
        flushQuote();

        QJsonArray secEls = buildBlockInlineElements(block, heading);
        if (!pendingSectionElements.isEmpty()) {
            QJsonObject nl;
            nl.insert(QStringLiteral("type"), QStringLiteral("text"));
            nl.insert(QStringLiteral("text"), QStringLiteral("\n"));
            pendingSectionElements.append(nl);
        }
        for (const QJsonValue &v : secEls) {
            pendingSectionElements.append(v);
        }
    }

    flushCode();
    flushList();
    flushQuote();
    flushSection();

    if (!hasRichStructure || richElements.isEmpty()) {
        return QString();
    }

    QJsonObject richBlock;
    richBlock.insert(QStringLiteral("type"), QStringLiteral("rich_text"));
    richBlock.insert(QStringLiteral("elements"), richElements);

    return QString::fromUtf8(QJsonDocument(QJsonArray{richBlock}).toJson(QJsonDocument::Compact));
}

QString RichTextComposer::pasteImageFromClipboard()
{
    const QClipboard *cb = QGuiApplication::clipboard();
    if (!cb) {
        return QString();
    }
    const QImage img = cb->image();
    if (img.isNull()) {
        return QString();
    }
    const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                            + QStringLiteral("/paste_uploads");
    QDir dir(dirPath);
    if (!dir.exists()) {
        dir.mkpath(dirPath);
    }
    const QString fileName = QStringLiteral("pasted_%1.png")
                                 .arg(QDateTime::currentMSecsSinceEpoch());
    const QString fullPath = dir.filePath(fileName);
    if (!img.save(fullPath, "PNG")) {
        return QString();
    }
    return fullPath;
}

QString RichTextComposer::toLocalFilePath(const QString &filePathOrUrl) const
{
    if (filePathOrUrl.startsWith(QLatin1String("file:"))) {
        return QUrl(filePathOrUrl).toLocalFile();
    }
    return filePathOrUrl;
}

QString RichTextComposer::toFileUrl(const QString &filePathOrUrl) const
{
    if (filePathOrUrl.startsWith(QLatin1String("file:"))) {
        return filePathOrUrl;
    }
    return QUrl::fromLocalFile(filePathOrUrl).toString();
}

QString RichTextComposer::fileNameForPath(const QString &filePathOrUrl) const
{
    const QFileInfo fi(toLocalFilePath(filePathOrUrl));
    return fi.fileName();
}

QString RichTextComposer::mediaCategory(const QString &filePathOrUrl) const
{
    const QString ext = QFileInfo(toLocalFilePath(filePathOrUrl)).suffix().toLower();
    static const QStringList imageExts = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("bmp"),
        QStringLiteral("svg")
    };
    static const QStringList videoExts = {
        QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("webm"),
        QStringLiteral("mkv"), QStringLiteral("avi"), QStringLiteral("m4v"),
        QStringLiteral("ogv")
    };
    if (imageExts.contains(ext)) {
        return QStringLiteral("image");
    }
    if (videoExts.contains(ext)) {
        return QStringLiteral("video");
    }
    return QStringLiteral("file");
}
