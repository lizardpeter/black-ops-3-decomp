// LUI/UI_DataModel.h (reconstructed): the UI data model nodes, Treyarch's definitions from the PS4 symbol builds
// (LUI/UI_DataModel.cpp). The PC node is the same 0x28 bytes, with the data at +8.
#pragma once

enum UIModelDataType
{
	UI_MODEL_DT_INVALID = 0,
	UI_MODEL_DT_BOOL = 1,
	UI_MODEL_DT_UINT64 = 2,
	UI_MODEL_DT_INT = 3,
	UI_MODEL_DT_REAL = 4,
	UI_MODEL_DT_STRING = 5,
	UI_MODEL_DT_FUNCTION = 6,
};

struct UIModelData
{
	UIModelDataType dataType;
	union
	{
		unsigned long long uint64;
		const char *string;
		int integer;
		float real;
		bool boolean;
		void *functionRef;
	};
};
static_assert(sizeof(UIModelData) == 0x10, "UIModelData");

struct UIModelNode
{
	unsigned int keyHash;
	UIModelData data;
	unsigned short ancestor;
	unsigned short firstChild;
	unsigned short index;
	unsigned short nextSibling;
	unsigned short firstSubscription;
	bool persistent;
	char unknown23[5];
};
static_assert(sizeof(UIModelNode) == 0x28, "UIModelNode");
static_assert(__builtin_offsetof(UIModelNode, data) == 8, "UIModelNode::data");

extern UIModelNode s_modelNodePool[];  // 1586CD220
extern unsigned short s_globalModel;   // 158835224: the root of the global models

unsigned short UI_Model_GetModelFromPath(unsigned short parentNodeIndex, const char *path, bool createIfMissing,
                                         bool persistent);

void UI_Model_NotifySubscriptions(unsigned short modelIndex);

int UI_Model_GetInt(unsigned short nodeIndex);
bool UI_Model_SetInt(unsigned short nodeIndex, int newValue);
bool UI_Model_SetReal(unsigned short nodeIndex, float newValue);
bool UI_Model_SetString(unsigned short nodeIndex, const char *newValue);
bool UI_Model_SetBool(unsigned short nodeIndex, bool newValue);

unsigned short UI_Model_AllocateNode(unsigned short parent, const char *key, bool persistent);
void sub_142134D10();
void sub_1421355D0(unsigned short subscription);
void UI_Model_UnsubscribeAndFreeModel(unsigned short index);
void UI_Model_FreeModel(unsigned short index);
void UI_Model_Init();
