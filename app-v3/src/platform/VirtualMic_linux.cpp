#include "VirtualMic.h"

#include <cerrno>
#include <dlfcn.h>

namespace pedalboard3::platform
{

namespace
{

// libjack is opened at run time, the way JUCE's own JACK driver does it, so a
// machine without JACK or PipeWire's JACK layer still starts.
struct Jack
{
    using ClientOpen = void* (*)(const char*, int, int*, ...);
    using ClientClose = int (*)(void*);
    using PortByName = void* (*)(void*, const char*);
    using Connect = int (*)(void*, const char*, const char*);

    ClientOpen clientOpen{};
    ClientClose clientClose{};
    PortByName portByName{};
    Connect connect{};

    static const Jack* get()
    {
        static const Jack jack = [] {
            Jack j;
            void* lib = dlopen("libjack.so.0", RTLD_LAZY | RTLD_LOCAL);
            if (lib == nullptr)
                lib = dlopen("libjack.so", RTLD_LAZY | RTLD_LOCAL);
            if (lib == nullptr)
                return j;

            j.clientOpen = reinterpret_cast<ClientOpen>(dlsym(lib, "jack_client_open"));
            j.clientClose = reinterpret_cast<ClientClose>(dlsym(lib, "jack_client_close"));
            j.portByName = reinterpret_cast<PortByName>(dlsym(lib, "jack_port_by_name"));
            j.connect = reinterpret_cast<Connect>(dlsym(lib, "jack_connect"));
            return j;
        }();

        const bool complete = jack.clientOpen != nullptr && jack.clientClose != nullptr &&
                              jack.portByName != nullptr && jack.connect != nullptr;
        return complete ? &jack : nullptr;
    }
};

constexpr int kJackNoStartServer = 0x01;

} // namespace

int linkVirtualMic(const std::vector<PortLink>& links)
{
    if (links.empty())
        return 0;

    const auto* jack = Jack::get();
    if (jack == nullptr)
        return 0;

    int status = 0;
    void* client = jack->clientOpen("Pedalboard 3 links", kJackNoStartServer, &status);
    if (client == nullptr)
        return 0;

    int linked = 0;
    for (const auto& link : links)
    {
        const auto from = link.from.toStdString();
        const auto to = link.to.toStdString();
        if (jack->portByName(client, from.c_str()) == nullptr || jack->portByName(client, to.c_str()) == nullptr)
            continue;

        const int result = jack->connect(client, from.c_str(), to.c_str());
        if (result == 0 || result == EEXIST)
            ++linked;
    }

    jack->clientClose(client);
    return linked;
}

} // namespace pedalboard3::platform
