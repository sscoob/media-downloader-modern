# Media Downloader Modern

Paste a link, choose what to save, and download it. This fork by **sscoob** gives Francis Banyikwa’s Media Downloader a new Qt frontend with light and dark themes, orange controls, and the same download engines.

![Download page in dark mode](docs/screenshots/download-dark.png)

## Get it for Windows

1. Open the [latest release](https://github.com/sscoob/media-downloader-modern/releases/latest).
2. Download **MediaDownloaderModern-x.y.z.setup.exe** and run it. Choose the current-user install to install without administrator access.
3. For a portable copy, extract **MediaDownloaderQt6-x.y.z.zip** and open **media-downloader.exe** inside the extracted folder. Keep the included `local` folder beside it.

Or paste this into PowerShell. It downloads the newest installer, checks its SHA-256 sum and starts it:

```powershell
irm https://raw.githubusercontent.com/sscoob/media-downloader-modern/main/scripts/install.ps1 | iex
```

The installer is not code signed, so Windows may ask before it runs. Releases after 6.0.0 carry a GitHub build attestation that proves they were built from this source: `gh attestation verify <file> --repo sscoob/media-downloader-modern`.

The installer can sit alongside the original app. Installed copies share preferences, presets and extensions with the original app, but keep their own unfinished download list. Modern checks its own GitHub releases for app updates.

## What's different

- A sidebar for single downloads, batches, playlists, the library, settings and about. Press Ctrl+1 to Ctrl+6 to switch.
- One click format buttons: Auto, Best, 1080p, 720p and MP3. 1080p and 720p take the closest quality there is instead of failing. Every preset is still under **More**.
- Download lists are cards with a thumbnail, a progress bar and a clear result. Failed downloads say why.
- The log is tucked behind **Details**, engine and option fields behind **Advanced**.
- Light, dark, pure dark and system themes apply instantly with no restart. Platform Default follows Windows Light/Dark mode live, and your own theme files still work.
- Smooth, short animations everywhere. One switch in Settings turns them off.
- Drop one link, many links, or a `.txt` file of links anywhere on the window with a live drop hint. Open the folder with one click when a download is done.
- The new labels are translated to every language of the app.
- A resizable window that also fits small screens.
- Keyboard first: press F1 for the list. Ctrl+V pastes a copied link (or multiple links in Batch) from anywhere, Ctrl+L jumps to the link box, Delete removes selected idle items, Esc or clicking outside closes dialogs, Alt+Left/Right (and mouse Back/Forward) moves between pages.
- The link box offers the link on your clipboard with one click, unwraps copied quotes/brackets automatically, and offers to open playlist or channel links directly in Playlist.
- Status card shows live speed and ETA, one-click retry, copy error, and copy log.
- Batch and Playlist show live counts with one-click **Retry failed** and **Clear done** actions. Library auto-refreshes, shows item/match counts, and supports search (`Ctrl+F`), `F2`, `Delete`, `Backspace`, `Enter` and `F5`.
- Progress on the Windows taskbar button, window title, and tray tooltip, with taskbar flash when everything finishes in the background.

| | |
| --- | --- |
| ![Batch](docs/screenshots/batch-dark.png) | ![Playlist](docs/screenshots/playlist-dark.png) |
| ![Library](docs/screenshots/library-dark.png) | ![Settings](docs/screenshots/settings-dark.png) |
| ![Light mode](docs/screenshots/download-light.png) | |

## Bugs fixed on top of the original

- Closing the window with the tray icon enabled quit the app.
- Deleting a folder in Library followed junctions and deleted files outside of it.
- Canceling a delete went on with the next file, and a delete prompt could act on another row.
- Sizes above 2 GiB, the order of formats, progress numbers and some file names were wrong.
- Batch took the keyboard focus away from other pages whenever an item was added.

Each fix is also a small branch on top of the original code (`fix/...`).

## Build on Windows

Use Qt 6.8.3 for MinGW 64-bit with the `qtimageformats` module (WebP thumbnails), MinGW 13.1, CMake, Ninja, and Windows PowerShell 5.1 or newer. From the project folder, run:

```powershell
.\scripts\build-release.ps1 -QtRoot 'C:\Qt\6.8.3\mingw_64' -MingwRoot 'C:\Qt\Tools\mingw1310_64'
```

The script finds CMake and Ninja in Visual Studio Build Tools or on PATH. It verifies and bundles the official upstream 5.6.8 third-party tools, and uses Inno Setup to build the installer. If needed, it downloads a hash-checked portable Inno Setup compiler. Use `-InnoDir` to choose its folder. Find the portable ZIP, installer, and checksums in `dist`.

## Syncing with upstream

Add [Media Downloader](https://github.com/mhogomchungu/media-downloader) as the `upstream` Git remote and fetch its tags. Merge a reviewed upstream tag on a separate branch. Keep the fork’s updater URL, version, installer identity, and release workflow. The layout lives in `src/modern` and reuses the widgets from `src/mainwindow.ui`. Test downloads and both Windows packages before merging.

## License and credits

Media Downloader by **Francis Banyikwa**. Redesigned frontend by **sscoob**. The app is licensed under [GPL version 2 or later](LICENSE.txt). The [Lucide icon license](src/modern/icons/LICENSE) and the licenses included with bundled tools apply to those components.
