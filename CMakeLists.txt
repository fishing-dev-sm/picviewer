cmake_minimum_required(VERSION 3.20)
project(picviewer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC OFF)

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    OpenGL
    OpenGLWidgets
    Svg
    Xml
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLER_QT6 REQUIRED IMPORTED_TARGET poppler-qt6)
pkg_check_modules(LIBZIP REQUIRED IMPORTED_TARGET libzip)
pkg_check_modules(MD4C_HTML REQUIRED IMPORTED_TARGET md4c-html)
pkg_check_modules(LIBAVIF REQUIRED IMPORTED_TARGET libavif)

set(PICVIEWER_SOURCES
    src/main.cpp
    src/core/FileType.h
    src/core/FileType.cpp
    src/core/ImageLoader.h
    src/core/ImageLoader.cpp
    src/core/MeshData.h
    src/core/MeshData.cpp
    src/core/MarkdownRenderer.h
    src/core/MarkdownRenderer.cpp
    src/annotation/AnnotationItem.h
    src/annotation/AnnotationItem.cpp
    src/annotation/AnnotationCanvas.h
    src/annotation/AnnotationCanvas.cpp
    src/viewers/ImageViewerWidget.h
    src/viewers/ImageViewerWidget.cpp
    src/viewers/Model3DWidget.h
    src/viewers/Model3DWidget.cpp
    src/viewers/PdfViewerWidget.h
    src/viewers/PdfViewerWidget.cpp
    src/viewers/MarkdownTextWidget.h
    src/viewers/MarkdownTextWidget.cpp
    src/ui/Icons.h
    src/ui/Icons.cpp
    src/ui/Theme.h
    src/ui/Theme.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
)

add_executable(picviewer ${PICVIEWER_SOURCES})

target_include_directories(picviewer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(picviewer PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    Qt6::Svg
    Qt6::Xml
    PkgConfig::POPPLER_QT6
    PkgConfig::LIBZIP
    PkgConfig::MD4C_HTML
    PkgConfig::LIBAVIF
)

target_compile_options(picviewer PRIVATE
    -Wall
    -Wextra
    -Wno-unused-parameter
)

install(TARGETS picviewer RUNTIME DESTINATION bin)
