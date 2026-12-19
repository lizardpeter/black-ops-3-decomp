// The few winmm mixer declarations the reconstruction uses (win32/win_voice.cpp).
//
// Build environment, not game source. The original includes the Windows SDK's mmsystem.h (mmeapi.h); these are the
// same declarations, trimmed. The SDK packs these structures to 1 byte (mmsystem.h's pshpack1.h), and the sizes the
// Store build passes (0x30, 0xAC, 0x1C, 0x94, 0x20) are the packed ones. In the hybrid build each function resolves to
// the original's import address table entry (WINMM.dll).
#pragma once

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef UINT MMRESULT;
typedef unsigned short WORD;
typedef unsigned long long UINT_PTR;
typedef unsigned long long DWORD_PTR;
typedef struct HMIXER__ *HMIXER;
typedef struct HMIXEROBJ__ *HMIXEROBJ;

#define MMSYSERR_NOERROR 0
#define MIXERLINE_COMPONENTTYPE_DST_WAVEIN 7
#define MIXER_GETLINEINFOF_LINEID 0x00000002
#define MIXER_GETLINEINFOF_COMPONENTTYPE 0x00000003
#define MIXER_GETLINECONTROLSF_ONEBYTYPE 0x00000002
#define MIXER_GETCONTROLDETAILSF_VALUE 0x00000000
#define MIXER_SETCONTROLDETAILSF_VALUE 0x00000000
#define MIXERCONTROL_CONTROLTYPE_VOLUME 0x50030001
#define MIXERCONTROL_CONTROLTYPE_MUTE 0x20010002

#pragma pack(push, 1)

typedef struct tagMIXERCAPSA
{
	WORD wMid;
	WORD wPid;
	UINT vDriverVersion;
	char szPname[32];
	DWORD fdwSupport;
	DWORD cDestinations;
} MIXERCAPSA;

typedef struct tagMIXERLINEA
{
	DWORD cbStruct;
	DWORD dwDestination;
	DWORD dwSource;
	DWORD dwLineID;
	DWORD fdwLine;
	DWORD_PTR dwUser;
	DWORD dwComponentType;
	DWORD cChannels;
	DWORD cConnections;
	DWORD cControls;
	char szShortName[16];
	char szName[64];
	struct
	{
		DWORD dwType;
		DWORD dwDeviceID;
		WORD wMid;
		WORD wPid;
		UINT vDriverVersion;
		char szPname[32];
	} Target;
} MIXERLINEA;

typedef struct tagMIXERCONTROLA
{
	DWORD cbStruct;
	DWORD dwControlID;
	DWORD dwControlType;
	DWORD fdwControl;
	DWORD cMultipleItems;
	char szShortName[16];
	char szName[64];
	DWORD Bounds[6];
	DWORD Metrics[6];
} MIXERCONTROLA;

typedef struct tagMIXERLINECONTROLSA
{
	DWORD cbStruct;
	DWORD dwLineID;
	union
	{
		DWORD dwControlID;
		DWORD dwControlType;
	};
	DWORD cControls;
	DWORD cbmxctrl;
	MIXERCONTROLA *pamxctrl;
} MIXERLINECONTROLSA;

typedef struct tMIXERCONTROLDETAILS
{
	DWORD cbStruct;
	DWORD dwControlID;
	DWORD cChannels;
	union
	{
		HWND hwndOwner;
		DWORD cMultipleItems;
	};
	DWORD cbDetails;
	void *paDetails;
} MIXERCONTROLDETAILS;

#pragma pack(pop)

static_assert(sizeof(MIXERCAPSA) == 0x30, "MIXERCAPSA");
static_assert(sizeof(MIXERLINEA) == 0xAC, "MIXERLINEA");
static_assert(sizeof(MIXERCONTROLA) == 0x94, "MIXERCONTROLA");
static_assert(sizeof(MIXERLINECONTROLSA) == 0x1C, "MIXERLINECONTROLSA");
static_assert(sizeof(MIXERCONTROLDETAILS) == 0x20, "MIXERCONTROLDETAILS");

UINT mixerGetNumDevs(void);
UINT waveInGetNumDevs(void);
MMRESULT mixerGetDevCapsA(UINT_PTR uMxId, MIXERCAPSA *pmxcaps, UINT cbmxcaps);
MMRESULT mixerOpen(HMIXER *phmx, UINT uMxId, DWORD_PTR dwCallback, DWORD_PTR dwInstance, DWORD fdwOpen);
MMRESULT mixerClose(HMIXER hmx);
MMRESULT mixerGetLineInfoA(HMIXEROBJ hmxobj, MIXERLINEA *pmxl, DWORD fdwInfo);
MMRESULT mixerGetLineControlsA(HMIXEROBJ hmxobj, MIXERLINECONTROLSA *pmxlc, DWORD fdwControls);
MMRESULT mixerGetControlDetailsA(HMIXEROBJ hmxobj, MIXERCONTROLDETAILS *pmxcd, DWORD fdwDetails);
MMRESULT mixerSetControlDetails(HMIXEROBJ hmxobj, MIXERCONTROLDETAILS *pmxcd, DWORD fdwDetails);

#ifdef __cplusplus
}
#endif
