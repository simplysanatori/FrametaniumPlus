// Is the app running? Looks at /proc: exe, cwd and command line under the install path (Wine and FEX
// apps show up there), and the listed process names (comm, exe and argument basenames).
#pragma once
#include <QStringList>
#include <optional>

namespace ftp::procs {

struct Running { int pid = 0; QString name; };

// paths: install folders or files (AppImage). names: process names from the app's config.
std::optional<Running> find(const QStringList& paths, const QStringList& names);

} // namespace ftp::procs
