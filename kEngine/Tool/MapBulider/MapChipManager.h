#pragma once
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <optional>
#include <utility>
#include "Tool/StateCounter/StateCounter.h"
#include "Data/Game/MapChip/MapChipField.h"
#include "Tool/MapBulider/Reader/MapReader.h"


struct BrokenBlock {
	Vector3 position;       // 格子の中心
	std::string unitName;   // "kDirt" / "kRock" など
};

enum class BlockHitResult {
	None,      // ブロックが無い
	Damaged,   // 削れたけど残っている（壊れないブロックもこれ）
	Broken,    // 壊れた
};

/// 全マップ（レイヤー）の窓口。MapChipField / MapReader は外に出さない
///  - 読み込み：MapData（共有キャッシュ）＋ csv → レイヤー
///  - 生成　　：登録された関数を呼ぶだけ（物は呼ばれた側が持つ）
///  - 読み書き：マス単位の ID（破壊・設置は MapBlockData から）
///  - 問い合わせ：ワールド座標だけで答える（当たり判定用）
class kEngine;
class Object;
class MapChipManager {
public:
	explicit MapChipManager(kEngine* system);
	//~MapChipManager();

	/// ================= 読み込み ================= ///
	int LoadLayer(const std::string& csvPath, const std::string& mapDataPath = "");
	/// 空のレイヤー（エディタ用）
	int CreateLayer(const std::string& mapDataPath, int width, int height);
	void UnloadLayer(int handle);
	void Clear();

	MapLayer* GetLayer(int handle);
	const MapLayer* GetLayer(int handle) const;

	/// ================= 生成の登録（シーン側のルール） ================= ///
	/// 複数：create で作った物を list に追加（vector<T*> / vector<unique_ptr<T>> 両方 OK）
	template<class Owner, class T, class Elem>
	void Register(const std::string& unitName, std::vector<Elem>* list,
		Owner* owner, T* (Owner::* create)(const MapReader::SpawnInfo&)) {
		reader_->Register(unitName, [list, owner, create](const MapReader::SpawnInfo& s) {   // ★reader_->
			list->emplace_back((owner->*create)(s));
			});
	}

	/// 単体：create で作った物を *slot に（既にあれば前のは delete → 最後の 1 個）
	template<class Owner, class T>
	void Register(const std::string& unitName, T** slot,
		Owner* owner, T* (Owner::* create)(const MapReader::SpawnInfo&)) {
		reader_->Register(unitName, [slot, owner, create](const MapReader::SpawnInfo& s) {   // ★reader_->
			delete* slot;
			*slot = (owner->*create)(s);
			});
	}

	/// 登録に無い物（戻り値は無視）
	template<class Owner, class R>
	void SetDefault(Owner* owner, R(Owner::* method)(const MapReader::SpawnInfo&)) {
		userDefault_ = [owner, method](const MapReader::SpawnInfo& s) { (owner->*method)(s); };
	}

	void ClearRegistry() { reader_->ClearRegistry(); userDefault_ = nullptr; }

	/// ================= 生成 ================= ///
	/// 登録に従って全マスの生成関数を呼ぶ（物は呼ばれた側が持つ）
	MapReader::SpawnReport Generate(int handle);
	void GenerateAll();
	/// MapUnit の見た目で Object を作る（new したものを返す。delete は呼んだ側）
	Object* BuildObject(const MapUnit& unit, const Vector3& position) const { return reader_->BuildObject(unit, position); }

	/// ================= マス単位の読み書き（破壊・設置用） ================= ///
	/// position のブロックを壊す（collision レイヤーから探す）
	bool Break(const Vector3& position);
	/// handle のレイヤーの position に unitName を置く
	bool Place(int handle, const Vector3& position, const std::string& unitName);
	void UpdateBlocks();
	void DrawBlocks(const Vector3& center, float drawRadius);
	std::optional<Vector3> GetBlockCenterAt(const Vector3& position) const;

	/// ================= 問い合わせ（ワールド座標） ================= ///
	/// collision レイヤーのどれかが壁なら true
	bool IsWallAt(const Vector3& position) const;
	/// collision レイヤーのどれかの範囲内なら true
	bool IsInsideAt(const Vector3& position) const;
	/// 押し戻し（今はメインの collision レイヤー 1 枚）
	CollisionResult GetMapCollisionCorrection(const AABB& box, const Vector3& velocity, float deltaTime) const;
	/// メインの collision レイヤーのマスの大きさ
	Vector2 GetBlockSize() const;
	/// 前回取り出してから壊れたブロックの中心（演出用）。取り出すと空になる(std::exchange)
	std::vector<BrokenBlock> ConsumeBrokenPositions() { return std::exchange(brokenBlock_, {}); }
	/// position のブロックを attack で叩く（耐久 = 標識 hpName、防御 = 標識 defName。壊れたら Break と同じ扱い）
	BlockHitResult Hit(const Vector3& position, float attack,
		const std::string& hpName = "hp", const std::string& defName = "def");

	/// ================= 当たり判定 ================= ///
	/// position のブロックの AABB（無ければ nullopt）
	std::optional<AABB> GetBlockAABBAt(const Vector3& position) const;
	/// position のマスを中心に、周り radius マス（radius = 1 → 3×3）にあるブロックの AABB（collision レイヤーのみ）
	std::vector<AABB> GetBlockAABBsAround(const Vector3& position, int radius = 1) const;

	/// ================= デバッグ ================= ///
	const std::string& GetLog() const { return reader_->GetLog(); }

private:

	kEngine* system_ = nullptr;

	/// 叩かれたブロックの耐久（叩かれた物だけ）。key = マス番号
	std::unordered_map<long long, StateCounter> blockHP_;

	std::unique_ptr<MapReader> reader_;
	MapReader::SpawnFunc userDefault_;

	/// ★宣言順に注意：data を先に → 解放は layers_ が先（field は data を借りている）
	std::map<std::string, std::unique_ptr<MapData>> dataStore_;
	std::vector<std::unique_ptr<MapLayer>> layers_;   // index = handle（Unload したら nullptr）

	/// 壊れたブロックを記録するところ
	std::vector<BrokenBlock> brokenBlock_;

private:
	int PushLayer(const MapGrid& grid, const MapData* data);
	MapReader::SpawnReport SpawnLayer(MapLayer& layer);
	const MapLayer* GetCollisionLayer() const;
	const MapData* LoadMapData(const std::string& jsonPath);
	static std::string NormalizePath(const std::string& path);
	static long long MakeKey(const MapIndex& m) {
		return (static_cast<long long>(m.x) << 32) | static_cast<unsigned int>(m.y);
	}
};