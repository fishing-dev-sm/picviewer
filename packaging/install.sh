#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${PROJECT_DIR}/build"
BIN_DIR="${HOME}/.local/bin"
APP_DIR="${HOME}/.local/share/applications"
ICON_DIR="${HOME}/.local/share/icons/hicolor/scalable/apps"
MIME_DIR="${HOME}/.local/share/mime/packages"

echo "==> 配置与编译 Release 版本 picviewer..."
cmake -S "${PROJECT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" -j"$(nproc)"

echo "==> 安装可执行文件到 ${BIN_DIR}/picviewer..."
mkdir -p "${BIN_DIR}" "${APP_DIR}" "${ICON_DIR}" "${MIME_DIR}"
install -m 755 "${BUILD_DIR}/picviewer" "${BIN_DIR}/picviewer"

echo "==> 安装图标、MIME 与 Desktop Entry..."
install -m 644 "${PROJECT_DIR}/packaging/picviewer.svg" "${ICON_DIR}/picviewer.svg"
install -m 644 "${PROJECT_DIR}/packaging/picviewer-mime.xml" "${MIME_DIR}/picviewer-mime.xml"
sed "s|@EXEC_PATH@|${BIN_DIR}/picviewer|g" \
    "${PROJECT_DIR}/packaging/picviewer.desktop.in" > "${BUILD_DIR}/picviewer.desktop"
install -m 644 "${BUILD_DIR}/picviewer.desktop" "${APP_DIR}/picviewer.desktop"

if command -v update-mime-database >/dev/null 2>&1; then
    update-mime-database "${HOME}/.local/share/mime"
fi
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${APP_DIR}"
fi

echo "==> 注册全部支持格式的系统默认双击打开程序 (xdg-mime)..."
MIME_TYPES=(
    image/png
    image/jpeg
    image/webp
    image/gif
    image/svg+xml
    image/bmp
    image/tiff
    image/x-icon
    image/vnd.microsoft.icon
    image/x-tga
    image/avif
    model/stl
    application/sla
    model/x.stl-ascii
    model/x.stl-binary
    model/3mf
    application/vnd.ms-package.3dmanufacturing-3dmodel+xml
    application/pdf
    text/markdown
    text/x-markdown
    text/plain
)

xdg-mime default picviewer.desktop "${MIME_TYPES[@]}"

echo "==> 安装与默认关联完成！"
echo "    二进制: ${BIN_DIR}/picviewer"
echo "    Desktop: ${APP_DIR}/picviewer.desktop"
