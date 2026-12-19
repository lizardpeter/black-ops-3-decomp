// win32/win_voice.h: the PC voice layer's mixer handling, as far as the reconstruction needs it. No BO3 build with
// symbols has it: names and the layout are black-ops-2-decomp's (its server PDB), as modern-warfare-3-decomp uses
// them, and the Store build's accesses match (records/names.tsv).
#pragma once

struct WaveInLineInfo
{
	int isValid;
	unsigned int mixerID;
	unsigned int dstWaveInLineID;
	int oldRecLevel;   // -1 if it couldn't be read
	int oldMuteState;  // 0 if it couldn't be read
};
static_assert(sizeof(WaveInLineInfo) == 20, "WaveInLineInfo (Store s_waveInLineInfo 1548F7460: 8 x 20 bytes)");

enum
{
	MAX_WAVEIN_LINES = 8,
};

extern WaveInLineInfo s_waveInLineInfo[MAX_WAVEIN_LINES];

void Mixer_InitWaveInLineInfo();

// ---- The GameChat2 data frames (sub_141EE98E0) ------------------------------------------------------------------
// The Store build's voice is GameChat2's: it captures and encodes, and every frame hands the game the packets it
// wants sent. Names are descriptive (no BO3 build with symbols has this code); the layouts are the exe's.

// MSVC's std::deque, as the exe inlines its push_back: with elements of 16 bytes or more each block holds one.
template <class T>
struct VoiceDeque
{
	void *proxy;
	T **map;
	unsigned long long mapSize;
	unsigned long long off;
	unsigned long long size;
};

// A guaranteed (reliable) packet for one endpoint: what GameChat2 gave, up to 0xFF bytes.
struct VoiceEndpointPacket
{
	unsigned char data[0x100];
	int size;
	int endpoint;
};
static_assert(sizeof(VoiceEndpointPacket) == 0x108, "VoiceEndpointPacket (operator new(0x108) at 141EE9B0B)");

// A best-effort (audio) packet for everyone: data[0] = size, then the packet.
struct VoiceSendPacket
{
	unsigned char data[0x100];
	int size;
};
static_assert(sizeof(VoiceSendPacket) == 0x104, "VoiceSendPacket (operator new(0x104) at 141EE9C4D)");

// One per session endpoint (s_voiceEndpoints, 14B605290): sub_141EE9650 sends each queue's packets reliably.
struct VoiceEndpoint
{
	void *sendEvent;  // waited on with a zero timeout before a send
	int sendState;
	int pad;
	VoiceDeque<VoiceEndpointPacket> queue;
};
static_assert(sizeof(VoiceEndpoint) == 0x38, "VoiceEndpoint");

enum
{
	MAX_VOICE_ENDPOINTS = 18,
	CRITSECT_VOICE = 0x6E,
};

extern bool s_voiceChatInitialized;                           // 1548A63CF: set by Voice_Init, cleared by Voice_Shutdown
extern VoiceEndpoint s_voiceEndpoints[MAX_VOICE_ENDPOINTS];   // 14B605290
extern VoiceDeque<VoiceSendPacket> s_voiceSendQueue;          // 14A860848: drained by sub_141EE91E0
extern int s_chatManagerInstanceGuard;                        // 15A3BE890: GameChat2's chat_manager singleton

struct dvar_t;
extern const dvar_t *winvoice_mic_mute;  // 148D06100
extern const dvar_t *winvoice_open_mic;  // 148D06108: send audio without +talk

void sub_141EE98E0(int localClientNum);
void sub_141EEAE40(VoiceDeque<VoiceEndpointPacket> *queue);  // the endpoint queue's _Growmap
void sub_141EEAFE0();                                         // s_voiceSendQueue's _Growmap
int sub_141EE7F30(void *dst, unsigned long long dstSize, const void *src, unsigned long long count);  // memcpy_s
void sub_141EE9650(int localClientNum);
void sub_142D9EA10();  // the chat_manager singleton's (empty) destructor, registered with atexit
