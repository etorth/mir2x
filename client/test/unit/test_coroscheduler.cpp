#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>
#include <stdexcept>
#include "coroscheduler.hpp"

namespace
{
    struct DestroyFlag
    {
        bool &destroyed;

        ~DestroyFlag()
        {
            destroyed = true;
        }
    };

    corof::awaitable<> logWhenDue(Scheduler &scheduler, uint64_t deadline, std::vector<std::string> &log, std::string name)
    {
        co_await scheduler.delayUntil(deadline);
        log.push_back(name);
    }

    corof::awaitable<> countTicks(Scheduler &scheduler, int &count, int limit)
    {
        while(count < limit){
            co_await scheduler.yield();
            count++;
        }
    }

    corof::awaitable<> waitWithFlag(Scheduler &scheduler, uint64_t deadline, bool &destroyed, bool &resumed)
    {
        const DestroyFlag flag{destroyed};
        co_await scheduler.delayUntil(deadline);
        resumed = true;
    }

    corof::awaitable<> awaitChild(Scheduler &scheduler, uint64_t deadline, bool &childDestroyed, bool &childResumed, bool &parentResumed)
    {
        co_await waitWithFlag(scheduler, deadline, childDestroyed, childResumed);
        parentResumed = true;
    }

    corof::awaitable<> clearWhenDue(Scheduler &scheduler, uint64_t deadline, corof::registry &victim)
    {
        co_await scheduler.delayUntil(deadline);
        victim.clear();
    }

    corof::awaitable<> throwWhenDue(Scheduler &scheduler, uint64_t deadline)
    {
        co_await scheduler.delayUntil(deadline);
        throw std::runtime_error("expected");
    }
}

TEST_CASE("Timers resume in deadline order and only when due")
{
    Scheduler scheduler;
    corof::registry reg;
    std::vector<std::string> log;

    logWhenDue(scheduler, 200, log, "late").resume(reg);
    logWhenDue(scheduler, 100, log, "early").resume(reg);

    REQUIRE(scheduler.size() == 2);
    REQUIRE(reg.size() == 2);

    scheduler.runDue(50);
    REQUIRE(log.empty());

    scheduler.runDue(150);
    REQUIRE(log == std::vector<std::string>{"early"});

    scheduler.runDue(250);
    REQUIRE(log == std::vector<std::string>{"early", "late"});

    REQUIRE(scheduler.size() == 0);
    REQUIRE(reg.empty()); // finished coroutines leave the registry
}

TEST_CASE("yield resumes once per runDue")
{
    Scheduler scheduler;
    corof::registry reg;
    int count = 0;

    countTicks(scheduler, count, 3).resume(reg);
    REQUIRE(count == 0);

    scheduler.runDue(0);
    REQUIRE(count == 1);

    scheduler.runDue(0);
    REQUIRE(count == 2);

    scheduler.runDue(0);
    REQUIRE(count == 3);

    REQUIRE(scheduler.size() == 0);
    REQUIRE(reg.empty());
}

TEST_CASE("Clearing a registry destroys the whole chain and unregisters its timer")
{
    Scheduler scheduler;
    bool childDestroyed = false;
    bool childResumed   = false;
    bool parentResumed  = false;

    corof::registry reg;
    awaitChild(scheduler, 100, childDestroyed, childResumed, parentResumed).resume(reg);
    REQUIRE(scheduler.size() == 1);
    REQUIRE(reg.size() == 1); // only the top frame, the child is owned by its parent

    reg.clear();
    REQUIRE(reg.empty());

    REQUIRE(childDestroyed);
    REQUIRE(scheduler.size() == 0);

    scheduler.runDue(1000);
    REQUIRE_FALSE(childResumed);
    REQUIRE_FALSE(parentResumed);
}

TEST_CASE("A resumed coroutine can clear another registry due in the same runDue")
{
    Scheduler scheduler;
    corof::registry killerReg;
    corof::registry victimReg;

    bool victimDestroyed = false;
    bool victimResumed   = false;

    // same deadline, the killer registers first so it is resumed first
    clearWhenDue(scheduler, 100, victimReg).resume(killerReg);
    waitWithFlag(scheduler, 100, victimDestroyed, victimResumed).resume(victimReg);
    REQUIRE(scheduler.size() == 2);

    scheduler.runDue(100);

    REQUIRE(victimDestroyed);
    REQUIRE_FALSE(victimResumed);
    REQUIRE(scheduler.size() == 0);
    REQUIRE(killerReg.empty());
    REQUIRE(victimReg.empty());
}

TEST_CASE("An exception from a resumed coroutine propagates out of runDue")
{
    Scheduler scheduler;
    corof::registry reg;

    throwWhenDue(scheduler, 10).resume(reg);
    REQUIRE_THROWS_AS(scheduler.runDue(20), std::runtime_error);
    REQUIRE(scheduler.size() == 0);

    // the frame stays suspended at its final point after the exception, the registry still owns it
    REQUIRE(reg.size() == 1);
    reg.clear();
    REQUIRE(reg.empty());
}
