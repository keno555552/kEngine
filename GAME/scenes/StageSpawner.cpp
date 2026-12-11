#include "StageSpawner.h"
#include "kEngine.h"

void StageSpawner::RegisterAll(const StageContainers& c) {
	mapChipManager_->ClearRegistry();
	if (c.player) RegisterPlayer(c.player, c.bullets);
	if (c.enemies) RegisterEnemy(c.enemies);
	if (c.signs) RegisterSign(c.signs);
	if (c.backPoint) RegisterBackPoint(c.backPoint, c.driller);
}

void StageSpawner::RegisterSign(std::vector<std::unique_ptr<Sign>>* list) {
	mapChipManager_->Register(signName_, list, this, &StageSpawner::CreateSign);
}

void StageSpawner::RegisterPlayer(Player** slot, std::vector<Bullet*>* bulletList) {
	bulletList_ = bulletList;
	mapChipManager_->Register(playerName_, slot, this, &StageSpawner::CreatePlayer);
}

void StageSpawner::RegisterEnemy(std::vector<Enemy*>* list) {
	mapChipManager_->Register(enemyName_, list, this, &StageSpawner::CreateEnemy);
}

void StageSpawner::RegisterBackPoint(BackPoint** slot, Driller* driller) {
	driller_ = driller;
	mapChipManager_->Register(backPointName_, slot, this, &StageSpawner::CreateBackPoint);
}



Sign* StageSpawner::CreateSign(const MapReader::SpawnInfo& s) {
	Sign* sign = new Sign(system_, s.position);

	sign->mainPosition.transform.translate.z += 0.45f;
	/// ★テスト：text の標識で色を変える（後で看板の文章番号になる）
	static const Vector4 kTestColors[] = {
		{ 1.0f, 0.3f, 0.3f, 1.0f },   // 0：赤
		{ 0.3f, 1.0f, 0.3f, 1.0f },   // 1：緑
		{ 0.3f, 0.3f, 1.0f, 1.0f },   // 2：青
		{ 1.0f, 1.0f, 0.3f, 1.0f },   // 3：黄
	};
	int text = static_cast<int>(s.GetProp("no", -1.0f));
	if (text >= 0 && text < 4) {
		for (auto& part : sign->objectParts_) {
			part.materialConfig->textureColor = kTestColors[text];
		}
	}
	return sign;
}


Player* StageSpawner::CreatePlayer(const MapReader::SpawnInfo& s) {
	Player* player = new Player(system_, s.position);
	player->InputBulletList(bulletList_);
	return player;
}

Enemy* StageSpawner::CreateEnemy(const MapReader::SpawnInfo& s) {
	return new Enemy(system_, s.position);
}

BackPoint* StageSpawner::CreateBackPoint(const MapReader::SpawnInfo& s) {
	BackPoint* backPoint = new BackPoint(system_, s.position);
	backPoint->LinkDriller(driller_);
	return backPoint;
}
