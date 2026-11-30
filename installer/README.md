# Installer

Fluxion is a Flash App, so it needs an installer: a small program that copies the app from some appvars into flash. you run it once.

I'm using [CEaShell-Installer](https://github.com/RoccoLoxPrograms/CEaShell-Installer) by RoccoLox Programs (with TIny_Hacker), the installer from [CEaShell](https://github.com/RoccoLoxPrograms/CEaShell). It's a git submodule in `ceashell-installer/`, pinned to one commit and not modified.

Licence stuff: the installer repo doesn't have its own LICENSE file at that commit, CEaShell is GPL-3.0. Fluxion itself is MIT, the installer is a separate program (`FLUXINST.8xp`) that just ships next to it, none of its code goes into Fluxion.

## Config

It didn't need any code changes, its makefile takes make variables and Fluxion's `makefile` passes them in:

| Variable            | Value               | What                                     |
|---------------------|---------------------|------------------------------------------|
| `NAME`              | `FLUXINST`          | installer program name                   |
| `DESCRIPTION`       | `Fluxion Installer` | what shells show                         |
| `ICON`              | Fluxion's `icon.png`| icon shells show                         |
| `APPVAR_PREFIX`     | `FLUXAP`            | appvars are `FLUXAP0`, `FLUXAP1`, ...    |
| `APPVAR_SPLIT_SIZE` | `65200`             | bytes per appvar (same as CEaShell)      |

The prefix is 6 characters on purpose. An appvar name is 8 characters at most and the OS's `os_ChkFindSym` cuts a longer one, so with a 7 character prefix (`FLUXAPP`) the 11th appvar, `FLUXAPP10`, was looked up as `FLUXAPP1`. The installer then found the same appvar again for every index up to 99, worked out an app of 6 MB, started it at a wrapped address and wrote relocations to wherever that pointed, which invalidated the OS on a real calculator. `tools/check_appvars.py` runs at the end of `make installer` and fails the build if the names aren't `PREFIX` + the index exactly.

## Patches

Anything i change in the installer is a patch in `installer/patches/`, applied (`patch -p1`) to the copy in `build-installer/` by `make installer`, so the submodule stays as upstream has it.

- `0001-sanity-checks.patch`: refuses to install (no flash is touched) when an appvar is found twice, when the app adds up to over 3 MB, or when it would start below `0x100000`. None of these happen with a correct set of appvars, they are what the prefix bug above looked like, so they turn a repeat of it into an error message.

## Build

```sh
git submodule update --init   # once, after cloning
make installer
```

That builds Fluxion as an app (`bin-app/Fluxion.8ek`), builds the installer in a copy (`build-installer/`, so the submodule never gets touched), and puts the stuff to send in `bin-installer/`:

- `FLUXINST.8xp` the installer
- `FLUXAP.0.8xv`, `FLUXAP.1.8xv`, ... the app split into appvars

Send all of them and run `FLUXINST`.

## Updating the pinned commit

```sh
git -C installer/ceashell-installer fetch
git -C installer/ceashell-installer checkout <commit>   # e.g. origin/main
git add installer/ceashell-installer
make installer
```

It builds whatever commit is staged, so `git add` it first. Also check upstream's makefile still has the same variables.
