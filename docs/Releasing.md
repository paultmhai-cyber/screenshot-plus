# Checklist for making a new release

These are the code changes that need to take place:
- [ ] Update version in `CMakeLists.txt` (`SCREENSHOTPLUS_VERSION`)
- [ ] Update the same version in `snapcraft.yaml`, `flake.nix` and the
      man page date in `data/man/man1/screenshot-plus.1`
- [ ] Update version and changelog at `packaging/debian/changelog`
- [ ] Update version and changelog at `packaging/rpm/screenshot-plus.spec`
- [ ] Update `data/appdata/org.screenshotplus.ScreenshotPlus.metainfo.xml`
      (new `<release>` entry)
- [ ] Commit and push to a PR
- [ ] Merge PR to master
- [ ] Create and push git tag `v<version>` on master
- [ ] Manually retrigger the Github actions so it uses the latest git tag 

These are the steps for actually making the release:
- [ ] Download all binaries from CI run started from PR related to code changes shown above
- [ ] Create sha256 for each binary and compare against sha256 shown in the CI to verify there was no corruption or inserted malware
- [ ] Create a new "New Release" in Github and explain changes in release notes
- [ ] Upload all binaries and sha's
- [ ] Check flatpak manifest `packaging/flatpak/org.screenshotplus.ScreenshotPlus.yml` pins still match `CMakeLists.txt` (Qt-Color-Widgets commit, KDSingleApplication tag); the Linux-pack workflow rewrites `branch: master` to the built commit, so no manual version bump is needed there
