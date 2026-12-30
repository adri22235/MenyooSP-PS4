#include "GTAmemory.h"

#include "macros.h"
#include "Util/GTAmath.h"
#include "Scripting/GTAentity.h"
#include "Natives/natives2.h"
#include "main.h"
#include "ps4_bridge.h"

#include <orbis/libkernel.h>

#include <cstring>
#include <cctype>
#include <cstdio>
#include <vector>
#include <array>

namespace {

constexpr uint64_t OFF_ENTITY_ADDR          = 0x1EE5180ULL;
constexpr uint64_t OFF_PLAYER_ADDR          = 0xB41DC0ULL;
constexpr uint64_t OFF_ADD_ENTITY_TO_POOL   = 0xB41D30ULL;
constexpr uint64_t OFF_ENTITY_POOL          = 0x3EB2BE0ULL;
constexpr uint64_t OFF_PED_POOL             = 0x32786F0ULL;
constexpr uint64_t OFF_VEHICLE_POOL         = 0x36488B0ULL;
constexpr uint64_t OFF_CAMERA_POOL          = 0x31E9F48ULL;
constexpr uint64_t OFF_GAMEPLAY_CAMERA      = 0x31E33F8ULL;
constexpr uint64_t OFF_BLIP_LIST            = 0x3132030ULL;
constexpr uint64_t OFF_WORLD_PTR_PTR        = 0x3278708ULL;
constexpr uint64_t OFF_GRAVITY_LEVEL        = 0x2F09DA0ULL;
constexpr uint64_t OFF_GRAVITY_VEC_Z        = 0x3DD4928ULL;
constexpr uint64_t OFF_GXT_TEXT_FILE        = 0x35D00D8ULL;
constexpr uint64_t OFF_GXT_LOOKUP_FN        = 0x1149B60ULL;
constexpr uint64_t OFF_GET_MODEL_INFO       = 0x1E29980ULL;
constexpr uint64_t OFF_MODEL_HASH_TABLE     = 0x3E111A8ULL;
constexpr uint64_t OFF_CAM_HANDLE_TO_PTR    = 0x1EF6C50ULL;
constexpr uint64_t OFF_SCR_PROGRAM_TABLE    = 0x3E0C958ULL;

static float g_dummy_boost_charge = 1.0f;

static unsigned int ps4_joaat(const char* stringPtr, unsigned int initialHash)
{
	if (!stringPtr) return initialHash;
	unsigned int hash = initialHash;
	for (const unsigned char* p = reinterpret_cast<const unsigned char*>(stringPtr); *p; ++p)
	{
		unsigned char c = static_cast<unsigned char>(tolower(*p));
		hash += c;
		hash += (hash << 10);
		hash ^= (hash >> 6);
	}
	hash += (hash << 3);
	hash ^= (hash >> 11);
	hash += (hash << 15);
	return hash;
}

static UINT64 ps4_entity_pos_stub(UINT64 addr, float* outPos)
{
	if (addr && outPos)
	{
		outPos[0] = *reinterpret_cast<const float*>(addr + 0x90);
		outPos[1] = *reinterpret_cast<const float*>(addr + 0x94);
		outPos[2] = *reinterpret_cast<const float*>(addr + 0x98);
	}
	return addr;
}

static char* ps4_gxt_stub(UINT64, unsigned int)
{
	return nullptr;
}

static uintptr_t get_entity_skeleton(uintptr_t ent)
{
	if (!ent) return 0;
	typedef uintptr_t (*GetFragFn)(uintptr_t);
	uintptr_t* vtbl = *reinterpret_cast<uintptr_t**>(ent);
	if (!vtbl) return 0;
	uintptr_t frag = reinterpret_cast<GetFragFn>(vtbl[0x80 / 8])(ent);
	if (frag)
	{
		uintptr_t p68 = *reinterpret_cast<const uintptr_t*>(frag + 0x68);
		uintptr_t p78 = *reinterpret_cast<const uintptr_t*>(frag + 0x78);
		if (p68 && p78)
		{
			return *reinterpret_cast<const uintptr_t*>(p68 + 0x178);
		}
		return 0;
	}
	uintptr_t p50 = *reinterpret_cast<const uintptr_t*>(ent + 0x50);
	return p50 ? *reinterpret_cast<const uintptr_t*>(p50 + 0x28) : 0;
}

static bool matches_model_list(uint32_t modelHash, const std::vector<DWORD>& modelHashes)
{
	if (modelHashes.empty()) return true;
	for (DWORD h : modelHashes)
	{
		if (h == modelHash) return true;
	}
	return false;
}

static inline bool is_valid_user_ptr(uintptr_t p)
{
	return p >= 0x10000ULL && p < 0x0000800000000000ULL && (p & 0x7ULL) == 0;
}

static uint32_t entity_model_hash(uintptr_t ent)
{
	if (!is_valid_user_ptr(ent)) return 0;
	uintptr_t modelInfo = *reinterpret_cast<const uintptr_t*>(ent + 0x20);
	return is_valid_user_ptr(modelInfo) ? *reinterpret_cast<const uint32_t*>(modelInfo + 0x18) : 0;
}

static Vector3 entity_pos_vec(uintptr_t ent)
{
	if (!is_valid_user_ptr(ent)) return Vector3();
	return Vector3(
		*reinterpret_cast<const float*>(ent + 0x90),
		*reinterpret_cast<const float*>(ent + 0x94),
		*reinterpret_cast<const float*>(ent + 0x98));
}

} // namespace

namespace MemryScan
{
	DWORD64 PatternScanner::FindPattern(std::vector<unsigned short>) { return 0; }
	DWORD64 PatternScanner::FindPattern(const char*, const char*) { return 0; }
	DWORD64 PatternScanner::FindPattern(const char*, const char*, DWORD64, size_t) { return 0; }
	DWORD64 PatternScanner::FindPattern(const std::string&) { return 0; }
	DWORD64 PatternScanner::FindPattern(MODULEINFO, const std::string&) { return 0; }
}

static MODULEINFO g_gtaModule{};

const UINT16 GTAmemory::poolCount_vehicles = 1024;
const UINT16 GTAmemory::poolCount_peds = 1024;
const UINT16 GTAmemory::poolCount_objects = 1024;

BlipList* GTAmemory::_blipList = nullptr;
BlipList* GTAmemory::GetBlipList()
{
	return GTAmemory::_blipList;
}

UINT64 GTAmemory::modelHashTable = 0, GTAmemory::modelNum2 = 0, GTAmemory::modelNum3 = 0, GTAmemory::modelNum4 = 0;
int GTAmemory::modelNum1 = 0;
unsigned short GTAmemory::modelHashEntries = 0;
std::array<std::vector<unsigned int>, 0x20> GTAmemory::vehicleModels{};

unsigned int(*GTAmemory::_getHashKey)(const char* stringPtr, unsigned int initialHash) = &ps4_joaat;
UINT64(*GTAmemory::_entityAddressFunc)(int handle) = nullptr;
UINT64(*GTAmemory::_playerAddressFunc)(int handle) = nullptr;
UINT64(*GTAmemory::_ptfxAddressFunc)(int handle) = nullptr;
int(*GTAmemory::_addEntityToPoolFunc)(UINT64 address) = nullptr;
UINT64(*GTAmemory::_entityPositionFunc)(UINT64 address, float* position) = &ps4_entity_pos_stub;
UINT64(*GTAmemory::_entityModel1Func)(UINT64 address) = nullptr;
UINT64(*GTAmemory::_entityModel2Func)(UINT64 address) = nullptr;
UINT64* GTAmemory::_entityPoolAddress = nullptr;
UINT64* GTAmemory::_vehiclePoolAddress = nullptr;
UINT64* GTAmemory::_pedPoolAddress = nullptr;
UINT64* GTAmemory::_objectPoolAddress = nullptr;
UINT64* GTAmemory::_cameraPoolAddress = nullptr;
UINT64* GTAmemory::_pickupObjectPoolAddress = nullptr;
unsigned char(*GTAmemory::SetNmBoolAddress)(__int64, __int64, unsigned char) = nullptr;
unsigned char(*GTAmemory::SetNmIntAddress)(__int64, __int64, int) = nullptr;
unsigned char(*GTAmemory::SetNmFloatAddress)(__int64, __int64, float) = nullptr;
unsigned char(*GTAmemory::SetNmVec3Address)(__int64, __int64, float, float, float) = nullptr;
unsigned char(*GTAmemory::SetNmStringAddress)(__int64, __int64, __int64) = nullptr;
UINT64 GTAmemory::CreateNmMessageFunc = 0;
UINT64 GTAmemory::GiveNmMessageFunc = 0;
UINT64(*GTAmemory::CheckpointBaseAddr)() = nullptr;
UINT64(*GTAmemory::CheckpointHandleAddr)(UINT64 baseAddr, int Handle) = nullptr;
UINT64* GTAmemory::checkpointPoolAddress = nullptr;
float* GTAmemory::_readWorldGravityAddress = nullptr;
float* GTAmemory::_writeWorldGravityAddress = nullptr;
UINT64* GTAmemory::_gamePlayCameraAddr = nullptr;
int* GTAmemory::_cursorSpriteAddr = nullptr;
bool* GTAmemory::_isMultiplayer = nullptr;
INT32* GTAmemory::_transitionStatus = nullptr;

UINT64 GTAmemory::_globalTextBlockAddr = 0;
std::vector<GTAmemory::GXT2Entry> GTAmemory::_vecGXT2Entries;
UINT64 GTAmemory::_gxtLabelFromHashAddr1 = 0;
char*(*GTAmemory::_gxtLabelFromHashFuncAddr)(UINT64 address, unsigned int hash) = &ps4_gxt_stub;

void GTAmemory::Init()
{
	if (!g_ps4_game_base) return;

	GetModuleInformation(GetCurrentProcess(), GetModuleHandleA(nullptr), &g_gtaModule, sizeof(MODULEINFO));

	_getHashKey               = &ps4_joaat;
	_entityAddressFunc        = reinterpret_cast<UINT64(*)(int)>(g_ps4_game_base + OFF_ENTITY_ADDR);
	_playerAddressFunc        = reinterpret_cast<UINT64(*)(int)>(g_ps4_game_base + OFF_PLAYER_ADDR);
	_addEntityToPoolFunc      = reinterpret_cast<int(*)(UINT64)>(g_ps4_game_base + OFF_ADD_ENTITY_TO_POOL);
	_entityPositionFunc       = &ps4_entity_pos_stub;
	_entityPoolAddress        = reinterpret_cast<UINT64*>(g_ps4_game_base + OFF_ENTITY_POOL);
	_pedPoolAddress           = reinterpret_cast<UINT64*>(g_ps4_game_base + OFF_PED_POOL);
	_vehiclePoolAddress       = reinterpret_cast<UINT64*>(g_ps4_game_base + OFF_VEHICLE_POOL);
	_cameraPoolAddress        = reinterpret_cast<UINT64*>(g_ps4_game_base + OFF_CAMERA_POOL);
	_gamePlayCameraAddr       = reinterpret_cast<UINT64*>(g_ps4_game_base + OFF_GAMEPLAY_CAMERA);
	_blipList                 = reinterpret_cast<BlipList*>(g_ps4_game_base + OFF_BLIP_LIST);
	_readWorldGravityAddress  = reinterpret_cast<float*>(g_ps4_game_base + OFF_GRAVITY_LEVEL);
	_writeWorldGravityAddress = reinterpret_cast<float*>(g_ps4_game_base + OFF_GRAVITY_LEVEL);
	_gxtLabelFromHashAddr1    = g_ps4_game_base + OFF_GXT_TEXT_FILE;
	_gxtLabelFromHashFuncAddr = reinterpret_cast<char*(*)(UINT64, unsigned int)>(g_ps4_game_base + OFF_GXT_LOOKUP_FN);
	modelHashTable            = g_ps4_game_base + OFF_MODEL_HASH_TABLE;
	modelHashEntries          = *reinterpret_cast<const unsigned short*>(modelHashTable + 0x28);

	ps4_boot_log("7b. GTAmemory calling GenerateVehicleModelList");
	GenerateVehicleModelList();
	ps4_boot_log("7c. GenerateVehicleModelList done");
}

Vector3 GTAmemory::ReadVector3(UINT64 address)
{
	if (!address) return Vector3();
	const float* data = reinterpret_cast<const float*>(address);
	return Vector3(data[0], data[1], data[2]);
}

void GTAmemory::WriteVector3(UINT64 address, const Vector3& value)
{
	if (!address) return;
	float* data = reinterpret_cast<float*>(address);
	data[0] = value.x;
	data[1] = value.y;
	data[2] = value.z;
}

bool GTAmemory::IsModelAPed(unsigned int modelHash)
{
	if (!g_ps4_game_base) return false;
	typedef UINT64 (*GetModelInfoFn)(uint32_t, int*);
	auto fn = reinterpret_cast<GetModelInfoFn>(g_ps4_game_base + OFF_GET_MODEL_INFO);
	int idx = 0xFFFF;
	UINT64 mi = fn(modelHash, &idx);
	if (!mi) return false;
	return (*reinterpret_cast<const uint16_t*>(mi + 0x9D) & 0x1F) == 6;
}

void GTAmemory::GenerateVehicleModelList()
{
	for (auto& v : vehicleModels) v.clear();
	if (!g_ps4_game_base || !modelHashTable) return;

	struct HashNode {
		uint32_t hash;
		uint32_t data;
		HashNode* next;
	};
	HashNode** buckets = *reinterpret_cast<HashNode***>(modelHashTable + 0x20);
	uint16_t count = *reinterpret_cast<const uint16_t*>(modelHashTable + 0x28);
	if (!buckets || count == 0) return;

	typedef UINT64 (*GetModelInfoFn)(uint32_t, int*);
	auto getModelInfo = reinterpret_cast<GetModelInfoFn>(g_ps4_game_base + OFF_GET_MODEL_INFO);

	for (uint16_t i = 0; i < count; ++i)
	{
		for (HashNode* node = buckets[i]; node != nullptr; node = node->next)
		{
			int idx = 0xFFFF;
			UINT64 mi = getModelInfo(node->hash, &idx);
			if (!mi) continue;
			if ((*reinterpret_cast<const uint16_t*>(mi + 0x9D) & 0x1F) == 5)
			{
				uint32_t vehClass = *reinterpret_cast<const uint32_t*>(mi + 0x548) & 0x1F;
				vehicleModels[vehClass].push_back(node->hash);
			}
		}
	}
}

UINT64 GTAmemory::GetEntityAddress(int handle)
{
	return (_entityAddressFunc && handle) ? _entityAddressFunc(handle) : 0;
}

UINT64 GTAmemory::GetPlayerAddress(int handle)
{
	return _playerAddressFunc ? _playerAddressFunc(handle) : 0;
}

UINT64 GTAmemory::GetCheckpointAddress(int)
{
	return 0;
}

UINT64 GTAmemory::GetPtfxAddress(int)
{
	return 0;
}

int GTAmemory::GetEntityBoneCount(int handle)
{
	UINT64 ent = GetEntityAddress(handle);
	uintptr_t skel = get_entity_skeleton(static_cast<uintptr_t>(ent));
	return skel ? *reinterpret_cast<const int*>(skel + 0x20) : 0;
}

UINT64 GTAmemory::GetEntityBoneMatrixAddress(int handle, int boneIndex)
{
	if (boneIndex < 0) return 0;
	UINT64 ent = GetEntityAddress(handle);
	uintptr_t skel = get_entity_skeleton(static_cast<uintptr_t>(ent));
	if (!skel) return 0;
	int cnt = *reinterpret_cast<const int*>(skel + 0x20);
	if (boneIndex >= cnt) return 0;
	uintptr_t mats = *reinterpret_cast<const uintptr_t*>(skel + 0x18);
	return mats ? static_cast<UINT64>(mats + static_cast<uintptr_t>(boneIndex) * 0x40ULL) : 0;
}

int GTAmemory::CursorSprite_get()
{
	return 1;
}

UINT64 GTAmemory::GetGameplayCameraAddress()
{
	if (!_gamePlayCameraAddr) return 0;
	UINT64 addr = *_gamePlayCameraAddr;
	return addr ? *reinterpret_cast<const UINT64*>(addr + 0x2C0) : 0;
}

UINT64 GTAmemory::GetCameraAddress(int handle)
{
	if (!g_ps4_game_base || handle < 0 || !_cameraPoolAddress || !*_cameraPoolAddress) return 0;
	uintptr_t pool = *_cameraPoolAddress;
	int idx = handle >> 8;
	if (idx < 0 || idx >= *reinterpret_cast<const int*>(pool + 0x10)) return 0;
	typedef uintptr_t (*CamLookupFn)(uintptr_t, int);
	return static_cast<UINT64>(reinterpret_cast<CamLookupFn>(g_ps4_game_base + OFF_CAM_HANDLE_TO_PTR)(pool, handle));
}

void GTAmemory::GetVehicleHandles(std::vector<Entity>& result, const Vector3& position, float radius, std::vector<DWORD> modelHashes)
{
	if (!_vehiclePoolAddress || !*_vehiclePoolAddress || !_addEntityToPoolFunc) return;
	uintptr_t vp = *reinterpret_cast<const uintptr_t*>(*_vehiclePoolAddress);
	if (!vp) return;
	uintptr_t poolAddr = *reinterpret_cast<const uintptr_t*>(vp + 0x00);
	uint32_t size = *reinterpret_cast<const uint32_t*>(vp + 0x08);
	uint64_t stride = *reinterpret_cast<const uint64_t*>(vp + 0x18);
	const uint32_t* bitArr = *reinterpret_cast<const uint32_t* const*>(vp + 0x30);
	static int s_vtrace = 0;
	if (s_vtrace < 3) {
		char buf[128];
		snprintf(buf, sizeof(buf), "GM_V vp=%p pool=%p sz=%u stride=%llu", (void*)vp, (void*)poolAddr, size, (unsigned long long)stride);
		ps4_boot_log(buf);
		++s_vtrace;
	}
	if (!poolAddr || !bitArr || !stride || size > 65536U) return;

	bool checkPos = radius >= 0.0f;
	static int s_vent_trace = 0;
	for (uint32_t i = 0; i < size; ++i)
	{
		if (((bitArr[i >> 5] >> (i & 0x1F)) & 1U) == 0) continue;
		uintptr_t slot = poolAddr + static_cast<uintptr_t>(i) * stride;
		uintptr_t ent = (stride == sizeof(uintptr_t)) ? *reinterpret_cast<const uintptr_t*>(slot) : slot;
		if (s_vent_trace < 5) {
			char vbuf[128];
			snprintf(vbuf, sizeof(vbuf), "GM_V_ENT i=%u slot=%p ent=%p", i, (void*)slot, (void*)ent);
			ps4_boot_log(vbuf);
		}
		if (!is_valid_user_ptr(ent)) continue;
		if (!modelHashes.empty() && !matches_model_list(entity_model_hash(ent), modelHashes)) continue;
		if (checkPos && position.DistanceTo(entity_pos_vec(ent)) > radius) continue;
		int h = _addEntityToPoolFunc(ent);
		if (s_vent_trace < 5) {
			char vbuf[64];
			snprintf(vbuf, sizeof(vbuf), "GM_V_ADD i=%u h=%d", i, h);
			ps4_boot_log(vbuf);
			++s_vent_trace;
		}
		if (h) result.push_back(h);
	}
}

void GTAmemory::GetVehicleHandles(std::vector<Entity>& result) { GetVehicleHandles(result, Vector3(), -1.0f, {}); }
void GTAmemory::GetVehicleHandles(std::vector<Entity>& result, std::vector<DWORD> modelHashes) { GetVehicleHandles(result, Vector3(), -1.0f, modelHashes); }
void GTAmemory::GetVehicleHandles(std::vector<Entity>& result, const Vector3& position, float radius) { GetVehicleHandles(result, position, radius, {}); }

void GTAmemory::GetPedHandles(std::vector<Entity>& result, const Vector3& position, float radius, std::vector<DWORD> modelHashes)
{
	if (!_pedPoolAddress || !*_pedPoolAddress || !_addEntityToPoolFunc) return;
	uintptr_t pp = *_pedPoolAddress;
	if (!is_valid_user_ptr(pp)) return;
	uintptr_t start = *reinterpret_cast<const uintptr_t*>(pp + 0x00);
	const uint8_t* byteArr = *reinterpret_cast<const uint8_t* const*>(pp + 0x08);
	int size = *reinterpret_cast<const int*>(pp + 0x10);
	int itemSize = *reinterpret_cast<const int*>(pp + 0x14);
	static int s_ptrace = 0;
	if (s_ptrace < 3) {
		char buf[128];
		snprintf(buf, sizeof(buf), "GM_P pp=%p start=%p sz=%d isz=%d", (void*)pp, (void*)start, size, itemSize);
		ps4_boot_log(buf);
		++s_ptrace;
	}
	if (!start || !byteArr || size <= 0 || size > 65536 || itemSize <= 0) return;

	bool checkPos = radius >= 0.0f;
	for (int i = 0; i < size; ++i)
	{
		if ((byteArr[i] & 0x80) != 0) continue;
		uintptr_t ent = start + static_cast<uintptr_t>(i) * itemSize;
		if (!is_valid_user_ptr(ent)) continue;
		if (!modelHashes.empty() && !matches_model_list(entity_model_hash(ent), modelHashes)) continue;
		if (checkPos && position.DistanceTo(entity_pos_vec(ent)) > radius) continue;
		int h = _addEntityToPoolFunc(ent);
		if (h) result.push_back(h);
	}
}

void GTAmemory::GetPedHandles(std::vector<Entity>& result) { GetPedHandles(result, Vector3(), -1.0f, {}); }
void GTAmemory::GetPedHandles(std::vector<Entity>& result, std::vector<DWORD> modelHashes) { GetPedHandles(result, Vector3(), -1.0f, modelHashes); }
void GTAmemory::GetPedHandles(std::vector<Entity>& result, const Vector3& position, float radius) { GetPedHandles(result, position, radius, {}); }

void GTAmemory::GetPropHandles(std::vector<Entity>& result, const Vector3& position, float radius, std::vector<DWORD> modelHashes)
{
	if (!_entityPoolAddress || !*_entityPoolAddress) return;
	uintptr_t ep = *_entityPoolAddress;
	if (!is_valid_user_ptr(ep)) return;
	uintptr_t start = *reinterpret_cast<const uintptr_t*>(ep + 0x00);
	const uint8_t* byteArr = *reinterpret_cast<const uint8_t* const*>(ep + 0x08);
	int size = *reinterpret_cast<const int*>(ep + 0x10);
	int itemSize = *reinterpret_cast<const int*>(ep + 0x14);
	static int s_otrace = 0;
	if (s_otrace < 3) {
		char buf[128];
		snprintf(buf, sizeof(buf), "GM_O ep=%p start=%p sz=%d isz=%d", (void*)ep, (void*)start, size, itemSize);
		ps4_boot_log(buf);
		++s_otrace;
	}
	if (!start || !byteArr || size <= 0 || size > 65536 || itemSize <= 0) return;

	bool checkPos = radius >= 0.0f;
	for (int i = 0; i < size; ++i)
	{
		uint8_t flag = byteArr[i];
		if ((flag & 0x80) || (flag & 0x7F) == 0) continue;
		uintptr_t ent = *reinterpret_cast<const uintptr_t*>(start + static_cast<uintptr_t>(i) * itemSize + 8);
		if (!is_valid_user_ptr(ent) || *reinterpret_cast<const uint8_t*>(ent + 0x28) != 5) continue;
		if (!modelHashes.empty() && !matches_model_list(entity_model_hash(ent), modelHashes)) continue;
		if (checkPos && position.DistanceTo(entity_pos_vec(ent)) > radius) continue;
		result.push_back((i << 8) | flag);
	}
}

void GTAmemory::GetPropHandles(std::vector<Entity>& result) { GetPropHandles(result, Vector3(), -1.0f, {}); }
void GTAmemory::GetPropHandles(std::vector<Entity>& result, std::vector<DWORD> modelHashes) { GetPropHandles(result, Vector3(), -1.0f, modelHashes); }
void GTAmemory::GetPropHandles(std::vector<Entity>& result, const Vector3& position, float radius) { GetPropHandles(result, position, radius, {}); }

void GTAmemory::GetEntityHandles(std::vector<Entity>& result, const Vector3& position, float radius, std::vector<DWORD> modelHashes)
{
	if (!_entityPoolAddress || !*_entityPoolAddress) return;
	uintptr_t ep = *_entityPoolAddress;
	if (!is_valid_user_ptr(ep)) return;
	uintptr_t start = *reinterpret_cast<const uintptr_t*>(ep + 0x00);
	const uint8_t* byteArr = *reinterpret_cast<const uint8_t* const*>(ep + 0x08);
	int size = *reinterpret_cast<const int*>(ep + 0x10);
	int itemSize = *reinterpret_cast<const int*>(ep + 0x14);
	if (!start || !byteArr || size <= 0 || size > 65536 || itemSize <= 0) return;

	bool checkPos = radius >= 0.0f;
	for (int i = 0; i < size; ++i)
	{
		uint8_t flag = byteArr[i];
		if ((flag & 0x80) || (flag & 0x7F) == 0) continue;
		uintptr_t ent = *reinterpret_cast<const uintptr_t*>(start + static_cast<uintptr_t>(i) * itemSize + 8);
		if (!is_valid_user_ptr(ent)) continue;
		uint8_t etype = *reinterpret_cast<const uint8_t*>(ent + 0x28);
		if (etype != 3 && etype != 4 && etype != 5) continue;
		if (!modelHashes.empty() && !matches_model_list(entity_model_hash(ent), modelHashes)) continue;
		if (checkPos && position.DistanceTo(entity_pos_vec(ent)) > radius) continue;
		result.push_back((i << 8) | flag);
	}
}

void GTAmemory::GetEntityHandles(std::vector<Entity>& result) { GetEntityHandles(result, Vector3(), -1.0f, {}); }
void GTAmemory::GetEntityHandles(std::vector<Entity>& result, std::vector<DWORD> modelHashes) { GetEntityHandles(result, Vector3(), -1.0f, modelHashes); }
void GTAmemory::GetEntityHandles(std::vector<Entity>& result, const Vector3& position, float radius) { GetEntityHandles(result, position, radius, {}); }

void GTAmemory::GetCheckpointHandles(std::vector<int>& result) { (void)result; }
void GTAmemory::GetPickupObjectHandles(std::vector<int>& result) { (void)result; }
void GTAmemory::GetPickupObjectHandles(std::vector<int>& result, const Vector3&, float) { (void)result; }

int GTAmemory::GetNumberOfVehicles()
{
	if (!_vehiclePoolAddress || !*_vehiclePoolAddress) return 0;
	uintptr_t vp = *reinterpret_cast<const uintptr_t*>(*_vehiclePoolAddress);
	return vp ? static_cast<int>(*reinterpret_cast<const uint32_t*>(vp + 0x0C)) : 0;
}

float GTAmemory::WorldGravity_get()
{
	return _readWorldGravityAddress ? *_readWorldGravityAddress : 9.8f;
}

void GTAmemory::WorldGravity_set(float value)
{
	if (_writeWorldGravityAddress) *_writeWorldGravityAddress = value;
	if (g_ps4_game_base)
	{
		*reinterpret_cast<float*>(g_ps4_game_base + OFF_GRAVITY_VEC_Z) = -value;
	}
}

INT32 GTAmemory::TransitionStatus()
{
	return 0;
}

uintptr_t GTAmemory::FindPattern(const char*, const char*)
{
	return 0;
}

void GTAmemory::LoadGlobalGXTEntries() {}
void GTAmemory::EditGXTLabel(DWORD, LPCSTR) {}

// SpSnow safe PS4 wrapper (avoids Win64 pattern scanning; XMAS weather can still be toggled in Weather options)
SpSnow _SpSnow;
SpSnow::SpSnow() : bDisabled(true), loop_spsnow(false), bInitialized(false), bUseAddr13(false), bUseAddr22(false), tracks_available(false),
	traxp(0), traxp_call(0), traxpt(0), traxv(0), traxv_call(0), traxvt(0) {}
void SpSnow::EnableSnow(bool) {}
void SpSnow::EnableTracks(bool, bool, bool, bool) {}
bool SpSnow::IsSnow() { return loop_spsnow; }
void SpSnow::ToggleSnow(bool bEnable) { loop_spsnow = bEnable; }
void SpSnow::Tick() {}

// GeneralGlobalHax PS4 1.57 offsets
void GeneralGlobalHax::DisableAnnoyingRecordingUI(bool) {}

static uintptr_t find_scr_program(uint32_t nameHash)
{
	if (!g_ps4_game_base) return 0;
	uintptr_t tbl = g_ps4_game_base + OFF_SCR_PROGRAM_TABLE;
	uint8_t idx = *reinterpret_cast<const uint8_t*>(tbl + (nameHash & 0x1FU) + 1);
	for (int guard = 0; idx != 0 && guard < 256; ++guard)
	{
		uintptr_t prog = *reinterpret_cast<const uintptr_t*>(tbl + static_cast<size_t>(idx) * 8 + 0xD8);
		if (prog >= 0x10000ULL && *reinterpret_cast<const uint32_t*>(prog + 0x58) == nameHash)
		{
			return prog;
		}
		idx = *reinterpret_cast<const uint8_t*>(tbl + idx + 0x21);
	}
	return 0;
}

static uint8_t* ysc_byte_ptr(uint8_t* const* blocks, uint32_t codeSize, uint32_t off)
{
	if (!blocks || off >= codeSize) return nullptr;
	uint8_t* page = blocks[off >> 14];
	return (reinterpret_cast<uintptr_t>(page) >= 0x10000ULL) ? (page + (off & 0x3FFFU)) : nullptr;
}

struct YscPatchSpec
{
	uint32_t       scriptHash;
	const char*    label;
	const uint8_t* pattern;
	const char*    mask;
	uint32_t       patternLen;
	uint32_t       patchRelOff;
	const uint8_t* patchBytes;
	uint32_t       patchLen;
	uintptr_t      lastBlocks = 0;
	uint32_t       lastSize = 0;
	int32_t        cachedMatchOff = -1;
	bool           loggedMiss = false;
};

static bool write_ysc_bytes(uint8_t* const* blocks, uint32_t codeSize, uint32_t baseOff, const uint8_t* bytes, uint32_t len)
{
	if (!len || baseOff + len > codeSize) return false;
	for (uint32_t k = 0; k < len; ++k)
	{
		uint8_t* dst = ysc_byte_ptr(blocks, codeSize, baseOff + k);
		if (!dst) return false;
		OrbisKernelVirtualQueryInfo vq{};
		if (sceKernelVirtualQuery(dst, 0, &vq, sizeof(vq)) < 0) return false;
		uintptr_t pgStart = reinterpret_cast<uintptr_t>(dst) & ~0xFFFULL;
		uintptr_t pgEnd = (reinterpret_cast<uintptr_t>(dst) + 0x1000ULL) & ~0xFFFULL;
		size_t pgLen = static_cast<size_t>(pgEnd - pgStart);
		bool chgProt = (vq.unk04 & 0x02) == 0;
		if (chgProt && sceKernelMprotect(reinterpret_cast<void*>(pgStart), pgLen, 0x07) < 0) return false;
		*dst = bytes[k];
		if (chgProt) sceKernelMprotect(reinterpret_cast<void*>(pgStart), pgLen, vq.unk04);
	}
	return true;
}

static bool apply_ysc_patch(YscPatchSpec& st)
{
	uintptr_t prog = find_scr_program(st.scriptHash);
	if (!prog) return false;
	uint8_t* const* blocks = *reinterpret_cast<uint8_t* const* const*>(prog + 0x10);
	uint32_t codeSize = *reinterpret_cast<const uint32_t*>(prog + 0x1C);
	if (reinterpret_cast<uintptr_t>(blocks) < 0x10000ULL || codeSize < st.patternLen) return false;

	uintptr_t blocksAddr = reinterpret_cast<uintptr_t>(blocks);
	if (blocksAddr == st.lastBlocks && codeSize == st.lastSize && st.cachedMatchOff >= 0)
	{
		uint32_t patchOff = static_cast<uint32_t>(st.cachedMatchOff) + st.patchRelOff;
		bool alreadyPatched = true;
		for (uint32_t k = 0; k < st.patchLen; ++k)
		{
			const uint8_t* p = ysc_byte_ptr(blocks, codeSize, patchOff + k);
			if (!p || *p != st.patchBytes[k]) { alreadyPatched = false; break; }
		}
		if (alreadyPatched) return true;
	}

	uint32_t limit = codeSize - st.patternLen;
	for (uint32_t i = 0; i <= limit; ++i)
	{
		bool matched = true;
		for (uint32_t j = 0; j < st.patternLen; ++j)
		{
			if (st.mask[j] == '?') continue;
			const uint8_t* p = ysc_byte_ptr(blocks, codeSize, i + j);
			if (!p || *p != st.pattern[j]) { matched = false; break; }
		}
		if (matched)
		{
			bool ok = write_ysc_bytes(blocks, codeSize, i + st.patchRelOff, st.patchBytes, st.patchLen);
			st.lastBlocks = blocksAddr;
			st.lastSize = codeSize;
			st.cachedMatchOff = ok ? static_cast<int32_t>(i) : -1;
			st.loggedMiss = false;
			char logbuf[128];
			std::snprintf(logbuf, sizeof(logbuf), "YSC_PATCH %s %s prog=%p sz=%u off=0x%x",
				st.label, ok ? "OK" : "FAIL", (void*)prog, codeSize, i);
			ps4_boot_log(logbuf);
			return ok;
		}
	}

	st.lastBlocks = blocksAddr;
	st.lastSize = codeSize;
	st.cachedMatchOff = -1;
	if (!st.loggedMiss)
	{
		st.loggedMiss = true;
		char logbuf[128];
		std::snprintf(logbuf, sizeof(logbuf), "YSC_MISS %s prog=%p sz=%u", st.label, (void*)prog, codeSize);
		ps4_boot_log(logbuf);
	}
	return false;
}

void GeneralGlobalHax::EnableBlockedMpVehiclesInSp(bool uSure)
{
	if (!uSure) return;

	// PS4 CUSA00411 1.57 YSC bytecode patches (prevent MP/DLC vehicle despawn in SP & unlock LSC mod shop)
	static const uint8_t kPatDespawn[13] = { 0x2D, 0x01, 0x04, 0x00, 0x00, 0x2C, 0x00, 0x00, 0x00, 0x56, 0x00, 0x00, 0x71 };
	static const uint8_t kFixDespawn[4]  = { 0x71, 0x2E, 0x01, 0x01 }; // PUSH_CONST_0; LEAVE 1, 1

	static const uint8_t kPatLsc1[7]     = { 0x2D, 0x03, 0x16, 0x00, 0x00, 0x38, 0x00 };
	static const uint8_t kPatLsc2[8]     = { 0x2D, 0x03, 0x07, 0x00, 0x00, 0x71, 0x38, 0x02 };
	static const uint8_t kFixLsc[4]      = { 0x72, 0x2E, 0x03, 0x01 }; // PUSH_CONST_1; LEAVE 3, 1

	static YscPatchSpec s_patches[3] = {
		{ 0x39DA738BU /*shop_controller*/, "shop_despawn", kPatDespawn, "xxxxxx???x??x", 13, 5, kFixDespawn, 4 },
		{ 0x1DC6B680U /*carmod_shop*/,     "carmod_1",     kPatLsc1,    "xxxxxxx",        7, 5, kFixLsc,     4 },
		{ 0x1DC6B680U /*carmod_shop*/,     "carmod_2",     kPatLsc2,    "xxxxxxxx",       8, 5, kFixLsc,     4 },
	};

	bool despawnPatched = apply_ysc_patch(s_patches[0]);
	apply_ysc_patch(s_patches[1]);
	apply_ysc_patch(s_patches[2]);

	// Only fall back to terminating shop_controller if its program is loaded and the bytecode pattern missed
	if (!despawnPatched && s_patches[0].loggedMiss)
	{
		TERMINATE_ALL_SCRIPTS_WITH_THIS_NAME("shop_controller");
	}
}

void** GeneralGlobalHax::WorldPtrPtr()
{
	if (!g_ps4_game_base)
	{
		static void* s_null = nullptr;
		return &s_null;
	}
	return reinterpret_cast<void**>(g_ps4_game_base + OFF_WORLD_PTR_PTR);
}

static uintptr_t get_local_ped_ptr()
{
	void* world = *GeneralGlobalHax::WorldPtrPtr();
	if (!world) return 0;
	return *reinterpret_cast<const uintptr_t*>(reinterpret_cast<uintptr_t>(world) + 0x08);
}

float GeneralGlobalHax::GetPlayerHeight()
{
	uintptr_t ped = get_local_ped_ptr();
	return ped ? *reinterpret_cast<const float*>(ped + 0x88) : 1.0f;
}

void GeneralGlobalHax::SetPlayerHeight(float value)
{
	uintptr_t ped = get_local_ped_ptr();
	if (ped) *reinterpret_cast<float*>(ped + 0x88) = value;
}

float GeneralGlobalHax::GetPlayerSwimSpeed()
{
	uintptr_t ped = get_local_ped_ptr();
	uintptr_t pInfo = ped ? *reinterpret_cast<const uintptr_t*>(ped + 0x1038) : 0;
	return pInfo ? *reinterpret_cast<const float*>(pInfo + 0x208) : 1.0f;
}

void GeneralGlobalHax::SetPlayerSwimSpeed(float value)
{
	uintptr_t ped = get_local_ped_ptr();
	uintptr_t pInfo = ped ? *reinterpret_cast<const uintptr_t*>(ped + 0x1038) : 0;
	if (pInfo) *reinterpret_cast<float*>(pInfo + 0x208) = value;
}

float GeneralGlobalHax::GetPlayerMovementSpeed()
{
	uintptr_t ped = get_local_ped_ptr();
	uintptr_t pInfo = ped ? *reinterpret_cast<const uintptr_t*>(ped + 0x1038) : 0;
	return pInfo ? *reinterpret_cast<const float*>(pInfo + 0xD40) : 1.0f;
}

void GeneralGlobalHax::SetPlayerMovementSpeed(float value)
{
	uintptr_t ped = get_local_ped_ptr();
	uintptr_t pInfo = ped ? *reinterpret_cast<const uintptr_t*>(ped + 0x1038) : 0;
	if (pInfo) *reinterpret_cast<float*>(pInfo + 0xD40) = value;
}

int GeneralGlobalHax::GetVehicleBoostState()
{
	uintptr_t ped = get_local_ped_ptr();
	uintptr_t veh = ped ? *reinterpret_cast<const uintptr_t*>(ped + 0x14B0) : 0;
	if (!veh) return 0;
	uintptr_t mi = *reinterpret_cast<const uintptr_t*>(veh + 0x968);
	if (!mi) return 0;
	uint32_t kind = *reinterpret_cast<const uint32_t*>(mi + 0x79C);
	if (kind == 2) return (*reinterpret_cast<const uint8_t*>(mi + 0x14B1) >> 5) & 1;
	return 0;
}

void GeneralGlobalHax::SetVehicleBoostState(int value)
{
	uintptr_t ped = get_local_ped_ptr();
	uintptr_t veh = ped ? *reinterpret_cast<const uintptr_t*>(ped + 0x14B0) : 0;
	if (!veh) return;
	uintptr_t mi = *reinterpret_cast<const uintptr_t*>(veh + 0x968);
	if (!mi) return;
	uint32_t kind = *reinterpret_cast<const uint32_t*>(mi + 0x79C);
	if (kind == 2)
	{
		uint8_t* flags = reinterpret_cast<uint8_t*>(mi + 0x14B1);
		if (value) *flags |= 0x20;
		else *flags &= static_cast<uint8_t>(~0x20);
	}
}

float* GeneralGlobalHax::GetVehicleBoostChargePtr()
{
	uintptr_t ped = get_local_ped_ptr();
	uintptr_t veh = ped ? *reinterpret_cast<const uintptr_t*>(ped + 0x14B0) : 0;
	if (!veh) return &g_dummy_boost_charge;
	return reinterpret_cast<float*>(veh + 0x2C8);
}
