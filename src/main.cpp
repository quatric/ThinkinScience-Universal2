// Runs the original i386 "Thinkin' Science" executable on any Mac by
// emulating the CPU and reimplementing the system calls it makes.
#include "emu.h"
#include "macho.h"
#include "host.h"
#include "qd.h"
#include "res.h"
#include "sound.h"
#include "window.h"

#include <cstdio>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <mach-o/dyld.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

MachO gImage;

namespace {

// Reports where a host crash happened (TS_LOG only); usually generated code
void onCrash(int sig, siginfo_t *info, void *ctx) {
	ucontext_t *uc = (ucontext_t *)ctx;
	char buf[512];
	int n;
#if defined(__x86_64__)
	auto &ss = uc->uc_mcontext->__ss;
	n = snprintf(buf, sizeof buf, "crash: signal %d at pc 0x%llx, address %p\n"
		"rax %llx rbx %llx rcx %llx rdx %llx rsi %llx rdi %llx rbp %llx rsp %llx r12 %llx r13 %llx r14 %llx r15 %llx\n",
		sig, ss.__rip, info->si_addr, ss.__rax, ss.__rbx, ss.__rcx, ss.__rdx, ss.__rsi, ss.__rdi, ss.__rbp,
		ss.__rsp, ss.__r12, ss.__r13, ss.__r14, ss.__r15);
	const uint8_t *p = (const uint8_t *)ss.__rip;
	for (int i = -16; i < 16; i++)
		n += snprintf(buf + n, sizeof buf - n, i == 0 ? "[%02x] " : "%02x ", p[i]);
	buf[n++] = '\n';
#else
	n = snprintf(buf, sizeof buf, "crash: signal %d at pc 0x%llx, address %p\n", sig,
		uc->uc_mcontext->__ss.__pc, info->si_addr);
#endif
	write(2, buf, n);
	signal(sig, SIG_DFL);
}

} // namespace

int main(int argc, char **argv) {
	// Inside the app bundle the original game sits in Resources/Game; Finder
	// may pass a -psn_ argument, which is not a path
	if (argc >= 2 && strncmp(argv[1], "-psn", 4) != 0) {
		host::gameApp = argv[1];
	} else {
		char buf[PATH_MAX], real[PATH_MAX];
		uint32_t size = sizeof buf;
		if (_NSGetExecutablePath(buf, &size) != 0 || !realpath(buf, real)) {
			fprintf(stderr, "usage: %s <path to Thinkin' Science.app>\n", argv[0]);
			return 1;
		}
		std::string contents = real; // .../Contents/MacOS/tsrun
		contents.erase(contents.rfind('/'));
		contents.erase(contents.rfind('/'));
		host::gameApp = contents + "/Resources/Game/Thinkin' Science";
	}
	while (!host::gameApp.empty() && host::gameApp.back() == '/')
		host::gameApp.pop_back();
	std::string exe = host::gameApp + "/Contents/MacOS/Thinkin' Science";
	struct stat st;
	if (::stat(exe.c_str(), &st) != 0) {
		fprintf(stderr, "no game executable at %s\n", exe.c_str());
		return 1;
	}

	if (getenv("TS_LOG")) {
		struct sigaction sa = {};
		sa.sa_sigaction = onCrash;
		sa.sa_flags = SA_SIGINFO;
		sigaction(SIGSEGV, &sa, nullptr);
		sigaction(SIGBUS, &sa, nullptr);
	}
	emu::init();
	imports::installHooks();
	if (!gImage.load(exe))
		emu::fatal("could not load %s", exe.c_str());
	host::init();
	qd::init();
	ev::init();
	res::init();
	snd::init();

	// Initial stack for crt1's start: argc, argv[], NULL, envp[], NULL, apple[], NULL
	gaddr exePath = emu::sysString(exe);
	uint32_t esp = kStackBase + kStackSize - 0x1000;
	esp -= 7 * 4;
	esp &= ~15u;
	uint32_t init[] = {1, exePath, 0, 0, exePath, 0, 0};
	for (int i = 0; i < 7; i++)
		emu::w32(esp + 4 * i, init[i]);
	emu::setReg(UC_X86_REG_ESP, esp);

	uc_err err = uc_emu_start(emu::uc, gImage.entry, 0, 0, 0);
	if (err != UC_ERR_OK)
		emu::fatal("emulation stopped: %s", uc_strerror(err));
	return 0;
}
