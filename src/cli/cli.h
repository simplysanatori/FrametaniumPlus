#pragma once
#include <QStringList>
namespace ftp {
class ICore;
// True if argv asks for a headless mode (--check, --update-all --yes, --add, --install, --list).
bool isCliMode(const QStringList& args);
int runCli(ICore& core, const QStringList& args);   // lane A
}
