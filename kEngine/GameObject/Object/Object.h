#pragma once
#include <vector>
#include <memory>
#include "Transform.h"
#include "TransformationMatrix.h"
#include "Data/Render/CPUData/MaterialConfig.h"
#include "MathsIncluder.h"
#include "Camera/Camera.h"
#include "Data/Render/CPUData/ObjectData.h"
#include "Geometry/Collision/crashDecision.h"

struct ModelData;
class kEngine;
class Object : public ObjectData {
public:
	~Object();

	void IntObject(kEngine* system);

	virtual void Update(Camera* camera = 0);

	virtual void Draw();

	int GetPartIndex()const { return (int)objectParts_.size(); }

	ObjectPart* FindPartByName(const std::string& name);

	void CreateDefaultData();
	void CreateModelData(int modelHandle);

	///衝突したときめり込まない場合 
	virtual void Conflict(const std::vector<Object*>& obj);
	virtual  Object* Collision(const Object* obj);

	/// 複数衝突したオブジェクトのポインターを渡す
	virtual  Object*  Collision(const std::vector<Object*>& obj);
	// obj の transform から AABB を計算して返す
    AABB GetAABB(const Object* obj) const;

	void CopyObject(Object* target);

protected:
	kEngine* system_ = nullptr; /// 借り
};



/// 指向点（銃口など）：モデルのノードを名前で拾って、ワールドの位置・向きを出す
///  データだけ持つ。持ち主（Object）は計算のときに渡す
class ArrowPoint {
public:
	/// モデルから名前でノードを探して初期化。見つからなければ false
	bool Init(const ModelData& model, const std::string& nodeName);
	bool SetParent(const Object* ownerObject);

	bool IsValid() const { return valid_; }
	bool IsAttached() const { return ownerObject_ != nullptr; }
	const std::string& GetName() const { return name_; }
	void SetName(const std::string& name) { name_ = name; }
	const std::string& GetParentName() const { return parentName_; }

	/// ワールド行列（描画と同じ組み立て：ノード × パーツ × 本体）。未登録なら false
	bool GetWorldMatrix(Matrix4x4& out) const;
	/// ワールド位置。未登録なら false
	bool GetWorldPosition(Vector3& out) const;
	/// ワールドでの向き（ノードの +Y、正規化済み）。未登録なら false
	bool GetWorldDirection(Vector3& out) const;

private:
	std::string name_;
	std::string parentName_;                    // 付いているパーツの名前（空 = 本体）
	Matrix4x4 localMatrix_ = Identity();        // モデル座標での行列
	const Object* ownerObject_ = nullptr;        // 持ち主
	const ObjectPart* followObject_ = nullptr;  // 付いているパーツ（nullptr = 本体）
	bool valid_ = false;
};