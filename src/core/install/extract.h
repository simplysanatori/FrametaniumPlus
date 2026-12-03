// Unpacking with libarchive, refusing anything that could land outside the target folder.
#pragma once
#include <QString>
#include <functional>

namespace ftp::archive {

// destDir is made if needed. Refuses absolute names, "..", links that point outside, device files.
bool extract(const QString& archivePath, const QString& destDir, QString* error,
             const std::function<bool()>& cancelled = {});
// The folder that holds the release: the only top-level folder, else dir itself.
QString contentRoot(const QString& dir);

} // namespace ftp::archive
