#include "factory.h"
#include "api.h"
namespace ftp {
ICore* createCore(QObject*) { return nullptr; }
}
