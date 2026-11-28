// client-side coroutine plumbing on top of corof::awaitable, everything here runs on the main thread
//
//     Scheduler     : timers, SDL_AppIterate() resumes the due ones through runDue()
//     DelayAwaiter  : co_await scheduler.delay(ns) / delayUntil(ns) / nextTick()
//     CoroScope     : owns detached coroutines, destroying the scope destroys them
//
// a leaf awaiter registers its coroutine handle when it suspends and unregisters itself in its destructor
// destroying a suspended corof::awaitable chain destroys every frame in it, so the leaf awaiter unregisters and no registry keeps a dangling handle

#pragma once
#include <map>
#include <memory>
#include <utility>
#include <cstdint>
#include <optional>
#include <coroutine>
#include <algorithm>
#include <unordered_map>
#include <SDL3/SDL.h>
#include "corof.hpp"
#include "fflerror.hpp"

class Scheduler final
{
    public:
        class DelayAwaiter final
        {
            private:
                Scheduler &m_scheduler;
                const uint64_t m_deadline;

            private:
                std::optional<std::pair<uint64_t, uint64_t>> m_key;

            public:
                DelayAwaiter(Scheduler &scheduler, uint64_t deadline)
                    : m_scheduler(scheduler)
                    , m_deadline(deadline)
                {}

            public:
                DelayAwaiter(const DelayAwaiter &) = delete;
                DelayAwaiter &operator = (const DelayAwaiter &) = delete;

            public:
                ~DelayAwaiter()
                {
                    if(m_key.has_value()){
                        m_scheduler.m_timerList.erase(m_key.value());
                    }
                }

            public:
                bool await_ready() const noexcept
                {
                    return false; // always yield, delay(0) means the next runDue()
                }

                void await_suspend(std::coroutine_handle<> handle)
                {
                    m_key = std::make_pair(m_deadline, m_scheduler.m_seqID++);
                    m_scheduler.m_timerList.emplace(m_key.value(), handle);
                }

                void await_resume() noexcept
                {
                    m_key.reset(); // runDue() already erased the entry
                }
        };

    private:
        uint64_t m_seqID = 0;
        std::map<std::pair<uint64_t, uint64_t>, std::coroutine_handle<>> m_timerList; // {deadline in ns, seqID} -> handle

    public:
        Scheduler() = default;

    public:
        Scheduler(const Scheduler &) = delete;
        Scheduler &operator = (const Scheduler &) = delete;

    public:
        static uint64_t now()
        {
            return SDL_GetTicksNS();
        }

    public:
        DelayAwaiter delayUntil(uint64_t deadline)
        {
            return DelayAwaiter(*this, deadline);
        }

        DelayAwaiter delay(uint64_t duration)
        {
            return DelayAwaiter(*this, now() + duration);
        }

        DelayAwaiter nextTick()
        {
            return DelayAwaiter(*this, 0);
        }

    public:
        size_t size() const
        {
            return m_timerList.size();
        }

    public:
        void runDue(uint64_t currTime)
        {
            // timers added while running wait for the next runDue(), so a co_await nextTick() loop can't spin here forever
            const auto lastSeqID = m_seqID;

            // take one due timer at a time and rescan after each resume
            // a resumed coroutine can add timers, or destroy another coroutine whose timer is already due

            while(true){
                auto p = std::find_if(m_timerList.begin(), m_timerList.end(), [currTime, lastSeqID](const auto &kv)
                {
                    return kv.first.first > currTime || kv.first.second < lastSeqID;
                });

                if(p == m_timerList.end() || p->first.first > currTime){
                    return;
                }

                const auto handle = p->second;
                m_timerList.erase(p);
                handle.resume();
            }
        }
};

class CoroScope final
{
    private:
        // a corof::awaitable started by resume() frees its own frame when done and doesn't expose its handle
        // this awaiter hands a coroutine its own handle without suspending
        struct SelfHandle
        {
            std::coroutine_handle<> handle;

            bool await_ready() const noexcept
            {
                return false;
            }

            bool await_suspend(std::coroutine_handle<> h) noexcept
            {
                handle = h;
                return false;
            }

            std::coroutine_handle<> await_resume() const noexcept
            {
                return handle;
            }
        };

    private:
        uint64_t m_nextID = 1;
        std::unordered_map<uint64_t, std::coroutine_handle<>> m_runningList; // frames not finished yet

    public:
        CoroScope() = default;

    public:
        CoroScope(const CoroScope &) = delete;
        CoroScope &operator = (const CoroScope &) = delete;

    public:
        ~CoroScope()
        {
            cancelAll();
        }

    private:
        corof::awaitable<> run(uint64_t id, corof::awaitable<> task)
        {
            m_runningList.emplace(id, co_await SelfHandle{});
            co_await std::move(task); // exception propagates to whoever resumed this coroutine
            m_runningList.erase(id);
        }

    public:
        void spawn(corof::awaitable<> task)
        {
            fflassert(!task.empty());
            run(m_nextID++, std::move(task)).resume();
        }

    public:
        size_t size() const
        {
            return m_runningList.size();
        }

    public:
        // never call it from inside a coroutine this scope owns, that destroys a running frame
        void cancelAll()
        {
            for(auto runningList = std::exchange(m_runningList, {}); auto &[id, handle]: runningList){
                handle.destroy();
            }
        }
};
