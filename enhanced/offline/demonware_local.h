// What the local Demonware service's parts share (enhanced/offline/winhttp_stub.cpp: HTTP and auth;
// demonware_lobby.cpp: the lobby; demonware_datagram.cpp: bdNet's datagrams; demonware_fastfile.cpp: the fast file
// of the day). Compiled into the package's winhttp.dll only; no CRT, no Windows headers.
#pragma once

namespace LocalDemonware
{
using u8 = unsigned char;
using u32 = unsigned int;
using u64 = unsigned long long;

void Log(const char *a, const char *b = "", const char *c = "");
void LogNumber(const char *what, u64 value);
bool Random(u8 *out, u32 size);
u32 Now(); // Unix time
// The session key the auth reply issued in this process (24 bytes), and the server ticket it went with (0x80).
bool SessionKey(u8 out[24]);
bool IssuedServerTicket(const u8 ticket[0x80]);
void Copy(void *d, const void *s, u32 n);
// The fast file of the day this service makes for a publisher file name (demonware_fastfile.cpp), or false.
bool FastFileOfTheDay(const char *name, const u8 **data, u32 *size);
bool Equal(const void *a, const void *b, u32 n);

namespace Crypto
{
bool Sha1(const u8 *data, u32 size, u8 out[20]);
bool HmacSha1(const u8 *key, u32 keySize, const u8 *data, u32 size, u8 out[20]);
bool Aes128Cbc(bool encrypt, const u8 key[16], const u8 iv[16], const u8 *in, u32 size, u8 *out);
} // namespace Crypto
} // namespace LocalDemonware
