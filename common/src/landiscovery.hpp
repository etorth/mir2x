// LAN server discovery packets, shared by the server responder and the client browser
//
// messages are explicit big-endian bytes, no raw structs, padding or host byte order

#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <optional>
#include <vector>

namespace landiscovery
{
    constexpr uint8_t MAGIC[4] = {'M', '2', 'X', 'D'};
    constexpr uint8_t VERSION  = 1;

    constexpr uint8_t TYPE_REQUEST = 1;
    constexpr uint8_t TYPE_REPLY   = 2;

    constexpr size_t MAX_HOSTNAME_SIZE = 96;
    constexpr size_t MAX_IP_SIZE       = 64;
    constexpr size_t MAX_PACKET_SIZE   = 256;

    struct Reply
    {
        std::string hostName;
        std::string ip;
        uint16_t tcpPort = 0;
        uint32_t playerCount = 0;
        uint32_t maxPlayerCount = 0;
    };

    inline void appendU8(std::vector<uint8_t> &buf, uint8_t v)
    {
        buf.push_back(v);
    }

    inline void appendU16(std::vector<uint8_t> &buf, uint16_t v)
    {
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
        buf.push_back(static_cast<uint8_t>( v       & 0xff));
    }

    inline void appendU32(std::vector<uint8_t> &buf, uint32_t v)
    {
        buf.push_back(static_cast<uint8_t>((v >> 24) & 0xff));
        buf.push_back(static_cast<uint8_t>((v >> 16) & 0xff));
        buf.push_back(static_cast<uint8_t>((v >>  8) & 0xff));
        buf.push_back(static_cast<uint8_t>( v        & 0xff));
    }

    inline void appendString(std::vector<uint8_t> &buf, std::string_view s, size_t maxSize)
    {
        if(s.size() > maxSize){
            s = s.substr(0, maxSize);
        }
        appendU8(buf, static_cast<uint8_t>(s.size()));
        buf.insert(buf.end(), reinterpret_cast<const uint8_t *>(s.data()), reinterpret_cast<const uint8_t *>(s.data()) + s.size());
    }

    class Reader
    {
        private:
            const uint8_t *m_data;
            size_t m_size;
            size_t m_pos = 0;

        public:
            Reader(const uint8_t *data, size_t size)
                : m_data(data)
                , m_size(size)
            {}

        public:
            bool empty() const
            {
                return m_pos == m_size;
            }

            bool readU8(uint8_t &v)
            {
                if(m_pos + 1 > m_size){
                    return false;
                }
                v = m_data[m_pos++];
                return true;
            }

            bool readU16(uint16_t &v)
            {
                if(m_pos + 2 > m_size){
                    return false;
                }
                v = static_cast<uint16_t>((static_cast<uint16_t>(m_data[m_pos]) << 8) | m_data[m_pos + 1]);
                m_pos += 2;
                return true;
            }

            bool readU32(uint32_t &v)
            {
                if(m_pos + 4 > m_size){
                    return false;
                }
                v = (static_cast<uint32_t>(m_data[m_pos    ]) << 24) |
                    (static_cast<uint32_t>(m_data[m_pos + 1]) << 16) |
                    (static_cast<uint32_t>(m_data[m_pos + 2]) <<  8) |
                     static_cast<uint32_t>(m_data[m_pos + 3]);
                m_pos += 4;
                return true;
            }

            bool readString(size_t maxSize, std::string &s)
            {
                uint8_t len = 0;
                if(!readU8(len) || len > maxSize || m_pos + len > m_size){
                    return false;
                }
                s.assign(reinterpret_cast<const char *>(m_data + m_pos), len);
                m_pos += len;
                return true;
            }
    };

    inline bool hasHeader(const uint8_t *data, size_t size, uint8_t type)
    {
        return data && size >= 6 && std::memcmp(data, MAGIC, sizeof(MAGIC)) == 0 && data[4] == VERSION && data[5] == type;
    }

    inline std::vector<uint8_t> encodeRequest()
    {
        std::vector<uint8_t> buf;
        buf.reserve(6);
        buf.insert(buf.end(), MAGIC, MAGIC + sizeof(MAGIC));
        appendU8(buf, VERSION);
        appendU8(buf, TYPE_REQUEST);
        return buf;
    }

    inline bool isRequest(const uint8_t *data, size_t size)
    {
        return size == 6 && hasHeader(data, size, TYPE_REQUEST);
    }

    inline std::vector<uint8_t> encodeReply(const Reply &reply)
    {
        std::vector<uint8_t> buf;
        buf.reserve(MAX_PACKET_SIZE);
        buf.insert(buf.end(), MAGIC, MAGIC + sizeof(MAGIC));
        appendU8(buf, VERSION);
        appendU8(buf, TYPE_REPLY);
        appendU16(buf, reply.tcpPort);
        appendU32(buf, reply.playerCount);
        appendU32(buf, reply.maxPlayerCount);
        appendString(buf, reply.hostName, MAX_HOSTNAME_SIZE);
        appendString(buf, reply.ip,       MAX_IP_SIZE);
        return buf;
    }

    inline std::optional<Reply> decodeReply(const uint8_t *data, size_t size)
    {
        if(!hasHeader(data, size, TYPE_REPLY)){
            return std::nullopt;
        }

        Reader reader(data + 6, size - 6);
        Reply reply;
        if(!reader.readU16(reply.tcpPort) ||
           !reader.readU32(reply.playerCount) ||
           !reader.readU32(reply.maxPlayerCount) ||
           !reader.readString(MAX_HOSTNAME_SIZE, reply.hostName) ||
           !reader.readString(MAX_IP_SIZE,       reply.ip) ||
           !reader.empty()){
            return std::nullopt;
        }
        return reply;
    }
}
