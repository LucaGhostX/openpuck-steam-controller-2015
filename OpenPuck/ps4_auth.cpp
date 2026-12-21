#include "ps4_auth.h"
#ifdef PORT_PS4_LOG
#include "ps4_auth_crypto.h"
#include "ps4_auth_mailbox.h"
#include "ps4_log.h"
#include "ps4_log_wire.h"

namespace {
ps4auth::Session session;
ps4auth::Mailbox mailbox;
bool enabled;
ps4auth::State lastState = ps4auth::State::Idle;
uint32_t lastGeneration;
}

bool ps4AuthBegin()
{
	uint8_t data[ps4cred::maxSize];
	const size_t n = ps4LogReadCredentials(data, sizeof data);
	enabled = n && ps4auth::cryptoBegin(data, n);
	ps4cred::wipe(data, sizeof data);
	session.reset();
	return enabled;
}

bool ps4AuthEnabled()
{
	return enabled;
}

uint16_t ps4AuthGet(uint8_t rid, uint8_t *buf, uint16_t size)
{
	if (!enabled)
		return 0;
	ps4AuthPoll();
	const uint16_t n = session.get(rid, buf, size);
	ps4AuthPoll();
	return n;
}

void ps4AuthSet(uint8_t rid, const uint8_t *buf, uint16_t size)
{
	if (rid != 0xf0 || !enabled)
		return;
	if (!session.set(buf, size))
		ps4LogEvent(pslog::AuthState, 8, 0, size);
	ps4AuthPoll();
}

void ps4AuthWorker()
{
	mailbox.work(ps4auth::cryptoSign);
}

void ps4AuthPoll()
{
	if (!enabled)
		return;
	mailbox.poll(session);
	const auto state = session.state();
	const auto generation = session.generation();
	if (state != lastState || generation != lastGeneration) {
		lastState = state;
		lastGeneration = generation;
		ps4LogEvent(pslog::AuthState, uint8_t(state));
	}
}
#endif
