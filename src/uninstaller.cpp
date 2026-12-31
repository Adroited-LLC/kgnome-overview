// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
#include "uninstaller.h"
#include "appcatalog.h"
#include "apporigin.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

#ifndef KGO_HELPER_PATH
#define KGO_HELPER_PATH ""
#endif

KGnomeUninstaller::KGnomeUninstaller(QObject *parent)
    : QObject(parent)
{
    const QString built = QStringLiteral(KGO_HELPER_PATH);
    if (!built.isEmpty() && QFileInfo(built).isExecutable()) {
        m_helper = built;
    } else {
        m_helper = QStandardPaths::findExecutable(QStringLiteral("kgnome-overview-uninstall"));
    }
    m_discover = QStandardPaths::findExecutable(QStringLiteral("plasma-discover"));
    if (m_helper.isEmpty()) {
        qWarning("kgnome-overview: uninstall helper not found (expected %s)", KGO_HELPER_PATH);
    }
    // Installs and removals change what info() would say.
    connect(AppCatalog::self(), &AppCatalog::changed, this, [this] {
        m_info.clear();
        ++m_revision;
        Q_EMIT revisionChanged();
    });
}

KGnomeUninstaller::~KGnomeUninstaller()
{
    if (m_process) {
        // let a running removal finish on its own rather than killing it halfway
        m_process->disconnect(this);
        m_process->setParent(nullptr);
        m_process = nullptr;
    }
}

QString KGnomeUninstaller::desktopId(const QString &idIn)
{
    QString id = idIn.trimmed();
    if (id.startsWith(QLatin1String("applications:"))) {
        id = id.mid(13);
    }
    if (!id.isEmpty() && !id.endsWith(QLatin1String(".desktop"))) {
        id += QLatin1String(".desktop");
    }
    return id;
}

QString KGnomeUninstaller::bareId(const QString &id)
{
    QString d = desktopId(id);
    d.chop(8);
    return d;
}

QVariantMap KGnomeUninstaller::info(const QString &storageId)
{
    const QString id = desktopId(storageId);
    if (id.isEmpty()) {
        return {};
    }
    auto it = m_info.constFind(id);
    if (it == m_info.constEnd()) {
        it = m_info.insert(id, AppOrigin::classify(id).toMap());
    }
    return *it;
}

bool KGnomeUninstaller::canUninstall(const QString &storageId)
{
    const QVariantMap i = info(storageId);
    if (!i.value(QStringLiteral("valid")).toBool() || i.value(QStringLiteral("protected")).toBool()) {
        return false;
    }
    if (i.value(QStringLiteral("removable")).toBool() && !m_helper.isEmpty()) {
        return true;
    }
    return !m_discover.isEmpty();
}

bool KGnomeUninstaller::isBusy(const QString &storageId) const
{
    return m_busy.contains(bareId(storageId));
}

void KGnomeUninstaller::setBusy(const QString &id, bool busy)
{
    const QString bare = bareId(id);
    if (busy == m_busy.contains(bare)) {
        return;
    }
    if (busy) {
        m_busy.append(bare);
    } else {
        m_busy.removeAll(bare);
    }
    Q_EMIT busyIdsChanged();
}

bool KGnomeUninstaller::uninstall(const QString &storageId)
{
    const QString id = desktopId(storageId);
    if (!canUninstall(id) || isBusy(id)) {
        return false;
    }
    const QVariantMap i = info(id);
    if (!i.value(QStringLiteral("removable")).toBool() || m_helper.isEmpty()) {
        const bool opened = openInDiscover(id);
        Q_EMIT finished(bareId(id), false, QStringLiteral("discover"), QString());
        return opened;
    }
    qInfo("kgnome-overview: uninstall %s (%s)", qPrintable(id), qPrintable(i.value(QStringLiteral("kind")).toString()));
    m_queue.append(id);
    setBusy(id, true);
    startNext();
    return true;
}

void KGnomeUninstaller::startNext()
{
    if (m_process || m_queue.isEmpty()) {
        return;
    }
    m_current = m_queue.takeFirst();
    m_buffer.clear();
    m_lastCode.clear();
    m_lastMessage.clear();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &KGnomeUninstaller::onOutput);
    connect(m_process, &QProcess::finished, this, [this](int exitCode) {
        onFinished(exitCode);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_lastCode = QStringLiteral("failed");
            m_lastMessage = m_process->errorString();
            onFinished(1);
        }
    });
    Q_EMIT started(bareId(m_current));
    m_process->start(m_helper, {QStringLiteral("--notify"), m_current});
}

void KGnomeUninstaller::onOutput()
{
    if (!m_process) {
        return;
    }
    m_buffer += m_process->readAllStandardOutput();
    int nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(nl);
        m_buffer.remove(0, nl + 1);
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        if (o.value(QLatin1String("event")).toString() == QLatin1String("done")) {
            m_lastCode = o.value(QLatin1String("code")).toString();
            m_lastMessage = o.value(QLatin1String("message")).toString();
        }
    }
}

void KGnomeUninstaller::onFinished(int exitCode)
{
    if (!m_process) {
        return;
    }
    onOutput();
    m_process->disconnect(this);
    m_process->deleteLater();
    m_process = nullptr;

    const QString id = m_current;
    m_current.clear();
    QString code = m_lastCode.isEmpty() ? (exitCode == 0 ? QStringLiteral("ok") : QStringLiteral("failed")) : m_lastCode;
    const bool ok = exitCode == 0 && code == QLatin1String("ok");
    if (code == QLatin1String("unsupported")) {
        // the helper couldn't do it (no PackageKit, file not owned by a package, ...)
        openInDiscover(id);
        code = QStringLiteral("discover");
    }
    qInfo("kgnome-overview: uninstall %s: %s %s", qPrintable(id), qPrintable(code), qPrintable(m_lastMessage));
    setBusy(id, false);
    m_info.remove(id);
    Q_EMIT finished(bareId(id), ok, code, m_lastMessage);
    startNext();
}

bool KGnomeUninstaller::openInDiscover(const QString &storageId)
{
    if (m_discover.isEmpty()) {
        return false;
    }
    const QVariantMap i = info(storageId);
    // AppStream ids are mostly the desktop id without ".desktop" (or the
    // Flatpak ref); Discover also tries the ".desktop" form.
    QString appstreamId = i.value(QStringLiteral("flatpakRef")).toString();
    if (appstreamId.isEmpty()) {
        appstreamId = bareId(storageId);
    }
    return QProcess::startDetached(m_discover, {QStringLiteral("--application"), QStringLiteral("appstream://") + appstreamId});
}
