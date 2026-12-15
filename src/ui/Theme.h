#pragma once

#include <QColor>
#include <QString>

namespace pv {

QString buildAppStyleSheet(bool darkTheme);
QColor iconColorForTheme(bool darkTheme);

} // namespace pv
