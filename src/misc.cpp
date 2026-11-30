// The rest of the Toolbox the game links against: cursors, menus, alerts,
// mouse polling, printing, save dialogs, the scrap, Apple events and
// Multiprocessing locks. Printing and saving report that the user cancelled.
#include "cf.h"
#include "heap.h"
#include "host.h"
#include "window.h"

#include <SDL.h>
#include <map>

static uint32_t fourcc(const char *s) {
	return (uint32_t)(uint8_t)s[0] << 24 | (uint32_t)(uint8_t)s[1] << 16 | (uint32_t)(uint8_t)s[2] << 8 | (uint8_t)s[3];
}

const int32_t userCanceledErr = -128;

// ---------------------------------------------------------------------------
// Cursors

static int cursorHidden = 0;
static void applyCursor() {
	SDL_ShowCursor(cursorHidden > 0 ? SDL_DISABLE : SDL_ENABLE);
}
IMPORT(InitCursor) {
	cursorHidden = 0;
	applyCursor();
}
IMPORT(SetCursor) {}
IMPORT(HideCursor) {
	cursorHidden++;
	applyCursor();
}
IMPORT(ShowCursor) {
	if (cursorHidden > 0)
		cursorHidden--;
	applyCursor();
}
IMPORT(ShieldCursor) {}
IMPORT(GetQDGlobalsArrow) {
	static gaddr arrow = heap::alloc(68, true);
	if (c.arg(0))
		memcpy(emu::ptr(c.arg(0)), emu::ptr(arrow), 68);
	c.ret(c.arg(0) ? c.arg(0) : arrow);
}

// ---------------------------------------------------------------------------
// Mouse polling outside the event loop

IMPORT(Button) {
	ev::pumpOnly();
	c.ret(host::mouseDown);
}
IMPORT(StillDown) {
	ev::pumpOnly();
	c.ret(host::mouseDown);
}

// ---------------------------------------------------------------------------
// Menus: the game runs full screen with the menu bar hidden

IMPORT(HideMenuBar) {}
IMPORT(ShowMenuBar) {}
IMPORT(AppendMenuItemTextWithCFString) { c.ret(0); }
IMPORT(CopyMenuItemTextAsCFString) {
	emu::w32(c.arg(2), cf::makeString(std::string()));
	c.ret(0);
}
IMPORT(CountMenuItems) { c.ret(0); }
IMPORT(DeleteMenuItems) { c.ret(0); }
IMPORT(DisableMenuItem) {}
IMPORT(EnableMenuItem) {}
IMPORT(GetIndMenuItemWithCommandID) { c.ret((uint32_t)-5620); } // menuItemNotFoundErr

// ---------------------------------------------------------------------------
// Alerts become native message boxes

namespace {
struct Alert {
	std::string title, text;
	gaddr notify = 0; // sheets report their button to this event target
	std::vector<std::string> buttons; // default first
	std::vector<int> items;
};
std::map<gaddr, Alert> alerts;

std::string alertText(gaddr s, const char *def) {
	if (s == 0xFFFFFFFF)
		return def;
	return s ? cf::utf8(s) : std::string();
}
}

IMPORT(CreateStandardAlert) {
	// (alertType, CFStringRef error, CFStringRef explanation, const AlertStdCFStringAlertParamRec *, DialogRef *)
	Alert a;
	a.title = cf::utf8(c.arg(1));
	a.text = c.arg(2) ? cf::utf8(c.arg(2)) : std::string();
	gaddr p = c.arg(3);
	if (p) {
		std::string def = alertText(emu::r32(p + 6), "OK"), cancel = alertText(emu::r32(p + 10), "Cancel"),
					other = alertText(emu::r32(p + 14), "Don't Save");
		if (!def.empty()) {
			a.buttons.push_back(def);
			a.items.push_back(1);
		}
		if (!other.empty() && emu::r32(p + 14)) {
			a.buttons.push_back(other);
			a.items.push_back(3);
		}
		if (!cancel.empty() && emu::r32(p + 10)) {
			a.buttons.push_back(cancel);
			a.items.push_back(2);
		}
	}
	if (a.buttons.empty()) {
		a.buttons.push_back("OK");
		a.items.push_back(1);
	}
	gaddr ref = heap::alloc(16, true);
	alerts[ref] = a;
	emu::w32(c.arg(4), ref);
	c.ret(0);
}
IMPORT(CreateStandardSheet) {
	// (alertType, error, explanation, param, EventTargetRef notifyTarget, DialogRef *):
	// CreateStandardAlert's arguments with the target in the out slot
	gaddr notify = c.arg(4), out = c.arg(5);
	emu::w32(c.esp + 4 + 4 * 4, out);
	imp_CreateStandardAlert(c);
	alerts[emu::r32(out)].notify = notify;
}
IMPORT(RunStandardAlert) {
	auto it = alerts.find(c.arg(0));
	int item = 1;
	if (it != alerts.end()) {
		int hit = host::messageBox(it->second.title, it->second.text, it->second.buttons);
		item = it->second.items[std::max(0, std::min(hit, (int)it->second.items.size() - 1))];
		alerts.erase(it);
	}
	if (c.arg(2))
		emu::w16(c.arg(2), (uint16_t)item);
	c.ret(0);
}
IMPORT(GetDialogWindow) { c.ret(c.arg(0)); }

namespace sheets {
// ShowSheetWindow on an alert sheet: ask now, then send the button's command
bool showSheet(gaddr dialog) {
	auto it = alerts.find(dialog);
	if (it == alerts.end())
		return false;
	Alert a = it->second;
	alerts.erase(it);
	int hit = host::messageBox(a.title, a.text, a.buttons);
	int item = a.items[std::max(0, std::min(hit, (int)a.items.size() - 1))];
	uint32_t ids[] = {0, fourcc("ok  "), fourcc("not!"), fourcc("othr")};
	uint8_t cmd[14] = {};
	memcpy(cmd + 4, &ids[item], 4);
	gaddr ref = ev::newEvent(fourcc("cmds"), 1);
	ev::event(ref)->set(fourcc("----"), fourcc("hcmd"), cmd, 14);
	ev::Target *t = ev::target(a.notify);
	ev::send(ref, t ? t : ev::appTarget());
	ev::releaseEvent(ref);
	return true;
}
}
IMPORT(NewModalFilterUPP) { c.ret(c.arg(0)); }
IMPORT(DisposeModalFilterUPP) {}
IMPORT(StdFilterProc) { c.ret(0); }

static gaddr constString(const char *s) {
	gaddr r = cf::makeString(std::string(s));
	cf::get(r)->refs = 1 << 30;
	return r;
}
IMPORT_DATA(kCFUserNotificationAlertHeaderKey) {
	gaddr p = emu::sysAlloc(4);
	emu::w32(p, constString("AlertHeader"));
	return p;
}
IMPORT_DATA(kCFUserNotificationAlertMessageKey) {
	gaddr p = emu::sysAlloc(4);
	emu::w32(p, constString("AlertMessage"));
	return p;
}
IMPORT_DATA(kCFUserNotificationDefaultButtonTitleKey) {
	gaddr p = emu::sysAlloc(4);
	emu::w32(p, constString("DefaultButtonTitle"));
	return p;
}
IMPORT_DATA(kCFUserNotificationOtherButtonTitleKey) {
	gaddr p = emu::sysAlloc(4);
	emu::w32(p, constString("OtherButtonTitle"));
	return p;
}
IMPORT_DATA(kCFUserNotificationIconURLKey) {
	gaddr p = emu::sysAlloc(4);
	emu::w32(p, constString("IconURL"));
	return p;
}

namespace {
std::map<gaddr, gaddr> notifications; // notification -> dictionary
}

IMPORT(CFUserNotificationCreate) {
	// (allocator, CFTimeInterval timeout, flags, SInt32 *error, CFDictionaryRef)
	gaddr ref = heap::alloc(16, true);
	notifications[ref] = c.arg(5);
	cf::retain(c.arg(5));
	if (c.arg(4))
		emu::w32(c.arg(4), 0);
	c.ret(ref);
}
IMPORT(CFUserNotificationReceiveResponse) {
	// (notification, CFTimeInterval timeout, CFOptionFlags *response)
	auto it = notifications.find(c.arg(0));
	uint32_t response = 0;
	if (it != notifications.end()) {
		cf::Obj *d = cf::get(it->second);
		std::string header, message, def = "OK", other;
		if (d) {
			for (auto &kv : d->pairs) {
				std::string k = cf::utf8(kv.first);
				if (k == "AlertHeader") header = cf::utf8(kv.second);
				else if (k == "AlertMessage") message = cf::utf8(kv.second);
				else if (k == "DefaultButtonTitle") def = cf::utf8(kv.second);
				else if (k == "OtherButtonTitle") other = cf::utf8(kv.second);
			}
		}
		std::vector<std::string> buttons = {def};
		if (!other.empty())
			buttons.push_back(other);
		int hit = host::messageBox(header, message, buttons);
		response = hit == 1 ? 2 : 0; // kCFUserNotificationOtherResponse
	}
	if (c.arg(3))
		emu::w32(c.arg(3), response);
	c.ret(0);
}

// ---------------------------------------------------------------------------
// Printing: report a cancelled print dialog

IMPORT(PMCreateSession) {
	emu::w32(c.arg(0), heap::alloc(16, true));
	c.ret(0);
}
IMPORT(PMCreatePageFormat) {
	emu::w32(c.arg(0), heap::alloc(16, true));
	c.ret(0);
}
IMPORT(PMCreatePrintSettings) {
	emu::w32(c.arg(0), heap::alloc(16, true));
	c.ret(0);
}
IMPORT(PMSessionDefaultPageFormat) { c.ret(0); }
IMPORT(PMSessionDefaultPrintSettings) { c.ret(0); }
IMPORT(PMSetJobNameCFString) { c.ret(0); }
IMPORT(PMSetOrientation) { c.ret(0); }
IMPORT(PMSessionPageSetupDialog) {
	emu::w8(c.arg(2), 0);
	c.ret(0);
}
IMPORT(PMSessionPrintDialog) {
	host::messageBox("Printing", "Printing is not available in this version.", {"OK"});
	emu::w8(c.arg(3), 0); // accepted = false
	c.ret(0);
}
IMPORT(PMSessionBeginDocument) { c.ret((uint32_t)userCanceledErr); }
IMPORT(PMSessionEndDocument) { c.ret(0); }
IMPORT(PMSessionBeginPage) { c.ret((uint32_t)userCanceledErr); }
IMPORT(PMSessionEndPage) { c.ret(0); }
IMPORT(PMSessionError) { c.ret(0); }
IMPORT(PMSessionGetGraphicsContext) { c.ret((uint32_t)userCanceledErr); }
IMPORT(PMRelease) { c.ret(0); }

// ---------------------------------------------------------------------------
// Navigation Services: saving is cancelled

IMPORT(NavGetDefaultDialogCreationOptions) {
	memset(emu::ptr(c.arg(0)), 0, 66);
	c.ret(0);
}
IMPORT(NavCreatePutFileDialog) {
	emu::w32(c.arg(5), heap::alloc(16, true));
	c.ret(0);
}
IMPORT(NavDialogRun) { c.ret(0); }
IMPORT(NavDialogGetReply) { c.ret((uint32_t)userCanceledErr); }
IMPORT(NavDialogSetSaveFileExtensionHidden) { c.ret(0); }

// ---------------------------------------------------------------------------
// Scrap, drag, Apple events, MP

IMPORT(GetCurrentScrap) {
	emu::w32(c.arg(0), heap::alloc(16, true));
	c.ret(0);
}
IMPORT(GetScrapFlavorSize) { c.ret((uint32_t)-102); } // noTypeErr
IMPORT(GetScrapFlavorData) { c.ret((uint32_t)-102); }
IMPORT(AddDragItemFlavor) { c.ret(0); }
IMPORT(AEGetNthPtr) { c.ret((uint32_t)-1701); } // errAEDescNotFound
IMPORT(AEInteractWithUser) { c.ret(0); }
IMPORT(MPCreateCriticalRegion) {
	emu::w32(c.arg(0), heap::alloc(16, true));
	c.ret(0);
}
IMPORT(MPEnterCriticalRegion) { c.ret(0); }
IMPORT(MPExitCriticalRegion) { c.ret(0); }

IMPORT(ExitToShell) {
	logf("ExitToShell");
	exit(0);
}
