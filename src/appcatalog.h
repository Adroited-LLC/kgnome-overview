// SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

class KDirWatch;

/**
 * The installed applications, shared by every AppsModel (app grid, dash
 * favourites, search). Queried from KApplicationTrader once per KSycoca
 * change (debounced) instead of once per model, with icon paths resolved
 * once. Everything here runs on KWin's main thread, so the work per change
 * must stay small.
 */
class AppCatalog : public QObject
{
    Q_OBJECT

public:
    struct Entry {
        QString name;
        QString iconName;
        QString storageId;
        QString genericName;
        QString comment;
        QString keywords;
        QString entryPath;
        QString iconPath;
    };

    static AppCatalog *self();

    /// Visible applications, sorted by name (locale-aware, case-insensitive).
    const QVector<Entry> &entries() const { return m_entries; }

    /// Any application by storage id ("applications:" prefix and missing
    /// ".desktop" are accepted), including NoDisplay ones (favourites).
    bool entryFor(const QString &storageId, Entry &out) const;

    /// Increments on every reload; lets callers cache per-generation data.
    quint64 generation() const { return m_generation; }

Q_SIGNALS:
    /// The application list (or the icon theme) changed.
    void changed();

private:
    explicit AppCatalog(QObject *parent);
    void scheduleReload();
    void reload();
    void checkIconTheme();
    static QString currentIconTheme();

    QVector<Entry> m_entries;
    QHash<QString, int> m_byId;
    QTimer m_debounce;
    KDirWatch *m_globalsWatch = nullptr;
    QString m_iconTheme;
    quint64 m_generation = 0;
};
