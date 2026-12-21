#include "ps4_auth_mailbox.h"
#include <cassert>
#include <cstdio>
#include <thread>

using namespace ps4auth;

static void challenge(Session &s, uint8_t id)
{
	for (uint8_t page = 0; page < 5; ++page) {
		uint8_t p[63]{};
		p[0] = id;
		p[1] = page;
		memset(p + 3, id, page == 4 ? 32 : 56);
		writeCrc(0xf0, p, 59);
		assert(s.set(p, sizeof p));
	}
}

int main()
{
	Session s;
	Mailbox m;
	std::atomic<bool> entered{false}, release{false};
	challenge(s, 1);
	m.poll(s);
	assert(s.state() == State::Signing);
	std::thread t([&] {
		m.work([&](const Job &j, uint8_t *reply) {
			assert(j.nonce[0] == 1 && j.nonce[255] == 1);
			entered.store(true, std::memory_order_release);
			while (!release.load(std::memory_order_acquire))
				std::this_thread::yield();
			memset(reply, 1, responseSize);
			return true;
		});
	});
	while (!entered.load(std::memory_order_acquire))
		std::this_thread::yield();
	// Core 0 remains able to process reports while the worker is stalled.
	for (int i = 0; i < 10000; ++i)
		m.poll(s);
	challenge(s, 2);
	for (int i = 0; i < 10000; ++i)
		m.poll(s);
	assert(s.state() == State::Pending);
	release.store(true, std::memory_order_release);
	t.join();
	m.poll(s);
	assert(s.state() == State::Signing);
	m.work([](const Job &j, uint8_t *reply) {
		assert(j.nonce[0] == 2 && j.nonce[255] == 2);
		memset(reply, 2, responseSize);
		return true;
	});
	m.poll(s);
	assert(s.state() == State::Ready);
	uint8_t buf[63]{};
	for (uint8_t i = 0; i < pageCount; ++i) {
		assert(s.get(0xf1, buf, sizeof buf) == sizeof buf);
		assert(buf[0] == 2 && buf[1] == i && buf[3] == 2);
	}
	assert(s.state() == State::Sent);
	challenge(s, 3);
	m.poll(s);
	m.work([](const Job &, uint8_t *) { return false; });
	m.poll(s);
	assert(s.state() == State::Failed);
	assert(!s.get(0xf1, buf, sizeof buf));
	challenge(s, 4);
	m.poll(s);
	s.reset();
	m.work([](const Job &, uint8_t *) { return false; });
	m.poll(s);
	assert(s.state() == State::Idle);
	puts("PS4 mailbox: concurrent stalled worker, reset, stale result, retry and failure passed (mock signer)");
}
