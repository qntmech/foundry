#pragma once

#include "Foundry/Core/Base.h"

#include <functional>
#include <unordered_map>

namespace Foundry
{
	// Typed event bus: subscribe with a callable, publish to every handler.
	// One bus instance per event type, available via GetEventBus<T>().
	//
	// Handlers may subscribe or unsubscribe while a publish is in flight;
	// the handler set is snapshotted before dispatch.
	template <typename TEvent> class EventBus
	{
	public:
		using SubscriptionId = unsigned int;
		using Handler = std::function<void(const TEvent&)>;

		// Returns a subscription id; pass it to Unsubscribe to detach.
		SubscriptionId Subscribe(Handler handler);

		void Unsubscribe(const SubscriptionId id);

		void Publish(const TEvent& event);

	private:
		std::unordered_map<SubscriptionId, Handler> m_Handlers;
		SubscriptionId m_NextId = 1;
	};

	template <typename TEvent> typename EventBus<TEvent>::SubscriptionId EventBus<TEvent>::Subscribe(Handler handler)
	{
		const SubscriptionId id = m_NextId++;
		m_Handlers.emplace(id, std::move(handler));
		return id;
	}

	template <typename TEvent> void EventBus<TEvent>::Unsubscribe(const SubscriptionId id)
	{
		m_Handlers.erase(id);
	}

	template <typename TEvent> void EventBus<TEvent>::Publish(const TEvent& event)
	{
		const auto handlers = m_Handlers;
		for (const auto& [id, handler] : handlers)
			handler(event);
	}

	// Process-wide bus for event type T.
	template <typename TEvent> EventBus<TEvent>& GetEventBus()
	{
		static EventBus<TEvent> bus;
		return bus;
	}
}