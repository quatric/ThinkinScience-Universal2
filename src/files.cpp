// File Manager. An FSRef holds an index into a table of host paths; an
// FSSpec names a file by its parent directory ID and leaf name, with
// directory IDs handed out on demand.
#include "files.h"
#include "cf.h"

#include <fcntl.h>
#include <map>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace {

const uint32_t kRefMagic = 0x46524546; // 'FREF'
const int16_t kVRefNum = -100;
const int16_t fnfErr = -43, dupFNErr = -48, paramErr = -50, rfNumErr = -51, ioErr = -36;

std::vector<std::string> refPaths;
std::map<std::string, uint32_t> dirIDs;
std::vector<std::string> dirPaths = {"", "", "/"}; // ID 2 is the root
std::map<int16_t, int> openFiles;
int16_t nextRefNum = 100;

uint32_t dirID(const std::string &dir) {
	if (dir.empty() || dir == "/")
		return 2;
	auto it = dirIDs.find(dir);
	if (it != dirIDs.end())
		return it->second;
	uint32_t id = (uint32_t)dirPaths.size() + 100;
	dirPaths.resize(id + 1);
	dirPaths[id] = dir;
	dirIDs[dir] = id;
	return id;
}

std::string dirPath(uint32_t id) {
	return id < dirPaths.size() ? dirPaths[id] : std::string();
}

void splitPath(const std::string &path, std::string &dir, std::string &leaf) {
	size_t slash = path.find_last_of('/');
	dir = slash == std::string::npos ? "" : path.substr(0, slash);
	leaf = slash == std::string::npos ? path : path.substr(slash + 1);
}

} // namespace

namespace files {

void writeFSRef(gaddr ref, const std::string &path) {
	uint32_t idx = 0;
	for (; idx < refPaths.size(); idx++) {
		if (refPaths[idx] == path)
			break;
	}
	if (idx == refPaths.size())
		refPaths.push_back(path);
	memset(emu::ptr(ref), 0, 80);
	emu::w32(ref, kRefMagic);
	emu::w32(ref + 4, idx);
}

std::string pathOfFSRef(gaddr ref) {
	if (!ref || emu::r32(ref) != kRefMagic || emu::r32(ref + 4) >= refPaths.size())
		return std::string();
	return refPaths[emu::r32(ref + 4)];
}

std::string pathOfFSSpec(gaddr spec) {
	std::string dir = dirPath(emu::r32(spec + 2));
	std::string name = cf::macRomanToUtf8(emu::pstr(spec + 6));
	for (char &ch : name) {
		if (ch == '/')
			ch = ':';
	}
	return dir + "/" + name;
}

void writeFSSpec(gaddr spec, const std::string &path) {
	std::string dir, leaf;
	splitPath(path, dir, leaf);
	for (char &ch : leaf) {
		if (ch == ':')
			ch = '/';
	}
	emu::w16(spec, (uint16_t)kVRefNum);
	emu::w32(spec + 2, dirID(dir));
	emu::wpstr(spec + 6, cf::utf8ToMacRoman(leaf), 63);
}

} // namespace files

IMPORT(FSpMakeFSRef) {
	std::string p = files::pathOfFSSpec(c.arg(0));
	struct stat st;
	if (::stat(p.c_str(), &st) != 0) {
		c.ret((uint32_t)(int32_t)fnfErr);
		return;
	}
	files::writeFSRef(c.arg(1), p);
	c.ret(0);
}

IMPORT(FSGetCatalogInfo) {
	// (ref, whichInfo, catalogInfo, outName, fsSpec, parentRef)
	std::string p = files::pathOfFSRef(c.arg(0));
	struct stat st;
	if (p.empty() || ::stat(p.c_str(), &st) != 0) {
		c.ret((uint32_t)(int32_t)fnfErr);
		return;
	}
	std::string dir, leaf;
	splitPath(p, dir, leaf);
	if (gaddr info = c.arg(2)) {
		memset(emu::ptr(info), 0, 144);
		emu::w16(info, S_ISDIR(st.st_mode) ? 0x10 : 0);
		emu::w16(info + 2, (uint16_t)kVRefNum);
		emu::w32(info + 4, dirID(dir));
		emu::w32(info + 8, S_ISDIR(st.st_mode) ? dirID(p) : (uint32_t)st.st_ino);
		uint64_t size = (uint64_t)st.st_size;
		memcpy(emu::ptr(info + 104), &size, 8);
		memcpy(emu::ptr(info + 112), &size, 8);
	}
	if (gaddr name = c.arg(3)) {
		std::u16string u = cf::utf16(leaf);
		if (u.size() > 255)
			u.resize(255);
		emu::w16(name, (uint16_t)u.size());
		memcpy(emu::ptr(name + 2), u.data(), u.size() * 2);
	}
	if (c.arg(4))
		files::writeFSSpec(c.arg(4), p);
	if (c.arg(5))
		files::writeFSRef(c.arg(5), dir);
	c.ret(0);
}

IMPORT(FSpCreate) {
	std::string p = files::pathOfFSSpec(c.arg(0));
	int fd = open(p.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
	if (fd < 0) {
		c.ret((uint32_t)(int32_t)(errno == EEXIST ? dupFNErr : ioErr));
		return;
	}
	close(fd);
	c.ret(0);
}

IMPORT(FSpOpenDF) {
	std::string p = files::pathOfFSSpec(c.arg(0));
	int8_t perm = (int8_t)c.arg(1);
	int fd = open(p.c_str(), perm == 1 ? O_RDONLY : O_RDWR);
	if (fd < 0)
		fd = open(p.c_str(), O_RDONLY);
	if (fd < 0) {
		c.ret((uint32_t)(int32_t)fnfErr);
		return;
	}
	int16_t ref = nextRefNum++;
	openFiles[ref] = fd;
	emu::w16(c.arg(2), (uint16_t)ref);
	c.ret(0);
}

IMPORT(FSClose) {
	auto it = openFiles.find((int16_t)c.arg(0));
	if (it == openFiles.end()) {
		c.ret((uint32_t)(int32_t)rfNumErr);
		return;
	}
	close(it->second);
	openFiles.erase(it);
	c.ret(0);
}

IMPORT(LSSetExtensionHiddenForRef) { c.ret(0); }

int16_t fileParamErr() { return paramErr; }
