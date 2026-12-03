# Media Downloader Modern

Paste a link, choose what to save, and download it. This fork by **sscoob** gives Francis Banyikwa’s Media Downloader a new Qt frontend with light and dark themes, orange controls, and the same download engines.

![Download page in dark mode](docs/screenshots/download-dark.png)

## Get it for Windows

1. Open the [latest release](https://github.com/sscoob/media-downloader-modern/releases/latest).
2. Download **MediaDownloaderModern-6.0.0.setup.exe** and run it. Choose the current-user install to install without administrator access.
3. For a portable copy, extract **MediaDownloaderQt6-6.0.0.zip** and open **media-downloader.exe** inside the extracted folder. Keep the included `local` folder beside it.

The installer can sit alongside the original app. Installed copies share preferences, presets and extensions with the original app, but keep their own unfinished download list. Modern checks its own GitHub releases for app updates.

## What's different

- A sidebar for single downloads, batches, playlists, the library, settings and about. Press Ctrl+1 to Ctrl+6 to switch.
- One click format buttons: Auto, Best, 1080p, 720p and MP3. 1080p and 720p take the closest quality there is instead of failing. Every preset is still under **More**.
- Download lists are cards with a thumbnail, a progress bar and a clear result. Failed downloads say why.
- The log is tucked behind **Details**, engine and option fields behind **Advanced**.
- Light, dark and system themes. Your own theme files still work.
- A resizable window that also fits small screens.

| | |
| --- | --- |
| ![Batch](docs/screenshots/batch-dark.png) | ![Playlist](docs/screenshots/playlist-dark.png) |
| ![Library](docs/screenshots/library-dark.png) | ![Settings](docs/screenshots/settings-dark.png) |
| ![Light mode](docs/screenshots/download-light.png) | |

New labels are in English only. Labels that come from the original app keep their translations.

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
