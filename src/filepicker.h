#pragma once

#include <QObject>
#include <QString>
#include <functional>

class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void pickDirectory(const QString &title, const QString &startDir,
                               std::function<void(const QString &)> callback) = 0;
    virtual void pickTextFile(const QString &title, const QString &startDir,
                              std::function<void(const QString &)> callback) = 0;
};
