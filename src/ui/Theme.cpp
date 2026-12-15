#include "ui/Theme.h"

namespace pv {

QColor iconColorForTheme(bool darkTheme) {
    return darkTheme ? QColor(226, 232, 240) : QColor(30, 41, 59);
}

QString buildAppStyleSheet(bool darkTheme) {
    if (darkTheme) {
        return QStringLiteral(R"(
QMainWindow, QWidget {
    background-color: #18191d;
    color: #e5e7eb;
    font-family: "Noto Sans CJK SC", "Inter", "DejaVu Sans", sans-serif;
    font-size: 13px;
}
QFrame#TopBar {
    background-color: #1e2026;
    border-bottom: 1px solid #2e323d;
}
QFrame#AnnotBar {
    background-color: #23262e;
    border-bottom: 1px solid #2e323d;
}
QFrame#StatusBarFrame {
    background-color: #1c1e24;
    border-top: 1px solid #2e323d;
}
QToolButton {
    background: transparent;
    color: #e5e7eb;
    border: 1px solid transparent;
    border-radius: 6px;
    padding: 4px 8px;
}
QToolButton:hover {
    background: #2c303a;
}
QToolButton:checked {
    background: #1d3557;
    border: 1px solid #3b82f6;
    color: #93c5fd;
}
QToolButton#PrimaryBtn {
    background: #2563eb;
    color: #ffffff;
    border: 1px solid #2563eb;
    font-weight: 600;
    padding: 4px 11px;
}
QToolButton#PrimaryBtn:hover {
    background: #1d4ed8;
}
QToolButton#AccentBtn {
    background: #1e293b;
    color: #93c5fd;
    border: 1px solid #3b82f6;
    font-weight: 600;
    padding: 4px 10px;
}
QToolButton#AccentBtn:hover {
    background: #25354c;
}
QLabel#MutedLabel {
    color: #9ca3af;
    font-size: 12px;
}
QFrame#Separator {
    background-color: #323642;
    max-width: 1px;
    min-width: 1px;
    margin: 6px 4px;
}
QSpinBox, QSlider {
    background: transparent;
    color: #e5e7eb;
}
QSpinBox {
    background: #262932;
    border: 1px solid #3b404e;
    border-radius: 5px;
    padding: 2px 6px;
}
)");
    }

    // Minimalist crisp light theme (default)
    return QStringLiteral(R"(
QMainWindow, QWidget {
    background-color: #f8fafc;
    color: #0f172a;
    font-family: "Noto Sans CJK SC", "Inter", "DejaVu Sans", sans-serif;
    font-size: 13px;
}
QFrame#TopBar {
    background-color: #ffffff;
    border-bottom: 1px solid #e2e8f0;
}
QFrame#AnnotBar {
    background-color: #f8fafc;
    border-bottom: 1px solid #e2e8f0;
}
QFrame#StatusBarFrame {
    background-color: #ffffff;
    border-top: 1px solid #e2e8f0;
}
QToolButton {
    background: transparent;
    color: #1e293b;
    border: 1px solid transparent;
    border-radius: 6px;
    padding: 4px 8px;
}
QToolButton:hover {
    background: #f1f5f9;
}
QToolButton:checked {
    background: #eff6ff;
    border: 1px solid #3b82f6;
    color: #1d4ed8;
}
QToolButton#PrimaryBtn {
    background: #2563eb;
    color: #ffffff;
    border: 1px solid #2563eb;
    font-weight: 600;
    padding: 4px 11px;
}
QToolButton#PrimaryBtn:hover {
    background: #1d4ed8;
}
QToolButton#AccentBtn {
    background: #eff6ff;
    color: #1d4ed8;
    border: 1px solid #bfdbfe;
    font-weight: 600;
    padding: 4px 10px;
}
QToolButton#AccentBtn:hover {
    background: #dbeafe;
}
QLabel#MutedLabel {
    color: #64748b;
    font-size: 12px;
}
QFrame#Separator {
    background-color: #e2e8f0;
    max-width: 1px;
    min-width: 1px;
    margin: 6px 4px;
}
QSpinBox {
    background: #ffffff;
    color: #0f172a;
    border: 1px solid #cbd5e1;
    border-radius: 5px;
    padding: 2px 6px;
}
)");
}

} // namespace pv
