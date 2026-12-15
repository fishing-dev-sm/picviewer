#include "viewers/Model3DWidget.h"

#include <QMatrix4x4>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace pv {

namespace {

const char* kMeshVertSrc = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;

uniform mat4 uMvp;
uniform mat4 uModel;

out vec3 vWorldPos;
out vec3 vNormal;
out vec3 vColor;

void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    vNormal = mat3(uModel) * aNormal;
    vColor = aColor;
    gl_Position = uMvp * vec4(aPos, 1.0);
}
)";

const char* kMeshFragSrc = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vColor;

uniform vec3 uCamPos;
uniform int uWireframe;
uniform int uDarkTheme;

out vec4 FragColor;

void main() {
    if (uWireframe == 1) {
        vec3 wireCol = (uDarkTheme == 1) ? vec3(0.55, 0.78, 1.0) : vec3(0.15, 0.25, 0.42);
        FragColor = vec4(wireCol, 1.0);
        return;
    }

    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    if (dot(N, V) < 0.0) {
        N = -N; // Clean two-sided CAD lighting
    }

    // Three-point studio lighting
    vec3 L1 = normalize(vec3(0.65, -0.55, 0.90));
    vec3 L2 = normalize(vec3(-0.75, 0.60, 0.45));
    vec3 L3 = normalize(vec3(0.10, 0.85, -0.35));

    float diff1 = max(dot(N, L1), 0.0) * 0.68;
    float diff2 = max(dot(N, L2), 0.0) * 0.26;
    float diff3 = max(dot(N, L3), 0.0) * 0.14;

    vec3 H1 = normalize(L1 + V);
    float spec = pow(max(dot(N, H1), 0.0), 42.0) * 0.22;

    float hemi = 0.24 + 0.10 * (N.z * 0.5 + 0.5);
    vec3 lit = vColor * (hemi + diff1 + diff2 + diff3) + vec3(spec);

    FragColor = vec4(clamp(lit, 0.0, 1.0), 1.0);
}
)";

const char* kGridVertSrc = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aColor;

uniform mat4 uMvp;
out vec3 vColor;

void main() {
    vColor = aColor;
    gl_Position = uMvp * vec4(aPos, 1.0);
}
)";

const char* kGridFragSrc = R"(
#version 330 core
in vec3 vColor;
out vec4 FragColor;

void main() {
    FragColor = vec4(vColor, 0.82);
}
)";

} // namespace

Model3DWidget::Model3DWidget(QWidget* parent)
    : QOpenGLWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

Model3DWidget::~Model3DWidget() {
    makeCurrent();
    m_meshVbo.destroy();
    m_meshVao.destroy();
    m_gridVbo.destroy();
    m_gridVao.destroy();
    m_meshShader.reset();
    m_gridShader.reset();
    doneCurrent();
}

bool Model3DWidget::loadFile(const QString& filePath, QString* errorOut) {
    MeshData loaded = loadMeshFile(filePath);
    if (!loaded.isValid()) {
        if (errorOut) *errorOut = loaded.errorMessage;
        return false;
    }

    m_mesh = std::move(loaded);
    m_meshDirty = true;
    resetCameraToBounds();

    if (m_glInitialized) {
        makeCurrent();
        uploadMeshBuffers();
        rebuildGridBuffer();
        doneCurrent();
    }

    update();
    emit statusInfoChanged(infoSummary());
    return true;
}

void Model3DWidget::resetCameraToBounds() {
    const QVector3D center = (m_mesh.minBound + m_mesh.maxBound) * 0.5f;
    const QVector3D half = (m_mesh.maxBound - m_mesh.minBound) * 0.5f;
    m_modelRadius = std::max(half.length(), 1.0f);
    m_target = center;
    m_yaw = 42.0f;
    m_pitch = 26.0f;
    m_distance = m_modelRadius * 3.35f;
}

void Model3DWidget::setCameraPreset(CameraPreset preset) {
    const QVector3D center = (m_mesh.minBound + m_mesh.maxBound) * 0.5f;
    m_target = center;
    m_distance = m_modelRadius * 3.35f;
    switch (preset) {
    case CameraPreset::Isometric:
        m_yaw = 42.0f;
        m_pitch = 26.0f;
        break;
    case CameraPreset::Front:
        m_yaw = 0.0f;
        m_pitch = 0.0f;
        break;
    case CameraPreset::Top:
        m_yaw = 0.0f;
        m_pitch = 89.0f;
        break;
    case CameraPreset::Right:
        m_yaw = 90.0f;
        m_pitch = 0.0f;
        break;
    }
    update();
}

void Model3DWidget::setWireframe(bool enabled) {
    m_wireframe = enabled;
    update();
}

void Model3DWidget::setShowGrid(bool enabled) {
    m_showGrid = enabled;
    update();
}

void Model3DWidget::setDarkTheme(bool dark) {
    m_darkTheme = dark;
    if (m_glInitialized) {
        makeCurrent();
        rebuildGridBuffer();
        doneCurrent();
    }
    update();
}

QImage Model3DWidget::captureForAnnotation() {
    update();
    QImage fb = grabFramebuffer();
    if (!fb.isNull() && fb.format() != QImage::Format_ARGB32_Premultiplied) {
        fb = fb.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    return fb;
}

QString Model3DWidget::infoSummary() const {
    if (!m_mesh.isValid()) return {};
    return QStringLiteral("%1  ·  %2 三角面  ·  %3 × %4 × %5 %6")
        .arg(m_mesh.formatName)
        .arg(m_mesh.triangleCount())
        .arg(m_mesh.originalSize.x(), 0, 'f', 1)
        .arg(m_mesh.originalSize.y(), 0, 'f', 1)
        .arg(m_mesh.originalSize.z(), 0, 'f', 1)
        .arg(m_mesh.unit);
}

void Model3DWidget::initializeGL() {
    initializeOpenGLFunctions();
    m_glInitialized = true;

    m_meshShader = std::make_unique<QOpenGLShaderProgram>();
    m_meshShader->addShaderFromSourceCode(QOpenGLShader::Vertex, kMeshVertSrc);
    m_meshShader->addShaderFromSourceCode(QOpenGLShader::Fragment, kMeshFragSrc);
    m_meshShader->link();

    m_gridShader = std::make_unique<QOpenGLShaderProgram>();
    m_gridShader->addShaderFromSourceCode(QOpenGLShader::Vertex, kGridVertSrc);
    m_gridShader->addShaderFromSourceCode(QOpenGLShader::Fragment, kGridFragSrc);
    m_gridShader->link();

    m_meshVao.create();
    m_meshVbo.create();
    m_gridVao.create();
    m_gridVbo.create();

    if (m_meshDirty) {
        uploadMeshBuffers();
    }
    rebuildGridBuffer();
}

void Model3DWidget::uploadMeshBuffers() {
    if (!m_glInitialized || m_mesh.vertices.empty()) {
        return;
    }

    m_meshVao.bind();
    m_meshVbo.bind();
    m_meshVbo.allocate(m_mesh.vertices.data(),
                       static_cast<int>(m_mesh.vertices.size() * sizeof(MeshVertex)));

    const int stride = static_cast<int>(sizeof(MeshVertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(6 * sizeof(float)));

    m_meshVbo.release();
    m_meshVao.release();
    m_meshDirty = false;
}

void Model3DWidget::rebuildGridBuffer() {
    if (!m_glInitialized) return;

    struct GridVert { float x, y, z, r, g, b; };
    std::vector<GridVert> lines;

    const float extent = std::max(50.0f, std::ceil(m_modelRadius * 2.2f / 10.0f) * 10.0f);
    const int halfSteps = 10;
    const float step = extent / static_cast<float>(halfSteps);

    const float gr = m_darkTheme ? 0.28f : 0.78f;
    const float gg = m_darkTheme ? 0.30f : 0.82f;
    const float gb = m_darkTheme ? 0.35f : 0.86f;

    for (int i = -halfSteps; i <= halfSteps; ++i) {
        const float pos = i * step;
        if (i == 0) continue;
        lines.push_back({-extent, pos, 0.0f, gr, gg, gb});
        lines.push_back({ extent, pos, 0.0f, gr, gg, gb});
        lines.push_back({pos, -extent, 0.0f, gr, gg, gb});
        lines.push_back({pos,  extent, 0.0f, gr, gg, gb});
    }

    // Subtle RGB axis cross at Z=0
    lines.push_back({-extent, 0.0f, 0.0f, gr, gg, gb});
    lines.push_back({ 0.0f,   0.0f, 0.0f, gr, gg, gb});
    lines.push_back({ 0.0f,   0.0f, 0.0f, 0.88f, 0.25f, 0.28f}); // +X red
    lines.push_back({ extent, 0.0f, 0.0f, 0.88f, 0.25f, 0.28f});

    lines.push_back({0.0f, -extent, 0.0f, gr, gg, gb});
    lines.push_back({0.0f,  0.0f,   0.0f, gr, gg, gb});
    lines.push_back({0.0f,  0.0f,   0.0f, 0.22f, 0.72f, 0.38f}); // +Y green
    lines.push_back({0.0f,  extent, 0.0f, 0.22f, 0.72f, 0.38f});

    m_gridVertexCount = static_cast<int>(lines.size());
    m_gridVao.bind();
    m_gridVbo.bind();
    m_gridVbo.allocate(lines.data(), static_cast<int>(lines.size() * sizeof(GridVert)));

    const int stride = static_cast<int>(sizeof(GridVert));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(3 * sizeof(float)));

    m_gridVbo.release();
    m_gridVao.release();
}

void Model3DWidget::resizeGL(int w, int h) {
    glViewport(0, 0, std::max(1, w), std::max(1, h));
}

void Model3DWidget::paintGL() {
    if (m_meshDirty) {
        uploadMeshBuffers();
        rebuildGridBuffer();
    }

    if (m_darkTheme) {
        glClearColor(0.11f, 0.12f, 0.14f, 1.0f);
    } else {
        glClearColor(0.96f, 0.97f, 0.985f, 1.0f);
    }
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const float aspect = static_cast<float>(std::max(1, width())) /
                         static_cast<float>(std::max(1, height()));
    QMatrix4x4 proj;
    const float nearPlane = std::max(0.01f, m_distance * 0.005f);
    const float farPlane = std::max(500.0f, m_distance * 20.0f);
    proj.perspective(38.0f, aspect, nearPlane, farPlane);

    const float yawRad = qDegreesToRadians(m_yaw);
    const float pitchRad = qDegreesToRadians(m_pitch);
    const QVector3D camOffset(
        m_distance * std::cos(pitchRad) * std::sin(yawRad),
        -m_distance * std::cos(pitchRad) * std::cos(yawRad),
        m_distance * std::sin(pitchRad));
    const QVector3D camPos = m_target + camOffset;

    QMatrix4x4 view;
    view.lookAt(camPos, m_target, QVector3D(0.0f, 0.0f, 1.0f));

    QMatrix4x4 model;
    model.setToIdentity();
    const QMatrix4x4 mvp = proj * view * model;

    if (m_showGrid && m_gridVertexCount > 0 && m_gridShader) {
        m_gridShader->bind();
        m_gridShader->setUniformValue("uMvp", mvp);
        m_gridVao.bind();
        glDrawArrays(GL_LINES, 0, m_gridVertexCount);
        m_gridVao.release();
        m_gridShader->release();
    }

    if (!m_mesh.vertices.empty() && m_meshShader) {
        m_meshShader->bind();
        m_meshShader->setUniformValue("uMvp", mvp);
        m_meshShader->setUniformValue("uModel", model);
        m_meshShader->setUniformValue("uCamPos", camPos);
        m_meshShader->setUniformValue("uWireframe", m_wireframe ? 1 : 0);
        m_meshShader->setUniformValue("uDarkTheme", m_darkTheme ? 1 : 0);

        m_meshVao.bind();
        if (m_wireframe) {
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        } else {
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        }
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_mesh.vertices.size()));
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        m_meshVao.release();
        m_meshShader->release();
    }

    // Overlay clean minimalist HUD with dimensions & orbit hint
    glDisable(GL_DEPTH_TEST);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    if (m_mesh.isValid()) {
        const QString hud = QStringLiteral("%1  |  %2 × %3 × %4 %5  |  %6 面  (左键旋转 · 右键平移 · 滚轮缩放)")
            .arg(m_mesh.formatName)
            .arg(m_mesh.originalSize.x(), 0, 'f', 1)
            .arg(m_mesh.originalSize.y(), 0, 'f', 1)
            .arg(m_mesh.originalSize.z(), 0, 'f', 1)
            .arg(m_mesh.unit)
            .arg(m_mesh.triangleCount());
        QFont f = font();
        f.setPointSize(9);
        p.setFont(f);
        const int tw = p.fontMetrics().horizontalAdvance(hud) + 22;
        const QRectF pill(14, height() - 36, tw, 24);
        p.setPen(QPen(m_darkTheme ? QColor(63, 68, 81) : QColor(203, 213, 225), 1.0));
        p.setBrush(m_darkTheme ? QColor(28, 30, 36, 215) : QColor(255, 255, 255, 225));
        p.drawRoundedRect(pill, 6, 6);
        p.setPen(m_darkTheme ? QColor(226, 232, 240) : QColor(51, 65, 85));
        p.drawText(pill, Qt::AlignCenter, hud);
    }
    p.end();
}

void Model3DWidget::mousePressEvent(QMouseEvent* event) {
    m_dragButton = event->button();
    m_lastMousePos = event->position();
}

void Model3DWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_dragButton == Qt::NoButton) return;

    const QPointF delta = event->position() - m_lastMousePos;
    m_lastMousePos = event->position();

    const bool panMode = (m_dragButton == Qt::RightButton) ||
                         (m_dragButton == Qt::MiddleButton) ||
                         (m_dragButton == Qt::LeftButton && (event->modifiers() & Qt::ShiftModifier));

    if (!panMode && m_dragButton == Qt::LeftButton) {
        m_yaw -= static_cast<float>(delta.x()) * 0.45f;
        m_pitch = std::clamp(m_pitch + static_cast<float>(delta.y()) * 0.45f, -89.0f, 89.0f);
        update();
    } else if (panMode) {
        const float yawRad = qDegreesToRadians(m_yaw);
        const float pitchRad = qDegreesToRadians(m_pitch);
        const QVector3D forward(-std::cos(pitchRad) * std::sin(yawRad),
                                 std::cos(pitchRad) * std::cos(yawRad),
                                -std::sin(pitchRad));
        const QVector3D right = QVector3D::crossProduct(forward, QVector3D(0, 0, 1)).normalized();
        const QVector3D up = QVector3D::crossProduct(right, forward).normalized();
        const float panScale = m_distance * 0.0014f;
        m_target -= right * static_cast<float>(delta.x()) * panScale;
        m_target += up * static_cast<float>(delta.y()) * panScale;
        update();
    }
}

void Model3DWidget::mouseReleaseEvent(QMouseEvent*) {
    m_dragButton = Qt::NoButton;
}

void Model3DWidget::wheelEvent(QWheelEvent* event) {
    const int delta = event->angleDelta().y();
    if (delta == 0) return;
    const float factor = delta > 0 ? 0.88f : 1.13f;
    m_distance = std::clamp(m_distance * factor, m_modelRadius * 0.25f, m_modelRadius * 25.0f);
    update();
}

} // namespace pv
