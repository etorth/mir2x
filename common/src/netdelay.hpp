#pragma once
#include <chrono>
#include <cstdint>
#include <algorithm>
#include "mathf.hpp"

// simulated network delay for local tests, see --simulate-network-delay and --simulate-network-jitter
// data sent is held for a fixed delay plus a random jitter in [0, jitter] ms
// the order is kept like tcp: data is never sent before the data before it, even if its own delay is shorter

class NetDelay final
{
    private:
        const uint64_t m_delay;
        const uint64_t m_jitter;

    private:
        std::chrono::steady_clock::time_point m_lastSendTime {};

    public:
        NetDelay(uint64_t delay, uint64_t jitter)
            : m_delay(delay)
            , m_jitter(jitter)
        {}

    public:
        bool hasDelay() const
        {
            return m_delay || m_jitter;
        }

        // when data posted now is sent
        std::chrono::steady_clock::time_point sendTime()
        {
            const auto delay = m_delay + mathf::rand<uint64_t>(0, m_jitter + 1);
            m_lastSendTime = std::max(m_lastSendTime, std::chrono::steady_clock::now() + std::chrono::milliseconds(delay));
            return m_lastSendTime;
        }
};
