#pragma once

#include <QImage>
#include <QPointF>
#include <QWidget>
#include <memory>
#include <poppler-qt6.h>

namespace pv {

class PdfViewerWidget : public QWidget {
    Q_OBJECT
public:
    explicit PdfViewerWidget(QWidget* parent = nullptr);
    ~PdfViewerWidget() override;

    bool loadFile(const QString& filePath, QString* errorOut = nullptr);
    void clear();

    int pageCount() const;
    int currentPage() const { return m_currentPage; } // 0-based
    void goToPage(int index);
    void nextPage();
    void prevPage();

    void zoomIn();
    void zoomOut();
    void zoomFit();
    void zoomActual();

    void setDarkTheme(bool dark);

    // Renders current PDF page cleanly at high DPI for crisp annotation & PNG export
    QImage captureForAnnotation() const;
    QString infoSummary() const;
    qreal zoomFactor() const { return m_zoom; }

signals:
    void pageChanged(int pageIndex, int totalPages);
    void zoomChanged(qreal zoom);
    void statusInfoChanged(const QString& info);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void renderCurrentPage();
    QRectF pageRectInWidget() const;
    void clampOffset();

    std::unique_ptr<Poppler::Document> m_doc;
    int m_currentPage = 0;
    QImage m_pageImage;
    QSizeF m_pageSizePt;

    qreal m_zoom = 1.0;
    QPointF m_panOffset{0, 0};
    bool m_fitOnResize = true;
    bool m_isPanning = false;
    QPointF m_lastMousePos;
    bool m_darkTheme = false;
};

} // namespace pv
