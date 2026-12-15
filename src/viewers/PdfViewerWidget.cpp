#include "viewers/PdfViewerWidget.h"

#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace pv {

PdfViewerWidget::PdfViewerWidget(QWidget* parent)
    : QWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

PdfViewerWidget::~PdfViewerWidget() {
    clear();
}

void PdfViewerWidget::clear() {
    m_doc.reset();
    m_currentPage = 0;
    m_pageImage = QImage();
    m_pageSizePt = QSizeF();
    m_zoom = 1.0;
    m_panOffset = QPointF(0, 0);
    m_fitOnResize = true;
    update();
}

bool PdfViewerWidget::loadFile(const QString& filePath, QString* errorOut) {
    clear();
    m_doc = Poppler::Document::load(filePath);
    if (!m_doc || m_doc->isLocked()) {
        m_doc.reset();
        if (errorOut) *errorOut = QStringLiteral("无法打开或解密 PDF 文件");
        return false;
    }

    m_doc->setRenderHint(Poppler::Document::Antialiasing, true);
    m_doc->setRenderHint(Poppler::Document::TextAntialiasing, true);
    m_doc->setRenderHint(Poppler::Document::TextHinting, true);

    if (m_doc->numPages() <= 0) {
        m_doc.reset();
        if (errorOut) *errorOut = QStringLiteral("PDF 不包含任何页面");
        return false;
    }

    m_currentPage = 0;
    m_fitOnResize = true;
    renderCurrentPage();
    zoomFit();
    emit pageChanged(m_currentPage, m_doc->numPages());
    emit statusInfoChanged(infoSummary());
    return true;
}

int PdfViewerWidget::pageCount() const {
    return m_doc ? m_doc->numPages() : 0;
}

void PdfViewerWidget::goToPage(int index) {
    if (!m_doc || m_doc->numPages() <= 0) return;
    const int clamped = std::clamp(index, 0, m_doc->numPages() - 1);
    if (clamped == m_currentPage && !m_pageImage.isNull()) return;
    m_currentPage = clamped;
    m_panOffset = QPointF(0, 0);
    renderCurrentPage();
    if (m_fitOnResize) {
        zoomFit();
    } else {
        update();
    }
    emit pageChanged(m_currentPage, m_doc->numPages());
    emit statusInfoChanged(infoSummary());
}

void PdfViewerWidget::nextPage() {
    goToPage(m_currentPage + 1);
}

void PdfViewerWidget::prevPage() {
    goToPage(m_currentPage - 1);
}

void PdfViewerWidget::zoomIn() {
    m_zoom = std::clamp(m_zoom * 1.2, 0.2, 6.0);
    m_fitOnResize = false;
    clampOffset();
    update();
    emit zoomChanged(m_zoom);
}

void PdfViewerWidget::zoomOut() {
    m_zoom = std::clamp(m_zoom / 1.2, 0.2, 6.0);
    m_fitOnResize = false;
    clampOffset();
    update();
    emit zoomChanged(m_zoom);
}

void PdfViewerWidget::zoomActual() {
    m_zoom = 1.0;
    m_panOffset = QPointF(0, 0);
    m_fitOnResize = false;
    update();
    emit zoomChanged(m_zoom);
}

void PdfViewerWidget::zoomFit() {
    if (m_pageImage.isNull() || width() <= 20 || height() <= 20) {
        m_zoom = 1.0;
        m_panOffset = QPointF(0, 0);
        return;
    }
    const qreal margin = 28.0;
    const qreal availW = std::max(40.0, static_cast<qreal>(width()) - margin * 2.0);
    const qreal availH = std::max(40.0, static_cast<qreal>(height()) - margin * 2.0);
    const qreal sx = availW / static_cast<qreal>(m_pageImage.width());
    const qreal sy = availH / static_cast<qreal>(m_pageImage.height());
    m_zoom = std::clamp(std::min(sx, sy), 0.1, 4.0);
    m_panOffset = QPointF(0, 0);
    m_fitOnResize = true;
    update();
    emit zoomChanged(m_zoom);
}

void PdfViewerWidget::setDarkTheme(bool dark) {
    m_darkTheme = dark;
    update();
}

void PdfViewerWidget::renderCurrentPage() {
    if (!m_doc) return;
    std::unique_ptr<Poppler::Page> page = m_doc->page(m_currentPage);
    if (!page) return;
    m_pageSizePt = page->pageSizeF();

    // Render crisp 180 DPI display bitmap (capped cleanly to prevent huge allocations)
    double dpi = 180.0;
    const double maxEdgePt = std::max(m_pageSizePt.width(), m_pageSizePt.height());
    if (maxEdgePt > 0 && (maxEdgePt / 72.0) * dpi > 2800.0) {
        dpi = 2800.0 * 72.0 / maxEdgePt;
    }

    QImage raw = page->renderToImage(dpi, dpi);
    if (!raw.isNull()) {
        QImage onWhite(raw.size(), QImage::Format_ARGB32_Premultiplied);
        onWhite.fill(Qt::white);
        QPainter p(&onWhite);
        p.drawImage(0, 0, raw);
        p.end();
        m_pageImage = onWhite;
    }
}

QImage PdfViewerWidget::captureForAnnotation() const {
    if (!m_doc) return m_pageImage;
    std::unique_ptr<Poppler::Page> page = m_doc->page(m_currentPage);
    if (!page) return m_pageImage;

    const QSizeF sz = page->pageSizeF();
    double dpi = 216.0;
    const double maxEdgePt = std::max(sz.width(), sz.height());
    if (maxEdgePt > 0 && (maxEdgePt / 72.0) * dpi > 3200.0) {
        dpi = 3200.0 * 72.0 / maxEdgePt;
    }
    QImage raw = page->renderToImage(dpi, dpi);
    if (raw.isNull()) return m_pageImage;

    QImage out(raw.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::white);
    QPainter p(&out);
    p.drawImage(0, 0, raw);
    p.end();
    return out;
}

QString PdfViewerWidget::infoSummary() const {
    if (!m_doc) return {};
    return QStringLiteral("PDF  ·  第 %1 / %2 页")
        .arg(m_currentPage + 1)
        .arg(m_doc->numPages());
}

QRectF PdfViewerWidget::pageRectInWidget() const {
    if (m_pageImage.isNull()) return {};
    const qreal w = m_pageImage.width() * m_zoom;
    const qreal h = m_pageImage.height() * m_zoom;
    const qreal x = (width() - w) * 0.5 + m_panOffset.x();
    const qreal y = (height() - h) * 0.5 + m_panOffset.y();
    return QRectF(x, y, w, h);
}

void PdfViewerWidget::clampOffset() {
    if (m_pageImage.isNull()) return;
    const qreal maxX = std::max(120.0, m_pageImage.width() * m_zoom * 0.8);
    const qreal maxY = std::max(120.0, m_pageImage.height() * m_zoom * 0.8);
    m_panOffset.setX(std::clamp(m_panOffset.x(), -maxX, maxX));
    m_panOffset.setY(std::clamp(m_panOffset.y(), -maxY, maxY));
}

void PdfViewerWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.fillRect(rect(), m_darkTheme ? QColor(24, 25, 29) : QColor(241, 245, 249));

    if (m_pageImage.isNull()) {
        p.setPen(m_darkTheme ? QColor(156, 163, 175) : QColor(100, 116, 139));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("无法渲染 PDF 页面"));
        return;
    }

    const QRectF target = pageRectInWidget();
    p.setPen(Qt::NoPen);
    p.setBrush(m_darkTheme ? QColor(0, 0, 0, 90) : QColor(15, 23, 42, 22));
    p.drawRoundedRect(target.adjusted(-1, 3, 2, 5), 4, 4);

    p.drawImage(target, m_pageImage);

    p.setPen(QPen(m_darkTheme ? QColor(63, 68, 81) : QColor(203, 213, 225), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(target);
}

void PdfViewerWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (m_fitOnResize) {
        zoomFit();
    }
}

void PdfViewerWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton) {
        m_isPanning = true;
        m_lastMousePos = event->position();
        setCursor(Qt::ClosedHandCursor);
    }
}

void PdfViewerWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_isPanning) {
        const QPointF pos = event->position();
        m_panOffset += (pos - m_lastMousePos);
        m_lastMousePos = pos;
        m_fitOnResize = false;
        clampOffset();
        update();
    }
}

void PdfViewerWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isPanning && (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton)) {
        m_isPanning = false;
        setCursor(Qt::ArrowCursor);
    }
}

void PdfViewerWidget::wheelEvent(QWheelEvent* event) {
    const int delta = event->angleDelta().y();
    if (delta == 0) return;

    if (event->modifiers() & Qt::ControlModifier) {
        const qreal factor = delta > 0 ? 1.15 : (1.0 / 1.15);
        m_zoom = std::clamp(m_zoom * factor, 0.2, 6.0);
        m_fitOnResize = false;
        clampOffset();
        update();
        emit zoomChanged(m_zoom);
        return;
    }

    // Smooth vertical scroll when zoomed in; flip page cleanly when fitting page
    if (m_fitOnResize || m_pageImage.height() * m_zoom <= height()) {
        if (delta < 0) nextPage();
        else prevPage();
    } else {
        m_panOffset.setY(m_panOffset.y() + delta * 0.6);
        clampOffset();
        update();
    }
}

} // namespace pv
