#pragma once
#include <memory>
#include <string>
#include <cstdint>
#include <concepts>
#include <system_error>
#include <asio.hpp>
#include "msgf.hpp"
#include "fflerror.hpp"

namespace asiof
{
    // an address from the command line, e.g. --bind-address, throws with the option name if it isn't one
    inline asio::ip::address makeAddress(const std::string &addr, const char *optionName)
    {
        asio::error_code ec;
        const auto result = asio::ip::make_address(addr, ec);

        if(ec){
            throw fflpanic("invalid {}: {}", optionName, addr);
        }
        return result;
    }

    // listens on addr:port, addr from --bind-address, a port in use throws with a message for the user
    inline std::unique_ptr<asio::ip::tcp::acceptor> makeAcceptor(asio::io_context &context, const std::string &addr, asio::ip::port_type port)
    {
        const auto address = makeAddress(addr, "--bind-address");
        try{
            return std::make_unique<asio::ip::tcp::acceptor>(context, asio::ip::tcp::endpoint(address, port));
        }
        catch(const std::system_error &e){
            if(e.code() == std::errc::address_in_use){
                throw fflpanic("port {} is already in use", port);
            }
            throw fflpanic("failed to create acceptor: {}", e.what());
        }
    }

    template<std::unsigned_integral T> asio::awaitable<T> readVLInteger(asio::ip::tcp::socket &sock)
    {
        uint8_t buf[16];
        size_t offset = 0;

        for(size_t offset = 0; offset < (sizeof(T) * 8 + 6) / 7; ++offset){
            co_await asio::async_read(sock, asio::buffer(buf + offset, 1), asio::deferred);
            if(!(buf[offset] & 0x80)){
                co_return msgf::decodeLength<T>(buf, offset + 1);
            }
        }
        throw fflpanic("variant packet size uses more than {} bytes", offset);
    }
}
