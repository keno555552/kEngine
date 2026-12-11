#include "CollisionManager.h"
#include <algorithm>
#include <numbers>
#include "GAME/Object/Player/Player.h"
#include "Tool/MapBulider/MapChipManager.h"
#include "GAME/Object/Bullet/Bullet.h"
#include "GAME/Object/BackPoint/BackPoint.h"
#include "GAME/Object/Enemy/Enemy.h"
#include "GAME/Object/Driller/Driller.h"
#include "GAME/Object/Sign/Sign.h"

void CollisionManager::Update(float deltaTime) {
	totelDeltaTime_ = deltaTime;

	PlayerMapCollision();
	PlayerEnemyCollision();
	PlayerSwingMapCollision();
	PlayerBackPointCollision();
	PlayerDrillerCollision();
	PlayerSignCollision();
	DrillerMapCollision();
	BulletMapCollision();
	BulletPlayerCollision();
	BulletEnemyCollision();
	EnemyMapCollision();
}

void CollisionManager::PlayerMapCollision() {
	if (!player_ || !mapChipManager_) return;

	/// ========== プレイヤーのマップ判定 ========== ///
	const CollisionResult result = mapChipManager_->GetMapCollisionCorrection(
		player_->GetAABB(), player_->GetVelocity(), totelDeltaTime_);

	/// 結果を渡す → 動くのは Player 自身
	player_->SetCollisionResult(result);
}

void CollisionManager::PlayerSwingMapCollision() {
	if (!player_ || !mapChipManager_) return;
	if (!player_->CanSwingDig()) return;   // 敵に当てた／もう 1 つ壊した振り

	const auto& boxes = player_->GetSwingHitBoxes();
	for (size_t i = 0; i < boxes.size(); ++i) {
		const OBB& obb = boxes[i];

		/// つるはしの位置のマス ＋ 周り 1 マス（9 マス）で、当たっている物を探す
		std::vector<AABB> blocks = mapChipManager_->GetBlockAABBsAround(obb.center, 1);
		std::erase_if(blocks, [&](const AABB& b) { return !crashDecision(b, obb); });
		if (blocks.empty()) continue;   // この位置ではまだ何にも当たっていない

		/// 一番近い 1 つだけ叩く
		const AABB& block = *std::min_element(blocks.begin(), blocks.end(), [&](const AABB& a, const AABB& b) {
			const Vector3 ca = (a.min + a.max) * 0.5f - obb.center;
			const Vector3 cb = (b.min + b.max) * 0.5f - obb.center;
			return Dot(ca, ca) < Dot(cb, cb);
			});
		const Vector3 center = (block.min + block.max) * 0.5f;

		/// 当たった面の位置・向き（Hit の前に：壊れても位置は使える）
		const Vector3 hit = {
			std::clamp(obb.center.x, block.min.x, block.max.x),
			std::clamp(obb.center.y, block.min.y, block.max.y),
			center.z };
		const Vector3 d = hit - center;
		const Vector3 normal = (std::abs(d.x) > std::abs(d.y))
			? Vector3{ d.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f }
		: Vector3{ 0.0f, d.y > 0.0f ? 1.0f : -1.0f, 0.0f };

		/// 叩く()
		const BlockHitResult r = mapChipManager_->Hit(center, 1.0f);
		player_->StopSwingDig();   // 1 振り 1 ブロック

		if (r == BlockHitResult::Damaged) {
			/// 残った → 火花 ＋ 弾かれる
			Transform t{};
			t.translate = hit;
			t.rotate = { 0.0f, 0.0f, std::atan2(normal.y, normal.x) - std::numbers::pi_v<float> *0.5f };
			EffectController::Play(GameFx::HitRock, t);
			player_->StopSwingAt(i, true);
		}
		/// 壊れた → 振りはそのまま最後まで（演出は ConsumeBrokenPositions の方）
		return;
	}
}

void CollisionManager::BulletMapCollision() {

	if (bulletList_ == nullptr || mapChipManager_ == nullptr) { return; }

	for (auto* bullet : *bulletList_) {
		if (bullet == nullptr || !bullet->IsAlive()) { continue; }

		const Vector3 pos = bullet->GetPosition();
		// マップ外 → 削除
		if (!mapChipManager_->IsInsideAt(pos)) {
			bullet->SetAlive(false);
			continue;
		}
		if (mapChipManager_->IsWallAt(pos)) {
			/// 前の位置 → 今の位置の線分で、どの面のどこに入ったか（分からなければ今の位置・逆向き）
			Vector3 hitPos = pos;
			Vector3 normal = bullet->GetDirection();
			normal *= -1.0f;   // 逆向き
			if (auto box = mapChipManager_->GetBlockAABBAt(pos)) {
				Segment seg{};
				seg.origin = bullet->GetPrevPosition();
				seg.diff = pos - seg.origin;
				float t = 0.0f;
				Vector3 n{};
				if (crashDecision(*box, seg, &t, &n) && t >= 0.0f) {   // t < 0 = 始点が既に中
					hitPos = seg.origin + seg.diff * t;
					normal = n;
				}
			}
			bullet->HitRockEffect(hitPos, normal);
			bullet->SetAlive(false);
		}
	}
}

void CollisionManager::BulletPlayerCollision() {
	if (bulletList_ == nullptr || player_ == nullptr) { return; }

	const float kMaxDistSq = 8.0f * 8.0f;
	Vector3 playerPos = player_->GetPosition();

	for (auto* bullet : *bulletList_) {
		if (bullet == nullptr || !bullet->IsAlive()) { continue; }

		Vector3 d = bullet->GetPosition() - playerPos;
		float distSq = d.x * d.x + d.y * d.y + d.z * d.z;
		if (distSq > kMaxDistSq) {
			bullet->SetAlive(false);
		}
	}
}

void CollisionManager::BulletEnemyCollision() {
	if (bulletList_ == nullptr || enemyList_ == nullptr) { return; }

	auto isOverlap = [](const AABB& a, const AABB& b) {
		return (a.min.x <= b.max.x && a.max.x >= b.min.x) &&
			(a.min.y <= b.max.y && a.max.y >= b.min.y) &&
			(a.min.z <= b.max.z && a.max.z >= b.min.z);
		};

	for (auto* bullet : *bulletList_) {
		if (bullet == nullptr || !bullet->IsAlive()) { continue; }
		AABB bBox = bullet->GetAABB(bullet);
		for (auto* enemy : *enemyList_) {
			if (enemy == nullptr || !enemy->IsAlive()) { continue; }
			AABB eBox = enemy->GetAABB();
			if (isOverlap(bBox, eBox)) {
				bullet->SetAlive(false);
				enemy->GetDamage(1);
				break;
			}
		}
	}
}


void CollisionManager::PlayerEnemyCollision() {
	if (player_ == nullptr || enemyList_ == nullptr) { return; }
	if (!player_->IsDisableDamage()) {

		AABB pBox = player_->GetAABB();

		auto isOverlap = [](const AABB& a, const AABB& b) {
			return (a.min.x <= b.max.x && a.max.x >= b.min.x) &&
				(a.min.y <= b.max.y && a.max.y >= b.min.y) &&
				(a.min.z <= b.max.z && a.max.z >= b.min.z);
			};

		for (auto* enemy : *enemyList_) {
			if (enemy == nullptr || !enemy->IsAlive()) { continue; }
			AABB eBox = enemy->GetAABB();
			if (isOverlap(pBox, eBox)) {
				// damage
				player_->GetDamage(1.0f, enemy->GetPosition());

				if (!player_->IsDead()) {
					// knockback: apply velocity impulse instead of teleport
					Vector3 dir = player_->GetPosition() - enemy->GetPosition();
					dir.y = 0.0f; // horizontal direction for push
					float lenSq = dir.x * dir.x + dir.y * dir.y + dir.z * dir.z;
					if (lenSq < 0.0001f) {
						dir = { 5.0f, 0.5f, 0.0f }; // fallback
					} else {
						dir = Normalize(dir);
					}
					const float kKnockbackSpeed = 4.0f; // adjust as needed
					Vector3 knockbackVel = dir * kKnockbackSpeed;
					knockbackVel.y = 0.5f; // small lift
					player_->SetVelocity(knockbackVel);
				}

				// refresh player box for further collisions this frame
				pBox = player_->GetAABB();
			}
		}
	}
	if (!player_->GetSwingHitBoxes().empty()) {

		const auto& boxes = player_->GetSwingHitBoxes();
		if (boxes.empty()) { return; }   // 振っていない

		for (auto* enemy : *enemyList_) {
			if (enemy == nullptr || !enemy->IsAlive()) { continue; }
			const AABB& eBox = enemy->GetAABB();
			for (const OBB& obb : boxes) {
				if (!crashDecision(eBox, obb)) { continue; }
				enemy->GetDamage(GameConfig::kDigPower);
				player_->StopSwingDig();   // この振りはもうブロックを叩かない
				break;   // 1 フレームに 1 回
			}
		}
	}

}

void CollisionManager::PlayerBackPointCollision() {
	if (player_ == nullptr || backPoint_ == nullptr) { return; }

	AABB pBox = player_->GetAABB();
	AABB bBox = backPoint_->GetAABB();
	auto isOverlap = [](const AABB& a, const AABB& b) {
		return (a.min.x <= b.max.x && a.max.x >= b.min.x) &&
			(a.min.y <= b.max.y && a.max.y >= b.min.y) &&
			(a.min.z <= b.max.z && a.max.z >= b.min.z);
		};
	if (isOverlap(pBox, bBox)) {
		backPoint_->SetIsBack(true);
	} else {
		backPoint_->SetIsBack(false);
	}

}

void CollisionManager::PlayerSignCollision() {
	if (player_ == nullptr || signList_ == nullptr) { return; }

	AABB pBox = player_->GetAABB();
	auto isOverlap = [](const AABB& a, const AABB& b) {
		return (a.min.x <= b.max.x && a.max.x >= b.min.x) &&
			(a.min.y <= b.max.y && a.max.y >= b.min.y) &&
			(a.min.z <= b.max.z && a.max.z >= b.min.z);
		};

	for (auto& sign : *signList_) {
		if (!sign) { continue; }
		sign->SetIsPlayerNear(isOverlap(pBox, sign->GetAABB()));
	}
}

void CollisionManager::PlayerDrillerCollision() {
	if (player_ == nullptr || driller_ == nullptr) { return; }

	/// 乗り込み判定（帰還）：z は比べない
	const AABB p = player_->GetAABB();
	const AABB d = driller_->GetBoardAABB();
	driller_->SetIsPlayerInBoard(
		p.min.x <= d.max.x && p.max.x >= d.min.x &&
		p.min.y <= d.max.y && p.max.y >= d.min.y);
}

void CollisionManager::EnemyMapCollision() {
	if (mapChipManager_ == nullptr || enemyList_ == nullptr) { return; }

	const Vector2 blockSize = mapChipManager_->GetBlockSize();
	for (auto* e : *enemyList_) {
		if (e == nullptr || !e->IsAlive()) { continue; }   // ★return → continue

		// ---- 足元：真下のマスが無くなったら落ちる ----
		Vector3 below = e->GetPosition();
		below.y -= blockSize.y;
		const bool groundBelow = mapChipManager_->IsInsideAt(below) && mapChipManager_->IsWallAt(below);
		if (!e->IsFalling() && !groundBelow) e->StartFall();

		// ---- 落下中：地図で止めながら動かす（Player と同じ）----
		if (e->IsFalling()) {
			const CollisionResult r = mapChipManager_->GetMapCollisionCorrection(
				e->GetAABB(), e->GetVelocity(), totelDeltaTime_);
			Vector3 pos = e->GetPosition() + r.correction;

			if (r.landed) {
				/// 当たり判定が小さいので、そのままだと沈む → 着地したマスの上の「マスの中心」に合わせる
				if (auto block = mapChipManager_->GetBlockAABBAt({ pos.x, pos.y - blockSize.y, pos.z })) {
					pos.y = block->max.y + blockSize.y * 0.5f;
				}
				e->Land();
			}
			e->SetPosition(pos);
			continue;   // 落ちている間は「壁・崖で向きを変える」判定をしない
		}

		// 正面の 1 マス先（向いている方向に半マス）
		Vector3 probe = e->GetPosition();
		probe.x += e->IsFaceRight() ? (blockSize.x * 0.5f) : -(blockSize.x * 0.5f);
		if (!mapChipManager_->IsInsideAt(probe)) { continue; }   // ★return → continue

		const bool frontWall = mapChipManager_->IsWallAt(probe);
		// 正面の 1 マス下に地面があるか
		Vector3 probeDown = probe;
		probeDown.y -= blockSize.y;
		const bool cliffAhead = !mapChipManager_->IsInsideAt(probeDown) || !mapChipManager_->IsWallAt(probeDown);

		if (frontWall || cliffAhead) {
			e->SetFaceRight(!e->IsFaceRight());
		}
	}
}

void CollisionManager::DrillerMapCollision() {
	if (!driller_ || !mapChipManager_ || !driller_->IsFalling()) return;

	const Vector3 tip = driller_->GetTipPoint();
	/// 停止点より下は壊さない（止まった時にドリルの先が刺さる地面）
	if (driller_->HasStopPoint() && tip.y < driller_->GetStopY()) return;

	/// ドリルの幅：中心 ± kDrillerDrillHalfWidthCell マス
	const float cellX = mapChipManager_->GetBlockSize().x;
	bool isBroken = false;
	for (int i = -kDrillerDrillHalfWidthCell; i <= kDrillerDrillHalfWidthCell; ++i) {
		const Vector3 point = tip + Vector3{ cellX * i, 0.0f, 0.0f };
		if (mapChipManager_->Break(point)) isBroken = true;
	}

	/// 1 マスでも壊したら速度 0 → また加速
	if (isBroken) driller_->OnDrillHit();
}

void CollisionManager::InputPlayer(Player* player) {
	player_ = player;
}

void CollisionManager::InputMapChip(MapChipManager* mapChipManager) {
	mapChipManager_ = mapChipManager;
}

void CollisionManager::InputBackPoint(BackPoint* backPoint) {
	backPoint_ = backPoint;
}

void CollisionManager::InputBulletList(std::vector<Bullet*>* bulletList) {
	bulletList_ = bulletList;
}

void CollisionManager::InputEnemyList(std::vector<Enemy*>* enemyList) {
	enemyList_ = enemyList;
}

void CollisionManager::InputSignList(std::vector<std::unique_ptr<Sign>>* signList) {
	signList_ = signList;
}

void CollisionManager::InputDriller(Driller* driller) {
	driller_ = driller;
}
