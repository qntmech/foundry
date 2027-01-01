#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

namespace Foundry
{
	// Runs Body(index) for every index in [0, Count), possibly across several
	// threads.
	//
	// Indices are claimed from a shared atomic counter rather than cut into
	// contiguous bands, because the work behind an index is rarely even: one
	// face of the prefiltered environment map costs 256x another's, and a
	// static split would leave most threads idle behind the largest band.
	//
	// The calling thread takes part too, so the worker count reserves one
	// thread for it -- the same split PhysicsWorld hands to Jolt's job system.
	// Body is therefore entered concurrently and must not share mutable state
	// across indices.
	//
	// A Count of 1, or a machine reporting no concurrency, runs the loop on the
	// calling thread and starts no threads at all.
	template <typename Body> void ParallelFor(uint32_t count, const Body& body)
	{
		if (count == 0)
			return;

		const unsigned int reported = std::thread::hardware_concurrency();
		const uint32_t reportedCount = reported > 0 ? reported : 1;
		const uint32_t workerCount = reportedCount > 1 ? reportedCount - 1 : 1;
		const uint32_t threadCount = std::min(count, workerCount);

		if (threadCount == 1)
		{
			for (uint32_t index = 0; index < count; ++index)
				body(index);
			return;
		}

		std::atomic<uint32_t> next{0};

		const auto run = [&next, count, &body]()
		{
			while (true)
			{
				const uint32_t index = next.fetch_add(1);
				if (index >= count)
					break;
				body(index);
			}
		};

		std::vector<std::thread> threads;
		threads.reserve(threadCount - 1);
		for (uint32_t worker = 1; worker < threadCount; ++worker)
			threads.emplace_back(run);

		run();

		for (std::thread& thread : threads)
			thread.join();
	}
}