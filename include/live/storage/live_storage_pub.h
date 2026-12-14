// live/storage/live_storage_pub.cpp (reconstructed): publisher storage files (playlists, motd, featured cards,
// experiments). The source file is the PS4 beta's (symbols); the signature check below is newer than the beta and has
// no symbol: its name and prototype are this reconstruction's.
#pragma once

// 141FBA790: checks a publisher file's first line (6 characters, then a base64 RSA signature over the rest, hashed
// with Tiger) against the key of its file type, and returns the text after that line, or nullptr after
// Com_Error_(ERR_SERVERDISCONNECT, "Failed to verify file type %i").
char *LiveStorage_VerifyPublisherFile(int fileType, char *file, int size);
