// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Unpacks the *.tgz files that the user or the app store put into a folder.
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Finds every *.tgz in the folder, unpacks it there and renames it to
// *.tgz.done. After a power cut the next call starts that archive again.
// progress (may be NULL) gets the archive's name and 0..100, by the packed
// bytes; it is called about once per percent, on the caller's stack.
// Returns the number of archives that were unpacked, or -1 at the first
// error: that archive keeps its name and rct_unpack_error() has the reason.
int rct_unpack_archives(const char* folder, void (*progress)(const char* name, unsigned percent));

// Unpacks the archive source/name into folder and leaves the archive as it
// is: for a file that the app repository put there and looks after. False at
// an error, with the reason in rct_unpack_error().
bool rct_unpack_archive_kept(const char* source, const char* name, const char* folder, void (*progress)(const char* name, unsigned percent));

// The reason of the last -1, in plain words, with the archive's name.
const char* rct_unpack_error(void);

#ifdef __cplusplus
}
#endif
