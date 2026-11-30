# Shipping checklist

What has to be done before a release.

## The app
- [ ] `make installer` builds clean (no warnings past the linker's executable stack ones)
- [ ] `FLUXINST` installs it on OS 5.8.0 and it runs from the apps menu
- [ ] Doesn't crash or RAM-reset on nasty inputs (huge exponents, deep nesting, divide by zero)

## The page
- [ ] `python3 tools/check_demos.py feature` and `demo` have no `??` except stored variables, which ends on "deleted" on purpose (a stale demo plays the wrong thing on the page)
- [ ] the Nspire demos still end right (the checker's node driver, or by hand on the page's Nspire toggle)
- [ ] `python3 tools/wall.py` if a tile's answer changed, and the release notes are in `docs/releases.md` (the page's what's new reads them)

## README
- [ ] What it is, with screenshots
- [ ] Install steps: arTIfiCE on OS 5.5+, and the [CE C libraries](https://github.com/CE-Programming/libraries/releases) (`graphx` etc. have to be on the calculator too)
- [ ] How to use it (keys)
- [ ] Credit PineappleCAS, keep its MIT licence text

## Release
- [ ] `make release`, then a GitHub release with everything in `release/Fluxion-<version>/` (`Fluxion-TI84CE-TIConnectCE.b84`, `Fluxion-TI84CE-TiLP.tig`, `Fluxion-TI84CE-loose-files.zip` with the loose `FLUXINST.8xp` + `FLUXAP` appvars, and `Fluxion-Nspire.tns`)
- [ ] The Linux tarball (`sh tools/linux-tarball.sh vX.Y.Z`) runs from a fresh unpack, data lands in `fluxion-data/`
- [ ] Demo video recorded in CEmu (most people don't have a CE)

---
Back to [goals](goals.md)
