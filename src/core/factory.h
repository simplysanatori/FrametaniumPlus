#pragma once
#include <QObject>
namespace ftp {
class ICore;
ICore* createCore(QObject* parent);   // lane A: the real core. nullptr until it exists.
}
