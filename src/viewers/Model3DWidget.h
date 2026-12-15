#pragma once

#include "core/MeshData.h"

#include <QImage>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QPointF>
#include <QVector3D>
#include <memory>

namespace pv {

enum class CameraPreset {
    Isometric,
    Front,
    Top,
    Right
};

class Model3DWidget : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT
public:
    explicit Model3DWidget(QWidget* parent = nullptr);
    ~Model3DWidget() override;

    bool loadFile(const QString& filePath, QString* errorOut = nullptr);
    void setCameraPreset(CameraPreset preset);
    void setWireframe(bool enabled);
    bool isWireframe() const { return m_wireframe; }
    void setShowGrid(bool enabled);
    bool showGrid() const { return m_showGrid; }
    void setDarkTheme(bool dark);

    QImage captureForAnnotation();
    QString infoSummary() const;

signals:
    void statusInfoChanged(const QString& info);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void uploadMeshBuffers();
    void rebuildGridBuffer();
    void resetCameraToBounds();

    MeshData m_mesh;
    bool m_meshDirty = false;
    bool m_glInitialized = false;

    std::unique_ptr<QOpenGLShaderProgram> m_meshShader;
    std::unique_ptr<QOpenGLShaderProgram> m_gridShader;
    QOpenGLVertexArrayObject m_meshVao;
    QOpenGLBuffer m_meshVbo{QOpenGLBuffer::VertexBuffer};
    QOpenGLVertexArrayObject m_gridVao;
    QOpenGLBuffer m_gridVbo{QOpenGLBuffer::VertexBuffer};
    int m_gridVertexCount = 0;

    // Spherical orbit camera (Z-up CAD convention)
    float m_yaw = 40.0f;
    float m_pitch = 26.0f;
    float m_distance = 120.0f;
    float m_modelRadius = 50.0f;
    QVector3D m_target{0, 0, 0};

    bool m_wireframe = false;
    bool m_showGrid = true;
    bool m_darkTheme = false;

    Qt::MouseButton m_dragButton = Qt::NoButton;
    QPointF m_lastMousePos;
};

} // namespace pv
