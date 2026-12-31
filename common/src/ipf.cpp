#include <format>
#include <vector>
#include <cstdint>
#include <algorithm>
#include "platform.hpp"
#include "ipf.hpp"

#if MIR2X_PLATFORM_WINDOWS
#include <winsock2.h>
#include <iphlpapi.h>
#else
#include <net/if.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#endif

static int ipv4Priority(uint32_t addr)
{
    const uint8_t a = (addr >> 24) & 0xff;
    const uint8_t b = (addr >> 16) & 0xff;

    // skip unspecified, loopback and link-local addresses
    if(a == 0 || a == 127 || (a == 169 && b == 254)){
        return -1;
    }

    if(a == 192 && b == 168               ) return 3;
    if(a ==  10                           ) return 2;
    if(a == 172 && b >= 16 && b <= 31     ) return 1;
    return 0;
}

static std::string ipv4String(uint32_t addr)
{
    return std::format("{}.{}.{}.{}", (addr >> 24) & 0xff, (addr >> 16) & 0xff, (addr >> 8) & 0xff, addr & 0xff);
}

static void addBroadcastIP(std::vector<std::string> &result, uint32_t ip, uint32_t mask)
{
    if(ipv4Priority(ip) < 0){
        return;
    }

    // /32 or /0 has no directed broadcast address worth sending
    if(mask == 0 || mask == 0xFFFFFFFFu){
        return;
    }

    const auto broadcast = ipv4String(ip | ~mask);
    if(std::find(result.begin(), result.end(), broadcast) == result.end()){
        result.push_back(broadcast);
    }
}

std::string ipf::getLocalIP()
{
    std::string result;
    int bestPriority = -1;

#if MIR2X_PLATFORM_WINDOWS
    constexpr auto flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_INCLUDE_GATEWAYS;
    ULONG bufferSize = 16 * 1024;
    std::vector<uint8_t> buffer(bufferSize);
    auto adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());

    ULONG status = GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &bufferSize);
    if(status == ERROR_BUFFER_OVERFLOW){
        buffer.resize(bufferSize);
        adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
        status = GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &bufferSize);
    }

    if(status != NO_ERROR){
        return {};
    }

    for(auto *adapter = adapters; adapter; adapter = adapter->Next){
        if(adapter->OperStatus != IfOperStatusUp){
            continue;
        }

        for(auto *unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next){
            const auto *sockAddr = unicast->Address.lpSockaddr;
            if(!sockAddr || sockAddr->sa_family != AF_INET){
                continue;
            }

            const auto *addr = reinterpret_cast<const sockaddr_in *>(sockAddr);
            const uint32_t ip = ntohl(addr->sin_addr.s_addr);
            const int priority = ipv4Priority(ip);
            if(priority < 0){
                continue;
            }

            // prefer the adapter that has a gateway, e.g. avoid a VMware host-only adapter
            const int score = priority + (adapter->FirstGatewayAddress ? 4 : 0);
            if(score <= bestPriority){
                continue;
            }

            result = ipv4String(ip);
            bestPriority = score;
        }
    }
#else
    ifaddrs *interfaceList = nullptr;
    if(getifaddrs(&interfaceList) != 0){
        return {};
    }

    for(auto *curr = interfaceList; curr; curr = curr->ifa_next){
        if(!curr->ifa_addr || curr->ifa_addr->sa_family != AF_INET){
            continue;
        }

        if(!(curr->ifa_flags & IFF_UP) || (curr->ifa_flags & IFF_LOOPBACK)){
            continue;
        }

        const auto *addr = reinterpret_cast<const sockaddr_in *>(curr->ifa_addr);
        const uint32_t ip = ntohl(addr->sin_addr.s_addr);
        const int priority = ipv4Priority(ip);
        if(priority <= bestPriority){
            continue;
        }

        result = ipv4String(ip);
        bestPriority = priority;
    }

    freeifaddrs(interfaceList);
#endif

    return result;
}

std::vector<std::string> ipf::getBroadcastIPs()
{
    std::vector<std::string> result;

#if MIR2X_PLATFORM_WINDOWS
    constexpr auto flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG bufferSize = 16 * 1024;
    std::vector<uint8_t> buffer(bufferSize);
    auto adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());

    ULONG status = GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &bufferSize);
    if(status == ERROR_BUFFER_OVERFLOW){
        buffer.resize(bufferSize);
        adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
        status = GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &bufferSize);
    }

    if(status != NO_ERROR){
        return result;
    }

    for(auto *adapter = adapters; adapter; adapter = adapter->Next){
        if(adapter->OperStatus != IfOperStatusUp){
            continue;
        }

        for(auto *unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next){
            const auto *sockAddr = unicast->Address.lpSockaddr;
            if(!sockAddr || sockAddr->sa_family != AF_INET){
                continue;
            }

            const auto prefixLength = unicast->OnLinkPrefixLength;
            if(prefixLength == 0 || prefixLength >= 32){
                continue;
            }

            const auto *addr = reinterpret_cast<const sockaddr_in *>(sockAddr);
            addBroadcastIP(result, ntohl(addr->sin_addr.s_addr), 0xFFFFFFFFu << (32 - prefixLength));
        }
    }
#else
    ifaddrs *interfaceList = nullptr;
    if(getifaddrs(&interfaceList) != 0){
        return result;
    }

    for(auto *curr = interfaceList; curr; curr = curr->ifa_next){
        if(!curr->ifa_addr || curr->ifa_addr->sa_family != AF_INET){
            continue;
        }

        if(!curr->ifa_netmask || curr->ifa_netmask->sa_family != AF_INET){
            continue;
        }

        if(!(curr->ifa_flags & IFF_UP) || (curr->ifa_flags & IFF_LOOPBACK)){
            continue;
        }

        const auto *addr = reinterpret_cast<const sockaddr_in *>(curr->ifa_addr);
        const auto *mask = reinterpret_cast<const sockaddr_in *>(curr->ifa_netmask);
        addBroadcastIP(result, ntohl(addr->sin_addr.s_addr), ntohl(mask->sin_addr.s_addr));
    }

    freeifaddrs(interfaceList);
#endif

    return result;
}
