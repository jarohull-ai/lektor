#pragma once

#include "filepicker.h"

#include <QVariantMap>

// Opens native directory and file dialogs through xdg-desktop-portal over D-Bus
// (org.freedesktop.portal.FileChooser), avoiding QFileDialog widget dependencies.
class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit PortalFilePicker(QObject *parent = nullptr);

    void pickDirectory(const QString &title, const QString &startDir,
                       std::function<void(const QString &)> callback) override;
    void pickTextFile(const QString &title, const QString &startDir,
                      std::function<void(const QString &)> callback) override;

private slots:
    void onPortalResponse(uint response, const QVariantMap &results);

private:
    void openPortal(const QString &title, const QVariantMap &options,
                    std::function<void(const QString &)> callback);

    QString m_activeRequestPath;
    std::function<void(const QString &)> m_callback;
};
