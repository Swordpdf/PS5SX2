// PS5 port (2.62, AI-assisted; chronbox, 2026-11-26: "NFS still broken in 2.61 ... falling back to v2.40 works"): the
// folders on NFS shares in the RADV build. link-radv.sh gives the C library's directory functions to the platform layer as a
// family (RADV calls dirfd and rewinddir on its own DIRs) and leaves dirshim.cpp out, and the platform knows nothing of the
// shares (OrbisNfs.h): from 2.60 on a share mounted and its folder listed nothing (chronbox's logs: 98 games on 2.40, 0 on
// 2.60 and 2.61, "0ms/0" for the share). Here opendir, readdir, closedir, rewinddir and dirfd answer for a folder under /nfs
// through OrbisNfs.cpp, as dirshim.cpp does in the ps5vk build, and hand every other DIR to the platform's function unchanged.
//
// link-radv.sh compiles this file and binds the names to it (--defsym opendir=orbis_nfs_opendir ...); the platform's own are
// ps5_<name>. The PC test (tests/nfs/test-nfs.sh) builds it with ORBIS_NFS_DIR_PC_TEST: the same code in front of the PC's
// C library, through ld --wrap (__wrap_<name> in front, __real_<name> behind).
//
// Copyright (C) 2026 swordpdf
// SPDX-License-Identifier: GPL-3.0-or-later

#include "OrbisNfs.h"
#include "OrbisSmb.h"

#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <mutex>
#include <string>
#include <vector>

#if defined(ORBIS_NFS_DIR_PC_TEST)
#define NFS_DIR_ENTRY(name) __wrap_##name
#define NFS_DIR_NEXT(name) __real_##name
#else
#define NFS_DIR_ENTRY(name) orbis_nfs_##name
#define NFS_DIR_NEXT(name) ps5_##name
#endif

extern "C" {
DIR* NFS_DIR_NEXT(opendir)(const char* path);
struct dirent* NFS_DIR_NEXT(readdir)(DIR* dir);
int NFS_DIR_NEXT(closedir)(DIR* dir);
void NFS_DIR_NEXT(rewinddir)(DIR* dir);
int NFS_DIR_NEXT(dirfd)(DIR* dir);
}

namespace
{
// A folder on a share: what OrbisNfs::OpenDir listed (null after a rewinddir the share didn't answer), its path for
// rewinddir, and the entry readdir hands out (valid until the next readdir on this DIR, or closedir, as POSIX has it).
struct NfsDir
{
	void* listing;
	std::string path;
	struct dirent entry;
	bool smb; // a folder on an SMB share (OrbisSmb.h), listed the same way
};

void* OpenListing(bool smb, const char* path)
{
	return smb ? OrbisSmb::OpenDir(path) : OrbisNfs::OpenDir(path);
}

void CloseListing(const NfsDir* d)
{
	if (d->smb)
		OrbisSmb::CloseDir(d->listing);
	else
		OrbisNfs::CloseDir(d->listing);
}

std::mutex s_mutex;
std::vector<NfsDir*> s_open; // the DIRs made here; any other DIR is the platform's

NfsDir* Ours(DIR* dir)
{
	if (!dir)
		return nullptr;
	std::lock_guard<std::mutex> lock(s_mutex);
	NfsDir* d = reinterpret_cast<NfsDir*>(dir);
	return std::find(s_open.begin(), s_open.end(), d) != s_open.end() ? d : nullptr;
}
} // namespace

extern "C" {
DIR* NFS_DIR_ENTRY(opendir)(const char* path)
{
	const bool smb = OrbisSmb::IsPath(path);
	if (!smb && !OrbisNfs::IsPath(path))
		return NFS_DIR_NEXT(opendir)(path);
	void* listing = OpenListing(smb, path); // errno set when the folder can't be listed
	if (!listing)
		return nullptr;
	NfsDir* d = new NfsDir{listing, path, {}, smb};
	std::lock_guard<std::mutex> lock(s_mutex);
	s_open.push_back(d);
	return reinterpret_cast<DIR*>(d);
}

struct dirent* NFS_DIR_ENTRY(readdir)(DIR* dir)
{
	NfsDir* d = Ours(dir);
	if (!d)
		return NFS_DIR_NEXT(readdir)(dir);
	if (!d->listing)
		return nullptr;
	const bool got = d->smb ? OrbisSmb::ReadDir(d->listing, &d->entry) : OrbisNfs::ReadDir(d->listing, &d->entry);
	return got ? &d->entry : nullptr;
}

int NFS_DIR_ENTRY(closedir)(DIR* dir)
{
	NfsDir* d = Ours(dir);
	if (!d)
		return NFS_DIR_NEXT(closedir)(dir);
	{
		std::lock_guard<std::mutex> lock(s_mutex);
		s_open.erase(std::find(s_open.begin(), s_open.end(), d));
	}
	if (d->listing)
		CloseListing(d);
	delete d;
	return 0;
}

// Back to the first entry, of the folder as it is now (POSIX): listed again.
void NFS_DIR_ENTRY(rewinddir)(DIR* dir)
{
	NfsDir* d = Ours(dir);
	if (!d)
		return NFS_DIR_NEXT(rewinddir)(dir);
	if (d->listing)
		CloseListing(d);
	d->listing = OpenListing(d->smb, d->path.c_str());
}

// A share's folder has no descriptor (OrbisNfs.cpp's open() refuses O_DIRECTORY the same way).
int NFS_DIR_ENTRY(dirfd)(DIR* dir)
{
	if (!Ours(dir))
		return NFS_DIR_NEXT(dirfd)(dir);
	errno = ENOTSUP;
	return -1;
}
} // extern "C"
