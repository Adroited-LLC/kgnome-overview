# Packaging kgnome-overview

`CMakeLists.txt` installs everything system-wide when `KGO_INSTALL_PACKAGES=ON` (the default):

- QML module `org.kgnome.overview` → `${KDE_INSTALL_QMLDIR}/org/kgnome/overview/`
- Out-of-process uninstall helper → `${KDE_INSTALL_LIBEXECDIR}/kgnome-overview-uninstall`
- KWin effect package → `${KDE_INSTALL_DATADIR}/kwin/effects/kgnomeoverview/` (excluding `BackendLocal.qml.in`)
- Plasma plasmoids → `${KDE_INSTALL_DATADIR}/plasma/plasmoids/org.kgnome.{overview.showapps,systemsheet}/`
- Helper scripts → `${KDE_INSTALL_DATADIR}/kgnome-overview/scripts/`
- Convenience symlinks in `${KDE_INSTALL_BINDIR}`:
  - `kgnome-overview-make-default`
  - `kgnome-overview-restore-defaults`

## Fedora (RPM / COPR)

Local test build from a git checkout:

```sh
ver=$(awk '/^Version:/ {print $2}' packaging/fedora/kgnome-overview.spec)
mkdir -p /tmp/rpmbuild/{SOURCES,SPECS,BUILD,RPMS,SRPMS}
git archive --format=tar.gz --prefix="kgnome-overview-${ver}/" HEAD \
    -o "/tmp/rpmbuild/SOURCES/kgnome-overview-${ver}.tar.gz"
rpmbuild -bb --define "_topdir /tmp/rpmbuild" packaging/fedora/kgnome-overview.spec
rpm -qlp /tmp/rpmbuild/RPMS/*/kgnome-overview-*.rpm
```

For Fedora COPR, create a project pointing at this GitHub repo using the **SCM** source type:

- Clone URL: `https://github.com/Adroited-LLC/kgnome-overview.git`
- Spec file path: `packaging/fedora/kgnome-overview.spec`
- Enable the GitHub webhook so tagged releases / pushes rebuild automatically (or use `rpkg`/SRPM upload for tagged tarballs matching `Source0`).

## Arch Linux (AUR)

When publishing a tagged release tarball:

```sh
cd packaging/arch
updpkgsums                     # replaces SKIP with the real tarball SHA-256
makepkg --printsrcinfo > .SRCINFO
makepkg -si                    # optional local build & install test
```

Push `PKGBUILD`, `kgnome-overview.install`, and `.SRCINFO` to the AUR git repo.

## Version bumps

Update the version in all five places when cutting a release:

1. `CMakeLists.txt` (`project(... VERSION x.y.z)`)
2. `package/metadata.json` (`KPlugin.Version`)
3. `packaging/fedora/kgnome-overview.spec` (`Version:` + `%changelog`)
4. `packaging/arch/PKGBUILD` (`pkgver=`)
5. `CHANGELOG.md`
