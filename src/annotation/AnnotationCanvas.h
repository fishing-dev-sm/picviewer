#pragma once

#include "annotation/AnnotationItem.h"

#include <QColor>
#include <QImage>
#include <QLineEdit>
#include <QPointF>
#include <QRectF>
#include <QVector>
#include <QWidget>

namespace pv {

class AnnotationCanvas : public QWidget {
    Q_OBJECT
public:
    explicit AnnotationCanvas(QWidget* parent = nullptr);

    void setBaseImage(const QImage& image, bool whiteboardMode = false);
    void initWhiteboard(int width = 1600, int height = 1000, const QColor& bg = Qt::white);
    void pasteImage(const QImage& image);
    void clearAnnotations();

    void setTool(AnnotationTool tool);
    AnnotationTool tool() const { return m_tool; }

    void setColor(const QColor& color);
    QColor color() const { return m_color; }

    void setStrokeWidth(qreal width);
    qreal strokeWidth() const { return m_strokeWidth; }

    void setDarkTheme(bool dark);

    bool canUndo() const { return m_undoStack.size() > 1; }
    bool canRedo() const { return !m_redoStack.isEmpty(); }
    bool isModified() const { return m_modified; }
    bool isWhiteboard() const { return m_whiteboard; }
    bool hasPendingCrop() const { return m_hasCropRect; }
    QSize canvasSize() const { return m_baseImage.size(); }
    qreal zoomFactor() const { return m_zoom; }

    void undo();
    void redo();
    void applyCrop();
    void cancelCrop();

    void zoomIn();
    void zoomOut();
    void zoomActual();
    void zoomFit();

    // Renders base image + all annotation items at full 1:1 resolution
    QImage renderComposite() const;

    // Programmatic helper for E2E verification or scripted strokes
    void addProgrammaticItem(const AnnotationItem& item);

signals:
    void stateChanged();
    void zoomChanged(qreal zoom);
    void statusMessage(const QString& text);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

private:
    struct Snapshot {
        QImage baseImage;
        QVector<AnnotationItem> items;
        int nextStepNumber = 1;
    };

    void pushSnapshot();
    void restoreSnapshot(const Snapshot& snap);
    void rebuildCompositeCache();
    void updateCursorForTool();
    void beginTextInput(const QPointF& imagePos);
    void commitTextInput();
    void cancelTextInput();
    void eraseAt(const QPointF& imagePos);

    QPointF widgetToImage(const QPointF& widgetPt) const;
    QPointF imageToWidget(const QPointF& imagePt) const;
    QRectF imageRectInWidget() const;
    void clampOffset();

    QImage m_baseImage;
    QImage m_compositeCache;
    QVector<AnnotationItem> m_items;
    QVector<Snapshot> m_undoStack;
    QVector<Snapshot> m_redoStack;

    AnnotationTool m_tool = AnnotationTool::Pen;
    QColor m_color = QColor(225, 29, 72); // Vivid crimson default on light canvas
    qreal m_strokeWidth = 4.0;
    int m_nextStepNumber = 1;
    bool m_whiteboard = true;
    bool m_modified = false;
    bool m_darkTheme = false;

    qreal m_zoom = 1.0;
    QPointF m_panOffset{0.0, 0.0};
    bool m_fitOnNextResize = true;

    bool m_isDrawing = false;
    bool m_isPanning = false;
    bool m_spacePressed = false;
    QPointF m_lastMousePos;
    AnnotationItem m_activeItem;
    bool m_erasedDuringDrag = false;

    bool m_isDraggingCrop = false;
    bool m_hasCropRect = false;
    QRectF m_cropRect;

    QLineEdit* m_textEdit = nullptr;
    QPointF m_textAnchorImage;
};

} // namespace pv
