#include "portalfilepicker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QFile>
#include <QUrl>
#include <QUuid>

namespace {

struct PortalFilterPattern {
    uint type; // 0 = glob, 1 = mime
    QString pattern;
};

struct PortalFilter {
    QString label;
    QList<PortalFilterPattern> patterns;
};

} // namespace

Q_DECLARE_METATYPE(PortalFilterPattern)
Q_DECLARE_METATYPE(QList<PortalFilterPattern>)
Q_DECLARE_METATYPE(PortalFilter)
Q_DECLARE_METATYPE(QList<PortalFilter>)

static QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilterPattern &p) {
    arg.beginStructure();
    arg << p.type << p.pattern;
    arg.endStructure();
    return arg;
}

static const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilterPattern &p) {
    arg.beginStructure();
    arg >> p.type >> p.pattern;
    arg.endStructure();
    return arg;
}

static QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilter &f) {
    arg.beginStructure();
    arg << f.label << f.patterns;
    arg.endStructure();
    return arg;
}

static const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilter &f) {
    arg.beginStructure();
    arg >> f.label >> f.patterns;
    arg.endStructure();
    return arg;
}

PortalFilePicker::PortalFilePicker(QObject *parent) : FilePicker(parent) {
    qDBusRegisterMetaType<PortalFilterPattern>();
    qDBusRegisterMetaType<QList<PortalFilterPattern>>();
    qDBusRegisterMetaType<PortalFilter>();
    qDBusRegisterMetaType<QList<PortalFilter>>();
}

void PortalFilePicker::pickDirectory(const QString &title, const QString &startDir,
                                     std::function<void(const QString &)> callback) {
    QVariantMap options;
    options.insert("directory", true);
    if (!startDir.isEmpty()) {
        QByteArray folder = QFile::encodeName(startDir);
        folder.append('\0');
        options.insert("current_folder", folder);
    }
    openPortal(title, options, std::move(callback));
}

void PortalFilePicker::pickTextFile(const QString &title, const QString &startDir,
                                    std::function<void(const QString &)> callback) {
    QVariantMap options;
    options.insert("directory", false);
    if (!startDir.isEmpty()) {
        QByteArray folder = QFile::encodeName(startDir);
        folder.append('\0');
        options.insert("current_folder", folder);
    }

    QList<PortalFilter> filters;
    filters.append({"Text / Markdown (*.txt, *.md)", {{0, "*.txt"}, {0, "*.md"}, {0, "*.markdown"}}});
    filters.append({"All files (*)", {{0, "*"}}});
    options.insert("filters", QVariant::fromValue(filters));

    openPortal(title, options, std::move(callback));
}

void PortalFilePicker::openPortal(const QString &title, const QVariantMap &options,
                                  std::function<void(const QString &)> callback) {
    auto bus = QDBusConnection::sessionBus();
    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect("org.freedesktop.portal.Desktop", m_activeRequestPath,
                       "org.freedesktop.portal.Request", "Response",
                       this, SLOT(onPortalResponse(uint, QVariantMap)));
        m_activeRequestPath.clear();
    }

    const QString token = "lektor_" + QUuid::createUuid().toString(QUuid::Id128);
    QString sender = bus.baseService();
    if (sender.startsWith(':'))
        sender.remove(0, 1);
    sender.replace('.', '_');

    const QString expectedPath = "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
    m_activeRequestPath = expectedPath;
    m_callback = std::move(callback);

    bus.connect("org.freedesktop.portal.Desktop", expectedPath,
                "org.freedesktop.portal.Request", "Response",
                this, SLOT(onPortalResponse(uint, QVariantMap)));

    QVariantMap opts = options;
    opts.insert("handle_token", token);

    QDBusInterface iface("org.freedesktop.portal.Desktop",
                         "/org/freedesktop/portal/desktop",
                         "org.freedesktop.portal.FileChooser",
                         bus);
    QDBusReply<QDBusObjectPath> reply = iface.call("OpenFile", QString(), title, opts);
    if (!reply.isValid()) {
        bus.disconnect("org.freedesktop.portal.Desktop", expectedPath,
                       "org.freedesktop.portal.Request", "Response",
                       this, SLOT(onPortalResponse(uint, QVariantMap)));
        m_activeRequestPath.clear();
        auto cb = std::move(m_callback);
        if (cb)
            cb({});
        return;
    }

    const QString actualPath = reply.value().path();
    if (actualPath != expectedPath) {
        bus.disconnect("org.freedesktop.portal.Desktop", expectedPath,
                       "org.freedesktop.portal.Request", "Response",
                       this, SLOT(onPortalResponse(uint, QVariantMap)));
        m_activeRequestPath = actualPath;
        bus.connect("org.freedesktop.portal.Desktop", actualPath,
                    "org.freedesktop.portal.Request", "Response",
                    this, SLOT(onPortalResponse(uint, QVariantMap)));
    }
}

void PortalFilePicker::onPortalResponse(uint response, const QVariantMap &results) {
    auto bus = QDBusConnection::sessionBus();
    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect("org.freedesktop.portal.Desktop", m_activeRequestPath,
                       "org.freedesktop.portal.Request", "Response",
                       this, SLOT(onPortalResponse(uint, QVariantMap)));
        m_activeRequestPath.clear();
    }

    auto cb = std::move(m_callback);
    if (!cb)
        return;

    if (response != 0) {
        cb({});
        return;
    }

    const QStringList uris = results.value("uris").toStringList();
    if (uris.isEmpty()) {
        cb({});
        return;
    }

    const QUrl url(uris.first());
    cb(url.isLocalFile() ? url.toLocalFile() : uris.first());
}
