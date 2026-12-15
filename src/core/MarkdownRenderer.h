#pragma once

#include <QString>

namespace pv {

QString renderMarkdownToHtml(const QString& markdownText, bool darkTheme = false);

} // namespace pv
