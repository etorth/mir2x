// local network address utilities independent asio
//
// Asio exposes per-socket endpoints and route-selected addresses
// but it has no API to enumerate the local interfaces: local_endpoint() is loopback for the local server connection
// and route selection needs an arbitrary destination.
//
// Getting the host's LAN IPv4 address therefore needs the platform's interface API
// shared here by the client and server.

#pragma once
#include <string>

namespace ipf
{
    // returns the preferred active non-loopback IPv4 address, e.g. 192.168.x.x
    // prefers 192.168/16, then 10/8, then 172.16/12, and returns empty if none is available
    std::string getLocalIP();
}
