#include "viewers/MarkdownTextWidget.h"
#include "core/MarkdownRenderer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace pv {

namespace {

class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(CodeEditor* editor)
        : QWidget(editor), m_editor(editor) {}

    QSize sizeHint() const override {
        return QSize(m_editor->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        m_editor->lineNumberAreaPaintEvent(event);
    }

private:
    CodeEditor* m_editor;
};

} // namespace

CodeEditor::CodeEditor(QWidget* parent)
    : QPlainTextEdit(parent) {
    m_lineNumberArea = new LineNumberArea(this);

    QFont mono(QStringLiteral("JetBrains Mono"));
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSize(11);
    setFont(mono);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 4);
    setFrameShape(QFrame::NoFrame);
    setLineWrapMode(QPlainTextEdit::WidgetWidth);

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);

    updateLineNumberAreaWidth(0);
    highlightCurrentLine();
}

void CodeEditor::setDarkTheme(bool dark) {
    m_darkTheme = dark;
    highlightCurrentLine();
    m_lineNumberArea->update();
}

int CodeEditor::lineNumberAreaWidth() const {
    int digits = 2;
    int maxNum = std::max(1, blockCount());
    while (maxNum >= 100) {
        maxNum /= 10;
        ++digits;
    }
    return 18 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void CodeEditor::updateLineNumberAreaWidth(int) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect& rect, int dy) {
    if (dy) {
        m_lineNumberArea->scroll(0, dy);
    } else {
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
    }
    if (rect.contains(viewport()->rect())) {
        updateLineNumberAreaWidth(0);
    }
}

void CodeEditor::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::highlightCurrentLine() {
    QList<QTextEdit::ExtraSelection> extraSelections;
    if (!isReadOnly()) {
        QTextEdit::ExtraSelection selection;
        selection.format.setBackground(m_darkTheme ? QColor(34, 38, 48) : QColor(244, 247, 252));
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = textCursor();
        selection.cursor.clearSelection();
        extraSelections.append(selection);
    }
    setExtraSelections(extraSelections);
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event) {
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), m_darkTheme ? QColor(28, 30, 36) : QColor(248, 250, 252));
    painter.setPen(m_darkTheme ? QColor(49, 53, 64) : QColor(226, 232, 240));
    painter.drawLine(m_lineNumberArea->width() - 1, event->rect().top(),
                     m_lineNumberArea->width() - 1, event->rect().bottom());

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    const QColor numColor = m_darkTheme ? QColor(115, 125, 145) : QColor(148, 163, 184);
    const QColor activeColor = m_darkTheme ? QColor(226, 232, 240) : QColor(51, 65, 85);
    const int curBlock = textCursor().blockNumber();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const QString number = QString::number(blockNumber + 1);
            painter.setPen(blockNumber == curBlock ? activeColor : numColor);
            painter.drawText(0, top, m_lineNumberArea->width() - 8, fontMetrics().height(),
                             Qt::AlignRight, number);
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

// --- MarkdownTextWidget ---

MarkdownTextWidget::MarkdownTextWidget(QWidget* parent)
    : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setHandleWidth(1);

    m_editor = new CodeEditor(m_splitter);
    m_preview = new QTextBrowser(m_splitter);
    m_preview->setOpenExternalLinks(true);
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->document()->setDocumentMargin(28);

    m_splitter->addWidget(m_editor);
    m_splitter->addWidget(m_preview);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 1);
    layout->addWidget(m_splitter);

    m_previewTimer.setSingleShot(true);
    m_previewTimer.setInterval(120);
    connect(&m_previewTimer, &QTimer::timeout, this, &MarkdownTextWidget::refreshMarkdownPreview);

    connect(m_editor, &QPlainTextEdit::textChanged, this, [this]() {
        if (m_isMarkdown && m_mdMode != MarkdownViewMode::Edit) {
            m_previewTimer.start();
        }
        emit statusInfoChanged(infoSummary());
    });
    connect(m_editor->document(), &QTextDocument::modificationChanged,
            this, &MarkdownTextWidget::modificationChanged);

    applyThemeStyles();
}

bool MarkdownTextWidget::loadFile(const QString& filePath, bool isMarkdown, QString* errorOut) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("无法读取文件: %1").arg(file.errorString());
        return false;
    }

    const QByteArray bytes = file.readAll();
    const QString text = QString::fromUtf8(bytes);

    m_filePath = filePath;
    m_isMarkdown = isMarkdown;

    const QFileInfo fi(filePath);
    m_preview->setSearchPaths({fi.absolutePath()});
    m_preview->document()->setBaseUrl(QUrl::fromLocalFile(fi.absolutePath() + QLatin1Char('/')));

    m_editor->blockSignals(true);
    m_editor->setPlainText(text);
    m_editor->document()->setModified(false);
    m_editor->blockSignals(false);

    if (m_isMarkdown) {
        setMarkdownMode(MarkdownViewMode::Preview);
        refreshMarkdownPreview();
    } else {
        m_editor->show();
        m_preview->hide();
    }

    emit modificationChanged(false);
    emit statusInfoChanged(infoSummary());
    return true;
}

bool MarkdownTextWidget::saveToFile(const QString& filePath, QString* errorOut) {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = QStringLiteral("无法写入文件: %1").arg(file.errorString());
        return false;
    }
    const QByteArray utf8 = m_editor->toPlainText().toUtf8();
    if (file.write(utf8) != utf8.size()) {
        if (errorOut) *errorOut = QStringLiteral("文件写入不完整");
        return false;
    }
    file.close();
    m_filePath = filePath;
    m_editor->document()->setModified(false);
    emit modificationChanged(false);
    emit statusInfoChanged(infoSummary());
    return true;
}

bool MarkdownTextWidget::saveInPlace(QString* errorOut) {
    if (m_filePath.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("没有目标文件路径");
        return false;
    }
    return saveToFile(m_filePath, errorOut);
}

bool MarkdownTextWidget::isModified() const {
    return m_editor->document()->isModified();
}

void MarkdownTextWidget::setMarkdownMode(MarkdownViewMode mode) {
    m_mdMode = mode;
    if (!m_isMarkdown) {
        m_editor->show();
        m_preview->hide();
        return;
    }

    switch (mode) {
    case MarkdownViewMode::Preview:
        refreshMarkdownPreview();
        m_editor->hide();
        m_preview->show();
        break;
    case MarkdownViewMode::Edit:
        m_preview->hide();
        m_editor->show();
        m_editor->setFocus();
        break;
    case MarkdownViewMode::Split:
        refreshMarkdownPreview();
        m_editor->show();
        m_preview->show();
        m_splitter->setSizes({width() / 2, width() / 2});
        break;
    }
    emit markdownModeChanged(mode);
    emit statusInfoChanged(infoSummary());
}

void MarkdownTextWidget::setDarkTheme(bool dark) {
    m_darkTheme = dark;
    m_editor->setDarkTheme(dark);
    applyThemeStyles();
    if (m_isMarkdown) {
        refreshMarkdownPreview();
    }
}

void MarkdownTextWidget::undo() {
    m_editor->undo();
}

void MarkdownTextWidget::redo() {
    m_editor->redo();
}

void MarkdownTextWidget::refreshMarkdownPreview() {
    const int scrollVal = m_preview->verticalScrollBar()->value();
    const QString html = renderMarkdownToHtml(m_editor->toPlainText(), m_darkTheme);
    m_preview->setHtml(html);
    m_preview->verticalScrollBar()->setValue(scrollVal);
}

void MarkdownTextWidget::applyThemeStyles() {
    if (m_darkTheme) {
        m_editor->setStyleSheet(QStringLiteral(
            "QPlainTextEdit { background: #18191d; color: #e5e7eb; selection-background-color: #2563eb; padding: 10px; }"));
        m_preview->setStyleSheet(QStringLiteral(
            "QTextBrowser { background: #18191d; color: #e5e7eb; }"));
        m_splitter->setStyleSheet(QStringLiteral("QSplitter::handle { background: #313540; }"));
    } else {
        m_editor->setStyleSheet(QStringLiteral(
            "QPlainTextEdit { background: #ffffff; color: #1f2328; selection-background-color: #bfdbfe; padding: 10px; }"));
        m_preview->setStyleSheet(QStringLiteral(
            "QTextBrowser { background: #ffffff; color: #1f2328; }"));
        m_splitter->setStyleSheet(QStringLiteral("QSplitter::handle { background: #e2e8f0; }"));
    }
}

QImage MarkdownTextWidget::captureForAnnotation() const {
    const qreal dpr = std::max(1.5, devicePixelRatioF());
    QWidget* target = (m_isMarkdown && m_mdMode != MarkdownViewMode::Edit && m_preview->isVisible())
        ? static_cast<QWidget*>(m_preview)
        : static_cast<QWidget*>(m_editor);

    const QSize sz = target->size().isEmpty() ? QSize(1200, 800) : target->size();
    QImage img(QSize(static_cast<int>(sz.width() * dpr), static_cast<int>(sz.height() * dpr)),
               QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(dpr);
    img.fill(m_darkTheme ? QColor(24, 25, 29) : Qt::white);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    target->render(&painter);
    painter.end();

    img.setDevicePixelRatio(1.0);
    return img;
}

QString MarkdownTextWidget::infoSummary() const {
    const int lines = m_editor->blockCount();
    const int chars = m_editor->toPlainText().size();
    QString prefix;
    if (m_isMarkdown) {
        switch (m_mdMode) {
        case MarkdownViewMode::Preview: prefix = QStringLiteral("Markdown 阅读"); break;
        case MarkdownViewMode::Edit:    prefix = QStringLiteral("Markdown 编辑"); break;
        case MarkdownViewMode::Split:   prefix = QStringLiteral("Markdown 分屏"); break;
        }
    } else {
        prefix = QStringLiteral("文本编辑");
    }
    return QStringLiteral("%1  ·  %2 行  ·  %3 字符%4")
        .arg(prefix)
        .arg(lines)
        .arg(chars)
        .arg(isModified() ? QStringLiteral("  ·  未保存") : QString());
}

void MarkdownTextWidget::setEditorText(const QString& text) {
    m_editor->setPlainText(text);
    if (m_isMarkdown) {
        refreshMarkdownPreview();
    }
}

QString MarkdownTextWidget::editorText() const {
    return m_editor->toPlainText();
}

} // namespace pv
