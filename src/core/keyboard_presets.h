#pragma once

#include <QColor>
#include <QMap>
#include <QString>
#include <QVector>

namespace msictl {

struct KeyboardPreset {
    QString name;               // ascii slug, e.g. "default", "aqua", "rainbow-split"
    QString title;              // display name, e.g. "Default", "Aqua", "Rainbow Split"
    QMap<QString, QColor> keys; // evdev uppercase key name -> color; missing keys stay off
};

const QVector<KeyboardPreset> &builtinKeyboardPresets();
const KeyboardPreset *findKeyboardPreset(const QString &name);

} // namespace msictl
