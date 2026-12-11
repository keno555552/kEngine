#pragma once
#include <memory>
#include <string>
#include <vector>
#include "Tool\MapBulider\MapChipManager.h"
#include "GAME\Object\Player\Player.h"
#include "GAME\Object\Bullet\Bullet.h"
#include "GAME\Object\Enemy\Enemy.h"
#include "GAME\Object\BackPoint\BackPoint.h"
#include "GAME\Object\Driller\Driller.h"
#include "GAME\Object\Sign\Sign.h"


/// 関卡が持つ入れ物（StageSpawner に渡す）。nullptr のものは登録しない
struct StageContainers {
	Player** player = nullptr;
	std::vector<Bullet*>* bullets = nullptr;               // 借り（Player に渡す）
	std::vector<Enemy*>* enemies = nullptr;
	std::vector<std::unique_ptr<Sign>>* signs = nullptr;
	BackPoint** backPoint = nullptr;
	Driller* driller = nullptr;                           // 借り（BackPoint に渡す）
};

/// マップのマス → ゲームの物 を作る工場（ゲーム側）
///  - MapChipManager（エンジン）は「登録された関数を呼ぶだけ」
///  - 何を作るか、標識（prop）をどう訳すかはここで決める
///  - 作った物の持ち主はシーン（入れ物を渡してもらう）
class kEngine;
class StageSpawner {
public:
	StageSpawner(kEngine* system, MapChipManager* mapChipManager)
		: system_(system), mapChipManager_(mapChipManager) {}

	/// ============ 登録（入れ物を渡す） ============ ///
	/// 登録を全部やり直す（前の登録は消える）
	void RegisterAll(const StageContainers& c);

	/// ============ 独立登録（入れ物を渡す） ============ ///
	void RegisterSign(std::vector<std::unique_ptr<Sign>>* list);
	void RegisterPlayer(Player** slot, std::vector<Bullet*>* bulletList);
	void RegisterEnemy(std::vector<Enemy*>* list);
	void RegisterBackPoint(BackPoint** slot, Driller* driller);
	
private:
	/// ============ 生成関数 ============ ///
	Sign* CreateSign(const MapReader::SpawnInfo& s);
	Player* CreatePlayer(const MapReader::SpawnInfo& s);
	Enemy* CreateEnemy(const MapReader::SpawnInfo& s);
	BackPoint* CreateBackPoint(const MapReader::SpawnInfo& s);

	/// ============ 借り（Register 時にもらう） ============ ///
	std::vector<Bullet*>* bulletList_ = nullptr;
	kEngine* system_ = nullptr;					// 借り
	MapChipManager* mapChipManager_ = nullptr;	// 借り
	Driller* driller_ = nullptr;                // 借り（Register 時にもらう）

	/// ============ map 対応名前 ============ ///
	std::string signName_ = "kSign";
	std::string enemyName_ = "kEnemy";
	std::string playerName_ = "kPlayer";
	std::string backPointName_ = "kShipPoint";
};