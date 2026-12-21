// mode_xbox_og.h -- Original Xbox Controller S XID personality.
#pragma once

#include "controllers.h"

class XboxOgController : public IController {
    public:
	void begin() override;
	void onInput(int slot, bool fresh) override;
	void task() override;
	void usbIdentity() override;
};

extern XboxOgController g_xboxOgCtl;
