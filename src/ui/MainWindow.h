#pragma once

#include "annotation/AnnotationCanvas.h"
#include "core/FileType.h"
#include "viewers/ImageViewerWidget.h"
#include "viewers/MarkdownTextWidget.h"
#include "viewers/Model3DWidget.h"
#include "viewers/PdfViewerWidget.h"

#include <QButtonGroup>
#include <QFrame>
#include <QLabel>
#include <QMainWindow>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QVector>

namespace pv {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

    bool openFile(const QString& filePath);
    void openWhiteboard();

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void onOpenDialog();
    void onNewWhiteboard();
    void onNavigatePrev();
    void onNavigateNext();
    void onEnterAnnotation();
    void onExitAnnotation();
    void onSave();
    void onSaveAs();
    void onCopyCompositeToClipboard();
    void onPasteFromClipboard();
    void onToggleTheme();
    void onToggleMinimalChrome();
    void onZoomIn();
    void onZoomOut();
    void onZoomFit();
    void onZoomActual();
    void onPickCustomColor();

private:
    void buildUi();
    void buildTopBar();
    void buildAnnotationBar();
    void buildStatusBar();
    void setupShortcuts();
    void applyTheme();
    void selectAnnotationTool(AnnotationTool tool, const QString& label = {});
    void adjustStrokeWidth(int delta);
    void refreshIcons();
    void refreshModeUi();
    void updateWindowTitle();
    void updateStatusInfo(const QString& text = {});
    void showTransientStatus(const QString& msg);
    bool confirmDiscardIfNeeded();
    bool saveAnnotationPngWithDialog();
    QString suggestedAnnotatedPngPath() const;
    QImage captureCurrentViewImage();

    // Central view stack
    QStackedWidget* m_stack = nullptr;
    ImageViewerWidget* m_imageViewer = nullptr;
    Model3DWidget* m_model3dViewer = nullptr;
    PdfViewerWidget* m_pdfViewer = nullptr;
    MarkdownTextWidget* m_textViewer = nullptr;
    AnnotationCanvas* m_canvas = nullptr;

    // Chrome bars
    QFrame* m_topBar = nullptr;
    QFrame* m_annotBar = nullptr;
    QFrame* m_statusBarFrame = nullptr;

    // Top bar controls
    QToolButton* m_btnOpen = nullptr;
    QToolButton* m_btnWhiteboard = nullptr;
    QToolButton* m_btnPrev = nullptr;
    QToolButton* m_btnNext = nullptr;

    // Context controls on top bar
    QWidget* m_imageContextGroup = nullptr;
    QToolButton* m_btnRotate = nullptr;
    QToolButton* m_btnPlayPause = nullptr;

    QWidget* m_model3dContextGroup = nullptr;
    QToolButton* m_btnIso = nullptr;
    QToolButton* m_btnFront = nullptr;
    QToolButton* m_btnTop = nullptr;
    QToolButton* m_btnRight = nullptr;
    QToolButton* m_btnWireframe = nullptr;
    QToolButton* m_btnGrid = nullptr;

    QWidget* m_pdfContextGroup = nullptr;
    QToolButton* m_btnPdfPrev = nullptr;
    QSpinBox* m_pdfPageSpin = nullptr;
    QLabel* m_pdfTotalLabel = nullptr;
    QToolButton* m_btnPdfNext = nullptr;

    QWidget* m_mdContextGroup = nullptr;
    QToolButton* m_btnMdPreview = nullptr;
    QToolButton* m_btnMdSplit = nullptr;
    QToolButton* m_btnMdEdit = nullptr;

    // Right side actions on top bar
    QToolButton* m_btnAnnotate = nullptr;
    QToolButton* m_btnExitAnnotate = nullptr;
    QToolButton* m_btnCopyPng = nullptr;
    QToolButton* m_btnSave = nullptr;
    QToolButton* m_btnTheme = nullptr;

    // Annotation toolbar controls
    QButtonGroup* m_toolGroup = nullptr;
    QVector<QPair<AnnotationTool, QToolButton*>> m_toolButtons;
    QVector<QPair<QColor, QToolButton*>> m_colorButtons;
    QToolButton* m_btnCustomColor = nullptr;
    QSpinBox* m_widthSpin = nullptr;
    QToolButton* m_btnUndo = nullptr;
    QToolButton* m_btnRedo = nullptr;
    QToolButton* m_btnApplyCrop = nullptr;
    QToolButton* m_btnPaste = nullptr;
    QToolButton* m_btnClearAnnot = nullptr;

    // Status bar labels
    QLabel* m_statusLeft = nullptr;
    QLabel* m_statusCenter = nullptr;
    QLabel* m_statusRight = nullptr;

    // App state
    QString m_currentFilePath;
    QStringList m_siblingFiles;
    int m_siblingIndex = -1;
    FileKind m_fileKind = FileKind::Whiteboard;
    bool m_annotating = true;
    bool m_darkTheme = true;
    bool m_minimalChrome = false;
};

} // namespace pv
