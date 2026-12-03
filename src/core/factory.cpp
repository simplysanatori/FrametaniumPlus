#include "factory.h"
#include "core.h"
namespace ftp {
ICore* createCore(QObject* parent) { return new Core(parent); }
}
