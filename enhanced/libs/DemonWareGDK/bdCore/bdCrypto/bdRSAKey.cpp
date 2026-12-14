// P0054: Demonware auth replies are verified against the local Demonware service, not Activision's key.
//
// bdAuth::handleAuthReply (14299FB60), the only caller, base64-decodes the reply's X-Signature header into 256 bytes
// and asks verifySignatureSHA256 (142D0C9B0) whether they sign the reply body with the built-in Demonware key
// (142DD7790). The enhanced build has no route to Demonware: its winhttp.dll is the local service
// (enhanced/offline/winhttp_stub.cpp), which signs each auth reply it makes with a random 256-byte token. This method
// accepts a signature only when that service says it produced exactly this body with exactly this token in this
// process; anything else, or no local service, is refused (false), so a reply from anywhere else is never accepted.
// The signature size is the key's (this + 0x50), as in the faithful method. docs/demonware.md.

#include <windows.h>

#include "libs/DemonWareGDK/bdCore/bdCrypto/bdRSAKey.h"

bool bdRSAKey::verifySignatureSHA256(const unsigned char *signature, const unsigned char *data, unsigned int dataSize)
{
	using Verify = int (*)(const unsigned char *, unsigned int, const char *, unsigned int);
	HMODULE winhttp = GetModuleHandleA("winhttp.dll");
	Verify verify = winhttp ? (Verify)GetProcAddress(winhttp, "T7LocalDemonwareVerifyReply") : nullptr;
	if (!verify || !signature || !data || m_keySize <= 0)
		return false;
	return verify(signature, (unsigned int)m_keySize, (const char *)data, dataSize) != 0;
}
