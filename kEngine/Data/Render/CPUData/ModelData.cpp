#include "ModelData.h"

uint32_t ModelData::FindNodeIndex(const std::string& name) const {
	for (uint32_t i = 0; i < (uint32_t)nodeList.size(); ++i) {
		if (nodeList[i].name == name) return i;
	}
	return (uint32_t)-1;
}

Matrix4x4 ModelData::GetNodeModelMatrix(uint32_t nodeIndex, uint32_t* outParentMesh) const {
	const uint32_t kNone = (uint32_t)-1;
	if (outParentMesh) *outParentMesh = kNone;
	if (nodeIndex >= nodeList.size()) return Identity();

	Matrix4x4 m = nodeList[nodeIndex].localMatrix;
	for (uint32_t p = nodeList[nodeIndex].parentIndex; p != kNone; p = nodeList[p].parentIndex) {
		/// 一番近い mesh 付きの祖先を覚える
		if (outParentMesh && *outParentMesh == kNone && nodeList[p].meshIndex != kNone) {
			*outParentMesh = nodeList[p].meshIndex;
		}
		m = m * nodeList[p].localMatrix;
	}
	return m;
}