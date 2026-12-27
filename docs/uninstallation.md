# Uninstallation

## Automatic Uninstallation

If you used the installer, remove the plugin like any other Windows app: open **Settings > Apps > Installed apps** (or **Control Panel > Programs and Features**) and find **MXBMRP3**. **Uninstall** removes it from every game and keeps your settings; **Modify** lets you pick which games to remove from, or delete your settings too. Either deletes the plugin DLO, `mxbmrp3_data.pkz`, Setup's `mxbmrp3_install.ini` and the `mxbmrp3_data\` and `mxbmrp3_update_backup\` folders.

Installed with the older `mxbmrp3-Setup.exe`? Its **Uninstall** lets you pick games and delete your settings too, and you can also run `mxbmrp3_uninstall.exe` from any game's `plugins\` folder.

Removed an install from 1.37.0 or older that you had updated from inside the plugin? It leaves one file behind: see [Troubleshooting](troubleshooting.md#installing-over-or-removing-an-older-version).

## Manual Uninstallation

If you installed from the ZIP, delete the files you added from each game's `plugins\` folder:

- the plugin DLO (`mxbmrp3.dlo`, `mxbmrp3_gpb.dlo`, or `mxbmrp3_krp.dlo`)
- `mxbmrp3_data.pkz`, and the `mxbmrp3_data\` folder if there is one (it holds only copies of your own files)
- the `mxbmrp3_update_backup\` folder, if you've ever updated from inside the plugin

**Leave the game's own files in place** - `proxy64.dlo`, `proxy_udp64.dlo`, `xinput64.dli`, and `telemetry64.dlo` (GP Bikes). They are not part of the plugin.

## Settings & Data

Both methods leave your settings, profiles, and stats untouched (unless you tick the uninstaller's option to remove them), so an upgrade or reinstall keeps them. To remove them by hand, delete the per-game folder:

```
Documents\PiBoSo\[Game]\mxbmrp3\
```
