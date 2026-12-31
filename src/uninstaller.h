// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantMap>

class QProcess;

/**
 * Uninstalls applications for the app grid's edit mode and the app menu.
 *
 * KWin must never block or crash because of a package manager, so the work
 * happens in the kgnome-overview-uninstall helper (src/helper/main.cpp),
 * started asynchronously, one removal at a time. info() only looks at the
 * .desktop file's location and is cached.
 *
 * Ids are accepted with or without ".desktop" (and with an "applications:"
 * prefix); busyIds holds them without ".desktop", like the views use.
 */
class KGnomeUninstaller : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Uninstaller)
    QML_SINGLETON

    Q_PROPERTY(QStringList busyIds READ busyIds NOTIFY busyIdsChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(bool helperAvailable READ helperAvailable CONSTANT)

public:
    explicit KGnomeUninstaller(QObject *parent = nullptr);
    ~KGnomeUninstaller() override;

    QStringList busyIds() const { return m_busy; }
    int revision() const { return m_revision; }
    bool helperAvailable() const { return !m_helper.isEmpty(); }

    /// {valid, kind: "flatpak"|"snap"|"local"|"package"|"unknown", name,
    ///  removable, needsAuth, protected, ...}
    Q_INVOKABLE QVariantMap info(const QString &storageId);
    /// The red X / "Uninstall…" can be offered (directly or through Discover).
    Q_INVOKABLE bool canUninstall(const QString &storageId);
    /// Queue the removal; false if it can't be offered. Unknown origins (and
    /// anything the helper can't handle) open the app's page in Discover.
    Q_INVOKABLE bool uninstall(const QString &storageId);
    Q_INVOKABLE bool openInDiscover(const QString &storageId);
    Q_INVOKABLE bool isBusy(const QString &storageId) const;

Q_SIGNALS:
    void busyIdsChanged();
    void revisionChanged();
    void started(const QString &id);
    /// code: ok, cancelled, deps, protected, notfound, failed, discover
    void finished(const QString &id, bool ok, const QString &code, const QString &message);

private:
    void startNext();
    void onOutput();
    void onFinished(int exitCode);
    void setBusy(const QString &id, bool busy);
    static QString bareId(const QString &id);
    static QString desktopId(const QString &id);

    QString m_helper;
    QString m_discover;
    QHash<QString, QVariantMap> m_info;
    int m_revision = 0;
    QStringList m_busy; // bare ids: queued + running
    QStringList m_queue; // desktop ids
    QProcess *m_process = nullptr;
    QString m_current; // desktop id
    QByteArray m_buffer;
    QString m_lastCode;
    QString m_lastMessage;
};
