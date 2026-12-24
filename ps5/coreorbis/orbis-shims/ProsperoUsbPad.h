// PS5SX2 (vk-285-140, AI-assisted): USB controllers the PS5 doesn't take as its own controllers: a PS3-mode USB guitar (a
// modded guitar set to act as a PS3 controller, a PS3 Guitar Hero or Rock Band guitar), PS3 USB pads, a DualShock 3 on a
// cable and Xbox 360 (XInput) pads and guitars. See ProsperoUsbPad.cpp.
#pragma once

#include "OrbisUsbPadDecode.h"

// Starts the thread that looks for such a device and reads it (once; later calls do nothing). The flag file nousbpad
// keeps it off.
void OrbisUsbPadStart();

// vk-285-142: the game is a Guitar Hero / Rock Band one: a USB device known only by its reports' shape is a guitar. Set
// before OrbisUsbPadStart.
void OrbisUsbPadSetGuitarHint(bool on);

// The Buzz! buzzers are on for this game (main-boot, before OrbisUsbPadStart): a device whose USB IDs say it is a Buzz! set
// is probed even though the game is not a guitar game (the blind probes of unknown devices stay off).
void OrbisUsbPadSetBuzzHint(bool on);

// Waits up to `ms` for the thread's first look at the USB devices. True when a guitar was found then (main-boot puts
// PCSX2's Guitar controller on PS2 port 1 for it).
bool OrbisUsbPadWaitGuitar(int ms);

// What the device holds now, for the pad thread. False with nothing connected.
struct OrbisUsbPadOut
{
	bool guitar = false;
	bool buzz = false;               // Buzz! buzzers: pad.buzz holds them (4 players x 5 buttons); not merged into a controller
	orbis_usbpad::PadOut pad;       // as a controller (a pad, or a guitar shown as a DualShock 2)
	orbis_usbpad::GuitarOut strings; // as a guitar (guitar == true)
};
bool OrbisUsbPadState(OrbisUsbPadOut& out);
