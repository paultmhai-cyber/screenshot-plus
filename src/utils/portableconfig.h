// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+: portable-mode path handling (config travels with the exe).

#pragma once

#include <QString>

// Pure path logic for portable mode, kept free of ConfigHandler so it can
// be unit-tested with plain QtCore.
//
// Portable mode is on when the executable's directory contains a marker
// file `portable.ini`, an existing `screenshot-plus.ini`, or a legacy
// `flameshot.ini` from previous portable builds (migrated once by
// configFilePath()), AND that directory is writable. The portable ZIP
// ships the marker; deleting the marker and both config files opts
// back into per-user settings even in that build, as the marker file
// and README promise.
// Otherwise the caller must fall back to the per-user config location
// (AppData on Windows) so the installer build behaves as before.
namespace PortableConfig {

// True if a new file can actually be created in the directory. This is a
// real probe, not just permission bits: a portable folder copied into
// Program Files or onto read-only media must fall back to AppData.
bool directoryIsWritable(const QString& directoryPath);

bool isPortableDirectory(const QString& directoryPath);

// Full path of the config file to use beside the executable, or an empty
// string when portable mode is off / the directory is not writable.
// Migrates a legacy `flameshot.ini` (previous portable builds) to
// `screenshot-plus.ini` on first use.
QString configFilePath(const QString& directoryPath);

// Turn the stored savePath value into a directory usable on THIS machine.
// Relative paths resolve against the executable directory (so a folder
// inside the portable tree keeps working on every machine / drive letter).
// Empty or non-existent paths (e.g. an absolute path from another PC)
// fall back to fallbackPath, which the caller derives per machine
// (Pictures folder), instead of raising a configuration error.
QString resolveSavePath(const QString& storedPath,
                        const QString& applicationDirectory,
                        const QString& fallbackPath);

// Turn a savePath chosen on this machine into the value worth storing.
// In portable mode: a folder inside the portable tree is stored relative,
// the machine's default Pictures folder is stored as empty (each machine
// re-derives its own), and any other absolute folder is stored as-is
// (resolveSavePath falls back gracefully where it does not exist).
QString storableSavePath(const QString& savePath,
                         const QString& applicationDirectory,
                         const QString& defaultSavePath,
                         bool portableMode);

} // namespace PortableConfig
