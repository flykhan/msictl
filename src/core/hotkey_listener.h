#pragma once

#include <QObject>
#include <QString>
#include <QVector>

namespace msictl {

// Listens for the unmapped EV_MSC/MSC_SCAN scancodes emitted by the MSI GS65
// Fn combinations on the AT Translated Set 2 keyboard.
class HotkeyListener : public QObject {
    Q_OBJECT
public:
    explicit HotkeyListener(QObject *parent = nullptr);
    ~HotkeyListener() override;

    bool start(QString *error = nullptr);
    void stop();
    bool isRunning() const;

    // Static mapping for tests and the daemon; unknown scancodes return an
    // empty QString. 0x8a -> "fn_f7", 0x96 -> "fn_home",
    // 0x8e -> "fn_pgup_pgdn".
    static QString actionForScancode(quint32 scancode);

signals:
    void hotkeyPressed(const QString &action);

private:
    struct Impl;
    Impl *m_impl = nullptr;
};

} // namespace msictl
