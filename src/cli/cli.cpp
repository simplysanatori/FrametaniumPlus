#include "cli.h"
#include "../core/api.h"
#include <QTextStream>
namespace ftp {
bool isCliMode(const QStringList& args) {
    for (const auto& a : args)
        if (a == "--check" || a == "--add" || a == "--install" || a == "--list" || a == "--yes") return true;
    return false;
}
int runCli(ICore&, const QStringList&) {
    QTextStream(stderr) << "not built yet\n";
    return 2;
}
}
