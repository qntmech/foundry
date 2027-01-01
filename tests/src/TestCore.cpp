#include <catch2/catch_test_macros.hpp>

#include "Foundry/Core/Events.h"
#include "Foundry/Core/FileSystem.h"
#include "Foundry/Core/Log.h"
#include "Foundry/Core/Time.h"
#include "Foundry/Core/UUID.h"

#include <filesystem>

TEST_CASE("Log level filtering", "[log]")
{
	Foundry::Log::SetLevel(Foundry::LogLevel::Warn);
	REQUIRE(Foundry::Log::GetLevel() == Foundry::LogLevel::Warn);

	Foundry::Log::SetLevel(Foundry::LogLevel::Info);
	REQUIRE(Foundry::Log::GetLevel() == Foundry::LogLevel::Info);
}

TEST_CASE("Time advances monotonically", "[time]")
{
	const double first = Foundry::Time::GetTime();
	const double second = Foundry::Time::GetTime();

	REQUIRE(first > 0.0);
	REQUIRE(second >= first);
}

TEST_CASE("FileSystem resolves project-relative paths", "[filesystem]")
{
	const std::filesystem::path project{"projects/game"};
	Foundry::FileSystem::SetProjectPath(project);

	REQUIRE(Foundry::FileSystem::Resolve("assets/model.gltf") == project / "assets/model.gltf");
	REQUIRE(Foundry::FileSystem::GetProjectPath() == project);
}

TEST_CASE("FileSystem passes absolute paths through", "[filesystem]")
{
	Foundry::FileSystem::SetProjectPath(std::filesystem::path{"projects/game"});

	const std::filesystem::path absolute{"/other/place"};
	REQUIRE(Foundry::FileSystem::Resolve(absolute) == absolute);
}

TEST_CASE("UUIDs are unique, ordered and round-trip through strings", "[uuid]")
{
	const auto first = Foundry::UUID::CreateRandom();
	const auto second = Foundry::UUID::CreateRandom();

	REQUIRE(first != second);
	REQUIRE_FALSE(first.IsNull());
	REQUIRE(((first < second) || (second < first) || (first == second)));

	const auto restored = Foundry::UUID(first.ToString());
	REQUIRE(restored == first);
	REQUIRE(restored.ToString() == first.ToString());
}

TEST_CASE("Null UUID", "[uuid]")
{
	const Foundry::UUID nullUuid;
	REQUIRE(nullUuid.IsNull());
	REQUIRE(nullUuid.ToString() == "00000000-0000-0000-0000-000000000000");
}

TEST_CASE("Event bus delivers, unsubscribes and isolates types", "[events]")
{
	struct TestEvent
	{
		int m_Value;
	};

	int received = 0;
	const auto id = Foundry::GetEventBus<TestEvent>().Subscribe(
	    [&received](const TestEvent& event)
	    {
		    received += event.m_Value;
	    });

	Foundry::GetEventBus<TestEvent>().Publish({2});
	Foundry::GetEventBus<TestEvent>().Publish({3});
	REQUIRE(received == 5);

	Foundry::GetEventBus<TestEvent>().Unsubscribe(id);
	Foundry::GetEventBus<TestEvent>().Publish({10});
	REQUIRE(received == 5);

	// Subscriptions on one bus are independent of each other.
	int otherReceived = 0;
	Foundry::GetEventBus<TestEvent>().Subscribe(
	    [&otherReceived](const TestEvent&)
	    {
		    ++otherReceived;
	    });
	Foundry::GetEventBus<TestEvent>().Publish({1});
	REQUIRE(otherReceived == 1);
	REQUIRE(received == 5);

	// A different event type has its own bus; handlers do not cross.
	int isolated = 0;
	struct OtherEvent
	{
	};
	Foundry::GetEventBus<OtherEvent>().Subscribe(
	    [&isolated](const OtherEvent&)
	    {
		    ++isolated;
	    });
	Foundry::GetEventBus<OtherEvent>().Publish({});
	REQUIRE(isolated == 1);
}