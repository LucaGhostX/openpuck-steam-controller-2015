#pragma once
#include "ps4_auth_protocol.h"

namespace ps4auth {
// Initialization belongs to core 0, before the worker starts. The private
// context is subsequently used exclusively by core 1.
bool cryptoBegin(const uint8_t *data, size_t size);
bool cryptoSign(const Job &job, uint8_t *reply);
}
