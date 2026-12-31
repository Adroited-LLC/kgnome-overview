# SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.20)
project(kgnome-overview
    VERSION 0.1.0
    DESCRIPTION "GNOME Shell-style overview, app grid and system menu for KDE Plasma 6"
    LANGUAGES CXX)

set(QT_MIN_VERSION 6.6.0)
set(KF_MIN_VERSION 6.0.0)

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMQmlModule)
include(FeatureSummary)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core DBus Gui Qml Quick)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Service CoreAddons Config)

add_subdirectory(src)

option(KGO_INSTALL_PACKAGES "Install KWin effect, Plasma plasmoids, and helper scripts" ON)
if(KGO_INSTALL_PACKAGES)
    install(DIRECTORY package/
        DESTINATION ${KDE_INSTALL_DATADIR}/kwin/effects/kgnomeoverview
        PATTERN "BackendLocal.qml.in" EXCLUDE
    )
    install(DIRECTORY plasmoid/org.kgnome.overview.showapps/
        DESTINATION ${KDE_INSTALL_DATADIR}/plasma/plasmoids/org.kgnome.overview.showapps
    )
    install(DIRECTORY plasmoid/org.kgnome.systemsheet/
        DESTINATION ${KDE_INSTALL_DATADIR}/plasma/plasmoids/org.kgnome.systemsheet
    )
    install(PROGRAMS
        scripts/make-default.sh
        scripts/restore-defaults.sh
        scripts/system-menu.sh
        DESTINATION ${KDE_INSTALL_DATADIR}/kgnome-overview/scripts
    )
    file(RELATIVE_PATH _make_default_rel
        "${KDE_INSTALL_FULL_BINDIR}"
        "${KDE_INSTALL_FULL_DATADIR}/kgnome-overview/scripts/make-default.sh")
    file(RELATIVE_PATH _restore_defaults_rel
        "${KDE_INSTALL_FULL_BINDIR}"
        "${KDE_INSTALL_FULL_DATADIR}/kgnome-overview/scripts/restore-defaults.sh")
    install(CODE "
        file(MAKE_DIRECTORY \"\$ENV{DESTDIR}${KDE_INSTALL_FULL_BINDIR}\")
        execute_process(COMMAND \"${CMAKE_COMMAND}\" -E create_symlink
            \"${_make_default_rel}\"
            \"\$ENV{DESTDIR}${KDE_INSTALL_FULL_BINDIR}/kgnome-overview-make-default\")
        execute_process(COMMAND \"${CMAKE_COMMAND}\" -E create_symlink
            \"${_restore_defaults_rel}\"
            \"\$ENV{DESTDIR}${KDE_INSTALL_FULL_BINDIR}/kgnome-overview-restore-defaults\")
    ")
endif()

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
