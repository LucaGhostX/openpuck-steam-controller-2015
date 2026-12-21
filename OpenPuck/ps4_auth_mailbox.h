#pragma once
#include "ps4_auth_protocol.h"
#include <atomic>

namespace ps4auth {
// Single producer and single consumer in each direction. Only core 0 owns
// Session; the worker never reads or modifies it. The slot cannot be reused
// until core 0 has consumed the result, including after a session reset.
class Mailbox {
	std::atomic<bool> pending_{false}, done_{false};
	bool busy_ = false, ok_ = false;
	Job job_{};
	uint8_t result_[responseSize]{};

public:
	// Core 0 only, including USB callbacks.
	void poll(Session &session)
	{
		if (busy_ && done_.load(std::memory_order_acquire)) {
			session.complete(job_.generation, ok_ ? result_ : nullptr);
			ps4cred::wipe(result_, sizeof result_);
			ps4cred::wipe(&job_, sizeof job_);
			done_.store(false, std::memory_order_relaxed);
			busy_ = false;
		}
		if (!busy_ && session.take(job_)) {
			busy_ = true;
			pending_.store(true, std::memory_order_release);
		}
	}

	// Core 1 only. A long crypto call never holds a session lock.
	template <typename Sign> void work(Sign sign)
	{
		if (!pending_.load(std::memory_order_acquire))
			return;
		pending_.store(false, std::memory_order_relaxed);
		ok_ = sign(job_, result_);
		done_.store(true, std::memory_order_release);
	}
};
}
