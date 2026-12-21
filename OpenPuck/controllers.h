#pragma once
#include <stdint.h>
// The upstream USB personalities remain the output layer. The Pico supplies
// only one PuckInput, on core 0; core 1 never calls these methods.
class IController {
public:
 virtual ~IController() = default;
 virtual void begin() = 0;
 virtual void onInput(int slot, bool fresh) { (void)slot; (void)fresh; }
 virtual void task() {}
 // Upstream dynamic personalities are mounted once at boot, with a pool of one.
 virtual bool dynamicMount() const { return false; }
 virtual uint8_t maxSlots() const { return 0; }
 virtual void usbIdentity() {}
 virtual void beginPool() {}
 virtual void mountSlots(uint8_t) {}
};
IController *controllerFor(uint8_t mode);
extern IController *g_active;
