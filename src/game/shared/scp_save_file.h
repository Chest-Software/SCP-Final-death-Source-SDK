// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
#ifndef SCP_SAVE_FILE_H
#define SCP_SAVE_FILE_H
class IFileSystem;
class CUtlBuffer;
bool SCPWriteSaveAtomic( IFileSystem *fs, const char *path, CUtlBuffer &buffer );
#endif
