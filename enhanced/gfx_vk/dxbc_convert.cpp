// Direct3D shader bytecode to SPIR-V (dxbc_convert.h).
//
// A register in the bytecode has no type: an instruction reads its bits as floats or integers. Registers are kept as
// uvec4 variables, and every float instruction works on a bitcast of what it reads. Only what an instruction reads
// and writes is loaded and stored, so the driver's compiler sees plain values.
//
// Where Direct3D defines a result that SPIR-V leaves open, the code here gives Direct3D's: shift counts use their low
// five bits, float to integer conversion clamps and takes NaN to 0, division by 0 gives all ones, bit fields may reach
// past bit 31, indexes into constant tables past the end give 0. Reads outside buffers and textures give 0 through the
// device's robustness features (vk_device.cpp).

#include "dxbc_convert.h"

#include <string.h>

#include "vk_platform.h"

namespace
{

template <typename T>
struct List
{
	T *data;
	u32 count, capacity;
	bool failed;

	void Reserve(u32 wanted)
	{
		if (wanted <= capacity)
			return;
		u32 grown = capacity ? capacity * 2 : 64;
		while (grown < wanted)
			grown *= 2;
		T *moved = (T *)GfxVkPlatform_Alloc((u64)grown * sizeof(T));
		if (!moved)
		{
			failed = true;
			count = 0;
			return;
		}
		if (count)
			memcpy(moved, data, (u64)count * sizeof(T));
		if (data)
			GfxVkPlatform_Free(data);
		data = moved;
		capacity = grown;
	}
	void Add(const T &value)
	{
		const T copy = value;
		Reserve(count + 1);
		if (count < capacity)
			data[count++] = copy;
	}
	void Free()
	{
		if (data)
			GfxVkPlatform_Free(data);
		data = nullptr;
		count = capacity = 0;
	}
};

// ---- the bytecode ------------------------------------------------------------------------------------------------
enum DxOp : u32
{
	OP_ADD, OP_AND, OP_BREAK, OP_BREAKC, OP_CALL, OP_CALLC, OP_CASE, OP_CONTINUE, OP_CONTINUEC, OP_CUT, OP_DEFAULT,
	OP_DERIV_RTX, OP_DERIV_RTY, OP_DISCARD, OP_DIV, OP_DP2, OP_DP3, OP_DP4, OP_ELSE, OP_EMIT, OP_EMITTHENCUT, OP_ENDIF,
	OP_ENDLOOP, OP_ENDSWITCH, OP_EQ, OP_EXP, OP_FRC, OP_FTOI, OP_FTOU, OP_GE, OP_IADD, OP_IF, OP_IEQ, OP_IGE, OP_ILT,
	OP_IMAD, OP_IMAX, OP_IMIN, OP_IMUL, OP_INE, OP_INEG, OP_ISHL, OP_ISHR, OP_ITOF, OP_LABEL, OP_LD, OP_LD_MS, OP_LOG,
	OP_LOOP, OP_LT, OP_MAD, OP_MIN, OP_MAX, OP_CUSTOMDATA, OP_MOV, OP_MOVC, OP_MUL, OP_NE, OP_NOP, OP_NOT, OP_OR,
	OP_RESINFO, OP_RET, OP_RETC, OP_ROUND_NE, OP_ROUND_NI, OP_ROUND_PI, OP_ROUND_Z, OP_RSQ, OP_SAMPLE, OP_SAMPLE_C,
	OP_SAMPLE_C_LZ, OP_SAMPLE_L, OP_SAMPLE_D, OP_SAMPLE_B, OP_SQRT, OP_SWITCH, OP_SINCOS, OP_UDIV, OP_ULT, OP_UGE,
	OP_UMUL, OP_UMAD, OP_UMAX, OP_UMIN, OP_USHR, OP_UTOF, OP_XOR, OP_DCL_RESOURCE, OP_DCL_CONSTANTBUFFER,
	OP_DCL_SAMPLER, OP_DCL_INDEX_RANGE, OP_DCL_OUTPUTTOPOLOGY, OP_DCL_INPUTPRIMITIVE, OP_DCL_MAXOUT, OP_DCL_INPUT,
	OP_DCL_INPUT_SGV, OP_DCL_INPUT_SIV, OP_DCL_INPUT_PS, OP_DCL_INPUT_PS_SGV, OP_DCL_INPUT_PS_SIV, OP_DCL_OUTPUT,
	OP_DCL_OUTPUT_SGV, OP_DCL_OUTPUT_SIV, OP_DCL_TEMPS, OP_DCL_INDEXABLETEMP, OP_DCL_GLOBALFLAGS, OP_RESERVED_10,
	OP_LOD, OP_GATHER4, OP_SAMPLE_POS, OP_SAMPLE_INFO, OP_RESERVED_10_1, OP_HS_DECLS, OP_HS_CONTROL_POINT_PHASE,
	OP_HS_FORK_PHASE, OP_HS_JOIN_PHASE, OP_EMIT_STREAM, OP_CUT_STREAM, OP_EMITTHENCUT_STREAM, OP_INTERFACE_CALL,
	OP_BUFINFO, OP_DERIV_RTX_COARSE, OP_DERIV_RTX_FINE, OP_DERIV_RTY_COARSE, OP_DERIV_RTY_FINE, OP_GATHER4_C,
	OP_GATHER4_PO, OP_GATHER4_PO_C, OP_RCP, OP_F32TOF16, OP_F16TOF32, OP_UADDC, OP_USUBB, OP_COUNTBITS, OP_FIRSTBIT_HI,
	OP_FIRSTBIT_LO, OP_FIRSTBIT_SHI, OP_UBFE, OP_IBFE, OP_BFI, OP_BFREV, OP_SWAPC, OP_DCL_STREAM,
	OP_DCL_FUNCTION_BODY, OP_DCL_FUNCTION_TABLE, OP_DCL_INTERFACE, OP_DCL_INPUT_CONTROL_POINT_COUNT,
	OP_DCL_OUTPUT_CONTROL_POINT_COUNT, OP_DCL_TESS_DOMAIN, OP_DCL_TESS_PARTITIONING, OP_DCL_TESS_OUTPUT_PRIMITIVE,
	OP_DCL_HS_MAX_TESSFACTOR, OP_DCL_HS_FORK_PHASE_INSTANCE_COUNT, OP_DCL_HS_JOIN_PHASE_INSTANCE_COUNT,
	OP_DCL_THREAD_GROUP, OP_DCL_UAV_TYPED, OP_DCL_UAV_RAW, OP_DCL_UAV_STRUCTURED, OP_DCL_TGSM_RAW,
	OP_DCL_TGSM_STRUCTURED, OP_DCL_RESOURCE_RAW, OP_DCL_RESOURCE_STRUCTURED, OP_LD_UAV_TYPED, OP_STORE_UAV_TYPED,
	OP_LD_RAW, OP_STORE_RAW, OP_LD_STRUCTURED, OP_STORE_STRUCTURED, OP_ATOMIC_AND, OP_ATOMIC_OR, OP_ATOMIC_XOR,
	OP_ATOMIC_CMP_STORE, OP_ATOMIC_IADD, OP_ATOMIC_IMAX, OP_ATOMIC_IMIN, OP_ATOMIC_UMAX, OP_ATOMIC_UMIN,
	OP_IMM_ATOMIC_ALLOC, OP_IMM_ATOMIC_CONSUME, OP_IMM_ATOMIC_IADD, OP_IMM_ATOMIC_AND, OP_IMM_ATOMIC_OR,
	OP_IMM_ATOMIC_XOR, OP_IMM_ATOMIC_EXCH, OP_IMM_ATOMIC_CMP_EXCH, OP_IMM_ATOMIC_IMAX, OP_IMM_ATOMIC_IMIN,
	OP_IMM_ATOMIC_UMAX, OP_IMM_ATOMIC_UMIN, OP_SYNC,
};

enum DxFile : u32
{
	FILE_TEMP, FILE_INPUT, FILE_OUTPUT, FILE_INDEXABLE_TEMP, FILE_IMM32, FILE_IMM64, FILE_SAMPLER, FILE_RESOURCE,
	FILE_CONSTANT_BUFFER, FILE_IMMEDIATE_CONSTANT_BUFFER, FILE_LABEL, FILE_PRIMITIVE_ID, FILE_OUTPUT_DEPTH, FILE_NULL,
	FILE_RASTERIZER, FILE_OUTPUT_COVERAGE, FILE_STREAM, FILE_UAV = 30, FILE_TGSM = 31, FILE_THREAD_ID = 32,
	FILE_THREAD_GROUP_ID = 33, FILE_THREAD_ID_IN_GROUP = 34, FILE_THREAD_ID_IN_GROUP_FLATTENED = 36,
};

enum DxDimension : u32
{
	DIM_UNKNOWN, DIM_BUFFER, DIM_1D, DIM_2D, DIM_2DMS, DIM_3D, DIM_CUBE, DIM_1DARRAY, DIM_2DARRAY, DIM_2DMSARRAY,
	DIM_CUBEARRAY,
};

enum DxSystemValue : u32
{
	SV_NONE = 0, SV_POSITION = 1, SV_VERTEX_ID = 6, SV_IS_FRONT_FACE = 9,
};

enum : u32
{
	MODIFIER_NEGATE = 1,
	MODIFIER_ABSOLUTE = 2,
	SIGNATURE_UINT = 1,
	SIGNATURE_INT = 2,
	SIGNATURE_FLOAT = 3,
	RETURN_SNORM = 2,
	RETURN_SINT = 3,
	RETURN_UINT = 4,
	STREAMS_MAX = 1,
	REGISTERS_MAX = 32,
	SLOTS_RESOURCE = GFXVK_RESOURCE_SLOTS,
	SLOTS_TGSM = 16,
};

struct Operand
{
	DxFile file;
	u32 components;      // 0, 1 or 4
	u8 swizzle[4];       // where each component is read from
	u8 mask;             // the components written
	u32 modifier;
	u32 imm[4];
	u32 indexCount;
	u32 index[3];        // the fixed part
	u32 relative[3];     // word offset of the operand that is added, or 0
};

struct SignatureElement
{
	char name[24];
	u32 systemValue, type, reg;
	u8 mask;
};

// ---- SPIR-V ------------------------------------------------------------------------------------------------------
enum SpvOp : u32
{
	SpvExtInstImport = 11, SpvExtInst = 12, SpvMemoryModel = 14, SpvEntryPoint = 15, SpvExecutionMode = 16,
	SpvCapability = 17, SpvTypeVoid = 19, SpvTypeBool = 20, SpvTypeInt = 21, SpvTypeFloat = 22, SpvTypeVector = 23,
	SpvTypeImage = 25, SpvTypeSampler = 26, SpvTypeSampledImage = 27, SpvTypeArray = 28, SpvTypeRuntimeArray = 29,
	SpvTypeStruct = 30, SpvTypePointer = 32, SpvTypeFunction = 33, SpvConstant = 43, SpvConstantComposite = 44,
	SpvFunction = 54, SpvFunctionEnd = 56, SpvVariable = 59, SpvImageTexelPointer = 60, SpvLoad = 61, SpvStore = 62,
	SpvAccessChain = 65, SpvDecorate = 71, SpvMemberDecorate = 72, SpvVectorShuffle = 79, SpvCompositeConstruct = 80,
	SpvCompositeExtract = 81, SpvSampledImage = 86, SpvImageSampleImplicitLod = 87, SpvImageSampleExplicitLod = 88,
	SpvImageSampleDrefImplicitLod = 89, SpvImageSampleDrefExplicitLod = 90, SpvImageFetch = 95, SpvImageGather = 96,
	SpvImageRead = 98, SpvImageWrite = 99, SpvImageQuerySizeLod = 103, SpvImageQuerySize = 104, SpvImageQueryLod = 105,
	SpvImageQueryLevels = 106, SpvConvertFToU = 109, SpvConvertFToS = 110, SpvConvertSToF = 111, SpvConvertUToF = 112,
	SpvBitcast = 124, SpvSNegate = 126, SpvFNegate = 127, SpvIAdd = 128, SpvFAdd = 129, SpvISub = 130, SpvIMul = 132,
	SpvFMul = 133, SpvUDiv = 134, SpvFDiv = 136, SpvUMod = 137, SpvDot = 148, SpvUMulExtended = 151,
	SpvSMulExtended = 152, SpvAny = 154, SpvSelect = 169, SpvIEqual = 170, SpvINotEqual = 171, SpvUGreaterThan = 172,
	SpvUGreaterThanEqual = 174, SpvSGreaterThanEqual = 175, SpvULessThan = 176, SpvSLessThan = 177, SpvFOrdEqual = 180,
	SpvFUnordNotEqual = 183, SpvFOrdLessThan = 184, SpvFOrdGreaterThanEqual = 190, SpvShiftRightLogical = 194,
	SpvShiftRightArithmetic = 195, SpvShiftLeftLogical = 196, SpvBitwiseOr = 197, SpvBitwiseXor = 198,
	SpvBitwiseAnd = 199, SpvNot = 200, SpvBitFieldInsert = 201, SpvBitFieldSExtract = 202, SpvBitFieldUExtract = 203,
	SpvBitReverse = 204, SpvBitCount = 205, SpvDPdxFine = 210, SpvDPdyFine = 211, SpvDPdxCoarse = 213,
	SpvDPdyCoarse = 214, SpvEmitVertex = 218, SpvEndPrimitive = 219, SpvControlBarrier = 224, SpvMemoryBarrier = 225,
	SpvAtomicExchange = 229, SpvAtomicCompareExchange = 230, SpvAtomicIAdd = 234, SpvAtomicISub = 235,
	SpvAtomicSMin = 236, SpvAtomicUMin = 237, SpvAtomicSMax = 238, SpvAtomicUMax = 239, SpvAtomicAnd = 240,
	SpvAtomicOr = 241, SpvAtomicXor = 242, SpvLoopMerge = 246, SpvSelectionMerge = 247, SpvLabel = 248, SpvBranch = 249,
	SpvBranchConditional = 250, SpvSwitch = 251, SpvReturn = 253, SpvUnreachable = 255,
	SpvDemoteToHelperInvocation = 5380,

	GlslRoundEven = 2, GlslTrunc = 3, GlslFAbs = 4, GlslFloor = 8, GlslCeil = 9, GlslFract = 10, GlslSin = 13,
	GlslCos = 14, GlslExp2 = 29, GlslLog2 = 30, GlslSqrt = 31, GlslInverseSqrt = 32, GlslUMin = 38, GlslSMin = 39,
	GlslUMax = 41, GlslSMax = 42, GlslFma = 50, GlslPackHalf2x16 = 58, GlslUnpackHalf2x16 = 62, GlslFindILsb = 73,
	GlslFindSMsb = 74, GlslFindUMsb = 75, GlslNMin = 79, GlslNMax = 80, GlslNClamp = 81,

	StorageUniformConstant = 0, StorageInput = 1, StorageUniform = 2, StorageOutput = 3, StorageWorkgroup = 4,
	StoragePrivate = 6, StorageFunction = 7, StorageImage = 11, StorageBuffer = 12,

	DecorationBlock = 2, DecorationArrayStride = 6, DecorationBuiltIn = 11, DecorationFlat = 14,
	DecorationNoPerspective = 13, DecorationCentroid = 16, DecorationSample = 17, DecorationInvariant = 18,
	DecorationCoherent = 23, DecorationNonWritable = 24, DecorationNonReadable = 25, DecorationLocation = 30,
	DecorationBinding = 33, DecorationDescriptorSet = 34, DecorationOffset = 35,

	BuiltInPosition = 0, BuiltInFragCoord = 15, BuiltInFrontFacing = 17, BuiltInFragDepth = 22, BuiltInWorkgroupId = 26,
	BuiltInLocalInvocationId = 27, BuiltInGlobalInvocationId = 28, BuiltInLocalInvocationIndex = 29,
	BuiltInVertexIndex = 42, BuiltInBaseVertex = 4424,

	ScopeDevice = 1, ScopeWorkgroup = 2,
	MemoryAcquireRelease = 8, MemoryUniform = 0x40, MemoryWorkgroup = 0x100, MemoryImage = 0x800,
	ImageOperandLod = 2, ImageOperandGrad = 4, ImageOperandConstOffset = 8, ImageOperandBias = 1,
	FormatUnknown = 0, FormatR32ui = 33, FormatR32i = 24,
};

enum ValueType : u32
{
	TYPE_FLOAT,
	TYPE_UINT,
	TYPE_INT,
	TYPE_BOOL,
};

struct Interned
{
	u32 hash, offset, words, id;  // an instruction in the globals section
};

struct Resource
{
	bool declared, typed, atomics;
	DxDimension dimension;
	ValueType type;               // typed: what a read gives
	u32 stride;                   // structured; 0 for raw
	u32 words;                    // group-shared memory: its size
	u32 variable, image;          // image: its type
	u32 counter;                  // a structured view's hidden counter
	u32 atomicPointer;
};

struct Flow
{
	DxOp kind;                    // OP_IF, OP_LOOP or OP_SWITCH
	u32 merge, next;              // next: the else block, or the loop's continue block
	bool elseSeen;
	u32 caseLabel;                // switch: the first of its case labels
	u32 caseIndex, caseCount;
	u32 defaultLabel;
};

class Converter
{
public:
	bool Run(const u8 *container, u32 size, DxbcShader *result);
	void Free();

private:
	// failing: the first reason is kept, and everything after it is thrown away
	void Fail(const char *why, u32 detail)
	{
		if (error)
			return;
		error = why;
		errorDetail = detail;
	}

	// ---- emitting
	static void Put(List<u32> &to, u32 op, const u32 *words, u32 count)
	{
		to.Reserve(to.count + count + 1);
		to.Add((count + 1) << 16 | op);
		for (u32 i = 0; i < count; i++)
			to.Add(words[i]);
	}
	template <typename... A>
	static void Emit(List<u32> &to, u32 op, A... words)
	{
		const u32 list[] = {(u32)words...};
		Put(to, op, list, sizeof...(A));
	}
	u32 NewId() { return nextId++; }
	template <typename... A>
	u32 Value(u32 op, u32 type, A... operands)
	{
		const u32 id = NewId();
		Emit(Code(), op, type, id, operands...);
		return id;
	}
	template <typename... A>
	u32 Glsl(u32 which, u32 type, A... operands)
	{
		return Value(SpvExtInst, type, glsl, which, operands...);
	}
	// Code after a branch out of a block needs a block of its own, though it is never reached.
	List<u32> &Code()
	{
		if (!blockOpen)
			Label(NewId());
		return body;
	}
	void Label(u32 id)
	{
		Emit(body, SpvLabel, id);
		blockOpen = true;
	}
	void Branch(u32 target)
	{
		if (!blockOpen)
			return;
		Emit(body, SpvBranch, target);
		blockOpen = false;
	}

	u32 Intern(u32 op, const u32 *operands, u32 count, u32 resultAt);
	template <typename... A>
	u32 Type(u32 op, A... operands)
	{
		const u32 list[] = {(u32)operands..., 0};
		return Intern(op, list, sizeof...(A), 0);
	}
	u32 TypeOf(ValueType type, u32 n);
	u32 Pointer(u32 storage, u32 type) { return Type(SpvTypePointer, storage, type); }
	u32 ConstantBits(ValueType type, u32 bits)
	{
		const u32 list[] = {TypeOf(type, 1), bits};
		return Intern(SpvConstant, list, 2, 1);
	}
	u32 U(u32 value) { return ConstantBits(TYPE_UINT, value); }
	u32 Splat(ValueType type, u32 bits, u32 n);
	u32 F(float value, u32 n)
	{
		u32 bits;
		memcpy(&bits, &value, 4);
		return Splat(TYPE_FLOAT, bits, n);
	}
	u32 Global(u32 storage, u32 type, u32 initializer = 0);
	u32 Local(u32 type);
	void Capability(u32 which);
	void Bind(u32 variable, u32 binding, VkDescriptorType type);
	u32 Load(u32 type, u32 pointer) { return Value(SpvLoad, type, pointer); }
	void Store(u32 pointer, u32 value) { Emit(Code(), SpvStore, pointer, value); }
	u32 Cast(ValueType to, u32 n, u32 value) { return Value(SpvBitcast, TypeOf(to, n), value); }

	// ---- operands
	u32 ReadOperand(u32 at, Operand *operand);
	u32 IndexOf(const Operand &operand, u32 which);
	u32 LoadRegister(const Operand &operand);
	u32 Read(const Operand &operand, u8 mask, ValueType type);
	u32 ReadScalar(const Operand &operand, u32 component, ValueType type);
	u32 Convert(u32 value, ValueType from, ValueType to, u32 n);
	u32 Swizzle(u32 vector, ValueType type, const u8 *from, u32 n);
	u32 Component(u32 vector, ValueType type, u32 n, u32 which);
	void Write(const Operand &dest, u32 value, ValueType type, u32 n);
	void WriteResult(const Operand &dest, const Operand &source, u32 vector, ValueType type);
	u32 &Temp(u32 index);

	// ---- the program
	bool ReadSignature(const u8 *chunk, u32 size, bool streams, List<SignatureElement> &out);
	void Declare(DxOp op, u32 token, u32 at, u32 end);
	void DeclareInterface();
	void DeclareBuffer(Resource &resource, u32 binding, bool writable, bool coherent);
	void DeclareImage(Resource &resource, u32 binding, u32 token, u32 returns, bool writable);
	void FindAtomics();
	void Prologue();
	void Epilogue();
	void Instruction(DxOp op, u32 token, u32 at, u32 end);
	void FlowInstruction(DxOp op, u32 token, u32 at);
	void ScanCases(u32 at, Flow *flow);
	Flow *Innermost(bool loopOnly);
	u32 Condition(u32 at, bool nonzero);
	void Compare(u32 spirvOp, ValueType type, const Operand *o);
	void Sample(DxOp op, const Operand *o, const int *offset);
	void Fetch(const Operand *o, const int *offset);
	void Info(DxOp op, u32 token, const Operand *o);
	u32 Coordinates(const Operand &operand, DxDimension dimension, ValueType type);
	u32 WordPointer(const Operand &where, u32 wordIndex);
	void ReadWords(const Operand &dest, const Operand &from, u32 firstWord);
	void WriteWords(const Operand &dest, const Operand &value, u32 firstWord);
	u32 ByteToWord(u32 bytes) { return Value(SpvShiftRightLogical, uint1, bytes, U(2)); }
	u32 StructureWord(const Operand &where, u32 element, u32 offset);
	void Atomic(DxOp op, const Operand *o, u32 count);
	void Sync(u32 token);
	u32 Stride(const Operand &where) { return where.file == FILE_TGSM ? tgsm[where.index[0]].stride : where.file == FILE_UAV ? uavs[where.index[0]].stride : resources[where.index[0]].stride; }

	const char *error;
	u32 errorDetail;
	const u32 *code;             // the program's tokens
	List<u32> program;           // a copy of them, when they aren't on a 4-byte boundary where they are
	u32 codeWords;
	GfxVkStage stage;
	DxbcShader *result;

	List<u32> capabilities, modes, decorations, globals, locals, body, interface;
	List<Interned> interned;
	u32 *internTable, internSize;
	u32 nextId, glsl;
	bool blockOpen;
	u32 uint1, uint4, float1, float4;

	List<SignatureElement> inputElements, outputElements;
	List<u32> temps;             // uvec4 variables
	List<u32> indexableTemps, indexableCounts;
	u32 constantBuffers[GFXVK_CONSTANT_SLOTS], constantCounts[GFXVK_CONSTANT_SLOTS];
	u32 immediateBuffer, immediateCount;
	u32 samplers[GFXVK_SAMPLER_SLOTS];
	Resource resources[SLOTS_RESOURCE], uavs[GFXVK_UNORDERED_SLOTS], tgsm[SLOTS_TGSM];
	u32 inputCopies[REGISTERS_MAX], outputCopies[REGISTERS_MAX];   // uvec4 variables
	u32 inputVariables[REGISTERS_MAX], outputVariables[REGISTERS_MAX];
	u32 depthCopy, depthVariable;
	u8 interpolation[REGISTERS_MAX];
	u32 threadId, threadGroupId, threadIdInGroup, threadIndex;
	u32 geometryVertices;        // vertices per input primitive
	List<Flow> flow;
	List<u32> cases;             // the values of open switches' cases: value, label
};

void Converter::Free()
{
	capabilities.Free(), modes.Free(), decorations.Free(), globals.Free(), locals.Free(), body.Free(), interface.Free();
	interned.Free(), inputElements.Free(), outputElements.Free(), temps.Free(), indexableTemps.Free();
	program.Free(), indexableCounts.Free(), flow.Free(), cases.Free();
	if (internTable)
		GfxVkPlatform_Free(internTable);
	internTable = nullptr;
}

// ---- types, constants, variables -----------------------------------------------------------------------------------

// A type or constant, made once: `operands` are the instruction's words without its result, which goes before word
// `resultAt` of them.
u32 Converter::Intern(u32 op, const u32 *operands, u32 count, u32 resultAt)
{
	u32 hash = 2166136261u ^ op;
	for (u32 i = 0; i < count; i++)
		hash = (hash ^ operands[i]) * 16777619u ^ hash >> 15;
	if (interned.count * 2 >= internSize)
	{
		const u32 grown = internSize ? internSize * 2 : 1024;
		u32 *table = (u32 *)GfxVkPlatform_Alloc((u64)grown * 4);
		if (!table)
		{
			Fail("out of memory", 0);
			return 0;
		}
		memset(table, 0, (u64)grown * 4);
		for (u32 i = 0; i < interned.count; i++)
		{
			u32 slot = interned.data[i].hash & (grown - 1);
			while (table[slot])
				slot = (slot + 1) & (grown - 1);
			table[slot] = i + 1;
		}
		if (internTable)
			GfxVkPlatform_Free(internTable);
		internTable = table;
		internSize = grown;
	}
	u32 slot = hash & (internSize - 1);
	for (; internTable[slot]; slot = (slot + 1) & (internSize - 1))
	{
		const Interned &entry = interned.data[internTable[slot] - 1];
		if (entry.hash != hash || entry.words != count + 2 || (globals.data[entry.offset] & 0xFFFF) != op)
			continue;
		const u32 *words = globals.data + entry.offset + 1;
		bool same = true;
		for (u32 i = 0; i < count && same; i++)
			same = words[i < resultAt ? i : i + 1] == operands[i];
		if (same)
			return entry.id;
	}
	const u32 id = NewId();
	Interned entry = {hash, globals.count, count + 2, id};
	globals.Add((count + 2) << 16 | op);
	for (u32 i = 0; i <= count; i++)
		globals.Add(i == resultAt ? id : operands[i < resultAt ? i : i - 1]);
	interned.Add(entry);
	internTable[slot] = interned.count;
	return id;
}

u32 Converter::TypeOf(ValueType type, u32 n)
{
	u32 scalar;
	switch (type)
	{
	case TYPE_FLOAT:
		scalar = Type(SpvTypeFloat, 32);
		break;
	case TYPE_UINT:
		scalar = Type(SpvTypeInt, 32, 0);
		break;
	case TYPE_INT:
		scalar = Type(SpvTypeInt, 32, 1);
		break;
	default:
		scalar = Type(SpvTypeBool);
		break;
	}
	return n == 1 ? scalar : Type(SpvTypeVector, scalar, n);
}

u32 Converter::Splat(ValueType type, u32 bits, u32 n)
{
	const u32 one = ConstantBits(type, bits);
	if (n == 1)
		return one;
	const u32 list[] = {TypeOf(type, n), one, one, one, one};
	return Intern(SpvConstantComposite, list, n + 1, 1);
}

u32 Converter::Global(u32 storage, u32 type, u32 initializer)
{
	const u32 id = NewId();
	const u32 pointer = Pointer(storage, type);
	if (initializer)
		Emit(globals, SpvVariable, pointer, id, storage, initializer);
	else
		Emit(globals, SpvVariable, pointer, id, storage);
	interface.Add(id);
	return id;
}

u32 Converter::Local(u32 type)
{
	const u32 id = NewId();
	Emit(locals, SpvVariable, Pointer(StorageFunction, type), id, StorageFunction);
	return id;
}

void Converter::Capability(u32 which)
{
	for (u32 i = 1; i < capabilities.count; i += 2)
		if (capabilities.data[i] == which)
			return;
	Emit(capabilities, SpvCapability, which);
}

void Converter::Bind(u32 variable, u32 binding, VkDescriptorType type)
{
	Emit(decorations, SpvDecorate, variable, DecorationDescriptorSet, stage == GFXVK_CS ? 0 : stage);
	Emit(decorations, SpvDecorate, variable, DecorationBinding, binding);
	if (result->bindingCount >= GFXVK_BINDINGS)
	{
		Fail("too many bindings", binding);
		return;
	}
	result->bindings[result->bindingCount].binding = binding;
	result->bindings[result->bindingCount++].type = type;
}

// ---- operands ------------------------------------------------------------------------------------------------------

// Decodes the operand at a word; returns the word after it.
u32 Converter::ReadOperand(u32 at, Operand *o)
{
	memset(o, 0, sizeof(*o));
	if (at >= codeWords)
	{
		Fail("an operand past the end", at);
		return at;
	}
	const u32 token = code[at++];
	for (u32 extended = token >> 31; extended && at < codeWords; at++)
	{
		if ((code[at] & 0x3F) == 1)
			o->modifier = code[at] >> 6 & 0xFF;
		extended = code[at] >> 31;
	}
	o->file = (DxFile)(token >> 12 & 0xFF);
	o->components = (token & 3) == 0 ? 0 : (token & 3) == 1 ? 1 : 4;
	if (o->components == 4)
	{
		const u32 mode = token >> 2 & 3;
		for (u32 i = 0; i < 4; i++)
			o->swizzle[i] = (u8)(mode == 0 ? i : mode == 1 ? token >> (4 + 2 * i) & 3 : token >> 4 & 3);
		o->mask = (u8)(mode == 0 ? token >> 4 & 0xF : 0xF);
	}
	else
	{
		o->mask = 1;
	}
	if (o->file == FILE_IMM32)
	{
		for (u32 i = 0; i < o->components && at < codeWords; i++)
			o->imm[i] = code[at++];
		if (o->components == 1)
			o->imm[1] = o->imm[2] = o->imm[3] = o->imm[0];
		else
			for (u32 i = 0; i < 4; i++)
				o->swizzle[i] = (u8)i;
	}
	else if (o->file == FILE_IMM64)
	{
		Fail("double precision", at);
	}
	o->indexCount = token >> 20 & 3;
	for (u32 i = 0; i < o->indexCount; i++)
	{
		const u32 representation = token >> (22 + 3 * i) & 7;
		if (representation == 1 || representation > 3)
			Fail("a 64-bit index", at);
		if (representation == 0 || representation == 3)
			o->index[i] = at < codeWords ? code[at++] : 0;
		if (representation == 2 || representation == 3)
		{
			Operand relative;
			o->relative[i] = at;
			at = ReadOperand(at, &relative);
		}
	}
	return at;
}

// The value of an operand's index: a constant, or the register it is relative to plus one.
u32 Converter::IndexOf(const Operand &o, u32 which)
{
	if (!o.relative[which])
		return U(o.index[which]);
	Operand relative;
	ReadOperand(o.relative[which], &relative);
	const u32 value = ReadScalar(relative, 0, TYPE_UINT);
	return o.index[which] ? Value(SpvIAdd, uint1, value, U(o.index[which])) : value;
}

u32 &Converter::Temp(u32 index)
{
	static u32 none;
	if (index >= temps.count)
	{
		Fail("an undeclared temporary", index);
		return none;
	}
	if (!temps.data[index])
		temps.data[index] = Local(uint4);
	return temps.data[index];
}

// All four components of a register, as a uvec4 (or, for the ones with fewer, a uint or uvec3 made into one).
u32 Converter::LoadRegister(const Operand &o)
{
	switch (o.file)
	{
	case FILE_TEMP:
		return Load(uint4, Temp(o.index[0]));
	case FILE_INDEXABLE_TEMP:
	{
		if (o.index[0] >= indexableTemps.count || !indexableTemps.data[o.index[0]])
			break;
		u32 index = IndexOf(o, 1);
		if (o.relative[1])
			index = Glsl(GlslUMin, uint1, index, U(indexableCounts.data[o.index[0]] - 1));
		return Load(uint4, Value(SpvAccessChain, Pointer(StorageFunction, uint4), indexableTemps.data[o.index[0]], index));
	}
	case FILE_INPUT:
		if (stage == GFXVK_GS)
		{
			if (o.indexCount != 2 || o.index[1] >= REGISTERS_MAX || !inputVariables[o.index[1]])
				break;
			const ValueType type = result->integerInputs >> o.index[1] & 1 ? TYPE_UINT : TYPE_FLOAT;
			const u32 vector = TypeOf(type, 4);
			return Convert(Load(vector, Value(SpvAccessChain, Pointer(StorageInput, vector), inputVariables[o.index[1]],
				IndexOf(o, 0))), type, TYPE_UINT, 4);
		}
		if (o.relative[0] || o.index[0] >= REGISTERS_MAX || !inputCopies[o.index[0]])
			break;
		return Load(uint4, inputCopies[o.index[0]]);
	case FILE_OUTPUT:
		if (o.relative[0] || o.index[0] >= REGISTERS_MAX || !outputCopies[o.index[0]])
			break;
		return Load(uint4, outputCopies[o.index[0]]);
	case FILE_CONSTANT_BUFFER:
		if (o.index[0] >= GFXVK_CONSTANT_SLOTS || !constantBuffers[o.index[0]])
			break;
		return Load(uint4, Value(SpvAccessChain, Pointer(StorageUniform, uint4), constantBuffers[o.index[0]], U(0),
			IndexOf(o, 1)));
	case FILE_IMMEDIATE_CONSTANT_BUFFER:
	{
		if (!immediateBuffer)
			break;
		// the entry after the last is zero
		const u32 index = Glsl(GlslUMin, uint1, IndexOf(o, 0), U(immediateCount));
		return Load(uint4, Value(SpvAccessChain, Pointer(StoragePrivate, uint4), immediateBuffer, index));
	}
	case FILE_THREAD_ID:
	case FILE_THREAD_GROUP_ID:
	case FILE_THREAD_ID_IN_GROUP:
	{
		u32 &variable = o.file == FILE_THREAD_ID ? threadId : o.file == FILE_THREAD_GROUP_ID ? threadGroupId : threadIdInGroup;
		if (!variable)
			break;
		return Value(SpvCompositeConstruct, uint4, Load(TypeOf(TYPE_UINT, 3), variable), U(0));
	}
	case FILE_THREAD_ID_IN_GROUP_FLATTENED:
	{
		if (!threadIndex)
			break;
		const u32 one = Load(uint1, threadIndex);
		return Value(SpvCompositeConstruct, uint4, one, one, one, one);
	}
	default:
		break;
	}
	Fail("an operand that can't be read", (u32)o.file << 16 | (o.index[0] & 0xFFFF));
	return Splat(TYPE_UINT, 0, 4);
}

u32 Converter::Convert(u32 value, ValueType from, ValueType to, u32 n)
{
	return from == to ? value : Cast(to, n, value);
}

// n components of a vec4.
u32 Converter::Swizzle(u32 vector, ValueType type, const u8 *from, u32 n)
{
	if (n == 1)
		return Value(SpvCompositeExtract, TypeOf(type, 1), vector, from[0]);
	if (n == 4 && from[0] == 0 && from[1] == 1 && from[2] == 2 && from[3] == 3)
		return vector;
	switch (n)
	{
	case 2:
		return Value(SpvVectorShuffle, TypeOf(type, 2), vector, vector, from[0], from[1]);
	case 3:
		return Value(SpvVectorShuffle, TypeOf(type, 3), vector, vector, from[0], from[1], from[2]);
	default:
		return Value(SpvVectorShuffle, TypeOf(type, 4), vector, vector, from[0], from[1], from[2], from[3]);
	}
}

u32 Converter::Component(u32 vector, ValueType type, u32 n, u32 which)
{
	return n == 1 ? vector : Value(SpvCompositeExtract, TypeOf(type, 1), vector, which);
}

static u32 CountBits(u32 mask)
{
	return (u32)__builtin_popcount(mask);
}

// The components of a source that go to the components in `mask`, as one value of that many components.
u32 Converter::Read(const Operand &o, u8 mask, ValueType type)
{
	u8 from[4];
	u32 n = 0;
	for (u32 i = 0; i < 4; i++)
		if (mask >> i & 1)
			from[n++] = o.swizzle[i];
	u32 value;
	if (o.file == FILE_IMM32)
	{
		u32 list[5] = {TypeOf(type, n)};
		u32 at = 0;
		for (u32 i = 0; i < 4; i++)
			if (mask >> i & 1)
				list[++at] = ConstantBits(type, o.imm[i]);
		value = n == 1 ? list[1] : Intern(SpvConstantComposite, list, n + 1, 1);
	}
	else
	{
		value = Convert(Swizzle(LoadRegister(o), TYPE_UINT, from, n), TYPE_UINT, type, n);
	}
	if (o.modifier)
	{
		const u32 vector = TypeOf(type, n);
		if (type == TYPE_FLOAT)
		{
			if (o.modifier & MODIFIER_ABSOLUTE)
				value = Glsl(GlslFAbs, vector, value);
			if (o.modifier & MODIFIER_NEGATE)
				value = Value(SpvFNegate, vector, value);
		}
		else if (o.modifier == MODIFIER_NEGATE)
		{
			value = Value(SpvSNegate, vector, value);
		}
		else
		{
			Fail("an absolute value of an integer", o.modifier);
		}
	}
	return value;
}

u32 Converter::ReadScalar(const Operand &o, u32 component, ValueType type)
{
	return Read(o, (u8)(1u << component), type);
}

// Stores a value of n components (as many as the destination's mask has, or one for all of them).
void Converter::Write(const Operand &dest, u32 value, ValueType type, u32 n)
{
	if (dest.file == FILE_NULL)
		return;
	const u32 wanted = CountBits(dest.mask);
	value = Convert(value, type, TYPE_UINT, n);
	u32 variable = 0;
	switch (dest.file)
	{
	case FILE_TEMP:
		variable = Temp(dest.index[0]);
		break;
	case FILE_INDEXABLE_TEMP:
		if (dest.index[0] < indexableTemps.count && indexableTemps.data[dest.index[0]])
		{
			u32 index = IndexOf(dest, 1);
			if (dest.relative[1])
				index = Glsl(GlslUMin, uint1, index, U(indexableCounts.data[dest.index[0]] - 1));
			variable = Value(SpvAccessChain, Pointer(StorageFunction, uint4), indexableTemps.data[dest.index[0]], index);
		}
		break;
	case FILE_OUTPUT:
		if (!dest.relative[0] && dest.index[0] < REGISTERS_MAX)
			variable = outputCopies[dest.index[0]];
		break;
	case FILE_OUTPUT_DEPTH:
		variable = depthCopy;
		break;
	default:
		break;
	}
	if (!variable)
	{
		Fail("an operand that can't be written", (u32)dest.file << 16 | (dest.index[0] & 0xFFFF));
		return;
	}
	if (wanted == 1)
	{
		const u32 component = (u32)__builtin_ctz(dest.mask);
		Store(Value(SpvAccessChain, Pointer(StorageFunction, uint1), variable, U(component)), value);
		return;
	}
	if (n == 1)
	{
		// one value for every component
		value = wanted == 2 ? Value(SpvCompositeConstruct, TypeOf(TYPE_UINT, 2), value, value)
			: wanted == 3 ? Value(SpvCompositeConstruct, TypeOf(TYPE_UINT, 3), value, value, value)
			: Value(SpvCompositeConstruct, uint4, value, value, value, value);
	}
	if (wanted != 4)
	{
		u32 pick[4], next = 4;
		for (u32 i = 0; i < 4; i++)
			pick[i] = dest.mask >> i & 1 ? next++ : i;
		value = Value(SpvVectorShuffle, uint4, Load(uint4, variable), value, pick[0], pick[1], pick[2], pick[3]);
	}
	Store(variable, value);
}

// Stores what a texture read gave (a vec4) through the swizzle on the resource operand.
void Converter::WriteResult(const Operand &dest, const Operand &source, u32 vector, ValueType type)
{
	if (dest.file == FILE_NULL)
		return;
	u8 from[4];
	u32 n = 0;
	for (u32 i = 0; i < 4; i++)
		if (dest.mask >> i & 1)
			from[n++] = source.swizzle[i];
	Write(dest, Swizzle(vector, type, from, n), type, n);
}

// ---- declarations --------------------------------------------------------------------------------------------------

// `streams`: a geometry shader's (OSG5), where each element starts with its output stream.
bool Converter::ReadSignature(const u8 *chunk, u32 size, bool streams, List<SignatureElement> &out)
{
	const u32 stride = streams ? 28 : 24;
	u32 count;
	if (size < 8)
		return false;
	memcpy(&count, chunk, 4);
	for (u32 i = 0; i < count; i++)
	{
		if (8 + (u64)(i + 1) * stride > size)
			return false;
		u32 fields[6];
		memcpy(fields, chunk + 8 + i * stride + stride - 24, 24);
		if (fields[0] >= size)
			return false;
		SignatureElement element = {};
		for (u32 c = 0; c + 1 < sizeof(element.name) && fields[0] + c < size && chunk[fields[0] + c]; c++)
			element.name[c] = (char)chunk[fields[0] + c];
		element.systemValue = fields[2];
		element.type = fields[3];
		element.reg = fields[4];
		element.mask = (u8)fields[5];
		out.Add(element);
	}
	return true;
}

static const u8 s_coordinates[] = {0, 1, 1, 2, 2, 3, 3, 2, 3, 3, 4};
static const u8 s_offsets[] = {0, 0, 1, 2, 2, 3, 0, 1, 2, 2, 0};

// A read-only or read-write buffer: an array of words.
void Converter::DeclareBuffer(Resource &resource, u32 binding, bool writable, bool coherent)
{
	const u32 words = Type(SpvTypeRuntimeArray, uint1);
	u32 block = 0;
	// one block type for them all: decorating it twice is an error
	for (u32 i = 0; i < SLOTS_RESOURCE + GFXVK_UNORDERED_SLOTS; i++)
	{
		const Resource &other = i < SLOTS_RESOURCE ? resources[i] : uavs[i - SLOTS_RESOURCE];
		if (other.variable && !other.typed)
			block = other.image;
	}
	if (!block)
	{
		block = NewId();
		Emit(globals, SpvTypeStruct, block, words);
		Emit(decorations, SpvDecorate, words, DecorationArrayStride, 4);
		Emit(decorations, SpvDecorate, block, DecorationBlock);
		Emit(decorations, SpvMemberDecorate, block, 0, DecorationOffset, 0);
	}
	resource.image = block;
	resource.variable = Global(StorageBuffer, block);
	Bind(resource.variable, binding, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
	if (!writable)
		Emit(decorations, SpvDecorate, resource.variable, DecorationNonWritable);
	if (coherent)
		Emit(decorations, SpvDecorate, resource.variable, DecorationCoherent);
}

void Converter::DeclareImage(Resource &resource, u32 binding, u32 token, u32 returns, bool writable)
{
	const DxDimension dimension = (DxDimension)(token >> 11 & 0x1F);
	resource.typed = true;
	resource.dimension = dimension;
	resource.type = (returns & 0xF) == RETURN_UINT ? TYPE_UINT : (returns & 0xF) == RETURN_SINT ? TYPE_INT : TYPE_FLOAT;
	static const u32 dims[] = {0, 5, 0, 1, 1, 2, 3, 0, 1, 1, 3};  // Buffer, 1D, 2D, 2D, 3D, Cube, 1D, 2D, 2D, Cube
	if (dimension < DIM_BUFFER || dimension > DIM_CUBEARRAY || dimension == DIM_2DMS || dimension == DIM_2DMSARRAY)
	{
		Fail("a kind of texture that isn't handled", dimension);
		return;
	}
	const bool array = dimension == DIM_1DARRAY || dimension == DIM_2DARRAY || dimension == DIM_CUBEARRAY;
	if (dimension == DIM_1D || dimension == DIM_1DARRAY)
		Capability(writable ? 44 : 43);   // Image1D, Sampled1D
	if (dimension == DIM_BUFFER)
		Capability(writable ? 47 : 46);   // ImageBuffer, SampledBuffer
	if (dimension == DIM_CUBEARRAY)
		Capability(writable ? 34 : 45);   // ImageCubeArray, SampledCubeArray
	u32 format = FormatUnknown;
	if (writable && resource.atomics)
		format = resource.type == TYPE_INT ? FormatR32i : FormatR32ui;
	else if (writable)
		Capability(56);                   // StorageImageWriteWithoutFormat
	resource.image = Type(SpvTypeImage, TypeOf(resource.type, 1), dims[dimension], 0, array, 0, writable ? 2 : 1, format);
	resource.variable = Global(StorageUniformConstant, resource.image);
	const bool buffer = dimension == DIM_BUFFER;
	Bind(resource.variable, binding, writable
		? (buffer ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE)
		: (buffer ? VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE));
}

void Converter::Declare(DxOp op, u32 token, u32 at, u32 end)
{
	Operand o;
	switch (op)
	{
	case OP_DCL_TEMPS:
		for (u32 i = 0; i < code[at] && i < 4096; i++)
			temps.Add(0);
		return;
	case OP_DCL_INDEXABLETEMP:
	{
		const u32 index = code[at], count = code[at + 1];
		if (index >= 4096 || !count)
		{
			Fail("an indexable temporary", index);
			return;
		}
		while (indexableTemps.count <= index && !indexableTemps.failed && !indexableCounts.failed)
		{
			indexableTemps.Add(0);
			indexableCounts.Add(0);
		}
		if (index >= indexableTemps.count || index >= indexableCounts.count)
			return;
		indexableTemps.data[index] = Local(Type(SpvTypeArray, uint4, U(count)));
		indexableCounts.data[index] = count;
		return;
	}
	case OP_DCL_GLOBALFLAGS:
		if (token >> 11 & 2)
			Fail("double precision", token);
		if (stage == GFXVK_PS && token >> 13 & 1)
			Emit(modes, SpvExecutionMode, 0, 9);  // EarlyFragmentTests; the entry point is filled in later
		return;
	case OP_DCL_THREAD_GROUP:
		Emit(modes, SpvExecutionMode, 0, 17, code[at], code[at + 1], code[at + 2]);  // LocalSize
		return;
	case OP_DCL_CONSTANTBUFFER:
	{
		ReadOperand(at, &o);
		const u32 slot = o.index[0];
		if (slot >= GFXVK_CONSTANT_SLOTS)
		{
			Fail("a constant buffer slot", slot);
			return;
		}
		// Indexed by a register: as long as a buffer can be, so that an index past what the shader declared still reads
		// what is bound there, as in Direct3D.
		const bool dynamic = token >> 11 & 1;
		constantCounts[slot] = dynamic || !o.index[1] ? 4096 : o.index[1];
		const u32 array = Type(SpvTypeArray, uint4, U(constantCounts[slot]));
		bool decorated = false;
		for (u32 i = 0; i < GFXVK_CONSTANT_SLOTS; i++)
			decorated |= i != slot && constantBuffers[i] && constantCounts[i] == constantCounts[slot];
		if (!decorated)
			Emit(decorations, SpvDecorate, array, DecorationArrayStride, 16);
		const u32 block = NewId();
		Emit(globals, SpvTypeStruct, block, array);
		Emit(decorations, SpvDecorate, block, DecorationBlock);
		Emit(decorations, SpvMemberDecorate, block, 0, DecorationOffset, 0);
		constantBuffers[slot] = Global(StorageUniform, block);
		Bind(constantBuffers[slot], slot, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
		return;
	}
	case OP_DCL_SAMPLER:
		ReadOperand(at, &o);
		if (o.index[0] >= GFXVK_SAMPLER_SLOTS)
		{
			Fail("a sampler slot", o.index[0]);
			return;
		}
		samplers[o.index[0]] = Global(StorageUniformConstant, Type(SpvTypeSampler));
		Bind(samplers[o.index[0]], GFXVK_BINDING_SAMPLER + o.index[0], VK_DESCRIPTOR_TYPE_SAMPLER);
		return;
	case OP_DCL_RESOURCE:
	case OP_DCL_RESOURCE_RAW:
	case OP_DCL_RESOURCE_STRUCTURED:
	{
		at = ReadOperand(at, &o);
		if (o.index[0] >= SLOTS_RESOURCE)
		{
			Fail("a resource slot", o.index[0]);
			return;
		}
		Resource &resource = resources[o.index[0]];
		const u32 binding = GFXVK_BINDING_RESOURCE + o.index[0];
		resource.declared = true;
		if (op == OP_DCL_RESOURCE)
		{
			DeclareImage(resource, binding, token, code[at], false);
			return;
		}
		resource.stride = op == OP_DCL_RESOURCE_STRUCTURED ? code[at] : 0;
		DeclareBuffer(resource, binding, false, false);
		return;
	}
	case OP_DCL_UAV_TYPED:
	case OP_DCL_UAV_RAW:
	case OP_DCL_UAV_STRUCTURED:
	{
		at = ReadOperand(at, &o);
		if (o.index[0] >= GFXVK_UNORDERED_SLOTS)
		{
			Fail("an unordered-access slot", o.index[0]);
			return;
		}
		Resource &resource = uavs[o.index[0]];
		const u32 binding = GFXVK_BINDING_UNORDERED + o.index[0];
		const bool coherent = token >> 16 & 1;
		resource.declared = true;
		if (op == OP_DCL_UAV_TYPED)
		{
			DeclareImage(resource, binding, token, code[at], true);
			if (coherent && resource.variable)
				Emit(decorations, SpvDecorate, resource.variable, DecorationCoherent);
			return;
		}
		resource.stride = op == OP_DCL_UAV_STRUCTURED ? code[at] : 0;
		DeclareBuffer(resource, binding, true, coherent);
		if (op == OP_DCL_UAV_STRUCTURED && token >> 23 & 1)
		{
			Resource counter = {};
			DeclareBuffer(counter, GFXVK_BINDING_COUNTER + o.index[0], true, false);
			resource.counter = counter.variable;
		}
		return;
	}
	case OP_DCL_TGSM_RAW:
	case OP_DCL_TGSM_STRUCTURED:
	{
		at = ReadOperand(at, &o);
		if (o.index[0] >= SLOTS_TGSM)
		{
			Fail("a group-shared register", o.index[0]);
			return;
		}
		Resource &resource = tgsm[o.index[0]];
		resource.declared = true;
		resource.stride = op == OP_DCL_TGSM_STRUCTURED ? code[at] : 0;
		const u32 bytes = op == OP_DCL_TGSM_STRUCTURED ? code[at] * code[at + 1] : code[at];
		resource.words = bytes / 4;
		resource.variable = Global(StorageWorkgroup, Type(SpvTypeArray, uint1, U(resource.words)));
		return;
	}
	case OP_DCL_INPUT:
	case OP_DCL_INPUT_SGV:
	case OP_DCL_INPUT_SIV:
	case OP_DCL_INPUT_PS:
	case OP_DCL_INPUT_PS_SGV:
	case OP_DCL_INPUT_PS_SIV:
		ReadOperand(at, &o);
		switch (o.file)
		{
		case FILE_INPUT:
			if (o.indexCount == 1 && o.index[0] < REGISTERS_MAX && op == OP_DCL_INPUT_PS)
				interpolation[o.index[0]] = (u8)(token >> 11 & 0xF);
			return;  // DeclareInterface makes them from the signature
		case FILE_THREAD_ID:
		case FILE_THREAD_GROUP_ID:
		case FILE_THREAD_ID_IN_GROUP:
		{
			u32 &variable = o.file == FILE_THREAD_ID ? threadId : o.file == FILE_THREAD_GROUP_ID ? threadGroupId : threadIdInGroup;
			variable = Global(StorageInput, TypeOf(TYPE_UINT, 3));
			Emit(decorations, SpvDecorate, variable, DecorationBuiltIn, o.file == FILE_THREAD_ID ? BuiltInGlobalInvocationId
				: o.file == FILE_THREAD_GROUP_ID ? BuiltInWorkgroupId : BuiltInLocalInvocationId);
			return;
		}
		case FILE_THREAD_ID_IN_GROUP_FLATTENED:
			threadIndex = Global(StorageInput, uint1);
			Emit(decorations, SpvDecorate, threadIndex, DecorationBuiltIn, BuiltInLocalInvocationIndex);
			return;
		default:
			Fail("an input that isn't handled", o.file);
			return;
		}
	case OP_DCL_OUTPUT:
	case OP_DCL_OUTPUT_SGV:
	case OP_DCL_OUTPUT_SIV:
		ReadOperand(at, &o);
		if (o.file == FILE_OUTPUT_DEPTH)
		{
			depthVariable = Global(StorageOutput, float1);
			depthCopy = Local(uint4);
			Emit(decorations, SpvDecorate, depthVariable, DecorationBuiltIn, BuiltInFragDepth);
			Emit(modes, SpvExecutionMode, 0, 12);  // DepthReplacing
		}
		else if (o.file != FILE_OUTPUT)
		{
			Fail("an output that isn't handled", o.file);
		}
		return;
	case OP_DCL_INPUTPRIMITIVE:
	{
		const u32 primitive = token >> 11 & 0x3F;  // point, line, triangle; lines and triangles with adjacency are 6, 7
		geometryVertices = primitive == 1 ? 1 : primitive == 2 ? 2 : 3;
		if (primitive < 1 || primitive > 3)
			Fail("a kind of input primitive", primitive);
		Emit(modes, SpvExecutionMode, 0, primitive == 1 ? 19 : primitive == 2 ? 20 : 22);
		return;
	}
	case OP_DCL_OUTPUTTOPOLOGY:
	{
		const u32 topology = token >> 11 & 0x7F;  // 1 point list, 3 line strip, 5 triangle strip
		Emit(modes, SpvExecutionMode, 0, topology == 1 ? 27 : topology == 3 ? 28 : 29);
		return;
	}
	case OP_DCL_MAXOUT:
		Emit(modes, SpvExecutionMode, 0, 26, code[at]);  // OutputVertices
		Emit(modes, SpvExecutionMode, 0, 0, 1);          // Invocations
		return;
	case OP_DCL_STREAM:
		ReadOperand(at, &o);
		if (o.index[0] >= STREAMS_MAX)
			Fail("a second output stream", o.index[0]);
		return;
	default:
		Fail("a declaration that isn't handled", op);
		return;
	}
}

// The registers that come from and go to the other stages, as the signatures give them. A register is one variable at
// the location of its number, of four components; it is carried as integers when any part of it is one.
void Converter::DeclareInterface()
{
	for (u32 pass = 0; pass < 2; pass++)
	{
		const bool input = pass == 0;
		List<SignatureElement> &elements = input ? inputElements : outputElements;
		u32 used = 0, integers = 0, positions = 0, types[REGISTERS_MAX] = {};
		for (u32 i = 0; i < elements.count; i++)
		{
			const SignatureElement &e = elements.data[i];
			if (e.reg >= REGISTERS_MAX)
			{
				if (e.reg != 0xFFFFFFFF)  // depth has no register
					Fail("a register number", e.reg);
				continue;
			}
			if (e.systemValue == SV_POSITION)
				positions |= 1u << e.reg;
			else if (e.systemValue == SV_NONE || !input)
				used |= 1u << e.reg;
			else if (e.systemValue != SV_VERTEX_ID && e.systemValue != SV_IS_FRONT_FACE)
				Fail("a system value that isn't handled", e.systemValue);
			if (e.type != SIGNATURE_FLOAT && (e.systemValue == SV_NONE || !input))
			{
				integers |= 1u << e.reg;
				types[e.reg] = e.type;
			}
		}
		u32 *variables = input ? inputVariables : outputVariables;
		u32 *copies = input ? inputCopies : outputCopies;
		for (u32 reg = 0; reg < REGISTERS_MAX; reg++)
		{
			const bool position = positions >> reg & 1;
			bool present = position || (used >> reg & 1);
			for (u32 i = 0; i < elements.count; i++)
				present |= elements.data[i].reg == reg;
			if (!present)
				continue;
			if (!(input && stage == GFXVK_GS))
				copies[reg] = Local(uint4);
			if (!position && !(used >> reg & 1))
				continue;  // only system values: the prologue makes it
			ValueType type = integers >> reg & 1 ? TYPE_UINT : TYPE_FLOAT;
			// a vertex attribute or a render target has the sign its format has
			if (((input && stage == GFXVK_VS) || (!input && stage == GFXVK_PS)) && types[reg] == SIGNATURE_INT)
				type = TYPE_INT;
			u32 variableType = TypeOf(type, 4);
			if (input && stage == GFXVK_GS)
				variableType = Type(SpvTypeArray, variableType, U(geometryVertices));
			variables[reg] = Global(input ? StorageInput : StorageOutput, variableType);
			if (position)
			{
				Emit(decorations, SpvDecorate, variables[reg], DecorationBuiltIn,
					input && stage == GFXVK_PS ? BuiltInFragCoord : BuiltInPosition);
				if (!input)
					Emit(decorations, SpvDecorate, variables[reg], DecorationInvariant);
				continue;
			}
			Emit(decorations, SpvDecorate, variables[reg], DecorationLocation, reg);
			if (input && stage == GFXVK_PS)
			{
				switch (interpolation[reg])
				{
				case 0:  // not declared: the shader doesn't read it
				case 2:
					if (type != TYPE_FLOAT)
						Emit(decorations, SpvDecorate, variables[reg], DecorationFlat);
					break;
				case 1:
					Emit(decorations, SpvDecorate, variables[reg], DecorationFlat);
					break;
				case 3:
					Emit(decorations, SpvDecorate, variables[reg], DecorationCentroid);
					break;
				case 4:
					Emit(decorations, SpvDecorate, variables[reg], DecorationNoPerspective);
					break;
				default:
					Fail("a kind of interpolation", interpolation[reg]);
					break;
				}
			}
		}
		if (input)
			result->inputs = used, result->integerInputs = integers;
		else
			result->outputs = used, result->integerOutputs = integers;
	}
}

// Image atomics need the format in the image's type, so which images have them is found before they are declared.
void Converter::FindAtomics()
{
	for (u32 at = 2; at < codeWords;)
	{
		const DxOp op = (DxOp)(code[at] & 0x7FF);
		u32 length = op == OP_CUSTOMDATA ? (at + 1 < codeWords ? code[at + 1] : 0) : code[at] >> 24 & 0x7F;
		if (!length)
		{
			Fail("an instruction of no length", at);
			return;
		}
		if (op >= OP_ATOMIC_AND && op <= OP_IMM_ATOMIC_UMIN)
		{
			u32 word = at + 1;
			for (u32 extended = code[at] >> 31; extended && word < codeWords; word++)
				extended = code[word] >> 31;
			Operand o;
			word = ReadOperand(word, &o);
			if (op >= OP_IMM_ATOMIC_ALLOC)
				ReadOperand(word, &o);
			if (o.file == FILE_UAV && o.index[0] < GFXVK_UNORDERED_SLOTS)
				uavs[o.index[0]].atomics = true;
		}
		at += length;
	}
}

// ---- entering and leaving --------------------------------------------------------------------------------------------

void Converter::Prologue()
{
	const u32 zero = Splat(TYPE_UINT, 0, 4);
	for (u32 reg = 0; reg < REGISTERS_MAX; reg++)
	{
		if (outputCopies[reg])
			Store(outputCopies[reg], zero);
		if (!inputCopies[reg])
			continue;
		u32 value = zero;
		if (inputVariables[reg])
		{
			ValueType type = result->integerInputs >> reg & 1 ? TYPE_UINT : TYPE_FLOAT;
			for (u32 i = 0; i < inputElements.count; i++)
				if (inputElements.data[i].reg == reg && inputElements.data[i].type == SIGNATURE_INT && stage == GFXVK_VS)
					type = TYPE_INT;
			value = Load(TypeOf(type, 4), inputVariables[reg]);
			for (u32 i = 0; i < inputElements.count; i++)
			{
				if (inputElements.data[i].reg == reg && inputElements.data[i].systemValue == SV_POSITION && stage == GFXVK_PS)
				{
					// Vulkan gives 1/w where Direct3D gives w
					const u32 w = Value(SpvFDiv, float1, F(1.0f, 1), Component(value, TYPE_FLOAT, 4, 3));
					value = Value(SpvCompositeConstruct, float4, Component(value, TYPE_FLOAT, 4, 0),
						Component(value, TYPE_FLOAT, 4, 1), Component(value, TYPE_FLOAT, 4, 2), w);
				}
			}
			value = Convert(value, type, TYPE_UINT, 4);
		}
		Store(inputCopies[reg], value);
		for (u32 i = 0; i < inputElements.count; i++)
		{
			const SignatureElement &e = inputElements.data[i];
			if (e.reg != reg || (e.systemValue != SV_VERTEX_ID && e.systemValue != SV_IS_FRONT_FACE))
				continue;
			u32 system;
			if (e.systemValue == SV_VERTEX_ID)
			{
				// Direct3D's vertex id doesn't count the draw's base vertex, Vulkan's does
				Capability(4427);  // DrawParameters
				const u32 index = Global(StorageInput, uint1), base = Global(StorageInput, uint1);
				Emit(decorations, SpvDecorate, index, DecorationBuiltIn, BuiltInVertexIndex);
				Emit(decorations, SpvDecorate, base, DecorationBuiltIn, BuiltInBaseVertex);
				system = Value(SpvISub, uint1, Load(uint1, index), Load(uint1, base));
			}
			else
			{
				const u32 front = Global(StorageInput, TypeOf(TYPE_BOOL, 1));
				Emit(decorations, SpvDecorate, front, DecorationBuiltIn, BuiltInFrontFacing);
				system = Value(SpvSelect, uint1, Load(TypeOf(TYPE_BOOL, 1), front), U(0xFFFFFFFF), U(0));
			}
			Store(Value(SpvAccessChain, Pointer(StorageFunction, uint1), inputCopies[reg], U((u32)__builtin_ctz(e.mask))),
				system);
		}
	}
	if (depthCopy)
		Store(depthCopy, zero);
}

void Converter::Epilogue()
{
	for (u32 reg = 0; reg < REGISTERS_MAX; reg++)
	{
		if (!outputCopies[reg] || !outputVariables[reg])
			continue;
		ValueType type = result->integerOutputs >> reg & 1 ? TYPE_UINT : TYPE_FLOAT;
		for (u32 i = 0; i < outputElements.count; i++)
			if (outputElements.data[i].reg == reg && outputElements.data[i].type == SIGNATURE_INT && stage == GFXVK_PS)
				type = TYPE_INT;
		Store(outputVariables[reg], Convert(Load(uint4, outputCopies[reg]), TYPE_UINT, type, 4));
	}
	if (depthCopy)
	{
		const u32 depth = Value(SpvCompositeExtract, uint1, Load(uint4, depthCopy), 0);
		Store(depthVariable, Convert(depth, TYPE_UINT, TYPE_FLOAT, 1));
	}
}

// ---- flow ----------------------------------------------------------------------------------------------------------

// Whether a register is not 0 (or is), as a bool.
u32 Converter::Condition(u32 at, bool nonzero)
{
	Operand o;
	ReadOperand(at, &o);
	return Value(nonzero ? SpvINotEqual : SpvIEqual, TypeOf(TYPE_BOOL, 1), ReadScalar(o, 0, TYPE_UINT), U(0));
}

Flow *Converter::Innermost(bool loopOnly)
{
	for (u32 i = flow.count; i-- > 0;)
		if (flow.data[i].kind == OP_LOOP || (!loopOnly && flow.data[i].kind == OP_SWITCH))
			return &flow.data[i];
	Fail("a break with nothing to leave", 0);
	return nullptr;
}

// Finds the cases of the switch whose body starts at a word: SPIR-V lists them before the first.
void Converter::ScanCases(u32 at, Flow *entry)
{
	u32 depth = 0;
	bool together = false;  // the last instruction was a case: this one shares its block
	entry->caseLabel = cases.count;
	while (at < codeWords)
	{
		const DxOp op = (DxOp)(code[at] & 0x7FF);
		const u32 length = op == OP_CUSTOMDATA ? code[at + 1] : code[at] >> 24 & 0x7F;
		if (!length)
			break;
		if (op == OP_SWITCH)
			depth++;
		if (op == OP_ENDSWITCH && !depth--)
			break;
		const bool label = !depth && (op == OP_CASE || op == OP_DEFAULT);
		if (label)
		{
			const u32 id = together ? (entry->caseCount && cases.count > entry->caseLabel + 1 && !entry->elseSeen
				? cases.data[cases.count - 1] : entry->defaultLabel) : NewId();
			entry->elseSeen = op == OP_DEFAULT;
			if (op == OP_CASE)
			{
				Operand value;
				ReadOperand(at + 1, &value);
				if (value.file != FILE_IMM32)
					Fail("a case that isn't a constant", at);
				cases.Add(value.imm[0]);
				cases.Add(id);
				entry->caseCount++;
			}
			else
			{
				entry->defaultLabel = id;
			}
		}
		together = label;
		at += length;
	}
	entry->elseSeen = false;
}

void Converter::FlowInstruction(DxOp op, u32 token, u32 at)
{
	const bool nonzero = token >> 18 & 1;
	Flow *top = flow.count ? &flow.data[flow.count - 1] : nullptr;
	switch (op)
	{
	case OP_IF:
	{
		const u32 condition = Condition(at, nonzero);
		const u32 then = NewId();
		Flow entry = {OP_IF, NewId(), NewId()};
		Emit(Code(), SpvSelectionMerge, entry.merge, 0);
		Emit(body, SpvBranchConditional, condition, then, entry.next);
		Label(then);
		flow.Add(entry);
		return;
	}
	case OP_ELSE:
		if (!top || top->kind != OP_IF || top->elseSeen)
			break;
		Branch(top->merge);
		Label(top->next);
		top->elseSeen = true;
		return;
	case OP_ENDIF:
		if (!top || top->kind != OP_IF)
			break;
		Branch(top->merge);
		if (!top->elseSeen)
		{
			Label(top->next);
			Branch(top->merge);
		}
		Label(top->merge);
		flow.count--;
		return;
	case OP_LOOP:
	{
		const u32 header = NewId(), start = NewId();
		Flow entry = {OP_LOOP, NewId(), NewId()};
		entry.caseLabel = header;
		Code();
		Branch(header);
		Label(header);
		Emit(body, SpvLoopMerge, entry.merge, entry.next, 0);
		Branch(start);
		Label(start);
		flow.Add(entry);
		return;
	}
	case OP_ENDLOOP:
		if (!top || top->kind != OP_LOOP)
			break;
		Branch(top->next);
		Label(top->next);
		Branch(top->caseLabel);
		Label(top->merge);
		flow.count--;
		return;
	case OP_BREAK:
	case OP_CONTINUE:
	{
		const Flow *target = Innermost(op == OP_CONTINUE);
		Code();
		if (target)
			Branch(op == OP_BREAK ? target->merge : target->next);
		return;
	}
	case OP_BREAKC:
	case OP_CONTINUEC:
	case OP_RETC:
	{
		const u32 condition = Condition(at, nonzero);
		const u32 leave = NewId(), stay = NewId();
		Emit(Code(), SpvSelectionMerge, stay, 0);
		Emit(body, SpvBranchConditional, condition, leave, stay);
		Label(leave);
		if (op == OP_RETC)
		{
			if (stage != GFXVK_GS)
				Epilogue();
			Emit(Code(), SpvReturn);
			blockOpen = false;
		}
		else if (const Flow *target = Innermost(op == OP_CONTINUEC))
		{
			Branch(op == OP_BREAKC ? target->merge : target->next);
		}
		Label(stay);
		return;
	}
	case OP_SWITCH:
	{
		Operand o;
		ReadOperand(at, &o);
		const u32 selector = ReadScalar(o, 0, TYPE_UINT);
		Flow entry = {OP_SWITCH, NewId(), 0};
		ScanCases(at - 1 + (token >> 24 & 0x7F), &entry);
		if (cases.failed)
			return;
		Emit(Code(), SpvSelectionMerge, entry.merge, 0);
		body.Add((3 + entry.caseCount * 2) << 16 | SpvSwitch);
		body.Add(selector);
		body.Add(entry.defaultLabel ? entry.defaultLabel : entry.merge);
		for (u32 i = 0; i < entry.caseCount * 2; i++)
			body.Add(cases.data[entry.caseLabel + i]);
		blockOpen = false;
		flow.Add(entry);
		return;
	}
	case OP_CASE:
	case OP_DEFAULT:
	{
		if (!top || top->kind != OP_SWITCH || (op == OP_CASE && top->caseIndex >= top->caseCount))
			break;
		const u32 label = op == OP_DEFAULT ? top->defaultLabel : cases.data[top->caseLabel + top->caseIndex++ * 2 + 1];
		if (label == top->next)
			return;  // shares the block of the case before it
		if (blockOpen)
			Branch(label);  // falls through
		Label(label);
		top->next = label;
		return;
	}
	case OP_ENDSWITCH:
		if (!top || top->kind != OP_SWITCH)
			break;
		Branch(top->merge);
		Label(top->merge);
		cases.count = top->caseLabel;
		flow.count--;
		return;
	default:
		break;
	}
	Fail("flow that doesn't nest", op);
}

// ---- instructions ----------------------------------------------------------------------------------------------------

void Converter::Compare(u32 spirvOp, ValueType type, const Operand *o)
{
	const u32 n = CountBits(o[0].mask);
	const u32 a = Read(o[1], o[0].mask, type), b = Read(o[2], o[0].mask, type);
	const u32 test = Value(spirvOp, TypeOf(TYPE_BOOL, n), a, b);
	Write(o[0], Value(SpvSelect, TypeOf(TYPE_UINT, n), test, Splat(TYPE_UINT, 0xFFFFFFFF, n), Splat(TYPE_UINT, 0, n)),
		TYPE_UINT, n);
}

u32 Converter::Coordinates(const Operand &o, DxDimension dimension, ValueType type)
{
	return Read(o, (u8)((1u << s_coordinates[dimension]) - 1), type);
}

void Converter::Sample(DxOp op, const Operand *o, const int *offset)
{
	const Operand &texture = o[2], &sampler = o[3];
	if (texture.file != FILE_RESOURCE || texture.index[0] >= SLOTS_RESOURCE || !resources[texture.index[0]].variable ||
		!resources[texture.index[0]].typed || sampler.index[0] >= GFXVK_SAMPLER_SLOTS || !samplers[sampler.index[0]])
	{
		Fail("a sample without a texture and sampler", op);
		return;
	}
	const Resource &resource = resources[texture.index[0]];
	const u32 image = Load(resource.image, resource.variable);
	const u32 both = Value(SpvSampledImage, Type(SpvTypeSampledImage, resource.image), image,
		Load(Type(SpvTypeSampler), samplers[sampler.index[0]]));
	const u32 result4 = TypeOf(resource.type, 4);
	if (op == OP_LOD)
	{
		// how far a sample is from the most detailed level, not counting the array slice
		Capability(50);  // ImageQuery
		const u32 where = Read(o[1], (u8)((1u << (resource.dimension == DIM_CUBE || resource.dimension == DIM_CUBEARRAY ||
			resource.dimension == DIM_3D ? 3 : resource.dimension == DIM_1D || resource.dimension == DIM_1DARRAY ? 1 : 2)) - 1),
			TYPE_FLOAT);
		const u32 levels = Value(SpvImageQueryLod, TypeOf(TYPE_FLOAT, 2), both, where);
		const u32 zero = F(0.0f, 1);
		WriteResult(o[0], texture, Value(SpvCompositeConstruct, float4, Component(levels, TYPE_FLOAT, 2, 0),
			Component(levels, TYPE_FLOAT, 2, 1), zero, zero), TYPE_FLOAT);
		return;
	}
	const u32 where = Coordinates(o[1], resource.dimension, TYPE_FLOAT);
	u32 operands[8], count = 0, mask = 0;
	if (op == OP_SAMPLE_L)
	{
		mask |= ImageOperandLod;
		operands[count++] = ReadScalar(o[4], 0, TYPE_FLOAT);
	}
	else if (op == OP_SAMPLE_C_LZ)
	{
		mask |= ImageOperandLod;
		operands[count++] = F(0.0f, 1);
	}
	else if (op == OP_SAMPLE_B)
	{
		mask |= ImageOperandBias;
		operands[count++] = ReadScalar(o[4], 0, TYPE_FLOAT);
	}
	else if (op == OP_SAMPLE_D)
	{
		const u8 axes = (u8)((1u << (resource.dimension == DIM_3D || resource.dimension == DIM_CUBE ||
			resource.dimension == DIM_CUBEARRAY ? 3 : resource.dimension == DIM_1D || resource.dimension == DIM_1DARRAY ? 1 : 2)) - 1);
		mask |= ImageOperandGrad;
		operands[count++] = Read(o[4], axes, TYPE_FLOAT);
		operands[count++] = Read(o[5], axes, TYPE_FLOAT);
	}
	const u32 offsetCount = s_offsets[resource.dimension];
	if (offsetCount && (offset[0] || offset[1] || offset[2]))
	{
		u32 list[4] = {TypeOf(TYPE_INT, offsetCount)};
		for (u32 i = 0; i < offsetCount; i++)
			list[i + 1] = ConstantBits(TYPE_INT, (u32)offset[i]);
		mask |= ImageOperandConstOffset;
		operands[count++] = offsetCount == 1 ? list[1] : Intern(SpvConstantComposite, list, offsetCount + 1, 1);
	}
	u32 words[12], length = 0, spirvOp;
	const bool compare = op == OP_SAMPLE_C || op == OP_SAMPLE_C_LZ;
	const u32 id = NewId();
	u32 reference = 0;
	if (compare)
		reference = ReadScalar(o[4], 0, TYPE_FLOAT);
	words[length++] = compare ? float1 : result4;
	words[length++] = id;
	words[length++] = both;
	words[length++] = where;
	if (compare)
		words[length++] = reference;
	if (op == OP_GATHER4)
	{
		spirvOp = SpvImageGather;
		words[length++] = U(sampler.swizzle[0]);
	}
	else if (compare)
	{
		spirvOp = op == OP_SAMPLE_C ? SpvImageSampleDrefImplicitLod : SpvImageSampleDrefExplicitLod;
	}
	else
	{
		spirvOp = op == OP_SAMPLE || op == OP_SAMPLE_B ? SpvImageSampleImplicitLod : SpvImageSampleExplicitLod;
	}
	if (mask)
	{
		words[length++] = mask;
		for (u32 i = 0; i < count; i++)
			words[length++] = operands[i];
	}
	Put(Code(), spirvOp, words, length);
	if (compare)
		Write(o[0], id, TYPE_FLOAT, 1);
	else
		WriteResult(o[0], texture, id, resource.type);
}

// ld and ld_uav_typed: texels by their integer position.
void Converter::Fetch(const Operand *o, const int *offset)
{
	const bool uav = o[2].file == FILE_UAV;
	const Resource &resource = uav ? uavs[o[2].index[0] % GFXVK_UNORDERED_SLOTS] : resources[o[2].index[0] % SLOTS_RESOURCE];
	if ((!uav && o[2].file != FILE_RESOURCE) || !resource.variable || !resource.typed)
	{
		Fail("a load from something undeclared", o[2].index[0]);
		return;
	}
	const u32 where = Coordinates(o[1], resource.dimension, TYPE_INT);
	const u32 image = Load(resource.image, resource.variable);
	const u32 type = TypeOf(resource.type, 4);
	u32 texel;
	const u32 offsetCount = s_offsets[resource.dimension];
	if (uav)
	{
		if (!resource.atomics)
			Capability(55);  // StorageImageReadWithoutFormat
		texel = Value(SpvImageRead, type, image, where);
	}
	else if (resource.dimension == DIM_BUFFER)
	{
		texel = Value(SpvImageFetch, type, image, where);
	}
	else if (offsetCount && (offset[0] || offset[1] || offset[2]))
	{
		u32 list[4] = {TypeOf(TYPE_INT, offsetCount)};
		for (u32 i = 0; i < offsetCount; i++)
			list[i + 1] = ConstantBits(TYPE_INT, (u32)offset[i]);
		const u32 constant = offsetCount == 1 ? list[1] : Intern(SpvConstantComposite, list, offsetCount + 1, 1);
		const u32 level = ReadScalar(o[1], 3, TYPE_INT);
		texel = Value(SpvImageFetch, type, image, where, ImageOperandLod | ImageOperandConstOffset, level, constant);
	}
	else
	{
		const u32 level = ReadScalar(o[1], 3, TYPE_INT);
		texel = Value(SpvImageFetch, type, image, where, ImageOperandLod, level);
	}
	WriteResult(o[0], o[2], texel, resource.type);
}

// resinfo and bufinfo: how big a texture or buffer is.
void Converter::Info(DxOp op, u32 token, const Operand *o)
{
	const Operand &what = o[op == OP_RESINFO ? 2 : 1];
	const bool uav = what.file == FILE_UAV;
	const Resource &resource = uav ? uavs[what.index[0] % GFXVK_UNORDERED_SLOTS] : resources[what.index[0] % SLOTS_RESOURCE];
	if ((!uav && what.file != FILE_RESOURCE) || !resource.variable)
	{
		Fail("the size of something undeclared", what.index[0]);
		return;
	}
	const u32 zero = U(0);
	if (op == OP_BUFINFO)
	{
		u32 count;
		if (resource.typed)
		{
			Capability(50);
			count = Value(SpvImageQuerySize, uint1, Load(resource.image, resource.variable));
		}
		else
		{
			const u32 words = Value(68, uint1, resource.variable, 0);  // OpArrayLength
			count = resource.stride ? Value(SpvUDiv, uint1, words, U(resource.stride / 4)) : Value(SpvShiftLeftLogical, uint1, words, U(2));
		}
		WriteResult(o[0], what, Value(SpvCompositeConstruct, uint4, count, resource.stride ? U(resource.stride) : zero, zero,
			zero), TYPE_UINT);
		return;
	}
	if (!resource.typed || resource.dimension == DIM_BUFFER)
	{
		Fail("resinfo of a buffer", what.index[0]);
		return;
	}
	Capability(50);
	const u32 image = Load(resource.image, resource.variable);
	const u32 n = resource.dimension == DIM_CUBE ? 2 : resource.dimension == DIM_CUBEARRAY ? 3 : s_coordinates[resource.dimension];
	const u32 size = uav ? Value(SpvImageQuerySize, TypeOf(TYPE_UINT, n), image)
		: Value(SpvImageQuerySizeLod, TypeOf(TYPE_UINT, n), image, ReadScalar(o[1], 0, TYPE_UINT));
	const u32 levels = uav ? U(1) : Value(SpvImageQueryLevels, uint1, image);
	const u32 returns = token >> 11 & 3;  // float, 1/size, integer
	const u32 lengths = resource.dimension == DIM_3D ? 3 : resource.dimension == DIM_1D || resource.dimension == DIM_1DARRAY ? 1 : 2;
	u32 parts[4];
	for (u32 i = 0; i < 4; i++)
	{
		parts[i] = i == 3 ? levels : i < n ? Component(size, TYPE_UINT, n, i) : zero;
		if (returns == 2)
			continue;
		parts[i] = Value(SpvConvertUToF, float1, parts[i]);
		if (returns == 1 && i < lengths)
			parts[i] = Value(SpvFDiv, float1, F(1.0f, 1), parts[i]);
	}
	const ValueType type = returns == 2 ? TYPE_UINT : TYPE_FLOAT;
	WriteResult(o[0], what, Value(SpvCompositeConstruct, TypeOf(type, 4), parts[0], parts[1], parts[2], parts[3]), type);
}

// A pointer to one word of a buffer or of group-shared memory.
u32 Converter::WordPointer(const Operand &where, u32 wordIndex)
{
	if (where.file == FILE_TGSM)
	{
		if (where.index[0] < SLOTS_TGSM && tgsm[where.index[0]].variable)
		{
			// Direct3D keeps an access past the end inside the group's memory; no Vulkan feature does
			const Resource &shared = tgsm[where.index[0]];
			return Value(SpvAccessChain, Pointer(StorageWorkgroup, uint1), shared.variable,
				Glsl(GlslUMin, uint1, wordIndex, U(shared.words - 1)));
		}
	}
	else if (where.file == FILE_UAV)
	{
		if (where.index[0] < GFXVK_UNORDERED_SLOTS && uavs[where.index[0]].variable && !uavs[where.index[0]].typed)
			return Value(SpvAccessChain, Pointer(StorageBuffer, uint1), uavs[where.index[0]].variable, U(0), wordIndex);
	}
	else if (where.file == FILE_RESOURCE)
	{
		if (where.index[0] < SLOTS_RESOURCE && resources[where.index[0]].variable && !resources[where.index[0]].typed)
			return Value(SpvAccessChain, Pointer(StorageBuffer, uint1), resources[where.index[0]].variable, U(0), wordIndex);
	}
	Fail("a buffer that isn't declared", (u32)where.file << 16 | (where.index[0] & 0xFFFF));
	return U(0);
}

u32 Converter::StructureWord(const Operand &where, u32 element, u32 offset)
{
	const u32 slots = where.file == FILE_TGSM ? (u32)SLOTS_TGSM : where.file == FILE_UAV ? (u32)GFXVK_UNORDERED_SLOTS : (u32)SLOTS_RESOURCE;
	const u32 stride = where.index[0] < slots ? Stride(where) : 0;
	if (!stride)
		Fail("a structured access to something else", where.index[0]);
	return Value(SpvIAdd, uint1, Value(SpvIMul, uint1, element, U(stride / 4)), ByteToWord(offset));
}

void Converter::ReadWords(const Operand &dest, const Operand &from, u32 firstWord)
{
	const u32 n = CountBits(dest.mask);
	u32 loaded[4] = {}, values[4], count = 0;
	for (u32 i = 0; i < 4; i++)
	{
		if (!(dest.mask >> i & 1))
			continue;
		const u32 word = from.swizzle[i];
		if (!loaded[word])
			loaded[word] = Load(uint1, WordPointer(from, word ? Value(SpvIAdd, uint1, firstWord, U(word)) : firstWord));
		values[count++] = loaded[word];
	}
	const u32 value = n == 1 ? values[0] : n == 2 ? Value(SpvCompositeConstruct, TypeOf(TYPE_UINT, 2), values[0], values[1])
		: n == 3 ? Value(SpvCompositeConstruct, TypeOf(TYPE_UINT, 3), values[0], values[1], values[2])
		: Value(SpvCompositeConstruct, uint4, values[0], values[1], values[2], values[3]);
	Write(dest, value, TYPE_UINT, n);
}

void Converter::WriteWords(const Operand &dest, const Operand &source, u32 firstWord)
{
	const u32 n = CountBits(dest.mask);
	const u32 value = Read(source, dest.mask, TYPE_UINT);
	u32 at = 0;
	for (u32 i = 0; i < 4; i++)
		if (dest.mask >> i & 1)
			Store(WordPointer(dest, i ? Value(SpvIAdd, uint1, firstWord, U(i)) : firstWord), Component(value, TYPE_UINT, n, at++));
}

void Converter::Atomic(DxOp op, const Operand *o, u32 count)
{
	const bool returns = op >= OP_IMM_ATOMIC_ALLOC;
	const Operand &where = o[returns ? 1 : 0];
	if (op == OP_IMM_ATOMIC_ALLOC || op == OP_IMM_ATOMIC_CONSUME)
	{
		if (where.file != FILE_UAV || where.index[0] >= GFXVK_UNORDERED_SLOTS || !uavs[where.index[0]].counter)
		{
			Fail("a counter on a view without one", where.index[0]);
			return;
		}
		const u32 pointer = Value(SpvAccessChain, Pointer(StorageBuffer, uint1), uavs[where.index[0]].counter, U(0), U(0));
		u32 value = Value(op == OP_IMM_ATOMIC_ALLOC ? SpvAtomicIAdd : SpvAtomicISub, uint1, pointer, U(ScopeDevice), U(0), U(1));
		if (op == OP_IMM_ATOMIC_CONSUME)
			value = Value(SpvISub, uint1, value, U(1));  // the value after
		Write(o[0], value, TYPE_UINT, 1);
		return;
	}
	const Operand &address = o[returns ? 2 : 1];
	const Operand *sources = &o[returns ? 3 : 2];
	u32 pointer;
	if (where.file == FILE_UAV && where.index[0] < GFXVK_UNORDERED_SLOTS && uavs[where.index[0]].typed)
	{
		const Resource &resource = uavs[where.index[0]];
		if (resource.type == TYPE_FLOAT)
			Fail("an atomic on floats", where.index[0]);
		pointer = Value(SpvImageTexelPointer, Pointer(StorageImage, TypeOf(resource.type, 1)), resource.variable,
			Coordinates(address, resource.dimension, TYPE_INT), U(0));
		if (resource.type == TYPE_INT)
		{
			Fail("an atomic on signed texels", where.index[0]);
			return;
		}
	}
	else
	{
		const bool structured = (where.file == FILE_TGSM && where.index[0] < SLOTS_TGSM && tgsm[where.index[0]].stride) ||
			(where.file == FILE_UAV && where.index[0] < GFXVK_UNORDERED_SLOTS && uavs[where.index[0]].stride);
		pointer = WordPointer(where, structured
			? StructureWord(where, ReadScalar(address, 0, TYPE_UINT), ReadScalar(address, 1, TYPE_UINT))
			: ByteToWord(ReadScalar(address, 0, TYPE_UINT)));
	}
	const u32 scope = U(where.file == FILE_TGSM ? ScopeWorkgroup : ScopeDevice), relaxed = U(0);
	const u32 first = ReadScalar(sources[0], 0, TYPE_UINT);
	u32 value, spirvOp;
	switch (op)
	{
	case OP_ATOMIC_CMP_STORE:
	case OP_IMM_ATOMIC_CMP_EXCH:
		value = Value(SpvAtomicCompareExchange, uint1, pointer, scope, relaxed, relaxed, ReadScalar(sources[1], 0, TYPE_UINT), first);
		if (returns)
			Write(o[0], value, TYPE_UINT, 1);
		return;
	case OP_ATOMIC_AND:
	case OP_IMM_ATOMIC_AND:
		spirvOp = SpvAtomicAnd;
		break;
	case OP_ATOMIC_OR:
	case OP_IMM_ATOMIC_OR:
		spirvOp = SpvAtomicOr;
		break;
	case OP_ATOMIC_XOR:
	case OP_IMM_ATOMIC_XOR:
		spirvOp = SpvAtomicXor;
		break;
	case OP_ATOMIC_IADD:
	case OP_IMM_ATOMIC_IADD:
		spirvOp = SpvAtomicIAdd;
		break;
	case OP_ATOMIC_IMAX:
	case OP_IMM_ATOMIC_IMAX:
		spirvOp = SpvAtomicSMax;
		break;
	case OP_ATOMIC_IMIN:
	case OP_IMM_ATOMIC_IMIN:
		spirvOp = SpvAtomicSMin;
		break;
	case OP_ATOMIC_UMAX:
	case OP_IMM_ATOMIC_UMAX:
		spirvOp = SpvAtomicUMax;
		break;
	case OP_ATOMIC_UMIN:
	case OP_IMM_ATOMIC_UMIN:
		spirvOp = SpvAtomicUMin;
		break;
	default:
		spirvOp = SpvAtomicExchange;
		break;
	}
	value = Value(spirvOp, uint1, pointer, scope, relaxed, first);
	if (returns)
		Write(o[0], value, TYPE_UINT, 1);
	(void)count;
}

void Converter::Sync(u32 token)
{
	const u32 flags = token >> 11 & 0xF;  // threads, group-shared memory, views within the group, views everywhere
	u32 memory = flags & 2 ? MemoryWorkgroup : 0;
	if (flags & 0xC)
		memory |= MemoryUniform | MemoryImage;
	if (memory)
		memory |= MemoryAcquireRelease;
	const u32 scope = U(flags & 8 ? ScopeDevice : ScopeWorkgroup);
	if (flags & 1)
		Emit(Code(), SpvControlBarrier, U(ScopeWorkgroup), scope, U(memory));
	else
		Emit(Code(), SpvMemoryBarrier, scope, U(memory));
}

void Converter::Instruction(DxOp op, u32 token, u32 at, u32 end)
{
	int offset[3] = {};
	for (u32 extended = token >> 31; extended && at < end; at++)
	{
		if ((code[at] & 0x3F) == 1)
			for (u32 i = 0; i < 3; i++)
				offset[i] = (int)(code[at] << (19 - 4 * i)) >> 28;
		extended = code[at] >> 31;
	}
	switch (op)
	{
	case OP_IF:
	case OP_ELSE:
	case OP_ENDIF:
	case OP_LOOP:
	case OP_ENDLOOP:
	case OP_BREAK:
	case OP_BREAKC:
	case OP_CONTINUE:
	case OP_CONTINUEC:
	case OP_SWITCH:
	case OP_CASE:
	case OP_DEFAULT:
	case OP_ENDSWITCH:
	case OP_RETC:
		FlowInstruction(op, token, at);
		return;
	case OP_RET:
		if (stage != GFXVK_GS)
			Epilogue();
		Emit(Code(), SpvReturn);
		blockOpen = false;
		return;
	case OP_NOP:
		return;
	default:
		break;
	}

	Operand o[8];
	u32 count = 0;
	while (at < end && count < 8 && !error)
		at = ReadOperand(at, &o[count++]);
	if (at != end)
	{
		Fail("an instruction's operands don't fill it", op);
		return;
	}
	const u32 needed = op == OP_DISCARD || op == OP_CUT_STREAM || op == OP_EMIT_STREAM || op == OP_EMITTHENCUT_STREAM ? 1
		: op == OP_SYNC || op == OP_EMIT || op == OP_CUT || op == OP_EMITTHENCUT ? 0
		: op == OP_SWAPC ? 5 : op == OP_UDIV || op == OP_IMUL || op == OP_UMUL || op == OP_SAMPLE || op == OP_LOD ||
		op == OP_GATHER4 || op == OP_MOVC || op == OP_IMAD || op == OP_UMAD || op == OP_MAD || op == OP_UBFE || op == OP_IBFE ||
		op == OP_LD_STRUCTURED || op == OP_STORE_STRUCTURED || (op >= OP_IMM_ATOMIC_IADD && op <= OP_IMM_ATOMIC_UMIN) ? 4
		: op == OP_SAMPLE_L || op == OP_SAMPLE_B || op == OP_SAMPLE_C || op == OP_SAMPLE_C_LZ || op == OP_BFI ? 5
		: op == OP_SAMPLE_D ? 6 : 2;
	if (count < needed)
	{
		Fail("too few operands", op);
		return;
	}

	const u8 mask = o[0].mask;
	const u32 n = CountBits(mask);
	const u32 floats = TypeOf(TYPE_FLOAT, n), uints = TypeOf(TYPE_UINT, n), ints = TypeOf(TYPE_INT, n);
	const bool saturate = token >> 13 & 1;
	const auto Float = [&](u32 value, u32 width) {
		if (saturate)
			value = Glsl(GlslNClamp, TypeOf(TYPE_FLOAT, width), value, F(0.0f, width), F(1.0f, width));
		Write(o[0], value, TYPE_FLOAT, width);
	};
	const auto A = [&](u32 which) { return Read(o[which], mask, TYPE_FLOAT); };
	const auto I = [&](u32 which) { return Read(o[which], mask, TYPE_UINT); };
	const auto S = [&](u32 which) { return Read(o[which], mask, TYPE_INT); };
	const auto Shift = [&](u32 which) { return Value(SpvBitwiseAnd, uints, I(which), Splat(TYPE_UINT, 31, n)); };
	const auto Missing = [&](u32 which) { return which >= count; };
	if ((op == OP_ADD || op == OP_MUL || op == OP_DIV || op == OP_MIN || op == OP_MAX || op == OP_AND || op == OP_OR ||
		op == OP_XOR || op == OP_IADD || op == OP_DP2 || op == OP_DP3 || op == OP_DP4 || op == OP_LD || op == OP_RESINFO ||
		op == OP_LD_RAW || op == OP_STORE_RAW || op == OP_LD_UAV_TYPED || op == OP_STORE_UAV_TYPED || op == OP_ISHL ||
		op == OP_ISHR || op == OP_USHR || op == OP_IMIN || op == OP_IMAX || op == OP_UMIN || op == OP_UMAX || op == OP_LT ||
		op == OP_GE || op == OP_EQ || op == OP_NE || op == OP_ILT || op == OP_IGE || op == OP_IEQ || op == OP_INE ||
		op == OP_ULT || op == OP_UGE || op == OP_SINCOS || (op >= OP_ATOMIC_AND && op <= OP_ATOMIC_UMIN)) && Missing(2))
	{
		Fail("too few operands", op);
		return;
	}

	switch (op)
	{
	// ---- moving
	case OP_MOV:
		// with a modifier or saturation it is a float; without, any bits
		if (saturate || o[1].modifier)
			Float(A(1), n);
		else
			Write(o[0], I(1), TYPE_UINT, n);
		return;
	case OP_MOVC:
	{
		const u32 test = Value(SpvINotEqual, TypeOf(TYPE_BOOL, n), I(1), Splat(TYPE_UINT, 0, n));
		if (saturate || o[2].modifier || o[3].modifier)
		{
			const u32 a = A(2), b = A(3);
			Float(Value(SpvSelect, floats, test, a, b), n);
			return;
		}
		const u32 a = I(2), b = I(3);
		Write(o[0], Value(SpvSelect, uints, test, a, b), TYPE_UINT, n);
		return;
	}
	case OP_SWAPC:
	{
		// each destination by its own mask; both are worked out before either is written
		u32 values[2] = {};
		for (u32 i = 0; i < 2; i++)
		{
			const u8 m = o[i].mask;
			const u32 width = CountBits(m), vector = TypeOf(TYPE_FLOAT, width);
			const u32 test = Value(SpvINotEqual, TypeOf(TYPE_BOOL, width), Read(o[2], m, TYPE_UINT), Splat(TYPE_UINT, 0, width));
			const u32 a = Read(o[3 + (i ^ 1)], m, TYPE_FLOAT), b = Read(o[3 + i], m, TYPE_FLOAT);
			values[i] = Value(SpvSelect, vector, test, a, b);
		}
		for (u32 i = 0; i < 2; i++)
			Write(o[i], values[i], TYPE_FLOAT, CountBits(o[i].mask));
		return;
	}

	// ---- floats
	case OP_ADD:
	{
		const u32 a = A(1), b = A(2);
		Float(Value(SpvFAdd, floats, a, b), n);
		return;
	}
	case OP_MUL:
	{
		const u32 a = A(1), b = A(2);
		Float(Value(SpvFMul, floats, a, b), n);
		return;
	}
	case OP_DIV:
	{
		const u32 a = A(1), b = A(2);
		Float(Value(SpvFDiv, floats, a, b), n);
		return;
	}
	case OP_MAD:
	{
		const u32 a = A(1), b = A(2), c = A(3);
		Float(Glsl(GlslFma, floats, a, b, c), n);
		return;
	}
	case OP_MIN:
	case OP_MAX:
	{
		const u32 a = A(1), b = A(2);
		Float(Glsl(op == OP_MIN ? GlslNMin : GlslNMax, floats, a, b), n);
		return;
	}
	case OP_DP2:
	case OP_DP3:
	case OP_DP4:
	{
		const u8 all = (u8)(op == OP_DP2 ? 3 : op == OP_DP3 ? 7 : 15);
		const u32 a = Read(o[1], all, TYPE_FLOAT), b = Read(o[2], all, TYPE_FLOAT);
		Float(Value(SpvDot, float1, a, b), 1);
		return;
	}
	case OP_RCP:
		Float(Value(SpvFDiv, floats, F(1.0f, n), A(1)), n);
		return;
	case OP_RSQ:
		Float(Glsl(GlslInverseSqrt, floats, A(1)), n);
		return;
	case OP_SQRT:
		Float(Glsl(GlslSqrt, floats, A(1)), n);
		return;
	case OP_EXP:
		Float(Glsl(GlslExp2, floats, A(1)), n);
		return;
	case OP_LOG:
		Float(Glsl(GlslLog2, floats, A(1)), n);
		return;
	case OP_FRC:
		Float(Glsl(GlslFract, floats, A(1)), n);
		return;
	case OP_ROUND_NE:
		Float(Glsl(GlslRoundEven, floats, A(1)), n);
		return;
	case OP_ROUND_NI:
		Float(Glsl(GlslFloor, floats, A(1)), n);
		return;
	case OP_ROUND_PI:
		Float(Glsl(GlslCeil, floats, A(1)), n);
		return;
	case OP_ROUND_Z:
		Float(Glsl(GlslTrunc, floats, A(1)), n);
		return;
	case OP_SINCOS:
	{
		u32 values[2] = {};
		for (u32 i = 0; i < 2; i++)
		{
			if (o[i].file == FILE_NULL)
				continue;
			const u32 width = CountBits(o[i].mask), vector = TypeOf(TYPE_FLOAT, width);
			values[i] = Glsl(i ? GlslCos : GlslSin, vector, Read(o[2], o[i].mask, TYPE_FLOAT));
			if (saturate)
				values[i] = Glsl(GlslNClamp, vector, values[i], F(0.0f, width), F(1.0f, width));
		}
		for (u32 i = 0; i < 2; i++)
			if (values[i])
				Write(o[i], values[i], TYPE_FLOAT, CountBits(o[i].mask));
		return;
	}
	case OP_DERIV_RTX:
	case OP_DERIV_RTX_COARSE:
	case OP_DERIV_RTY:
	case OP_DERIV_RTY_COARSE:
	case OP_DERIV_RTX_FINE:
	case OP_DERIV_RTY_FINE:
		Capability(51);  // DerivativeControl
		Float(Value(op == OP_DERIV_RTX_FINE ? SpvDPdxFine : op == OP_DERIV_RTY_FINE ? SpvDPdyFine
			: op == OP_DERIV_RTX || op == OP_DERIV_RTX_COARSE ? SpvDPdxCoarse : SpvDPdyCoarse, floats, A(1)), n);
		return;

	// ---- comparing
	case OP_LT:
		Compare(SpvFOrdLessThan, TYPE_FLOAT, o);
		return;
	case OP_GE:
		Compare(SpvFOrdGreaterThanEqual, TYPE_FLOAT, o);
		return;
	case OP_EQ:
		Compare(SpvFOrdEqual, TYPE_FLOAT, o);
		return;
	case OP_NE:
		Compare(SpvFUnordNotEqual, TYPE_FLOAT, o);
		return;
	case OP_ILT:
		Compare(SpvSLessThan, TYPE_INT, o);
		return;
	case OP_IGE:
		Compare(SpvSGreaterThanEqual, TYPE_INT, o);
		return;
	case OP_IEQ:
		Compare(SpvIEqual, TYPE_UINT, o);
		return;
	case OP_INE:
		Compare(SpvINotEqual, TYPE_UINT, o);
		return;
	case OP_ULT:
		Compare(SpvULessThan, TYPE_UINT, o);
		return;
	case OP_UGE:
		Compare(SpvUGreaterThanEqual, TYPE_UINT, o);
		return;

	// ---- integers
	case OP_AND:
	case OP_OR:
	case OP_XOR:
	case OP_IADD:
	{
		const u32 a = I(1), b = I(2);
		Write(o[0], Value(op == OP_AND ? SpvBitwiseAnd : op == OP_OR ? SpvBitwiseOr : op == OP_XOR ? SpvBitwiseXor : SpvIAdd,
			uints, a, b), TYPE_UINT, n);
		return;
	}
	case OP_NOT:
		Write(o[0], Value(SpvNot, uints, I(1)), TYPE_UINT, n);
		return;
	case OP_INEG:
		Write(o[0], Value(SpvSNegate, ints, S(1)), TYPE_INT, n);
		return;
	case OP_IMAD:
	case OP_UMAD:
	{
		const u32 a = I(1), b = I(2), c = I(3);
		Write(o[0], Value(SpvIAdd, uints, Value(SpvIMul, uints, a, b), c), TYPE_UINT, n);
		return;
	}
	case OP_IMUL:
	case OP_UMUL:
	{
		// the high half, then the low half
		u32 values[2] = {};
		for (u32 i = 0; i < 2; i++)
		{
			if (o[i].file == FILE_NULL)
				continue;
			const u32 width = CountBits(o[i].mask), vector = TypeOf(TYPE_UINT, width);
			const u32 a = Read(o[2], o[i].mask, TYPE_UINT), b = Read(o[3], o[i].mask, TYPE_UINT);
			if (i == 1)
			{
				values[i] = Value(SpvIMul, vector, a, b);
				continue;
			}
			const u32 pair = Value(op == OP_IMUL ? SpvSMulExtended : SpvUMulExtended, Type(SpvTypeStruct, vector, vector), a, b);
			values[i] = Value(SpvCompositeExtract, vector, pair, 1);
		}
		for (u32 i = 0; i < 2; i++)
			if (values[i])
				Write(o[i], values[i], TYPE_UINT, CountBits(o[i].mask));
		return;
	}
	case OP_UDIV:
	{
		// the quotient, then the remainder; all ones when dividing by 0
		u32 values[2] = {};
		for (u32 i = 0; i < 2; i++)
		{
			if (o[i].file == FILE_NULL)
				continue;
			const u32 width = CountBits(o[i].mask), vector = TypeOf(TYPE_UINT, width);
			const u32 a = Read(o[2], o[i].mask, TYPE_UINT), b = Read(o[3], o[i].mask, TYPE_UINT);
			const u32 zero = Value(SpvIEqual, TypeOf(TYPE_BOOL, width), b, Splat(TYPE_UINT, 0, width));
			const u32 divisor = Value(SpvSelect, vector, zero, Splat(TYPE_UINT, 1, width), b);
			values[i] = Value(SpvSelect, vector, zero, Splat(TYPE_UINT, 0xFFFFFFFF, width),
				Value(i ? SpvUMod : SpvUDiv, vector, a, divisor));
		}
		for (u32 i = 0; i < 2; i++)
			if (values[i])
				Write(o[i], values[i], TYPE_UINT, CountBits(o[i].mask));
		return;
	}
	case OP_IMIN:
	case OP_IMAX:
	{
		const u32 a = S(1), b = S(2);
		Write(o[0], Glsl(op == OP_IMIN ? GlslSMin : GlslSMax, ints, a, b), TYPE_INT, n);
		return;
	}
	case OP_UMIN:
	case OP_UMAX:
	{
		const u32 a = I(1), b = I(2);
		Write(o[0], Glsl(op == OP_UMIN ? GlslUMin : GlslUMax, uints, a, b), TYPE_UINT, n);
		return;
	}
	case OP_ISHL:
	case OP_USHR:
	{
		const u32 a = I(1), b = Shift(2);
		Write(o[0], Value(op == OP_ISHL ? SpvShiftLeftLogical : SpvShiftRightLogical, uints, a, b), TYPE_UINT, n);
		return;
	}
	case OP_ISHR:
	{
		const u32 a = I(1), b = Shift(2);
		Write(o[0], Value(SpvShiftRightArithmetic, uints, a, b), TYPE_UINT, n);
		return;
	}
	case OP_UBFE:
	case OP_IBFE:
	case OP_BFI:
	{
		// SPIR-V takes one width and offset for all components and may not reach past bit 31
		const u32 width = Shift(1), start = Shift(2), value = I(3);
		const u32 base = op == OP_BFI ? I(4) : 0;
		u32 parts[4];
		for (u32 i = 0; i < n; i++)
		{
			const u32 from = Component(start, TYPE_UINT, n, i);
			const u32 bits = Glsl(GlslUMin, uint1, Component(width, TYPE_UINT, n, i), Value(SpvISub, uint1, U(32), from));
			const u32 one = Component(value, TYPE_UINT, n, i);
			if (op == OP_BFI)
				parts[i] = Value(SpvBitFieldInsert, uint1, Component(base, TYPE_UINT, n, i), one, from, bits);
			else if (op == OP_UBFE)
				parts[i] = Value(SpvBitFieldUExtract, uint1, one, from, bits);
			else
				parts[i] = Cast(TYPE_UINT, 1, Value(SpvBitFieldSExtract, TypeOf(TYPE_INT, 1), Cast(TYPE_INT, 1, one), from, bits));
		}
		Write(o[0], n == 1 ? parts[0] : n == 2 ? Value(SpvCompositeConstruct, uints, parts[0], parts[1])
			: n == 3 ? Value(SpvCompositeConstruct, uints, parts[0], parts[1], parts[2])
			: Value(SpvCompositeConstruct, uints, parts[0], parts[1], parts[2], parts[3]), TYPE_UINT, n);
		return;
	}
	case OP_BFREV:
		Write(o[0], Value(SpvBitReverse, uints, I(1)), TYPE_UINT, n);
		return;
	case OP_COUNTBITS:
		Write(o[0], Value(SpvBitCount, uints, I(1)), TYPE_UINT, n);
		return;
	case OP_FIRSTBIT_LO:
		Write(o[0], Glsl(GlslFindILsb, uints, I(1)), TYPE_UINT, n);
		return;

	// ---- converting
	case OP_ITOF:
		Float(Value(SpvConvertSToF, floats, S(1)), n);
		return;
	case OP_UTOF:
		Float(Value(SpvConvertUToF, floats, I(1)), n);
		return;
	case OP_FTOI:
	case OP_FTOU:
	{
		const bool isSigned = op == OP_FTOI;
		const u32 value = A(1), bools = TypeOf(TYPE_BOOL, n);
		const u32 low = F(isSigned ? -2147483648.0f : 0.0f, n), high = F(isSigned ? 2147483520.0f : 4294967040.0f, n);
		const u32 inside = Glsl(GlslNClamp, floats, value, low, high);
		u32 whole = Value(isSigned ? SpvConvertFToS : SpvConvertFToU, isSigned ? ints : uints, inside);
		if (isSigned)
			whole = Cast(TYPE_UINT, n, whole);
		const u32 above = Value(SpvFOrdGreaterThanEqual, bools, value, F(isSigned ? 2147483648.0f : 4294967296.0f, n));
		whole = Value(SpvSelect, uints, above, Splat(TYPE_UINT, isSigned ? 0x7FFFFFFF : 0xFFFFFFFF, n), whole);
		if (isSigned)  // unsigned, NaN is 0 already: it clamps to the low end
			whole = Value(SpvSelect, uints, Value(SpvFOrdEqual, bools, value, value), whole, Splat(TYPE_UINT, 0, n));
		Write(o[0], whole, TYPE_UINT, n);
		return;
	}
	case OP_F16TOF32:
	case OP_F32TOF16:
	{
		const u32 value = op == OP_F16TOF32 ? I(1) : A(1);
		const u32 float2 = TypeOf(TYPE_FLOAT, 2);
		u32 parts[4];
		for (u32 i = 0; i < n; i++)
		{
			const u32 one = Component(value, op == OP_F16TOF32 ? TYPE_UINT : TYPE_FLOAT, n, i);
			parts[i] = op == OP_F16TOF32 ? Component(Glsl(GlslUnpackHalf2x16, float2, one), TYPE_FLOAT, 2, 0)
				: Glsl(GlslPackHalf2x16, uint1, Value(SpvCompositeConstruct, float2, one, F(0.0f, 1)));
		}
		const u32 vector = op == OP_F16TOF32 ? floats : uints;
		const u32 all = n == 1 ? parts[0] : n == 2 ? Value(SpvCompositeConstruct, vector, parts[0], parts[1])
			: n == 3 ? Value(SpvCompositeConstruct, vector, parts[0], parts[1], parts[2])
			: Value(SpvCompositeConstruct, vector, parts[0], parts[1], parts[2], parts[3]);
		if (op == OP_F16TOF32)
			Float(all, n);
		else
			Write(o[0], all, TYPE_UINT, n);
		return;
	}

	// ---- textures and buffers
	case OP_SAMPLE:
	case OP_SAMPLE_C:
	case OP_SAMPLE_C_LZ:
	case OP_SAMPLE_L:
	case OP_SAMPLE_D:
	case OP_SAMPLE_B:
	case OP_GATHER4:
	case OP_LOD:
		Sample(op, o, offset);
		return;
	case OP_LD:
	case OP_LD_UAV_TYPED:
		Fetch(o, offset);
		return;
	case OP_RESINFO:
	case OP_BUFINFO:
		Info(op, token, o);
		return;
	case OP_STORE_UAV_TYPED:
	{
		if (o[0].file != FILE_UAV || o[0].index[0] >= GFXVK_UNORDERED_SLOTS || !uavs[o[0].index[0]].typed ||
			!uavs[o[0].index[0]].variable)
		{
			Fail("a store to something else", o[0].index[0]);
			return;
		}
		const Resource &resource = uavs[o[0].index[0]];
		const u32 where = Coordinates(o[1], resource.dimension, TYPE_INT);
		const u32 texel = Read(o[2], 0xF, resource.type);
		Emit(Code(), SpvImageWrite, Load(resource.image, resource.variable), where, texel);
		return;
	}
	case OP_LD_STRUCTURED:
	{
		const u32 element = ReadScalar(o[1], 0, TYPE_UINT), byte = ReadScalar(o[2], 0, TYPE_UINT);
		ReadWords(o[0], o[3], StructureWord(o[3], element, byte));
		return;
	}
	case OP_STORE_STRUCTURED:
	{
		const u32 element = ReadScalar(o[1], 0, TYPE_UINT), byte = ReadScalar(o[2], 0, TYPE_UINT);
		WriteWords(o[0], o[3], StructureWord(o[0], element, byte));
		return;
	}
	case OP_LD_RAW:
		ReadWords(o[0], o[2], ByteToWord(ReadScalar(o[1], 0, TYPE_UINT)));
		return;
	case OP_STORE_RAW:
		WriteWords(o[0], o[2], ByteToWord(ReadScalar(o[1], 0, TYPE_UINT)));
		return;
	case OP_ATOMIC_AND:
	case OP_ATOMIC_OR:
	case OP_ATOMIC_XOR:
	case OP_ATOMIC_IADD:
	case OP_ATOMIC_IMAX:
	case OP_ATOMIC_IMIN:
	case OP_ATOMIC_UMAX:
	case OP_ATOMIC_UMIN:
	case OP_IMM_ATOMIC_ALLOC:
	case OP_IMM_ATOMIC_CONSUME:
	case OP_IMM_ATOMIC_IADD:
	case OP_IMM_ATOMIC_AND:
	case OP_IMM_ATOMIC_OR:
	case OP_IMM_ATOMIC_XOR:
	case OP_IMM_ATOMIC_EXCH:
	case OP_IMM_ATOMIC_IMAX:
	case OP_IMM_ATOMIC_IMIN:
	case OP_IMM_ATOMIC_UMAX:
	case OP_IMM_ATOMIC_UMIN:
		Atomic(op, o, count);
		return;
	case OP_ATOMIC_CMP_STORE:
	case OP_IMM_ATOMIC_CMP_EXCH:
		if (count < (op == OP_ATOMIC_CMP_STORE ? 4u : 5u))
			break;
		Atomic(op, o, count);
		return;
	case OP_SYNC:
		Sync(token);
		return;

	// ---- the rest
	case OP_DISCARD:
	{
		const u32 test = Value(token >> 18 & 1 ? SpvINotEqual : SpvIEqual, TypeOf(TYPE_BOOL, 1), ReadScalar(o[0], 0, TYPE_UINT), U(0));
		const u32 leave = NewId(), stay = NewId();
		// Direct3D goes on running a discarded pixel for its neighbours' derivatives
		Capability(5379);  // DemoteToHelperInvocation
		Emit(Code(), SpvSelectionMerge, stay, 0);
		Emit(body, SpvBranchConditional, test, leave, stay);
		Label(leave);
		Emit(body, SpvDemoteToHelperInvocation);
		Branch(stay);
		Label(stay);
		return;
	}
	case OP_EMIT:
	case OP_EMIT_STREAM:
	case OP_EMITTHENCUT:
	case OP_EMITTHENCUT_STREAM:
		Epilogue();
		Emit(Code(), SpvEmitVertex);
		if (op == OP_EMITTHENCUT || op == OP_EMITTHENCUT_STREAM)
			Emit(Code(), SpvEndPrimitive);
		return;
	case OP_CUT:
	case OP_CUT_STREAM:
		Emit(Code(), SpvEndPrimitive);
		return;
	default:
		break;
	}
	Fail("an instruction that isn't handled", op);
}

// ---- a whole shader --------------------------------------------------------------------------------------------------

bool Converter::Run(const u8 *container, u32 size, DxbcShader *out)
{
	memset(out, 0, sizeof(*out));
	result = out;
	nextId = 1;
	u32 header[8];
	if (size < sizeof(header))
	{
		Fail("not a shader", size);
	}
	else
	{
		memcpy(header, container, sizeof(header));
		if (memcmp(container, "DXBC", 4) || header[6] > size || header[7] > 64 || 32 + (u64)header[7] * 4 > size)
			Fail("not a shader", header[0]);
	}
	for (u32 i = 0; !error && i < header[7]; i++)
	{
		u32 at, length;
		memcpy(&at, container + 32 + i * 4, 4);
		if ((u64)at + 8 > size)
		{
			Fail("a chunk past the end", at);
			break;
		}
		memcpy(&length, container + at + 4, 4);
		if ((u64)at + 8 + length > size)
		{
			Fail("a chunk past the end", at);
			break;
		}
		const u8 *chunk = container + at + 8;
		if (!memcmp(container + at, "SHEX", 4) || !memcmp(container + at, "SHDR", 4))
		{
			if (length < 8)
			{
				Fail("a program without a header", at);
				break;
			}
			if ((u64)chunk & 3)
			{
				// in a fastfile's memory a shader starts at any byte
				program.count = 0;
				program.Reserve(length / 4);
				if (program.failed)
				{
					Fail("out of memory", length);
					break;
				}
				memcpy(program.data, chunk, length / 4 * 4);
				code = program.data;
			}
			else
				code = (const u32 *)chunk;
			codeWords = code[1];
			if (codeWords > length / 4)
				Fail("a program past the end", codeWords);
		}
		else if (!memcmp(container + at, "ISGN", 4) || !memcmp(container + at, "OSGN", 4) ||
			!memcmp(container + at, "OSG5", 4))
		{
			if (!ReadSignature(chunk, length, container[at + 3] == '5', container[at] == 'I' ? inputElements : outputElements))
				Fail("a signature past the end", at);
		}
	}
	if (!error && !code)
		Fail("no program", 0);
	if (error)
	{
		out->error = error;
		out->errorDetail = errorDetail;
		return false;
	}

	static const GfxVkStage stages[] = {GFXVK_PS, GFXVK_VS, GFXVK_GS, GFXVK_HS, GFXVK_DS, GFXVK_CS};
	const u32 kind = code[0] >> 16;
	stage = kind < 6 ? stages[kind] : GFXVK_STAGES;
	out->stage = stage;
	if (stage != GFXVK_PS && stage != GFXVK_VS && stage != GFXVK_GS && stage != GFXVK_CS)
		Fail("a stage that isn't handled", kind);

	uint1 = TypeOf(TYPE_UINT, 1), uint4 = TypeOf(TYPE_UINT, 4);
	float1 = TypeOf(TYPE_FLOAT, 1), float4 = TypeOf(TYPE_FLOAT, 4);
	glsl = NewId();
	const u32 entry = NewId(), start = NewId();
	const u32 nothing = Type(SpvTypeVoid), function = Type(SpvTypeFunction, nothing);
	Capability(1);  // Shader
	if (stage == GFXVK_GS)
		Capability(2);
	FindAtomics();
	Label(start);

	bool declaring = true;
	for (u32 at = 2; at < codeWords && !error;)
	{
		const u32 token = code[at];
		const DxOp op = (DxOp)(token & 0x7FF);
		if (op == OP_CUSTOMDATA)
		{
			const u32 length = at + 1 < codeWords ? code[at + 1] : 0;
			if (length < 2 || at + length > codeWords)
			{
				Fail("custom data past the end", at);
				break;
			}
			if (token >> 11 == 3)
			{
				// the immediate constant buffer, and one entry of zeros after it
				immediateCount = (length - 2) / 4;
				const u32 array = Type(SpvTypeArray, uint4, U(immediateCount + 1));
				List<u32> rows = {};
				rows.Add(array);
				for (u32 i = 0; i < immediateCount; i++)
				{
					const u32 *row = code + at + 2 + i * 4;
					const u32 list[] = {uint4, U(row[0]), U(row[1]), U(row[2]), U(row[3])};
					rows.Add(Intern(SpvConstantComposite, list, 5, 1));
				}
				rows.Add(Splat(TYPE_UINT, 0, 4));
				const u32 table = Intern(SpvConstantComposite, rows.data, rows.count, 1);
				rows.Free();
				immediateBuffer = Global(StoragePrivate, array, table);
			}
			at += length;
			continue;
		}
		const u32 length = token >> 24 & 0x7F;
		if (!length || at + length > codeWords)
		{
			Fail("an instruction past the end", at);
			break;
		}
		const bool declaration = (op >= OP_DCL_RESOURCE && op <= OP_DCL_GLOBALFLAGS) || (op >= OP_DCL_STREAM && op <= OP_DCL_RESOURCE_STRUCTURED);
		if (declaration)
		{
			Declare(op, token, at + 1, at + length);
		}
		else
		{
			if (declaring)
			{
				DeclareInterface();
				Prologue();
				declaring = false;
			}
			Instruction(op, token, at + 1, at + length);
		}
		at += length;
	}
	if (flow.count)
		Fail("flow that doesn't end", flow.count);
	if (blockOpen && !error)
	{
		if (stage != GFXVK_GS)
			Epilogue();
		Emit(body, SpvReturn);
	}

	static const u32 models[] = {0, 4, 3, 1, 2, 5};  // by GfxVkStage: Vertex, Fragment, Geometry, TessellationControl, ...
	List<u32> words = {};
	words.Add(0x07230203);
	words.Add(0x00010600);
	words.Add(0);
	words.Add(0);
	words.Add(0);
	Emit(capabilities, SpvCapability, 4466);  // SignedZeroInfNanPreserve: infinities and NaN follow Direct3D's rules
	const auto Append = [&](const List<u32> &section) {
		words.Reserve(words.count + section.count);
		if (words.failed)
			return;
		if (section.count)
			memcpy(words.data + words.count, section.data, (u64)section.count * 4);
		words.count += section.count;
	};
	Append(capabilities);
	Emit(words, SpvExtInstImport, glsl, 0x4C534C47, 0x6474732E, 0x3035342E, 0);  // "GLSL.std.450"
	Emit(words, SpvMemoryModel, 0, 1);                                         // Logical, GLSL450
	words.Add((5 + interface.count) << 16 | SpvEntryPoint);
	words.Add(models[stage < GFXVK_STAGES ? stage : 0]);
	words.Add(entry);
	words.Add(0x6E69616D);                                                     // "main"
	words.Add(0);
	Append(interface);
	if (stage == GFXVK_PS)
		Emit(words, SpvExecutionMode, entry, 7);                               // OriginUpperLeft
	for (u32 i = 0; i < modes.count; i += modes.data[i] >> 16)
		modes.data[i + 1] = entry;
	Append(modes);
	Emit(words, SpvExecutionMode, entry, 4461, 32);                            // SignedZeroInfNanPreserve
	Append(decorations);
	Append(globals);
	Emit(words, SpvFunction, nothing, entry, 0, function);
	Emit(words, SpvLabel, start);
	Append(locals);
	if (!words.failed && body.count > 2)
	{
		// the first block's label is written above, before its variables
		words.Reserve(words.count + body.count);
		if (!words.failed)
		{
			memcpy(words.data + words.count, body.data + 2, (u64)(body.count - 2) * 4);
			words.count += body.count - 2;
		}
	}
	Emit(words, SpvFunctionEnd);
	const bool lost = words.failed || capabilities.failed || modes.failed || decorations.failed || globals.failed ||
		locals.failed || body.failed || interface.failed || interned.failed || temps.failed || flow.failed || cases.failed ||
		indexableTemps.failed || indexableCounts.failed || inputElements.failed || outputElements.failed;
	if (lost)
		Fail("out of memory", 0);
	if (error)
	{
		words.Free();
		out->error = error;
		out->errorDetail = errorDetail;
		return false;
	}
	words.data[3] = nextId;
	out->spirv = words.data;
	out->wordCount = words.count;
	return true;
}

}  // namespace

bool Dxbc_Convert(const void *container, u32 size, DxbcShader *out)
{
	Converter *converter = (Converter *)GfxVkPlatform_Alloc(sizeof(Converter));
	if (!converter)
	{
		memset(out, 0, sizeof(*out));
		out->error = "out of memory";
		return false;
	}
	memset((void *)converter, 0, sizeof(Converter));
	const bool converted = converter->Run((const u8 *)container, size, out);
	converter->Free();
	GfxVkPlatform_Free(converter);
	return converted;
}

// The input signature's elements, six words each (name's offset, index, system value, type, register, masks), and the chunk
// they are in; null when there is none or it doesn't fit.
static const u8 *InputSignature(const u8 *container, u32 size, u32 *count, u32 *chunkSize)
{
	u32 chunks;
	if (size < 32 || memcmp(container, "DXBC", 4))
		return nullptr;
	memcpy(&chunks, container + 28, 4);
	for (u32 i = 0; i < chunks && 36 + i * 4 <= size; i++)
	{
		u32 at;
		memcpy(&at, container + 32 + i * 4, 4);
		if (at > size - 16 || memcmp(container + at, "ISGN", 4))
			continue;
		memcpy(chunkSize, container + at + 4, 4);
		memcpy(count, container + at + 8, 4);
		if (*chunkSize < 8 || *chunkSize > size - at - 8 || *count > (*chunkSize - 8) / 24)
			return nullptr;
		return container + at + 8;
	}
	return nullptr;
}

int Dxbc_InputRegister(const void *container, u32 size, const char *name, u32 index)
{
	u32 count, chunkSize;
	const u8 *chunk = InputSignature((const u8 *)container, size, &count, &chunkSize);
	if (!chunk)
		return -1;
	for (u32 i = 0; i < count; i++)
	{
		u32 element[5];
		memcpy(element, chunk + 8 + i * 24, sizeof(element));
		if (element[1] != index)
			continue;
		// names compare without regard to case
		const char *want = name;
		u32 at = element[0];
		while (at < chunkSize && *want && ((chunk[at] ^ *want) & ~0x20) == 0)
			at++, want++;
		if (at < chunkSize && !*want && !chunk[at])
			return (int)element[4];
	}
	return -1;
}

u32 Dxbc_InputCount(const void *container, u32 size)
{
	u32 count, chunkSize, given = 0;
	const u8 *chunk = InputSignature((const u8 *)container, size, &count, &chunkSize);
	for (u32 i = 0; chunk && i < count; i++)
	{
		u32 systemValue;
		memcpy(&systemValue, chunk + 8 + i * 24 + 8, 4);
		given += systemValue == 0;
	}
	return given;
}

void Dxbc_ConstantSizes(const void *data, u32 size, u16 *sizes)
{
	const u8 *container = (const u8 *)data;
	const auto Word = [&](u32 at) { u32 w; memcpy(&w, container + at, 4); return w; };
	memset(sizes, 0, GFXVK_CONSTANT_SLOTS * sizeof(*sizes));
	if (size < 32)
		return;
	const u32 chunks = Word(28);
	for (u32 i = 0; i < chunks && 32 + i * 4 + 4 <= size; i++)
	{
		const u32 at = Word(32 + i * 4);
		if (at > size || size - at < 16 || (memcmp(container + at, "SHEX", 4) && memcmp(container + at, "SHDR", 4)))
			continue;
		u32 end = at + 8 + Word(at + 4);
		if (end > size)
			end = size;
		for (u32 token = at + 16; token + 16 <= end;)
		{
			const u32 op = Word(token), code = op & 0x7FF;
			const u32 length = code == OP_CUSTOMDATA ? Word(token + 4) : op >> 24 & 0x7F;
			if (code == OP_DCL_CONSTANTBUFFER)
			{
				const u32 slot = Word(token + 8), registers = Word(token + 12);
				if (slot < GFXVK_CONSTANT_SLOTS)
					sizes[slot] = (u16)(op >> 11 & 1 || !registers || registers >= 4096 ? GFXVK_CONSTANTS_ALL : registers * 16);
			}
			if (!length || length > (end - token) / 4)
				break;
			token += length * 4;
		}
		return;
	}
}
