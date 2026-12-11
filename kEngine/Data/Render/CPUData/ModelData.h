#pragma once
#include "Data/Geometry/ModelStructure/NodeData.h"
#include "Data/Render/CPUData/MaterialData.h"
#include "Data/Render/CPUData/MeshData.h"
#include "Data/Animation/Animation.h"
#include "Data/Geometry/ModelStructure/SkinData.h"
#include "Data/Animation/Skeleton.h"

struct ModelData
{
	/// 読み込んだモデルデータ、
	std::vector<MaterialData> materialList;
	std::vector<MeshData> meshDataList;		// MaterialDataがIndex参照
	std::vector<uint32_t> rootNodeList;		// root node の index
	std::vector<NodeData> nodeList;			// MeshDataがIndex参照

	/// アニメーションデータ
	std::vector<Animation> animationList;
	std::vector<SkinData> skinListList;
	Skeleton skeleton;

	/// 読み込みのpathを保存する
	std::string filePath = "resources/object/plane/plane.obj";

	/// 資料の内容を確認するためのフラグ
	bool haveSkinning = false;
	bool haveAnimation = false;

	/// ======================== ノード検索 ======================== ///
/// 名前でノードを探す。無ければ (uint32_t)-1
	uint32_t FindNodeIndex(const std::string& name) const;
	/// ノードのモデル座標行列（自分 → 親 → … を local * parent で掛ける）
	///  outParentMesh : 一番近い mesh 付きの祖先の meshIndex（無ければ (uint32_t)-1 = 本体に付く）
	///  ※ globalMatrix は parent * local で計算されているので使わない
	Matrix4x4 GetNodeModelMatrix(uint32_t nodeIndex, uint32_t* outParentMesh = nullptr) const;
};

//struct ModelData
//{
//	std::vector<VertexData> vertices;
//	MaterialData material;
//	NodeData rootNode;
//};