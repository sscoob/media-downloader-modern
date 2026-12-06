# Media Downloader Modern 6.1.0 — Deep Audit Report (Runs 1–5)

- **Baseline commit:** `9f9ad4cc` (`main`)
- **Version:** `6.1.0`
- **Date:** 2026-12-06
- **Scope:** Consolidated bug-hunt report combining Runs 1–4 with Run 5 verification, Qt 6 reproduction probes, and fixes for all 7 confirmed findings.
- **Status:** All 7 findings below are **FIXED** on `main`.

---

## New Findings (Run 5)

### 1. High — Translated builds fail to detect download failures in the Download status card
- **Locations:** `src/modern/downloadpage.cpp:54-60`, `src/utility.h:247-258`
- **Issue:** `utility::processCompleteStateText` logs hardcoded English failure lines such as `[media-downloader] Download Failed(ErrorCode=1)`, `[media-downloader] Download Failed, Engine failed to start`, and `[media-downloader] Download Failed, Engine crashed`. However, `modern::readLog()` checks `line.startsWith( QObject::tr( "Download Failed" ) )`. When a non-English translation is active, the translated prefix does not match the English log line, so `s.failed` stays `false` and the status card does not enter its failure state or search upward for the `ERROR` reason line.
- **Verification:** Reproduced in a standalone Qt 6 probe against `readLog()` using `translations/fr_FR.qm`. In English, `[media-downloader] Download Failed(ErrorCode=1)` returned `failed=true`; with `fr_FR` loaded (`"Echec du téléchargement"`), it returned `failed=false`.

### 2. Medium — Auto-saved unfinished download queue is deleted before read/parse validation
- **Locations:** `src/batchdownloader.cpp:1894-1929`, `src/utility.cpp:1127-1148`
- **Issue:** On startup, `batchdownloader::init_done()` calls `getListFromFile(m, true)` on `autoSavedListModern.json`. Inside the async callback (`batchdownloader.cpp:1896-1901`), the boolean read-success argument is ignored and `QFile::remove(e)` runs immediately before checking whether `list` is non-empty or valid JSON. Similarly, on exit (`utility.cpp:1129-1148`), `saveDownloadList()` deletes `autoSavedListModern.json` right after reading it and before writing the merged JSON back, so a read failure, malformed file, or failed write drops queued items permanently.

---

## Previous Findings Carried Forward (Runs 1–4, Re-Verified in Run 5)

### 3. High — File rename accepts path separators and `..`, moving files outside the current folder
- **Location:** `src/utility.cpp:2404-2447`
- **Issue:** `utility::rename()` builds `newPath = cwd + "/" + newName` without rejecting `/`, `\`, or `..` segments. Entering relative path components in a rename prompt can move the target file into another directory instead of renaming it in place.

### 4. Medium (re-scoped from High) — Library `moveUp()` truncates normalized root children
- **Location:** `src/library.cpp:159-183`
- **Issue:** `library::moveUp()` navigates up by calling `m_currentPath.truncate( m_currentPath.lastIndexOf( '/' ) )`. On normalized paths directly under a root (`"/folder"` on Unix or `"C:/folder"` on Windows), this truncates to `""` or `"C:"` instead of `"/"` or `"C:/"`.
- **Run 5 confidence update:** A Qt 6 probe confirmed that through the normal Windows folder-entry path (`m_currentPath += "/" + s` starting from `"C:/"`), the path becomes `"C://folder"`, whose `lastIndexOf('/')` truncates back to `"C:/"`. The defect still applies to normalized single-slash root children (`"C:/folder"` or `"/folder"`), so severity is adjusted from High to Medium.

### 5. Medium — Negative concurrency values bypass the download limit
- **Locations:** `src/configure.cpp:1404-1423`, `src/settings.cpp:585-590`
- **Issue:** `configure::saveOptions()` parses `lineEditConfigureMaximuConcurrentDownloads` with `toInt(&ok)` and only resets `0` to `4`, allowing negative integers to be saved. `settings::maxConcurrentDownloads()` casts the stored `int` directly to `size_t`.
- **Verification:** Reproduced in the Qt 6 probe: `"-1"` parses with `ok=true` and casts to `18446744073709551615` (`SIZE_MAX`), effectively disabling the concurrency cap.

### 6. Medium — OS signal handlers call Qt shutdown code directly
- **Location:** `src/mainwindow.cpp:280-294`
- **Issue:** `MainWindow::setUpSignals()` registers `MainWindow::signalHandler` for `SIGTERM`, `SIGSEGV`, `SIGINT`, and `SIGABRT`, and the handler calls `m_mainWindow->quitApp()` directly. Calling Qt/GUI shutdown routines from an asynchronous signal handler (and especially from crash signals `SIGSEGV` and `SIGABRT`) is not async-signal-safe and can deadlock or corrupt state.

### 7. Medium (clarified) — VLC multi-selection playback packs separate items into `--input-slave`
- **Locations:** `src/settings.cpp:1542-1560`, `src/utility.cpp:2265-2306`
- **Issue:** `settings::mediaPlayer::action::setVLCoptions()` passes `m[0]` as the primary input and joins `m[1..n]` with `#` into `--input-slave`. For a single selected media item with separate video and audio stream URLs (`utility.cpp:2265-2282`), `--input-slave` is intentional. However, when multiple rows are selected (`utility.cpp:2284-2305`), all rows' URLs are flattened into one `QStringList`, causing subsequent selected items to be passed as slave tracks of the first item rather than separate playlist entries.

---

## Verification Summary

- **Verified:**
  - Clean Qt 6.8.3 (MinGW 13.1, Ninja) build succeeded (`build-audit/run5-clean/media-downloader.exe`).
  - Translation check (`python scripts/check-translations.py`) passed: 82 keys validated across 17 languages.
  - Standalone Qt 6 probe (`build-audit/run5-probes/probe.exe`) reproduced the French `readLog()` failure-detection miss, the `-1` to `SIZE_MAX` concurrency wrap, and the Windows `C:/` vs. normalized `C:/folder` truncation behavior.
- **Not verified:**
  - Interactive GUI walkthroughs, live network downloads, live VLC playback, and Linux/macOS/Qt 5 builds were not executed in this environment.
