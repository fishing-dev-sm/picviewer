#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

namespace pv {

QIcon makeVectorIcon(const QString& name, const QColor& color, int size = 18);

} // namespace pv
