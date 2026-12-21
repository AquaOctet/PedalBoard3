#include "VirtualMic.h"

namespace pedalboard3::platform
{

// No virtual microphone of our own on this platform yet (#163).
int linkVirtualMic(const std::vector<PortLink>&)
{
    return 0;
}

} // namespace pedalboard3::platform
