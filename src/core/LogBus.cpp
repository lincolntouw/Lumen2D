#include "core/LogBus.h"

namespace lumen {

LogBus& LogBus::instance()
{
    static LogBus bus;
    return bus;
}

} // namespace lumen
