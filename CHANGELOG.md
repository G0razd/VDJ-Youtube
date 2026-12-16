# Changelog

All notable changes to this project will be documented in this file.

## [1.5] - Unreleased
### Fixed
- Songs load and download again: YouTube rarely offers one file with both sound and picture any more, so the plugin now falls back to the audio track.
- Videos whose id starts with a dash can be played and downloaded.
- Downloads merged with `ffmpeg` are saved instead of being reported as failed.
- A song starts as soon as its stream is ready, not after its whole background download.
- A failed download leaves no broken file, and can be tried again without restarting VirtualDJ.
- Searches with quotes or letters outside the Windows code page work.
### Added
- The reason a song could not be loaded or downloaded is shown instead of a general error.
- When YouTube refuses a request and the bundled `yt-dlp.exe` is more than 14 days old, the plugin updates it once and tries again.

## [1.4] - 2025-12-30
### Fixed
- Fixed "Download Now" causing playback errors by downloading to a temporary file first.
- Added debug logging to `vdj_youtube_debug.log`.
- Re-enabled "Download Now" context menu.

## [1.2] - 2025-12-30
### Fixed
- Disabled "Download Now" context menu temporarily due to stability issues.
- Fixed GitHub Actions release workflow permissions (403 error).

## [1.1] - 2025-12-30
### Fixed
- Fixed `yt-dlp` path detection: now falls back to system `yt-dlp` if the bundled executable is missing.
- Fixed 1080p playback issues by forcing MP4 container merging.

## [1.0] - 2025-12-30
### Added
- Initial release.
- Search and Stream from YouTube.
- 1080p video support (requires ffmpeg).
- Caching system ("Download Now").
- History folder for cached tracks.
- Playlist caching support.
- Embedded icon.
