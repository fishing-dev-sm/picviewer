#include "ui/MainWindow.h"
#include "ui/Icons.h"
#include "ui/Theme.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QColorDialog>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMimeData>
#include <QShortcut>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace pv {

namespace {

QFrame* makeVDivider(QWidget* parent) {
    auto* f = new QFrame(parent);
    f->setObjectName(QStringLiteral("Separator"));
    f->setFrameShape(QFrame::VLine);
    return f;
}

QToolButton* makeBtn(const QString& text, const QString& tip, QWidget* parent, bool checkable = false) {
    auto* b = new QToolButton(parent);
    b->setText(text);
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setAutoRaise(false);
    b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    b->setCursor(Qt::PointingHandCursor);
    b->setMinimumHeight(28);
    return b;
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setAcceptDrops(true);
    resize(1180, 780);
    setMinimumSize(640, 460);

    buildUi();
    setupShortcuts();

    applyTheme();
    openWhiteboard();
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    buildTopBar();
    buildAnnotationBar();

    m_stack = new QStackedWidget(central);
    m_imageViewer = new ImageViewerWidget(m_stack);
    m_model3dViewer = new Model3DWidget(m_stack);
    m_pdfViewer = new PdfViewerWidget(m_stack);
    m_textViewer = new MarkdownTextWidget(m_stack);
    m_canvas = new AnnotationCanvas(m_stack);

    m_stack->addWidget(m_imageViewer);   // 0
    m_stack->addWidget(m_model3dViewer); // 1
    m_stack->addWidget(m_pdfViewer);     // 2
    m_stack->addWidget(m_textViewer);    // 3
    m_stack->addWidget(m_canvas);        // 4

    buildStatusBar();

    rootLayout->addWidget(m_topBar);
    rootLayout->addWidget(m_annotBar);
    rootLayout->addWidget(m_stack, 1);
    rootLayout->addWidget(m_statusBarFrame);
    setCentralWidget(central);

    // Wire viewer signals
    connect(m_imageViewer, &ImageViewerWidget::zoomChanged, this, [this](qreal z) {
        m_statusRight->setText(QStringLiteral("%1%").arg(qRound(z * 100)));
    });
    connect(m_imageViewer, &ImageViewerWidget::statusInfoChanged, this, [this](const QString& info) {
        updateStatusInfo(info);
    });
    connect(m_imageViewer, &ImageViewerWidget::playbackStateChanged, this, [this](bool playing) {
        m_btnPlayPause->setText(playing ? QStringLiteral("暂停") : QStringLiteral("播放"));
    });

    connect(m_model3dViewer, &Model3DWidget::statusInfoChanged, this, [this](const QString& info) {
        updateStatusInfo(info);
    });

    connect(m_pdfViewer, &PdfViewerWidget::pageChanged, this, [this](int page, int total) {
        m_pdfPageSpin->blockSignals(true);
        m_pdfPageSpin->setRange(1, std::max(1, total));
        m_pdfPageSpin->setValue(page + 1);
        m_pdfPageSpin->blockSignals(false);
        m_pdfTotalLabel->setText(QStringLiteral("/ %1").arg(total));
    });
    connect(m_pdfViewer, &PdfViewerWidget::zoomChanged, this, [this](qreal z) {
        m_statusRight->setText(QStringLiteral("%1%").arg(qRound(z * 100)));
    });
    connect(m_pdfViewer, &PdfViewerWidget::statusInfoChanged, this, [this](const QString& info) {
        updateStatusInfo(info);
    });

    connect(m_textViewer, &MarkdownTextWidget::modificationChanged, this, [this](bool) {
        updateWindowTitle();
        updateStatusInfo(m_textViewer->infoSummary());
    });
    connect(m_textViewer, &MarkdownTextWidget::statusInfoChanged, this, [this](const QString& info) {
        updateStatusInfo(info);
    });
    connect(m_textViewer, &MarkdownTextWidget::markdownModeChanged, this, [this](MarkdownViewMode mode) {
        m_btnMdPreview->setChecked(mode == MarkdownViewMode::Preview);
        m_btnMdSplit->setChecked(mode == MarkdownViewMode::Split);
        m_btnMdEdit->setChecked(mode == MarkdownViewMode::Edit);
    });

    connect(m_canvas, &AnnotationCanvas::stateChanged, this, [this]() {
        m_btnUndo->setEnabled(m_canvas->canUndo());
        m_btnRedo->setEnabled(m_canvas->canRedo());
        m_btnApplyCrop->setVisible(m_canvas->hasPendingCrop());
        updateWindowTitle();
        if (m_annotating) {
            const QSize sz = m_canvas->canvasSize();
            const QString prefix = m_fileKind == FileKind::Whiteboard
                ? QStringLiteral("白板画图")
                : QStringLiteral("标注模式（保存将导出 PNG）");
            updateStatusInfo(QStringLiteral("%1  ·  %2 × %3").arg(prefix).arg(sz.width()).arg(sz.height()));
        }
    });
    connect(m_canvas, &AnnotationCanvas::zoomChanged, this, [this](qreal z) {
        m_statusRight->setText(QStringLiteral("%1%").arg(qRound(z * 100)));
    });
    connect(m_canvas, &AnnotationCanvas::statusMessage, this, &MainWindow::showTransientStatus);
}

void MainWindow::buildTopBar() {
    m_topBar = new QFrame(this);
    m_topBar->setObjectName(QStringLiteral("TopBar"));
    m_topBar->setFixedHeight(42);

    auto* h = new QHBoxLayout(m_topBar);
    h->setContentsMargins(10, 4, 10, 4);
    h->setSpacing(4);

    m_btnOpen = makeBtn(QStringLiteral("打开"), QStringLiteral("打开文件 (Ctrl+O)"), m_topBar);
    m_btnWhiteboard = makeBtn(QStringLiteral("白板"), QStringLiteral("新建空白画板 (Ctrl+N)"), m_topBar);
    m_btnPrev = makeBtn(QString(), QStringLiteral("上一个文件 (←)"), m_topBar);
    m_btnNext = makeBtn(QString(), QStringLiteral("下一个文件 (→)"), m_topBar);

    connect(m_btnOpen, &QToolButton::clicked, this, &MainWindow::onOpenDialog);
    connect(m_btnWhiteboard, &QToolButton::clicked, this, &MainWindow::onNewWhiteboard);
    connect(m_btnPrev, &QToolButton::clicked, this, &MainWindow::onNavigatePrev);
    connect(m_btnNext, &QToolButton::clicked, this, &MainWindow::onNavigateNext);

    h->addWidget(m_btnOpen);
    h->addWidget(m_btnWhiteboard);
    h->addWidget(makeVDivider(m_topBar));
    h->addWidget(m_btnPrev);
    h->addWidget(m_btnNext);

    // Image context controls
    m_imageContextGroup = new QWidget(m_topBar);
    auto* imgL = new QHBoxLayout(m_imageContextGroup);
    imgL->setContentsMargins(0, 0, 0, 0);
    imgL->setSpacing(4);
    imgL->addWidget(makeVDivider(m_imageContextGroup));
    m_btnRotate = makeBtn(QStringLiteral("旋转"), QStringLiteral("顺时针旋转 90° (R)"), m_imageContextGroup);
    auto* btnFit = makeBtn(QStringLiteral("适应"), QStringLiteral("适应窗口 (0)"), m_imageContextGroup);
    auto* btn100 = makeBtn(QStringLiteral("1:1"), QStringLiteral("原始尺寸 (1)"), m_imageContextGroup);
    m_btnPlayPause = makeBtn(QStringLiteral("暂停"), QStringLiteral("播放/暂停动图 (Space)"), m_imageContextGroup);
    connect(m_btnRotate, &QToolButton::clicked, m_imageViewer, &ImageViewerWidget::rotateClockwise);
    connect(btnFit, &QToolButton::clicked, m_imageViewer, &ImageViewerWidget::zoomFit);
    connect(btn100, &QToolButton::clicked, m_imageViewer, &ImageViewerWidget::zoomActual);
    connect(m_btnPlayPause, &QToolButton::clicked, m_imageViewer, &ImageViewerWidget::togglePlayPause);
    imgL->addWidget(m_btnRotate);
    imgL->addWidget(btnFit);
    imgL->addWidget(btn100);
    imgL->addWidget(m_btnPlayPause);
    h->addWidget(m_imageContextGroup);

    // 3D context controls
    m_model3dContextGroup = new QWidget(m_topBar);
    auto* m3L = new QHBoxLayout(m_model3dContextGroup);
    m3L->setContentsMargins(0, 0, 0, 0);
    m3L->setSpacing(4);
    m3L->addWidget(makeVDivider(m_model3dContextGroup));
    m_btnIso = makeBtn(QStringLiteral("等轴"), QStringLiteral("等轴测视角 (0)"), m_model3dContextGroup);
    m_btnFront = makeBtn(QStringLiteral("正视"), QStringLiteral("正视图"), m_model3dContextGroup);
    m_btnTop = makeBtn(QStringLiteral("顶视"), QStringLiteral("顶视图"), m_model3dContextGroup);
    m_btnRight = makeBtn(QStringLiteral("右视"), QStringLiteral("右视图"), m_model3dContextGroup);
    m_btnWireframe = makeBtn(QStringLiteral("线框"), QStringLiteral("切换线框模式 (W)"), m_model3dContextGroup, true);
    m_btnGrid = makeBtn(QStringLiteral("网格"), QStringLiteral("显示/隐藏地面网格 (G)"), m_model3dContextGroup, true);
    m_btnGrid->setChecked(true);
    connect(m_btnIso, &QToolButton::clicked, this, [this]() { m_model3dViewer->setCameraPreset(CameraPreset::Isometric); });
    connect(m_btnFront, &QToolButton::clicked, this, [this]() { m_model3dViewer->setCameraPreset(CameraPreset::Front); });
    connect(m_btnTop, &QToolButton::clicked, this, [this]() { m_model3dViewer->setCameraPreset(CameraPreset::Top); });
    connect(m_btnRight, &QToolButton::clicked, this, [this]() { m_model3dViewer->setCameraPreset(CameraPreset::Right); });
    connect(m_btnWireframe, &QToolButton::toggled, m_model3dViewer, &Model3DWidget::setWireframe);
    connect(m_btnGrid, &QToolButton::toggled, m_model3dViewer, &Model3DWidget::setShowGrid);
    m3L->addWidget(m_btnIso);
    m3L->addWidget(m_btnFront);
    m3L->addWidget(m_btnTop);
    m3L->addWidget(m_btnRight);
    m3L->addWidget(m_btnWireframe);
    m3L->addWidget(m_btnGrid);
    h->addWidget(m_model3dContextGroup);

    // PDF context controls
    m_pdfContextGroup = new QWidget(m_topBar);
    auto* pdfL = new QHBoxLayout(m_pdfContextGroup);
    pdfL->setContentsMargins(0, 0, 0, 0);
    pdfL->setSpacing(4);
    pdfL->addWidget(makeVDivider(m_pdfContextGroup));
    m_btnPdfPrev = makeBtn(QStringLiteral("上页"), QStringLiteral("上一页 (PgUp)"), m_pdfContextGroup);
    m_pdfPageSpin = new QSpinBox(m_pdfContextGroup);
    m_pdfPageSpin->setRange(1, 1);
    m_pdfPageSpin->setFixedWidth(56);
    m_pdfTotalLabel = new QLabel(QStringLiteral("/ 1"), m_pdfContextGroup);
    m_pdfTotalLabel->setObjectName(QStringLiteral("MutedLabel"));
    m_btnPdfNext = makeBtn(QStringLiteral("下页"), QStringLiteral("下一页 (PgDn)"), m_pdfContextGroup);
    connect(m_btnPdfPrev, &QToolButton::clicked, m_pdfViewer, &PdfViewerWidget::prevPage);
    connect(m_btnPdfNext, &QToolButton::clicked, m_pdfViewer, &PdfViewerWidget::nextPage);
    connect(m_pdfPageSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        m_pdfViewer->goToPage(val - 1);
    });
    pdfL->addWidget(m_btnPdfPrev);
    pdfL->addWidget(m_pdfPageSpin);
    pdfL->addWidget(m_pdfTotalLabel);
    pdfL->addWidget(m_btnPdfNext);
    h->addWidget(m_pdfContextGroup);

    // Markdown context controls
    m_mdContextGroup = new QWidget(m_topBar);
    auto* mdL = new QHBoxLayout(m_mdContextGroup);
    mdL->setContentsMargins(0, 0, 0, 0);
    mdL->setSpacing(4);
    mdL->addWidget(makeVDivider(m_mdContextGroup));
    m_btnMdPreview = makeBtn(QStringLiteral("阅读"), QStringLiteral("Markdown 渲染阅读"), m_mdContextGroup, true);
    m_btnMdSplit = makeBtn(QStringLiteral("分屏"), QStringLiteral("源码 + 实时预览"), m_mdContextGroup, true);
    m_btnMdEdit = makeBtn(QStringLiteral("编辑"), QStringLiteral("纯源码编辑"), m_mdContextGroup, true);
    m_btnMdPreview->setChecked(true);
    connect(m_btnMdPreview, &QToolButton::clicked, this, [this]() { m_textViewer->setMarkdownMode(MarkdownViewMode::Preview); });
    connect(m_btnMdSplit, &QToolButton::clicked, this, [this]() { m_textViewer->setMarkdownMode(MarkdownViewMode::Split); });
    connect(m_btnMdEdit, &QToolButton::clicked, this, [this]() { m_textViewer->setMarkdownMode(MarkdownViewMode::Edit); });
    mdL->addWidget(m_btnMdPreview);
    mdL->addWidget(m_btnMdSplit);
    mdL->addWidget(m_btnMdEdit);
    h->addWidget(m_mdContextGroup);

    h->addStretch(1);

    // Right actions
    m_btnAnnotate = makeBtn(QStringLiteral("标注"), QStringLiteral("进入标注模式 (A)，保存将导出为 PNG"), m_topBar);
    m_btnAnnotate->setObjectName(QStringLiteral("AccentBtn"));
    m_btnExitAnnotate = makeBtn(QStringLiteral("返回查看"), QStringLiteral("退出标注并返回原文件视图 (Esc)"), m_topBar);
    m_btnCopyPng = makeBtn(QStringLiteral("复制 PNG"), QStringLiteral("复制当前合成画面到剪贴板 (Ctrl+Shift+C)"), m_topBar);
    m_btnSave = makeBtn(QStringLiteral("保存"), QStringLiteral("保存 (Ctrl+S)"), m_topBar);
    m_btnSave->setObjectName(QStringLiteral("PrimaryBtn"));
    m_btnTheme = makeBtn(QString(), QStringLiteral("切换亮色 / 深色主题"), m_topBar);

    connect(m_btnAnnotate, &QToolButton::clicked, this, &MainWindow::onEnterAnnotation);
    connect(m_btnExitAnnotate, &QToolButton::clicked, this, &MainWindow::onExitAnnotation);
    connect(m_btnCopyPng, &QToolButton::clicked, this, &MainWindow::onCopyCompositeToClipboard);
    connect(m_btnSave, &QToolButton::clicked, this, &MainWindow::onSave);
    connect(m_btnTheme, &QToolButton::clicked, this, &MainWindow::onToggleTheme);

    h->addWidget(m_btnAnnotate);
    h->addWidget(m_btnExitAnnotate);
    h->addWidget(m_btnCopyPng);
    h->addWidget(m_btnSave);
    h->addWidget(makeVDivider(m_topBar));
    h->addWidget(m_btnTheme);
}

void MainWindow::buildAnnotationBar() {
    m_annotBar = new QFrame(this);
    m_annotBar->setObjectName(QStringLiteral("AnnotBar"));
    m_annotBar->setFixedHeight(40);

    auto* h = new QHBoxLayout(m_annotBar);
    h->setContentsMargins(10, 4, 10, 4);
    h->setSpacing(4);

    m_toolGroup = new QButtonGroup(this);
    m_toolGroup->setExclusive(true);

    struct ToolSpec {
        AnnotationTool tool;
        const char* icon;
        QString label;
        QString tip;
    };
    const QVector<ToolSpec> specs = {
        {AnnotationTool::Pen,         "pen",         QStringLiteral("画笔 (P/B)"), QStringLiteral("自由画笔")},
        {AnnotationTool::Highlighter, "highlighter", QStringLiteral("荧光 (H)"),   QStringLiteral("荧光笔高亮")},
        {AnnotationTool::Line,        "line",        QStringLiteral("直线 (L)"),   QStringLiteral("直线（按住 Shift 吸附 45°）")},
        {AnnotationTool::Arrow,       "arrow",       QStringLiteral("箭头 (A)"),   QStringLiteral("指示箭头（按住 Shift 吸附 45°）")},
        {AnnotationTool::Rect,        "rect",        QStringLiteral("矩形 (R)"),   QStringLiteral("矩形框（按住 Shift 正方形）")},
        {AnnotationTool::Ellipse,     "ellipse",     QStringLiteral("椭圆 (O)"),   QStringLiteral("椭圆（按住 Shift 正圆）")},
        {AnnotationTool::Text,        "text",        QStringLiteral("文字 (T)"),   QStringLiteral("点击画布输入文字")},
        {AnnotationTool::Mosaic,      "mosaic",      QStringLiteral("马赛克 (M)"), QStringLiteral("框选区域打码")},
        {AnnotationTool::StepBadge,   "badge",       QStringLiteral("序号 (N)"),   QStringLiteral("步骤气泡 ①②③")},
        {AnnotationTool::Eraser,      "eraser",      QStringLiteral("橡皮 (E)"),   QStringLiteral("擦除标注图元")},
        {AnnotationTool::Crop,        "crop",        QStringLiteral("裁剪 (C)"),   QStringLiteral("框选裁剪导出区域")},
        {AnnotationTool::Pan,         "pan",         QStringLiteral("抓手 (V)"),   QStringLiteral("平移画布（也可按住空格拖拽）")},
    };

    for (const auto& sp : specs) {
        auto* btn = makeBtn(QString(), QStringLiteral("%1 — %2").arg(sp.label, sp.tip), m_annotBar, true);
        btn->setProperty("iconName", QString::fromLatin1(sp.icon));
        btn->setFixedSize(30, 28);
        if (sp.tool == AnnotationTool::Pen) {
            btn->setChecked(true);
        }
        m_toolGroup->addButton(btn);
        m_toolButtons.append({sp.tool, btn});
        connect(btn, &QToolButton::clicked, this, [this, tool = sp.tool]() {
            m_canvas->setTool(tool);
        });
        h->addWidget(btn);
    }

    m_btnApplyCrop = makeBtn(QStringLiteral("确认裁剪"), QStringLiteral("应用当前裁剪框 (Enter)"), m_annotBar);
    m_btnApplyCrop->setObjectName(QStringLiteral("PrimaryBtn"));
    m_btnApplyCrop->hide();
    connect(m_btnApplyCrop, &QToolButton::clicked, m_canvas, &AnnotationCanvas::applyCrop);
    h->addWidget(m_btnApplyCrop);

    h->addWidget(makeVDivider(m_annotBar));

    // Curated crisp color swatches
    const QVector<QColor> palette = {
        QColor(225, 29, 72),   // Crimson Red
        QColor(234, 88, 12),   // Vivid Orange
        QColor(234, 179, 8),   // Amber Yellow
        QColor(22, 163, 74),   // Emerald Green
        QColor(37, 99, 235),   // Cobalt Blue
        QColor(15, 23, 42),    // Ink Black
    };

    for (const QColor& c : palette) {
        auto* sw = new QToolButton(m_annotBar);
        sw->setFixedSize(20, 20);
        sw->setCursor(Qt::PointingHandCursor);
        sw->setToolTip(QStringLiteral("画笔颜色 %1").arg(c.name()));
        sw->setStyleSheet(QStringLiteral(
            "QToolButton { background: %1; border: 2px solid #ffffff; border-radius: 10px; }"
            "QToolButton:hover { border: 2px solid #2563eb; }").arg(c.name()));
        connect(sw, &QToolButton::clicked, this, [this, c]() {
            m_canvas->setColor(c);
            showTransientStatus(QStringLiteral("已选颜色 %1").arg(c.name()));
        });
        m_colorButtons.append({c, sw});
        h->addWidget(sw);
    }

    m_btnCustomColor = makeBtn(QStringLiteral("调色"), QStringLiteral("自定义颜色"), m_annotBar);
    connect(m_btnCustomColor, &QToolButton::clicked, this, &MainWindow::onPickCustomColor);
    h->addWidget(m_btnCustomColor);

    auto* widthLbl = new QLabel(QStringLiteral("粗细"), m_annotBar);
    widthLbl->setObjectName(QStringLiteral("MutedLabel"));
    m_widthSpin = new QSpinBox(m_annotBar);
    m_widthSpin->setRange(1, 36);
    m_widthSpin->setValue(4);
    m_widthSpin->setSuffix(QStringLiteral("px"));
    m_widthSpin->setFixedWidth(64);
    connect(m_widthSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        m_canvas->setStrokeWidth(val);
    });
    h->addWidget(widthLbl);
    h->addWidget(m_widthSpin);

    h->addStretch(1);

    m_btnPaste = makeBtn(QStringLiteral("贴图"), QStringLiteral("粘贴剪贴板图片到画布 (Ctrl+V)"), m_annotBar);
    m_btnUndo = makeBtn(QString(), QStringLiteral("撤销 (Ctrl+Z)"), m_annotBar);
    m_btnRedo = makeBtn(QString(), QStringLiteral("重做 (Ctrl+Shift+Z / Ctrl+Y)"), m_annotBar);
    m_btnClearAnnot = makeBtn(QStringLiteral("清空"), QStringLiteral("清空当前所有标注"), m_annotBar);
    m_btnUndo->setEnabled(false);
    m_btnRedo->setEnabled(false);

    connect(m_btnPaste, &QToolButton::clicked, this, &MainWindow::onPasteFromClipboard);
    connect(m_btnUndo, &QToolButton::clicked, m_canvas, &AnnotationCanvas::undo);
    connect(m_btnRedo, &QToolButton::clicked, m_canvas, &AnnotationCanvas::redo);
    connect(m_btnClearAnnot, &QToolButton::clicked, m_canvas, &AnnotationCanvas::clearAnnotations);

    h->addWidget(m_btnPaste);
    h->addWidget(makeVDivider(m_annotBar));
    h->addWidget(m_btnUndo);
    h->addWidget(m_btnRedo);
    h->addWidget(m_btnClearAnnot);
}

void MainWindow::buildStatusBar() {
    m_statusBarFrame = new QFrame(this);
    m_statusBarFrame->setObjectName(QStringLiteral("StatusBarFrame"));
    m_statusBarFrame->setFixedHeight(25);

    auto* h = new QHBoxLayout(m_statusBarFrame);
    h->setContentsMargins(12, 0, 12, 0);
    h->setSpacing(12);

    m_statusLeft = new QLabel(m_statusBarFrame);
    m_statusLeft->setObjectName(QStringLiteral("MutedLabel"));
    m_statusCenter = new QLabel(m_statusBarFrame);
    m_statusCenter->setObjectName(QStringLiteral("MutedLabel"));
    m_statusRight = new QLabel(QStringLiteral("100%"), m_statusBarFrame);
    m_statusRight->setObjectName(QStringLiteral("MutedLabel"));

    h->addWidget(m_statusLeft);
    h->addStretch(1);
    h->addWidget(m_statusCenter);
    h->addStretch(1);
    h->addWidget(m_statusRight);
}

void MainWindow::setupShortcuts() {
    auto bind = [this](const QKeySequence& seq, auto slot) {
        auto* sc = new QShortcut(seq, this);
        connect(sc, &QShortcut::activated, this, slot);
    };

    bind(QKeySequence::Open, &MainWindow::onOpenDialog);
    bind(QKeySequence::New, &MainWindow::onNewWhiteboard);
    bind(QKeySequence::Save, &MainWindow::onSave);
    bind(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), &MainWindow::onSaveAs);
    bind(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C), &MainWindow::onCopyCompositeToClipboard);
    bind(QKeySequence::Quit, &MainWindow::close);
    bind(QKeySequence(Qt::CTRL | Qt::Key_W), &MainWindow::close);
    bind(QKeySequence(Qt::Key_F11), &MainWindow::onToggleMinimalChrome);

    bind(QKeySequence(Qt::CTRL | Qt::Key_Equal), &MainWindow::onZoomIn);
    bind(QKeySequence(Qt::CTRL | Qt::Key_Plus), &MainWindow::onZoomIn);
    bind(QKeySequence(Qt::CTRL | Qt::Key_Minus), &MainWindow::onZoomOut);
    bind(QKeySequence(Qt::CTRL | Qt::Key_0), &MainWindow::onZoomFit);
    bind(QKeySequence(Qt::CTRL | Qt::Key_1), &MainWindow::onZoomActual);

    auto doUndo = [this]() {
        if (auto* le = qobject_cast<QLineEdit*>(QApplication::focusWidget())) {
            le->undo();
            return;
        }
        if (m_annotating) {
            m_canvas->undo();
        } else if (m_fileKind == FileKind::Text || m_fileKind == FileKind::Markdown) {
            m_textViewer->undo();
        }
    };

    auto doRedo = [this]() {
        if (auto* le = qobject_cast<QLineEdit*>(QApplication::focusWidget())) {
            le->redo();
            return;
        }
        if (m_annotating) {
            m_canvas->redo();
        } else if (m_fileKind == FileKind::Text || m_fileKind == FileKind::Markdown) {
            m_textViewer->redo();
        }
    };

    auto* undoSc = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Z), this);
    connect(undoSc, &QShortcut::activated, this, doUndo);

    auto* redoSc1 = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), this);
    connect(redoSc1, &QShortcut::activated, this, doRedo);

    auto* redoSc2 = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Y), this);
    connect(redoSc2, &QShortcut::activated, this, doRedo);
}

void MainWindow::applyTheme() {
    setStyleSheet(buildAppStyleSheet(m_darkTheme));
    m_imageViewer->setDarkTheme(m_darkTheme);
    m_model3dViewer->setDarkTheme(m_darkTheme);
    m_pdfViewer->setDarkTheme(m_darkTheme);
    m_textViewer->setDarkTheme(m_darkTheme);
    m_canvas->setDarkTheme(m_darkTheme);

    const QString swatchBorder = m_darkTheme ? QStringLiteral("#3b404e") : QStringLiteral("#ffffff");
    for (const auto& pair : m_colorButtons) {
        pair.second->setStyleSheet(QStringLiteral(
            "QToolButton { background: %1; border: 2px solid %2; border-radius: 10px; }"
            "QToolButton:hover { border: 2px solid #3b82f6; }")
            .arg(pair.first.name(), swatchBorder));
    }

    refreshIcons();
}

void MainWindow::selectAnnotationTool(AnnotationTool tool, const QString& label) {
    m_canvas->setTool(tool);
    for (const auto& pair : m_toolButtons) {
        if (pair.first == tool) {
            pair.second->setChecked(true);
            break;
        }
    }
    if (!label.isEmpty()) {
        showTransientStatus(QStringLiteral("已切换工具：%1").arg(label));
    }
}

void MainWindow::adjustStrokeWidth(int delta) {
    const int next = std::clamp(m_widthSpin->value() + delta, m_widthSpin->minimum(), m_widthSpin->maximum());
    m_widthSpin->setValue(next);
    showTransientStatus(QStringLiteral("画笔粗细：%1px").arg(next));
}

void MainWindow::refreshIcons() {
    const QColor ic = iconColorForTheme(m_darkTheme);
    const QColor primaryIc = Qt::white;
    const QColor accentIc = m_darkTheme ? QColor(147, 197, 253) : QColor(29, 78, 216);

    m_btnOpen->setIcon(makeVectorIcon("open", ic));
    m_btnWhiteboard->setIcon(makeVectorIcon("whiteboard", ic));
    m_btnPrev->setIcon(makeVectorIcon("prev", ic));
    m_btnNext->setIcon(makeVectorIcon("next", ic));
    m_btnRotate->setIcon(makeVectorIcon("rotate", ic));
    m_btnAnnotate->setIcon(makeVectorIcon("annotate", accentIc));
    m_btnExitAnnotate->setIcon(makeVectorIcon("back", ic));
    m_btnCopyPng->setIcon(makeVectorIcon("copy", ic));
    m_btnSave->setIcon(makeVectorIcon("save", primaryIc));
    m_btnTheme->setIcon(makeVectorIcon("theme", ic));

    for (const auto& pair : m_toolButtons) {
        const QString name = pair.second->property("iconName").toString();
        pair.second->setIcon(makeVectorIcon(name, ic));
    }
    m_btnPaste->setIcon(makeVectorIcon("paste", ic));
    m_btnUndo->setIcon(makeVectorIcon("undo", ic));
    m_btnRedo->setIcon(makeVectorIcon("redo", ic));
    m_btnClearAnnot->setIcon(makeVectorIcon("clear", ic));
}

bool MainWindow::openFile(const QString& filePath) {
    const QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        QMessageBox::warning(this, QStringLiteral("无法打开文件"),
                             QStringLiteral("文件不存在或不可读：\n%1").arg(filePath));
        return false;
    }

    if (!confirmDiscardIfNeeded()) {
        return false;
    }

    const QString absPath = fi.absoluteFilePath();
    const FileKind kind = detectFileKind(absPath);
    QString err;
    bool ok = false;

    switch (kind) {
    case FileKind::Image:
    case FileKind::AnimatedImage:
    case FileKind::Svg:
        ok = m_imageViewer->loadFile(absPath, kind, &err);
        break;
    case FileKind::Model3D:
        ok = m_model3dViewer->loadFile(absPath, &err);
        break;
    case FileKind::Pdf:
        ok = m_pdfViewer->loadFile(absPath, &err);
        break;
    case FileKind::Markdown:
        ok = m_textViewer->loadFile(absPath, true, &err);
        break;
    case FileKind::Text:
        ok = m_textViewer->loadFile(absPath, false, &err);
        break;
    case FileKind::Whiteboard:
        openWhiteboard();
        return true;
    }

    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("加载失败"),
                             QStringLiteral("无法打开文件：\n%1\n\n原因：%2").arg(absPath, err));
        return false;
    }

    m_currentFilePath = absPath;
    m_fileKind = kind;
    m_annotating = false;

    m_siblingFiles = listSiblingFiles(absPath);
    m_siblingIndex = m_siblingFiles.indexOf(absPath);

    refreshModeUi();
    updateWindowTitle();
    return true;
}

void MainWindow::openWhiteboard() {
    if (!confirmDiscardIfNeeded()) {
        return;
    }
    m_currentFilePath.clear();
    m_siblingFiles.clear();
    m_siblingIndex = -1;
    m_fileKind = FileKind::Whiteboard;
    m_annotating = true;

    m_canvas->initWhiteboard(1600, 1000, Qt::white);
    // Sync pen tool button
    for (const auto& pair : m_toolButtons) {
        if (pair.first == AnnotationTool::Pen) {
            pair.second->setChecked(true);
            break;
        }
    }

    refreshModeUi();
    updateWindowTitle();
    updateStatusInfo(QStringLiteral("白板画图  ·  1600 × 1000  ·  Ctrl+V 可粘贴图片，Ctrl+S 保存 PNG"));
}

void MainWindow::refreshModeUi() {
    const bool hasSiblings = m_siblingFiles.size() > 1 && !m_annotating;
    m_btnPrev->setVisible(hasSiblings);
    m_btnNext->setVisible(hasSiblings);

    m_imageContextGroup->setVisible(!m_annotating &&
        (m_fileKind == FileKind::Image || m_fileKind == FileKind::AnimatedImage || m_fileKind == FileKind::Svg));
    m_btnPlayPause->setVisible(m_fileKind == FileKind::AnimatedImage && m_imageViewer->isAnimated());
    m_model3dContextGroup->setVisible(!m_annotating && m_fileKind == FileKind::Model3D);
    m_pdfContextGroup->setVisible(!m_annotating && m_fileKind == FileKind::Pdf);
    m_mdContextGroup->setVisible(!m_annotating && m_fileKind == FileKind::Markdown);

    m_btnAnnotate->setVisible(!m_annotating);
    m_btnExitAnnotate->setVisible(m_annotating && m_fileKind != FileKind::Whiteboard);
    m_annotBar->setVisible(m_annotating && !m_minimalChrome);

    if (m_annotating) {
        m_stack->setCurrentWidget(m_canvas);
        m_btnSave->setText(QStringLiteral("保存 PNG"));
        m_btnSave->setToolTip(QStringLiteral("弹出保存框导出标注后的 PNG (Ctrl+S)"));
        m_statusRight->setText(QStringLiteral("%1%").arg(qRound(m_canvas->zoomFactor() * 100)));
    } else {
        switch (m_fileKind) {
        case FileKind::Image:
        case FileKind::AnimatedImage:
        case FileKind::Svg:
            m_stack->setCurrentWidget(m_imageViewer);
            m_btnSave->setText(QStringLiteral("导出 PNG"));
            m_btnSave->setToolTip(QStringLiteral("导出当前图像为 PNG (Ctrl+S)"));
            updateStatusInfo(m_imageViewer->infoSummary());
            m_statusRight->setText(QStringLiteral("%1%").arg(qRound(m_imageViewer->zoomFactor() * 100)));
            break;
        case FileKind::Model3D:
            m_stack->setCurrentWidget(m_model3dViewer);
            m_btnSave->setText(QStringLiteral("截图 PNG"));
            m_btnSave->setToolTip(QStringLiteral("将当前 3D 视角导出为 PNG (Ctrl+S)"));
            updateStatusInfo(m_model3dViewer->infoSummary());
            m_statusRight->setText(QStringLiteral("3D"));
            break;
        case FileKind::Pdf:
            m_stack->setCurrentWidget(m_pdfViewer);
            m_btnSave->setText(QStringLiteral("导出 PNG"));
            m_btnSave->setToolTip(QStringLiteral("导出当前 PDF 页为 PNG (Ctrl+S)"));
            updateStatusInfo(m_pdfViewer->infoSummary());
            m_statusRight->setText(QStringLiteral("%1%").arg(qRound(m_pdfViewer->zoomFactor() * 100)));
            break;
        case FileKind::Markdown:
        case FileKind::Text:
            m_stack->setCurrentWidget(m_textViewer);
            m_btnSave->setText(QStringLiteral("保存"));
            m_btnSave->setToolTip(QStringLiteral("按原文件格式保存文本 (Ctrl+S)"));
            updateStatusInfo(m_textViewer->infoSummary());
            m_statusRight->setText(QStringLiteral("UTF-8"));
            break;
        case FileKind::Whiteboard:
            m_stack->setCurrentWidget(m_canvas);
            break;
        }
    }
}

void MainWindow::updateWindowTitle() {
    if (m_fileKind == FileKind::Whiteboard) {
        const QString dirty = m_canvas->isModified() ? QStringLiteral(" *") : QString();
        setWindowTitle(QStringLiteral("白板画图%1 — picviewer").arg(dirty));
        return;
    }
    const QString name = QFileInfo(m_currentFilePath).fileName();
    QString suffix;
    if (m_annotating) {
        suffix = m_canvas->isModified() ? QStringLiteral(" [标注中 *]") : QStringLiteral(" [标注]");
    } else if ((m_fileKind == FileKind::Text || m_fileKind == FileKind::Markdown) && m_textViewer->isModified()) {
        suffix = QStringLiteral(" *");
    }
    setWindowTitle(QStringLiteral("%1%2 — picviewer").arg(name, suffix));
}

void MainWindow::updateStatusInfo(const QString& text) {
    if (!text.isEmpty()) {
        m_statusLeft->setText(text);
    }
    if (m_siblingFiles.size() > 1 && m_siblingIndex >= 0 && !m_annotating) {
        m_statusCenter->setText(QStringLiteral("%1 / %2  ·  %3")
            .arg(m_siblingIndex + 1)
            .arg(m_siblingFiles.size())
            .arg(QFileInfo(m_currentFilePath).fileName()));
    } else if (!m_currentFilePath.isEmpty()) {
        m_statusCenter->setText(QFileInfo(m_currentFilePath).fileName());
    } else {
        m_statusCenter->setText(QStringLiteral("picviewer 极简白板"));
    }
}

void MainWindow::showTransientStatus(const QString& msg) {
    m_statusCenter->setText(msg);
    QTimer::singleShot(2800, this, [this]() {
        updateStatusInfo();
    });
}

bool MainWindow::confirmDiscardIfNeeded() {
    if (m_annotating && m_canvas->isModified()) {
        const auto ret = QMessageBox::question(
            this,
            QStringLiteral("未保存的标注"),
            QStringLiteral("当前画布有尚未导出的标注内容，是否先保存为 PNG？"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);
        if (ret == QMessageBox::Cancel) return false;
        if (ret == QMessageBox::Save) return saveAnnotationPngWithDialog();
        return true;
    }

    if (!m_annotating && (m_fileKind == FileKind::Text || m_fileKind == FileKind::Markdown) &&
        m_textViewer->isModified()) {
        const auto ret = QMessageBox::question(
            this,
            QStringLiteral("未保存的文本修改"),
            QStringLiteral("文件「%1」已修改，是否保存？").arg(QFileInfo(m_currentFilePath).fileName()),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);
        if (ret == QMessageBox::Cancel) return false;
        if (ret == QMessageBox::Save) {
            QString err;
            if (!m_textViewer->saveInPlace(&err)) {
                QMessageBox::warning(this, QStringLiteral("保存失败"), err);
                return false;
            }
        }
        return true;
    }

    return true;
}

QImage MainWindow::captureCurrentViewImage() {
    if (m_annotating) {
        return m_canvas->renderComposite();
    }
    switch (m_fileKind) {
    case FileKind::Image:
    case FileKind::AnimatedImage:
    case FileKind::Svg:
        return m_imageViewer->captureForAnnotation();
    case FileKind::Model3D:
        return m_model3dViewer->captureForAnnotation();
    case FileKind::Pdf:
        return m_pdfViewer->captureForAnnotation();
    case FileKind::Markdown:
    case FileKind::Text:
        return m_textViewer->captureForAnnotation();
    case FileKind::Whiteboard:
        return m_canvas->renderComposite();
    }
    return {};
}

QString MainWindow::suggestedAnnotatedPngPath() const {
    if (!m_currentFilePath.isEmpty()) {
        const QFileInfo fi(m_currentFilePath);
        return fi.absoluteDir().filePath(fi.completeBaseName() + QStringLiteral("_annotated.png"));
    }
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (baseDir.isEmpty() || !QDir(baseDir).exists()) {
        baseDir = QDir::homePath();
    }
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    return QDir(baseDir).filePath(QStringLiteral("whiteboard_%1.png").arg(stamp));
}

bool MainWindow::saveAnnotationPngWithDialog() {
    const QImage img = captureCurrentViewImage();
    if (img.isNull()) {
        QMessageBox::warning(this, QStringLiteral("导出失败"), QStringLiteral("当前没有可导出的画面"));
        return false;
    }

    QString target = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("保存标注为 PNG"),
        suggestedAnnotatedPngPath(),
        QStringLiteral("PNG 图像 (*.png)"));
    if (target.isEmpty()) {
        return false;
    }
    if (!target.endsWith(QLatin1String(".png"), Qt::CaseInsensitive)) {
        target += QStringLiteral(".png");
    }

    if (!img.save(target, "PNG")) {
        QMessageBox::warning(this, QStringLiteral("保存失败"),
                             QStringLiteral("无法写入 PNG 文件：\n%1").arg(target));
        return false;
    }

    showTransientStatus(QStringLiteral("已保存 PNG: %1").arg(QFileInfo(target).fileName()));
    return true;
}

void MainWindow::onOpenDialog() {
    const QString startDir = m_currentFilePath.isEmpty()
        ? QDir::homePath()
        : QFileInfo(m_currentFilePath).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("打开文件"),
        startDir,
        openFileFilter());
    if (!path.isEmpty()) {
        openFile(path);
    }
}

void MainWindow::onNewWhiteboard() {
    openWhiteboard();
}

void MainWindow::onNavigatePrev() {
    if (m_siblingFiles.size() <= 1 || m_siblingIndex < 0) return;
    const int nextIdx = (m_siblingIndex - 1 + m_siblingFiles.size()) % m_siblingFiles.size();
    openFile(m_siblingFiles[nextIdx]);
}

void MainWindow::onNavigateNext() {
    if (m_siblingFiles.size() <= 1 || m_siblingIndex < 0) return;
    const int nextIdx = (m_siblingIndex + 1) % m_siblingFiles.size();
    openFile(m_siblingFiles[nextIdx]);
}

void MainWindow::onEnterAnnotation() {
    if (m_annotating) return;
    const QImage snapshot = captureCurrentViewImage();
    if (snapshot.isNull()) {
        showTransientStatus(QStringLiteral("当前视图为空，无法进入标注"));
        return;
    }

    m_canvas->setBaseImage(snapshot, false);
    m_annotating = true;
    refreshModeUi();
    updateWindowTitle();
    showTransientStatus(QStringLiteral("已进入标注模式 — 保存时将弹窗导出为 PNG"));
}

void MainWindow::onExitAnnotation() {
    if (!m_annotating || m_fileKind == FileKind::Whiteboard) {
        return;
    }
    if (m_canvas->isModified()) {
        const auto ret = QMessageBox::question(
            this,
            QStringLiteral("退出标注"),
            QStringLiteral("当前标注尚未保存，是否先保存为 PNG？"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);
        if (ret == QMessageBox::Cancel) return;
        if (ret == QMessageBox::Save && !saveAnnotationPngWithDialog()) return;
    }

    m_annotating = false;
    refreshModeUi();
    updateWindowTitle();
}

void MainWindow::onSave() {
    // Rule 1: Any annotated view or whiteboard ALWAYS prompts to save as PNG
    if (m_annotating || m_fileKind == FileKind::Whiteboard) {
        saveAnnotationPngWithDialog();
        return;
    }

    // Rule 2: Plain text / Markdown normal editing saves in-place in original file format
    if (m_fileKind == FileKind::Text || m_fileKind == FileKind::Markdown) {
        QString err;
        if (!m_textViewer->saveInPlace(&err)) {
            QMessageBox::warning(this, QStringLiteral("保存失败"), err);
            return;
        }
        showTransientStatus(QStringLiteral("已保存原文件: %1").arg(QFileInfo(m_currentFilePath).fileName()));
        return;
    }

    // Rule 3: Non-text viewers (Image / 3D / PDF) export current view as PNG via save dialog
    saveAnnotationPngWithDialog();
}

void MainWindow::onSaveAs() {
    if (m_annotating || m_fileKind == FileKind::Whiteboard) {
        saveAnnotationPngWithDialog();
        return;
    }

    if (m_fileKind == FileKind::Text || m_fileKind == FileKind::Markdown) {
        const QString target = QFileDialog::getSaveFileName(
            this,
            QStringLiteral("另存为"),
            m_currentFilePath,
            QStringLiteral("所有文件 (*)"));
        if (target.isEmpty()) return;
        QString err;
        if (!m_textViewer->saveToFile(target, &err)) {
            QMessageBox::warning(this, QStringLiteral("另存失败"), err);
            return;
        }
        m_currentFilePath = target;
        updateWindowTitle();
        showTransientStatus(QStringLiteral("已另存为: %1").arg(QFileInfo(target).fileName()));
        return;
    }

    saveAnnotationPngWithDialog();
}

void MainWindow::onCopyCompositeToClipboard() {
    const QImage img = captureCurrentViewImage();
    if (img.isNull()) return;
    QApplication::clipboard()->setImage(img);
    showTransientStatus(QStringLiteral("已复制 PNG 画面到剪贴板 (%1 × %2)").arg(img.width()).arg(img.height()));
}

void MainWindow::onPasteFromClipboard() {
    const QImage clip = QApplication::clipboard()->image();
    if (clip.isNull()) {
        showTransientStatus(QStringLiteral("剪贴板中没有图片"));
        return;
    }
    if (!m_annotating) {
        onEnterAnnotation();
    }
    m_canvas->pasteImage(clip);
}

void MainWindow::onToggleTheme() {
    m_darkTheme = !m_darkTheme;
    applyTheme();
}

void MainWindow::onToggleMinimalChrome() {
    m_minimalChrome = !m_minimalChrome;
    m_topBar->setVisible(!m_minimalChrome);
    m_annotBar->setVisible(m_annotating && !m_minimalChrome);
    m_statusBarFrame->setVisible(!m_minimalChrome);
}

void MainWindow::onZoomIn() {
    if (m_annotating) m_canvas->zoomIn();
    else if (m_fileKind == FileKind::Pdf) m_pdfViewer->zoomIn();
    else if (m_fileKind == FileKind::Image || m_fileKind == FileKind::AnimatedImage || m_fileKind == FileKind::Svg)
        m_imageViewer->zoomIn();
}

void MainWindow::onZoomOut() {
    if (m_annotating) m_canvas->zoomOut();
    else if (m_fileKind == FileKind::Pdf) m_pdfViewer->zoomOut();
    else if (m_fileKind == FileKind::Image || m_fileKind == FileKind::AnimatedImage || m_fileKind == FileKind::Svg)
        m_imageViewer->zoomOut();
}

void MainWindow::onZoomFit() {
    if (m_annotating) m_canvas->zoomFit();
    else if (m_fileKind == FileKind::Pdf) m_pdfViewer->zoomFit();
    else if (m_fileKind == FileKind::Model3D) m_model3dViewer->setCameraPreset(CameraPreset::Isometric);
    else if (m_fileKind == FileKind::Image || m_fileKind == FileKind::AnimatedImage || m_fileKind == FileKind::Svg)
        m_imageViewer->zoomFit();
}

void MainWindow::onZoomActual() {
    if (m_annotating) m_canvas->zoomActual();
    else if (m_fileKind == FileKind::Pdf) m_pdfViewer->zoomActual();
    else if (m_fileKind == FileKind::Image || m_fileKind == FileKind::AnimatedImage || m_fileKind == FileKind::Svg)
        m_imageViewer->zoomActual();
}

void MainWindow::onPickCustomColor() {
    const QColor picked = QColorDialog::getColor(m_canvas->color(), this, QStringLiteral("选择标注颜色"));
    if (picked.isValid()) {
        m_canvas->setColor(picked);
        showTransientStatus(QStringLiteral("已选颜色 %1").arg(picked.name()));
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (confirmDiscardIfNeeded()) {
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    for (const QUrl& url : urls) {
        if (url.isLocalFile()) {
            openFile(url.toLocalFile());
            break;
        }
    }
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    QWidget* focused = QApplication::focusWidget();
    const bool inTextInput =
        (!m_annotating && (m_fileKind == FileKind::Text ||
         (m_fileKind == FileKind::Markdown && m_textViewer->markdownMode() != MarkdownViewMode::Preview))) ||
        qobject_cast<QLineEdit*>(focused) != nullptr ||
        qobject_cast<QAbstractSpinBox*>(focused) != nullptr;

    // Ctrl+V paste image & Ctrl+C copy composite PNG when not editing text
    if (!inTextInput && event->matches(QKeySequence::Paste)) {
        onPasteFromClipboard();
        return;
    }
    if (!inTextInput && event->matches(QKeySequence::Copy)) {
        onCopyCompositeToClipboard();
        return;
    }

    if (event->key() == Qt::Key_Escape) {
        if (m_minimalChrome) {
            onToggleMinimalChrome();
            return;
        }
        if (m_annotating && m_fileKind != FileKind::Whiteboard && !m_canvas->hasPendingCrop()) {
            onExitAnnotation();
            return;
        }
    }

    if (inTextInput) {
        QMainWindow::keyPressEvent(event);
        return;
    }

    const Qt::KeyboardModifiers mods = event->modifiers();
    const bool hasCtrlOrAlt = (mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) != 0;
    if (hasCtrlOrAlt) {
        QMainWindow::keyPressEvent(event);
        return;
    }

    // Annotation / whiteboard tool shortcuts (conventional single-key bindings)
    if (m_annotating) {
        switch (event->key()) {
        case Qt::Key_P:
        case Qt::Key_B:
            selectAnnotationTool(AnnotationTool::Pen, QStringLiteral("画笔"));
            return;
        case Qt::Key_H:
            selectAnnotationTool(AnnotationTool::Highlighter, QStringLiteral("荧光笔"));
            return;
        case Qt::Key_L:
            selectAnnotationTool(AnnotationTool::Line, QStringLiteral("直线"));
            return;
        case Qt::Key_A:
            selectAnnotationTool(AnnotationTool::Arrow, QStringLiteral("箭头"));
            return;
        case Qt::Key_R:
            selectAnnotationTool(AnnotationTool::Rect, QStringLiteral("矩形"));
            return;
        case Qt::Key_O:
            selectAnnotationTool(AnnotationTool::Ellipse, QStringLiteral("椭圆"));
            return;
        case Qt::Key_T:
            selectAnnotationTool(AnnotationTool::Text, QStringLiteral("文字"));
            return;
        case Qt::Key_M:
            selectAnnotationTool(AnnotationTool::Mosaic, QStringLiteral("马赛克"));
            return;
        case Qt::Key_N:
            selectAnnotationTool(AnnotationTool::StepBadge, QStringLiteral("步骤序号"));
            return;
        case Qt::Key_E:
            selectAnnotationTool(AnnotationTool::Eraser, QStringLiteral("橡皮擦"));
            return;
        case Qt::Key_C:
            selectAnnotationTool(AnnotationTool::Crop, QStringLiteral("裁剪"));
            return;
        case Qt::Key_V:
            selectAnnotationTool(AnnotationTool::Pan, QStringLiteral("抓手平移"));
            return;
        case Qt::Key_BracketLeft:
            adjustStrokeWidth(-1);
            return;
        case Qt::Key_BracketRight:
            adjustStrokeWidth(1);
            return;
        default:
            break;
        }
    }

    switch (event->key()) {
    case Qt::Key_Left:
        if (!m_annotating) {
            onNavigatePrev();
            return;
        }
        break;
    case Qt::Key_Right:
        if (!m_annotating) {
            onNavigateNext();
            return;
        }
        break;
    case Qt::Key_PageUp:
        if (!m_annotating && m_fileKind == FileKind::Pdf) {
            m_pdfViewer->prevPage();
            return;
        }
        break;
    case Qt::Key_PageDown:
        if (!m_annotating && m_fileKind == FileKind::Pdf) {
            m_pdfViewer->nextPage();
            return;
        }
        break;
    case Qt::Key_A:
        if (!m_annotating) {
            onEnterAnnotation();
            return;
        }
        break;
    case Qt::Key_T:
        if (!m_annotating) {
            onEnterAnnotation();
            selectAnnotationTool(AnnotationTool::Text, QStringLiteral("文字"));
            return;
        }
        break;
    case Qt::Key_F:
        onToggleMinimalChrome();
        return;
    case Qt::Key_R:
        if (!m_annotating && (m_fileKind == FileKind::Image || m_fileKind == FileKind::AnimatedImage || m_fileKind == FileKind::Svg)) {
            if (mods & Qt::ShiftModifier) {
                m_imageViewer->rotateCounterClockwise();
            } else {
                m_imageViewer->rotateClockwise();
            }
            return;
        }
        break;
    case Qt::Key_W:
        if (!m_annotating && m_fileKind == FileKind::Model3D) {
            m_btnWireframe->toggle();
            return;
        }
        break;
    case Qt::Key_G:
        if (!m_annotating && m_fileKind == FileKind::Model3D) {
            m_btnGrid->toggle();
            return;
        }
        break;
    case Qt::Key_0:
        onZoomFit();
        return;
    case Qt::Key_1:
        onZoomActual();
        return;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        onZoomIn();
        return;
    case Qt::Key_Minus:
        onZoomOut();
        return;
    case Qt::Key_Space:
        if (!m_annotating && m_fileKind == FileKind::AnimatedImage) {
            m_imageViewer->togglePlayPause();
            return;
        }
        break;
    default:
        break;
    }

    QMainWindow::keyPressEvent(event);
}

} // namespace pv
