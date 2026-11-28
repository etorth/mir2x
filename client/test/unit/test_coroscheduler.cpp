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
            co_await scheduler.nextTick();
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

    corof::awaitable<> cancelWhenDue(Scheduler &scheduler, uint64_t deadline, CoroScope &victim)
    {
        co_await scheduler.delayUntil(deadline);
        victim.cancelAll();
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
    CoroScope scope;
    std::vector<std::string> log;

    scope.spawn(logWhenDue(scheduler, 200, log, "late"));
    scope.spawn(logWhenDue(scheduler, 100, log, "early"));

    REQUIRE(scheduler.size() == 2);
    REQUIRE(scope.size() == 2);

    scheduler.runDue(50);
    REQUIRE(log.empty());

    scheduler.runDue(150);
    REQUIRE(log == std::vector<std::string>{"early"});

    scheduler.runDue(250);
    REQUIRE(log == std::vector<std::string>{"early", "late"});

    REQUIRE(scheduler.size() == 0);
    REQUIRE(scope.size() == 0); // finished coroutines leave the scope
}

TEST_CASE("nextTick resumes once per runDue")
{
    Scheduler scheduler;
    CoroScope scope;
    int count = 0;

    scope.spawn(countTicks(scheduler, count, 3));
    REQUIRE(count == 0);

    scheduler.runDue(0);
    REQUIRE(count == 1);

    scheduler.runDue(0);
    REQUIRE(count == 2);

    scheduler.runDue(0);
    REQUIRE(count == 3);

    REQUIRE(scheduler.size() == 0);
    REQUIRE(scope.size() == 0);
}

TEST_CASE("Cancelling a scope destroys the whole chain and unregisters its timer")
{
    Scheduler scheduler;
    bool childDestroyed = false;
    bool childResumed   = false;
    bool parentResumed  = false;

    {
        CoroScope scope;
        scope.spawn(awaitChild(scheduler, 100, childDestroyed, childResumed, parentResumed));
        REQUIRE(scheduler.size() == 1);

        scope.cancelAll();
        REQUIRE(scope.size() == 0);
    }

    REQUIRE(childDestroyed);
    REQUIRE(scheduler.size() == 0);

    scheduler.runDue(1000);
    REQUIRE_FALSE(childResumed);
    REQUIRE_FALSE(parentResumed);
}

TEST_CASE("A resumed coroutine can cancel another one due in the same runDue")
{
    Scheduler scheduler;
    CoroScope killerScope;
    CoroScope victimScope;

    bool victimDestroyed = false;
    bool victimResumed   = false;

    // same deadline, the killer registers first so it is resumed first
    killerScope.spawn(cancelWhenDue(scheduler, 100, victimScope));
    victimScope.spawn(waitWithFlag(scheduler, 100, victimDestroyed, victimResumed));
    REQUIRE(scheduler.size() == 2);

    scheduler.runDue(100);

    REQUIRE(victimDestroyed);
    REQUIRE_FALSE(victimResumed);
    REQUIRE(scheduler.size() == 0);
    REQUIRE(killerScope.size() == 0);
}

TEST_CASE("An exception from a resumed coroutine propagates out of runDue")
{
    Scheduler scheduler;
    CoroScope scope;

    scope.spawn(throwWhenDue(scheduler, 10));
    REQUIRE_THROWS_AS(scheduler.runDue(20), std::runtime_error);
    REQUIRE(scheduler.size() == 0);
}
