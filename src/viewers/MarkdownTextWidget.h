#pragma once

#include <QImage>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QTextBrowser>
#include <QTimer>
#include <QWidget>

namespace pv {

enum class MarkdownViewMode {
    Preview,
    Edit,
    Split
};

class CodeEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit CodeEditor(QWidget* parent = nullptr);
    void setDarkTheme(bool dark);
    int lineNumberAreaWidth() const;
    void lineNumberAreaPaintEvent(QPaintEvent* event);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void highlightCurrentLine();
    void updateLineNumberArea(const QRect& rect, int dy);

private:
    QWidget* m_lineNumberArea = nullptr;
    bool m_darkTheme = false;
};

class MarkdownTextWidget : public QWidget {
    Q_OBJECT
public:
    explicit MarkdownTextWidget(QWidget* parent = nullptr);

    bool loadFile(const QString& filePath, bool isMarkdown, QString* errorOut = nullptr);
    bool saveToFile(const QString& filePath, QString* errorOut = nullptr);
    bool saveInPlace(QString* errorOut = nullptr);

    bool isMarkdown() const { return m_isMarkdown; }
    bool isModified() const;
    QString filePath() const { return m_filePath; }

    void setMarkdownMode(MarkdownViewMode mode);
    MarkdownViewMode markdownMode() const { return m_mdMode; }
    void setDarkTheme(bool dark);
    void undo();
    void redo();

    QImage captureForAnnotation() const;
    QString infoSummary() const;

    // Programmatic helper for E2E verification
    void setEditorText(const QString& text);
    QString editorText() const;

signals:
    void modificationChanged(bool modified);
    void statusInfoChanged(const QString& info);
    void markdownModeChanged(MarkdownViewMode mode);

private:
    void refreshMarkdownPreview();
    void applyThemeStyles();

    QSplitter* m_splitter = nullptr;
    CodeEditor* m_editor = nullptr;
    QTextBrowser* m_preview = nullptr;
    QTimer m_previewTimer;

    QString m_filePath;
    bool m_isMarkdown = false;
    MarkdownViewMode m_mdMode = MarkdownViewMode::Preview;
    bool m_darkTheme = false;
};

} // namespace pv
