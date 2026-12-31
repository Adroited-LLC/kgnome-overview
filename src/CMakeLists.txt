# SPDX-FileCopyrightText: 2026 Matt Hoffer <matt@adroited.com>
# SPDX-License-Identifier: GPL-2.0-or-later
ecm_add_qml_module(kgnomeoverviewplugin
    URI org.kgnome.overview
    VERSION 1.0
    GENERATE_PLUGIN_SOURCE
    DEPENDENCIES QtQuick
)

# Where the uninstall helper ends up (the plugin starts it by absolute path;
# ~/.local/libexec is not on PATH).
set(KGO_HELPER_PATH "${KDE_INSTALL_FULL_LIBEXECDIR}/kgnome-overview-uninstall")

target_sources(kgnomeoverviewplugin PRIVATE
    appcatalog.cpp appcatalog.h
    apporigin.cpp apporigin.h
    appsmodel.cpp appsmodel.h
    launcher.cpp launcher.h
    iconresolver.cpp iconresolver.h
    uninstaller.cpp uninstaller.h
)

target_compile_definitions(kgnomeoverviewplugin PRIVATE
    KGO_VERSION="${PROJECT_VERSION}"
    KGO_HELPER_PATH="${KGO_HELPER_PATH}"
)

target_link_libraries(kgnomeoverviewplugin PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick
    KF6::Service KF6::CoreAddons KF6::ConfigCore
)

ecm_finalize_qml_module(kgnomeoverviewplugin DESTINATION ${KDE_INSTALL_QMLDIR})

# Out-of-process uninstaller (PackageKit / Flatpak / Snap / Trash), so KWin
# never waits on a package manager or a password prompt.
add_executable(kgnome-overview-uninstall
    helper/main.cpp
    apporigin.cpp apporigin.h
)
target_include_directories(kgnome-overview-uninstall PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kgnome-overview-uninstall PRIVATE
    Qt6::Core Qt6::DBus
    KF6::Service KF6::ConfigCore
)
install(TARGETS kgnome-overview-uninstall DESTINATION ${KDE_INSTALL_LIBEXECDIR})
