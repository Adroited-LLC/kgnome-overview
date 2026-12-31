// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
//
// kgnome-overview-uninstall: removes one application, outside KWin.
//
//   kgnome-overview-uninstall [--dry-run] [--notify] <desktop-id>
//   kgnome-overview-uninstall --info <desktop-id>
//
// The overview's Uninstaller (src/uninstaller.cpp) starts this helper so the
// compositor never waits for PackageKit, Flatpak or a polkit prompt, and a
// crash here can't take the session down. Progress goes to stdout as one
// JSON object per line:
//   {"event":"info", "kind":"flatpak|snap|local|package|unknown", "name":..., ...}
//   {"event":"done", "ok":true|false, "code":"ok|unsupported|protected|notfound|cancelled|deps|failed",
//    "message":"..."}
// Exit status: 0 removed, 1 failed, 2 unsupported (the caller offers Discover),
// 3 cancelled (e.g. the password prompt was dismissed).
//
// --notify also shows a desktop notification when done (the overview has
// usually been closed for the password prompt by then).

#include "apporigin.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

#include <cstdio>

using AppOrigin::Info;
using AppOrigin::Kind;

namespace
{
enum Exit { ExitOk = 0, ExitFailed = 1, ExitUnsupported = 2, ExitCancelled = 3 };

struct Result {
    Exit exit = ExitFailed;
    QString code;
    QString message;
};

void emitLine(const QVariantMap &map)
{
    const QByteArray line = QJsonDocument(QJsonObject::fromVariantMap(map)).toJson(QJsonDocument::Compact);
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

Result ok(const QString &message)
{
    return {ExitOk, QStringLiteral("ok"), message};
}
Result fail(Exit exit, const QString &code, const QString &message)
{
    return {exit, code, message};
}

// --- desktop notifications (org.freedesktop.Notifications) -----------------
uint notify(uint replaces, const QString &icon, const QString &summary, const QString &body, int timeoutMs)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
                                                      QStringLiteral("/org/freedesktop/Notifications"),
                                                      QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    const QVariantMap hints;
    msg << QStringLiteral("kgnome-overview") << replaces << icon << summary << body << QStringList() << hints << timeoutMs;
    const QDBusReply<uint> reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
    return reply.isValid() ? reply.value() : 0;
}

// --- PackageKit (org.freedesktop.PackageKit, see pk-enum.h) ----------------
constexpr quint64 PK_FILTER_INSTALLED = 1ULL << 2; // PK_FILTER_ENUM_INSTALLED
constexpr quint64 PK_TRANSACTION_SIMULATE = 1ULL << 2; // PK_TRANSACTION_FLAG_ENUM_SIMULATE
constexpr uint PK_INFO_INSTALLED = 1; // PK_INFO_ENUM_INSTALLED
constexpr uint PK_EXIT_SUCCESS = 1;
constexpr uint PK_EXIT_CANCELLED = 3;
constexpr uint PK_ERROR_DEP_RESOLUTION_FAILED = 13;
constexpr uint PK_ERROR_TRANSACTION_CANCELLED = 17;
constexpr uint PK_ERROR_CANNOT_REMOVE_SYSTEM_PACKAGE = 20;
constexpr uint PK_ERROR_NOT_AUTHORIZED = 48;

/// One PackageKit transaction, run to completion with a local event loop
/// (fine here: this is a short-lived helper, not the compositor).
class PkTransaction : public QObject
{
    Q_OBJECT
public:
    QStringList packages; // package ids from Package signals
    QStringList installedPackages;
    uint errorCode = 0;
    QString errorDetails;
    uint exitCode = 0;
    bool finished = false;
    QString setupError;

    bool create()
    {
        QDBusInterface pk(QStringLiteral("org.freedesktop.PackageKit"), QStringLiteral("/org/freedesktop/PackageKit"),
                          QStringLiteral("org.freedesktop.PackageKit"), QDBusConnection::systemBus());
        if (!pk.isValid()) {
            setupError = QStringLiteral("PackageKit is not available");
            return false;
        }
        const QDBusReply<QDBusObjectPath> reply = pk.call(QStringLiteral("CreateTransaction"));
        if (!reply.isValid()) {
            setupError = reply.error().message();
            return false;
        }
        m_path = reply.value().path();
        auto bus = QDBusConnection::systemBus();
        const QString service = QStringLiteral("org.freedesktop.PackageKit");
        const QString iface = QStringLiteral("org.freedesktop.PackageKit.Transaction");
        bus.connect(service, m_path, iface, QStringLiteral("Package"), this, SLOT(onPackage(uint, QString, QString)));
        bus.connect(service, m_path, iface, QStringLiteral("ErrorCode"), this, SLOT(onErrorCode(uint, QString)));
        bus.connect(service, m_path, iface, QStringLiteral("Finished"), this, SLOT(onFinished(uint, uint)));
        // interactive: PackageKit may ask polkit for a password prompt
        call(QStringLiteral("SetHints"),
             {QStringList{QStringLiteral("interactive=true"), QStringLiteral("locale=%1.UTF-8").arg(QLocale::system().name())}});
        return true;
    }

    /// Starts a method and waits for Finished (or a timeout, minutes: the
    /// user may take a while with the password prompt).
    bool run(const QString &method, const QVariantList &args)
    {
        const QDBusMessage reply = call(method, args);
        if (reply.type() == QDBusMessage::ErrorMessage) {
            setupError = reply.errorMessage();
            return false;
        }
        if (!finished) {
            QEventLoop loop;
            connect(this, &PkTransaction::done, &loop, &QEventLoop::quit);
            QTimer::singleShot(10 * 60 * 1000, &loop, &QEventLoop::quit);
            loop.exec();
        }
        if (!finished) {
            setupError = QStringLiteral("PackageKit did not answer");
            return false;
        }
        return true;
    }

Q_SIGNALS:
    void done();

private Q_SLOTS:
    void onPackage(uint info, const QString &packageId, const QString &)
    {
        packages << packageId;
        if (info == PK_INFO_INSTALLED) {
            installedPackages << packageId;
        }
    }
    void onErrorCode(uint code, const QString &details)
    {
        errorCode = code;
        errorDetails = details;
    }
    void onFinished(uint exit, uint)
    {
        exitCode = exit;
        finished = true;
        Q_EMIT done();
    }

private:
    QDBusMessage call(const QString &method, const QVariantList &args)
    {
        QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.PackageKit"), m_path,
                                                          QStringLiteral("org.freedesktop.PackageKit.Transaction"), method);
        msg.setArguments(args);
        msg.setInteractiveAuthorizationAllowed(true);
        return QDBusConnection::systemBus().call(msg, QDBus::Block, 30000);
    }
    QString m_path;
};

QString packageName(const QString &packageId)
{
    return packageId.section(QLatin1Char(';'), 0, 0);
}

Result removePackage(const Info &info, bool dryRun)
{
    // which installed package owns the .desktop file?
    PkTransaction search;
    if (!search.create() || !search.run(QStringLiteral("SearchFiles"), {QVariant::fromValue(PK_FILTER_INSTALLED), QStringList{info.entryPath}})) {
        return fail(ExitUnsupported, QStringLiteral("unsupported"), search.setupError);
    }
    QStringList ids = search.installedPackages.isEmpty() ? search.packages : search.installedPackages;
    ids.removeDuplicates();
    if (search.exitCode != PK_EXIT_SUCCESS || ids.isEmpty()) {
        return fail(ExitUnsupported, QStringLiteral("unsupported"),
                    QStringLiteral("No installed package owns %1").arg(info.entryPath));
    }
    QStringList names;
    for (const QString &id : std::as_const(ids)) {
        const QString name = packageName(id);
        if (AppOrigin::isProtectedPackage(name)) {
            return fail(ExitFailed, QStringLiteral("protected"),
                        QStringLiteral("%1 is part of the system (package %2) and can't be removed here").arg(info.name, name));
        }
        names << name;
    }
    names.removeDuplicates();
    emitLine({{QStringLiteral("event"), QStringLiteral("packages")}, {QStringLiteral("packages"), ids}});

    // allow_deps=false: refuse instead of removing whatever depends on it;
    // autoremove=false: leave other packages alone.
    PkTransaction remove;
    const quint64 flags = dryRun ? PK_TRANSACTION_SIMULATE : 0;
    if (!remove.create() || !remove.run(QStringLiteral("RemovePackages"), {QVariant::fromValue(flags), ids, false, false})) {
        return fail(ExitFailed, QStringLiteral("failed"), remove.setupError);
    }
    if (remove.exitCode == PK_EXIT_SUCCESS) {
        return ok(dryRun ? QStringLiteral("Would remove %1").arg(names.join(QStringLiteral(", ")))
                         : QStringLiteral("Removed %1").arg(names.join(QStringLiteral(", "))));
    }
    switch (remove.errorCode) {
    case PK_ERROR_NOT_AUTHORIZED:
    case PK_ERROR_TRANSACTION_CANCELLED:
        return fail(ExitCancelled, QStringLiteral("cancelled"), QStringLiteral("Not authorized"));
    case PK_ERROR_DEP_RESOLUTION_FAILED:
        return fail(ExitFailed, QStringLiteral("deps"),
                    QStringLiteral("Other installed software needs %1").arg(names.join(QStringLiteral(", "))));
    case PK_ERROR_CANNOT_REMOVE_SYSTEM_PACKAGE:
        return fail(ExitFailed, QStringLiteral("protected"), remove.errorDetails);
    default:
        break;
    }
    if (remove.exitCode == PK_EXIT_CANCELLED) {
        return fail(ExitCancelled, QStringLiteral("cancelled"), QStringLiteral("Cancelled"));
    }
    return fail(ExitFailed, QStringLiteral("failed"),
                remove.errorDetails.isEmpty() ? QStringLiteral("PackageKit could not remove %1").arg(names.join(QStringLiteral(", ")))
                                              : remove.errorDetails);
}

// --- Flatpak / Snap: their own CLIs handle polkit ---------------------------
Result runTool(const QString &tool, const QStringList &args, bool dryRun)
{
    const QString exe = QStandardPaths::findExecutable(tool);
    if (exe.isEmpty()) {
        return fail(ExitUnsupported, QStringLiteral("unsupported"), QStringLiteral("%1 is not installed").arg(tool));
    }
    if (dryRun) {
        return ok(QStringLiteral("Would run: %1 %2").arg(tool, args.join(QLatin1Char(' '))));
    }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.setStandardInputFile(QProcess::nullDevice());
    p.start(exe, args);
    if (!p.waitForStarted(10000)) {
        return fail(ExitFailed, QStringLiteral("failed"), p.errorString());
    }
    p.waitForFinished(-1);
    const QString out = QString::fromLocal8Bit(p.readAll()).trimmed();
    if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) {
        return ok(out.section(QLatin1Char('\n'), -1));
    }
    const QString last = out.section(QLatin1Char('\n'), -1).trimmed();
    if (last.contains(QLatin1String("Not authorized"), Qt::CaseInsensitive) || last.contains(QLatin1String("dismissed"), Qt::CaseInsensitive)) {
        return fail(ExitCancelled, QStringLiteral("cancelled"), last);
    }
    // snap without an interactive polkit path: let Discover do it
    if (tool == QLatin1String("snap") && last.contains(QLatin1String("access denied"), Qt::CaseInsensitive)) {
        return fail(ExitUnsupported, QStringLiteral("unsupported"), last);
    }
    return fail(ExitFailed, QStringLiteral("failed"), last.isEmpty() ? QStringLiteral("%1 failed").arg(tool) : last);
}

Result removeLocal(const Info &info, bool dryRun)
{
    if (dryRun) {
        return ok(QStringLiteral("Would move %1 to the Trash").arg(info.entryPath));
    }
    QFile file(info.entryPath);
    if (file.moveToTrash()) {
        return ok(QStringLiteral("Moved the launcher to the Trash"));
    }
    return fail(ExitFailed, QStringLiteral("failed"), file.errorString());
}

Result uninstall(const Info &info, bool dryRun)
{
    if (!info.valid) {
        return fail(ExitFailed, QStringLiteral("notfound"), QStringLiteral("No such application: %1").arg(info.storageId));
    }
    if (info.protectedApp) {
        return fail(ExitFailed, QStringLiteral("protected"), QStringLiteral("%1 is part of the desktop and can't be removed here").arg(info.name));
    }
    switch (info.kind) {
    case Kind::Flatpak:
        return runTool(QStringLiteral("flatpak"),
                       {QStringLiteral("uninstall"), QStringLiteral("--noninteractive"),
                        info.flatpakUser ? QStringLiteral("--user") : QStringLiteral("--system"), info.flatpakRef},
                       dryRun);
    case Kind::Snap:
        return runTool(QStringLiteral("snap"), {QStringLiteral("remove"), info.snapName}, dryRun);
    case Kind::Local:
        return removeLocal(info, dryRun);
    case Kind::Package:
        return removePackage(info, dryRun);
    case Kind::Unknown:
        break;
    }
    return fail(ExitUnsupported, QStringLiteral("unsupported"), QStringLiteral("Don't know how %1 was installed").arg(info.name));
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kgnome-overview-uninstall"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Uninstall an application (used by kgnome-overview)"));
    parser.addHelpOption();
    const QCommandLineOption infoOpt(QStringLiteral("info"), QStringLiteral("Only print how the app was installed."));
    const QCommandLineOption dryRunOpt(QStringLiteral("dry-run"), QStringLiteral("Check what would be removed, change nothing."));
    const QCommandLineOption notifyOpt(QStringLiteral("notify"), QStringLiteral("Show a desktop notification with the result."));
    parser.addOptions({infoOpt, dryRunOpt, notifyOpt});
    parser.addPositionalArgument(QStringLiteral("desktop-id"), QStringLiteral("e.g. org.kde.kate.desktop"));
    parser.process(app);
    if (parser.positionalArguments().size() != 1) {
        parser.showHelp(2);
    }

    const Info info = AppOrigin::classify(parser.positionalArguments().constFirst());
    QVariantMap infoMap = info.toMap();
    infoMap.insert(QStringLiteral("event"), QStringLiteral("info"));
    emitLine(infoMap);
    if (parser.isSet(infoOpt)) {
        return info.valid ? ExitOk : ExitFailed;
    }

    const bool dryRun = parser.isSet(dryRunOpt);
    const bool notifications = parser.isSet(notifyOpt) && !dryRun;
    const QString icon = info.iconName.isEmpty() ? QStringLiteral("edit-delete") : info.iconName;
    uint notificationId = 0;
    if (notifications && info.removable()) {
        notificationId = notify(0, icon, QStringLiteral("Uninstalling %1…").arg(info.name), QString(), 0);
    }

    const Result r = uninstall(info, dryRun);
    emitLine({{QStringLiteral("event"), QStringLiteral("done")},
              {QStringLiteral("ok"), r.exit == ExitOk},
              {QStringLiteral("code"), r.code},
              {QStringLiteral("message"), r.message}});

    if (notifications) {
        if (r.exit == ExitOk) {
            notify(notificationId, icon, QStringLiteral("%1 was uninstalled").arg(info.name), QString(), 5000);
        } else if (r.exit == ExitFailed) {
            notify(notificationId, icon, QStringLiteral("Couldn't uninstall %1").arg(info.name), r.message, 10000);
        } else if (notificationId) {
            // cancelled, or handed over to Discover: just drop the progress note
            QDBusMessage close = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
                                                                QStringLiteral("/org/freedesktop/Notifications"),
                                                                QStringLiteral("org.freedesktop.Notifications"),
                                                                QStringLiteral("CloseNotification"));
            close << notificationId;
            QDBusConnection::sessionBus().call(close, QDBus::Block, 2000);
        }
    }
    return r.exit;
}

#include "main.moc"
