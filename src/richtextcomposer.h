#pragma once

#include <QColor>
#include <QObject>
#include <QFutureWatcher>
#include <QTimer>
#include <QPointer>
#include <QQuickTextDocument>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QTextCharFormat>
#include <QTextDocument>

class RichTextComposer : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition WRITE setCursorPosition NOTIFY cursorPositionChanged)
    Q_PROPERTY(int selectionStart READ selectionStart WRITE setSelectionStart NOTIFY selectionStartChanged)
    Q_PROPERTY(int selectionEnd READ selectionEnd WRITE setSelectionEnd NOTIFY selectionEndChanged)

    Q_PROPERTY(bool bold READ bold NOTIFY formattingChanged)
    Q_PROPERTY(bool italic READ italic NOTIFY formattingChanged)
    Q_PROPERTY(bool underline READ underline NOTIFY formattingChanged)
    Q_PROPERTY(bool strikeout READ strikeout NOTIFY formattingChanged)
    Q_PROPERTY(bool inlineCode READ inlineCode NOTIFY formattingChanged)
    Q_PROPERTY(bool codeBlock READ codeBlock NOTIFY formattingChanged)
    Q_PROPERTY(bool blockquote READ blockquote NOTIFY formattingChanged)
    Q_PROPERTY(bool bulletList READ bulletList NOTIFY formattingChanged)
    Q_PROPERTY(bool orderedList READ orderedList NOTIFY formattingChanged)
    Q_PROPERTY(int headingLevel READ headingLevel NOTIFY formattingChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY formattingChanged)
    Q_PROPERTY(QColor textColor READ textColor NOTIFY formattingChanged)
    Q_PROPERTY(QColor highlightColor READ highlightColor NOTIFY formattingChanged)
    Q_PROPERTY(QColor accentColor READ accentColor WRITE setAccentColor NOTIFY accentColorChanged)
    Q_PROPERTY(bool hasLink READ hasLink NOTIFY formattingChanged)
    Q_PROPERTY(QString currentLinkUrl READ currentLinkUrl NOTIFY formattingChanged)
    Q_PROPERTY(QString currentLinkText READ currentLinkText NOTIFY formattingChanged)
    Q_PROPERTY(QVariantMap writingIssue READ writingIssue NOTIFY writingIssueChanged)
    Q_PROPERTY(bool isEmpty READ isEmpty NOTIFY contentChanged)
    Q_PROPERTY(QString plainText READ plainText NOTIFY contentChanged)

public:
    explicit RichTextComposer(QObject *parent = nullptr);

    QQuickTextDocument *document() const { return m_quickDoc; }
    void setDocument(QQuickTextDocument *doc);

    int cursorPosition() const { return m_cursorPosition; }
    void setCursorPosition(int pos);

    int selectionStart() const { return m_selectionStart; }
    void setSelectionStart(int pos);

    int selectionEnd() const { return m_selectionEnd; }
    void setSelectionEnd(int pos);

    bool bold() const { return m_bold; }
    bool italic() const { return m_italic; }
    bool underline() const { return m_underline; }
    bool strikeout() const { return m_strikeout; }
    bool inlineCode() const { return m_inlineCode; }
    bool codeBlock() const { return m_codeBlock; }
    bool blockquote() const { return m_blockquote; }
    bool bulletList() const { return m_bulletList; }
    bool orderedList() const { return m_orderedList; }
    int headingLevel() const { return m_headingLevel; }
    QString fontFamily() const { return m_fontFamily; }
    QColor textColor() const { return m_textColor; }
    QColor highlightColor() const { return m_highlightColor; }
    QColor accentColor() const { return m_accentColor; }
    void setAccentColor(const QColor &color);
    bool hasLink() const { return m_hasLink; }
    QString currentLinkUrl() const { return m_currentLinkUrl; }
    QString currentLinkText() const { return m_currentLinkText; }
    bool isEmpty() const;
    QString plainText() const;

    // Formatting commands
    Q_INVOKABLE void toggleBold();
    Q_INVOKABLE void toggleItalic();
    Q_INVOKABLE void toggleUnderline();
    Q_INVOKABLE void toggleStrikeout();
    Q_INVOKABLE void toggleInlineCode();
    Q_INVOKABLE void toggleCodeBlock();
    Q_INVOKABLE void toggleBlockquote();
    Q_INVOKABLE void toggleBulletList();
    Q_INVOKABLE void toggleOrderedList();
    Q_INVOKABLE void setHeadingLevel(int level);
    Q_INVOKABLE void setFontFamily(const QString &family);
    Q_INVOKABLE void setTextColor(const QColor &color);
    Q_INVOKABLE void clearTextColor();
    Q_INVOKABLE void setHighlightColor(const QColor &color);
    Q_INVOKABLE void clearHighlightColor();
    Q_INVOKABLE bool insertLink(const QString &url, const QString &label = QString());
    Q_INVOKABLE void insertParagraphBreak();
    Q_INVOKABLE void insertDivider();
    Q_INVOKABLE void clearFormatting();
    Q_INVOKABLE void insertTextAtCursor(const QString &text);
    Q_INVOKABLE int replaceNickAtCursor(const QString &nick);
    Q_INVOKABLE bool completeEmoticon(const QString &typed);
    QVariantMap writingIssue() const { return m_writingIssue; }
    Q_INVOKABLE QVariantMap firstGrammarIssue() const;
    Q_INVOKABLE void applyGrammarIssue(const QVariantMap &issue);
    Q_INVOKABLE bool handleEnterInStructuredBlock();
    Q_INVOKABLE void loadSlackMarkdown(const QString &mrkdwn);
    Q_INVOKABLE void clearDocument();

    // Serialization & media helpers
    Q_INVOKABLE QString toSlackMarkdown() const;
    Q_INVOKABLE QString toSlackBlocksJson() const;
    Q_INVOKABLE QString pasteImageFromClipboard();
    Q_INVOKABLE QString mediaCategory(const QString &filePathOrUrl) const;
    Q_INVOKABLE QString fileNameForPath(const QString &filePathOrUrl) const;
    Q_INVOKABLE QString toLocalFilePath(const QString &filePathOrUrl) const;
    Q_INVOKABLE QString toFileUrl(const QString &filePathOrUrl) const;

signals:
    void writingIssueChanged();
    void documentChanged();
    void cursorPositionChanged();
    void selectionStartChanged();
    void selectionEndChanged();
    void formattingChanged();
    void accentColorChanged();
    void contentChanged();
    void cursorPositionRequested(int pos);

private slots:
    void onContentsChange(int position, int charsRemoved, int charsAdded);
    void onContentsChanged();

private:
    void scheduleWritingCheck();
    void checkWriting();
    QTimer m_writingTimer;
    QFutureWatcher<QVariantMap> m_spellingResult;
    quint64 m_draftGeneration = 0;
    bool m_spellingPending = false;
    quint64 m_checkGeneration = 0;
    QVariantMap m_writingIssue;
    QTextDocument *textDocument() const;
    QTextCursor activeCursor() const;
    void applyCharFormat(const QTextCharFormat &fmt);
    void toggleListStyle(int style);
    void refreshStateFromCursor();

    QPointer<QQuickTextDocument> m_quickDoc;
    int m_cursorPosition { 0 };
    int m_selectionStart { 0 };
    int m_selectionEnd { 0 };

    bool m_bold { false };
    bool m_italic { false };
    bool m_underline { false };
    bool m_strikeout { false };
    bool m_inlineCode { false };
    bool m_codeBlock { false };
    bool m_blockquote { false };
    bool m_bulletList { false };
    bool m_orderedList { false };
    int m_headingLevel { 0 };
    QString m_fontFamily;
    QColor m_textColor { Qt::transparent };
    QColor m_highlightColor { Qt::transparent };
    QColor m_accentColor { Qt::transparent };
    bool m_hasLink { false };
    QString m_currentLinkUrl;
    QString m_currentLinkText;

    bool m_applyingFormat { false };
    bool m_hasPendingFormat { false };
    int m_pendingPosition { -1 };
    QTextCharFormat m_pendingFormat;
};
