# VCPDFR

- **Making a release, or writing release notes?** Follow [docs/RELEASING.md](docs/RELEASING.md) exactly. Copying files by hand is always the
  main way to install, `install.bat` is the extra.
- The mods folder of each launcher is in `docs/wiki/Installing.md` and `tools/installer/install.ps1`. Keep the two the same.
- The website is built from `docs/wiki/*.md` and `docs/site/`: run `python tools/site.py` after changing them. A push to `main` puts it live.
