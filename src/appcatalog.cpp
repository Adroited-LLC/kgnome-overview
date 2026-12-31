// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
#include "appcatalog.h"
#include "iconresolver.h"

#include <KApplicationTrader>
#include <KConfig>
#include <KConfigGroup>
#include <KDirWatch>
#include <KService>
#include <KSycoca>

#include <QCollator>
#include <QCoreApplication>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace
{
QString normalizedId(const QString &idIn)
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

AppCatalog::Entry entryFromService(const KService::Ptr &s)
{
    AppCatalog::Entry e;
    e.name = s->name();
    e.iconName = s->icon();
    e.storageId = s->storageId();
    e.genericName = s->genericName();
    e.comment = s->comment();
    e.keywords = s->keywords().join(QLatin1Char(' '));
    e.entryPath = s->entryPath();
    e.iconPath = IconResolver::resolve(e.iconName);
    return e;
}
}

AppCatalog *AppCatalog::self()
{
    // Parented to the application so it goes away with KWin's QCoreApplication,
    // before KSycoca's own globals.
    static AppCatalog *s_self = new AppCatalog(QCoreApplication::instance());
    return s_self;
}

AppCatalog::AppCatalog(QObject *parent)
    : QObject(parent)
{
    // KSycoca often reports several changes in a row (one per touched
    // directory, then the rebuild); refresh once when they settle.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(300);
    connect(&m_debounce, &QTimer::timeout, this, &AppCatalog::reload);
    connect(KSycoca::self(), &KSycoca::databaseChanged, this, &AppCatalog::scheduleReload);

    // An icon theme switch in System Settings doesn't touch KSycoca.
    m_iconTheme = currentIconTheme();
    m_globalsWatch = new KDirWatch(this);
    m_globalsWatch->addFile(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals"));
    connect(m_globalsWatch, &KDirWatch::dirty, this, &AppCatalog::checkIconTheme);
    connect(m_globalsWatch, &KDirWatch::created, this, &AppCatalog::checkIconTheme);

    reload();
}

QString AppCatalog::currentIconTheme()
{
    KConfig globals(QStringLiteral("kdeglobals"), KConfig::NoGlobals);
    return globals.group(QStringLiteral("Icons")).readEntry("Theme", QStringLiteral("breeze"));
}

void AppCatalog::checkIconTheme()
{
    const QString theme = currentIconTheme();
    if (theme != m_iconTheme) {
        m_iconTheme = theme;
        scheduleReload();
    }
}

void AppCatalog::scheduleReload()
{
    m_debounce.start();
}

void AppCatalog::reload()
{
    IconResolver::clearCache();

    const KService::List services = KApplicationTrader::query([](const KService::Ptr &s) {
        return s->isApplication() && !s->noDisplay() && s->showInCurrentDesktop() && s->showOnCurrentPlatform();
    });
    QVector<Entry> entries;
    entries.reserve(services.size());
    QSet<QString> seen;
    for (const KService::Ptr &s : services) {
        if (seen.contains(s->storageId())) {
            continue;
        }
        seen.insert(s->storageId());
        entries << entryFromService(s);
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    std::sort(entries.begin(), entries.end(), [&collator](const Entry &a, const Entry &b) {
        return collator.compare(a.name, b.name) < 0;
    });

    m_entries = entries;
    m_byId.clear();
    m_byId.reserve(m_entries.size());
    for (int i = 0; i < m_entries.size(); ++i) {
        m_byId.insert(m_entries.at(i).storageId, i);
    }
    ++m_generation;
    Q_EMIT changed();
}

bool AppCatalog::entryFor(const QString &storageId, Entry &out) const
{
    const QString id = normalizedId(storageId);
    if (id.isEmpty()) {
        return false;
    }
    const auto it = m_byId.constFind(id);
    if (it != m_byId.constEnd()) {
        out = m_entries.at(*it);
        return true;
    }
    const KService::Ptr s = KService::serviceByStorageId(id);
    if (!s || !s->isApplication()) {
        return false;
    }
    out = entryFromService(s);
    return true;
}
