#include "core/MarkdownRenderer.h"

#include <QByteArray>
#include <md4c-html.h>

namespace pv {

namespace {

void mdCallback(const MD_CHAR* text, MD_SIZE size, void* userdata) {
    auto* out = static_cast<QByteArray*>(userdata);
    out->append(text, static_cast<qsizetype>(size));
}

} // namespace

QString renderMarkdownToHtml(const QString& markdownText, bool darkTheme) {
    const QByteArray input = markdownText.toUtf8();
    QByteArray bodyHtml;
    bodyHtml.reserve(input.size() * 2 + 256);

    const unsigned parserFlags =
        MD_FLAG_TABLES |
        MD_FLAG_STRIKETHROUGH |
        MD_FLAG_TASKLISTS |
        MD_FLAG_PERMISSIVEAUTOLINKS |
        MD_FLAG_PERMISSIVEURLAUTOLINKS |
        MD_FLAG_PERMISSIVEEMAILAUTOLINKS;

    md_html(input.constData(),
            static_cast<MD_SIZE>(input.size()),
            &mdCallback,
            &bodyHtml,
            parserFlags,
            0);

    QString body = QString::fromUtf8(bodyHtml);

    // Replace HTML checkbox inputs (unsupported in QTextBrowser) with clean Unicode checkboxes
    body.replace(QStringLiteral("<input type=\"checkbox\" class=\"task-list-item-checkbox\" disabled checked>"),
                 QStringLiteral("<span style=\"color:#16a34a;font-weight:bold;\">&#9745;</span> "));
    body.replace(QStringLiteral("<input type=\"checkbox\" class=\"task-list-item-checkbox\" disabled>"),
                 QStringLiteral("<span style=\"color:#94a3b8;\">&#9744;</span> "));

    const QString bg      = darkTheme ? QStringLiteral("#18191d") : QStringLiteral("#ffffff");
    const QString fg      = darkTheme ? QStringLiteral("#e5e7eb") : QStringLiteral("#1f2328");
    const QString muted   = darkTheme ? QStringLiteral("#9ca3af") : QStringLiteral("#57606a");
    const QString accent  = darkTheme ? QStringLiteral("#60a5fa") : QStringLiteral("#2563eb");
    const QString codeBg  = darkTheme ? QStringLiteral("#24262d") : QStringLiteral("#f6f8fa");
    const QString border  = darkTheme ? QStringLiteral("#313540") : QStringLiteral("#d8dee4");
    const QString quoteBg = darkTheme ? QStringLiteral("#1f222a") : QStringLiteral("#f8fafc");

    return QStringLiteral(R"(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<style>
body {
    background-color: %1;
    color: %2;
    font-family: "Noto Sans CJK SC", "Source Han Sans SC", "Inter", "DejaVu Sans", sans-serif;
    font-size: 14px;
    line-height: 1.7;
    margin: 0;
}
h1, h2, h3, h4, h5, h6 {
    color: %2;
    font-weight: 600;
    margin-top: 22px;
    margin-bottom: 10px;
}
h1 { font-size: 24px; border-bottom: 1px solid %6; padding-bottom: 6px; }
h2 { font-size: 20px; border-bottom: 1px solid %6; padding-bottom: 4px; }
h3 { font-size: 16px; }
p { margin-top: 0; margin-bottom: 12px; }
a { color: %4; text-decoration: none; }
code {
    font-family: "JetBrains Mono", "Fira Code", "DejaVu Sans Mono", monospace;
    background-color: %5;
    padding: 2px 5px;
    font-size: 13px;
}
pre {
    background-color: %5;
    border: 1px solid %6;
    padding: 12px 14px;
    margin: 12px 0;
    font-family: "JetBrains Mono", "Fira Code", "DejaVu Sans Mono", monospace;
    font-size: 13px;
    white-space: pre-wrap;
}
blockquote {
    background-color: %7;
    border-left: 4px solid %4;
    color: %3;
    margin: 12px 0;
    padding: 8px 14px;
}
table {
    border-collapse: collapse;
    margin: 14px 0;
    width: 100%;
}
th, td {
    border: 1px solid %6;
    padding: 7px 11px;
    text-align: left;
}
th {
    background-color: %5;
    font-weight: 600;
}
hr {
    border: none;
    border-top: 1px solid %6;
    margin: 18px 0;
}
ul, ol {
    margin-top: 4px;
    margin-bottom: 12px;
}
li {
    margin-bottom: 4px;
}
img {
    max-width: 100%;
}
</style>
</head>
<body>%8</body>
</html>)")
        .arg(bg, fg, muted, accent, codeBg, border, quoteBg, body);
}

} // namespace pv
