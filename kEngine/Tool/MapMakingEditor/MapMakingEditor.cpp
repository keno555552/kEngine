#include <algorithm>
#include <fstream>
#include <iostream>
#include <filesystem>
#include <algorithm>
#include <set>
#include "Tool/JsonHelper/JsonHelper.h"
#include "Tool/FileManager/FileManager.h"
#include "Tool/EffectSystem/Adapter/ScriptBuiltins.h"
#include "MapMakingEditor.h"
#include "DebugDraw.h"
#include "ImguiManager.h"
#include "ImGuiWidgets.h"
#include "config.h"

#include "Renderer/Resource/ResourceManager.h"
#include "Renderer/Mesh/ModelGroup.h"
#include "Renderer/Mesh/VertexIndex.h"

#include "Tool/MapBulider/Reader/MapReader.h"


#ifdef USE_IMGUI
namespace {
	constexpr int kDefaultMapW = 40;
	constexpr int kDefaultMapH = 20;
	constexpr int kMaxPreviewInstances = 8000;          // config の 3D インスタンス上限 10000 より少し下

	constexpr const char* kJsonFilter = "JSON (*.json)\0*.json\0";

	using CellList = std::vector<std::pair<int, int>>;

	/// 移行用：TileMapData（int）→ MapGrid（Cell）。標識はまだ無い
	///  - 編集器の中身を MapGrid にしたら消す
	MapGrid ToMapGrid(const TileMapData& map, const std::string& mapDataName) {
		MapGrid grid;
		grid.name = map.name;
		grid.mapDataName = mapDataName;
		grid.cells.resize(map.Height());
		for (int y = 0; y < map.Height(); ++y) {
			grid.cells[y].reserve(map.Row[y].size());
			for (int id : map.Row[y]) grid.cells[y].push_back(Cell{ id });
		}
		return grid;
	}

	/// 四角：2マスを角とする範囲。filled = false なら外周だけ
	CellList RectCells(int x0, int y0, int x1, int y1, bool filled) {
		const int minX = (std::min)(x0, x1), maxX = (std::max)(x0, x1);
		const int minY = (std::min)(y0, y1), maxY = (std::max)(y0, y1);
		CellList out;
		for (int y = minY; y <= maxY; ++y) {
			for (int x = minX; x <= maxX; ++x) {
				if (filled || x == minX || x == maxX || y == minY || y == maxY) out.push_back({ x, y });
			}
		}
		return out;
	}

	/// 種類の autoAdd 標識をマスに付ける
	void AddAutoProps(Cell& cell, const MapData* data) {
		const MapUnit* unit = data ? data->FindUnit(cell.id) : nullptr;
		if (!unit) return;                                     // 空白・MapData に無い番号 → 何も付かない
		for (const auto& p : unit->props) {
			if (p.autoAdd && !p.name.empty()) cell.SetProp(p.name, p.value);
		}
	}

	/// マスに物件を置く：別の種類になったら標識を全部消して、新しい種類の autoAdd を付ける
	/// 戻り値：変わったら true
	bool PlaceUnit(Cell& cell, int id, const MapData* data) {
		Cell next{ id };
		AddAutoProps(next, data);
		if (cell.id == next.id && cell.props == next.props) return false;
		cell = std::move(next);
		return true;
	}

	/// 楕円：範囲に内接。filled = false なら「中にあって、上下左右のどれかが外」のマスだけ
	CellList EllipseCells(int x0, int y0, int x1, int y1, bool filled) {
		const int minX = (std::min)(x0, x1), maxX = (std::max)(x0, x1);
		const int minY = (std::min)(y0, y1), maxY = (std::max)(y0, y1);
		const float rx = (maxX - minX + 1) * 0.5f;          // 半径（マス単位）
		const float ry = (maxY - minY + 1) * 0.5f;
		const float cxf = minX + rx, cyf = minY + ry;       // 中心（マスの角の座標）

		auto inside = [&](int x, int y) {
			const float dx = (x + 0.5f - cxf) / rx;          // マスの中心で判定
			const float dy = (y + 0.5f - cyf) / ry;
			return dx * dx + dy * dy <= 1.0f;
			};

		CellList out;
		for (int y = minY; y <= maxY; ++y) {
			for (int x = minX; x <= maxX; ++x) {
				if (!inside(x, y)) continue;
				const bool edge = !inside(x - 1, y) || !inside(x + 1, y) || !inside(x, y - 1) || !inside(x, y + 1);
				if (filled || edge) out.push_back({ x, y });
			}
		}
		return out;
	}

	/// 塗りつぶし：(sx, sy) と同じ番号で上下左右につながっている所を value に。変えたマス数を返す
	int FloodFill(MapGrid& map, int sx, int sy, int value, const MapData* data) {
		const int target = map.cells[sy][sx].id;
		if (target == value) return 0;                      // 同じ番号で塗ると無限に続くので何もしない

		int count = 0;
		std::vector<std::pair<int, int>> stack{ { sx, sy } };
		while (!stack.empty()) {
			const auto [x, y] = stack.back();
			stack.pop_back();
			if (!map.InBounds(x, y) || map.cells[y][x].id != target) continue;
			PlaceUnit(map.cells[y][x], value, data);     // 種類が変わる → 標識を消して autoAdd を付ける
			++count;
			stack.push_back({ x + 1, y });
			stack.push_back({ x - 1, y });
			stack.push_back({ x, y + 1 });
			stack.push_back({ x, y - 1 });
		}
		return count;
	}

	Matrix4x4 MakeScreenMatrix(Matrix4x4 viewProj, const ImVec2& min, const ImVec2& size) {
		return viewProj * MakeViewportMatrix(min.x, min.y, size.x, size.y, 0.0f, 1.0f);
	}

	Vector3 CellToWorld(int x, int y, int height, const Vector2& sp) {
		return Vector3{ (x + 0.5f) * sp.x, (height - 1 - y + 0.5f) * sp.y, 0.0f };
	}

	bool ScreenToCell(const ImVec2& mouse, const Matrix4x4& toScreen, const MapGrid& map, const Vector2& sp, int& outX, int& outY) {
		const Matrix4x4 toWorld = Inverse(toScreen);
		Vector3 nearP = viewFinalTransform(Vector3{ mouse.x, mouse.y, 0.0f }, toWorld);
		Vector3 farP = viewFinalTransform(Vector3{ mouse.x, mouse.y, 1.0f }, toWorld);

		Segment ray{ nearP, farP - nearP };
		const Plane ground{ Vector3{ 0.0f, 0.0f, 1.0f }, 0.0f };      // Z = 0
		float t = 0.0f;
		if (!crashDecision(ray, ground, &t)) return false;

		Vector3 hit = nearP + ray.diff * t;
		outX = (int)floorf(hit.x / sp.x + 0.5f);
		outY = map.Height() - 1 - (int)floorf(hit.y / sp.y + 0.5f);
		return map.InBounds(outX, outY);
	}

	/// master側でImGuiのマルチビューポートが有効になったため、ウィンドウ座標はデスクトップ座標になる。
	/// このエディタのレイアウト計算はメインウィンドウ基準(左上=0,0)なので、ここで変換する。
	ImVec2 MainViewportOrigin() { return ImGui::GetMainViewport()->Pos; }
	void SetNextWindowPosLocal(const ImVec2& localPos) {
		const ImVec2 o = MainViewportOrigin();
		ImGui::SetNextWindowPos(ImVec2(o.x + localPos.x, o.y + localPos.y));
	}
	ImVec2 GetWindowPosLocal() {
		const ImVec2 o = MainViewportOrigin();
		const ImVec2 p = ImGui::GetWindowPos();
		return ImVec2(p.x - o.x, p.y - o.y);
	}
	/// LoadModelBranch が対応している拡張子だけ（*.* は入れない：非対応形式は空モデルになる）
	constexpr const char* kModelFilter = "Model (*.obj;*.gltf;*.glb)\0*.obj;*.gltf;*.glb\0";
	/// TextureManager は読めないと assert で止まるので画像だけ
	constexpr const char* kTextureFilter = "Image (*.png;*.jpg;*.dds)\0*.png;*.jpg;*.jpeg;*.dds\0";
}
#endif

/// for save load(しばらくのもの、後でクラス化にする)
namespace {
	constexpr int kFileVersion = 1;
	constexpr const char* kProjectFilter = "MapEditor Project (*.mmproj)\0*.mmproj\0";

	bool WriteJsonFile(const std::string& path, const nlohmann::json& j) {
		std::ofstream out(path);
		if (!out.is_open()) return false;
		out << j.dump(4);
		return true;
	}
	bool ReadJsonFile(const std::string& path, nlohmann::json& out) {
		std::ifstream in(path);
		if (!in.is_open()) return false;
		out = nlohmann::json::parse(in, nullptr, false);
		return !out.is_discarded();
	}

	nlohmann::json EngineParamsToJson(const EngineModelParams& p) {
		return {
			{ "sphereLat", p.sphereLat },{ "sphereLong", p.sphereLong },
			{ "ringDivide", p.ringDivide },{ "ringOuter", p.ringOuter },{ "ringInner", p.ringInner },
			{ "cylinderDivide", p.cylinderDivide },{ "cylinderTop", p.cylinderTop },
			{ "cylinderBottom", p.cylinderBottom },{ "cylinderHeight", p.cylinderHeight },
			{ "cylinderReverseY", p.cylinderReverseY },
		};
	}
	EngineModelParams JsonToEngineParams(const nlohmann::json& j) {
		EngineModelParams p{};
		p.sphereLat = j.value("sphereLat", p.sphereLat);
		p.sphereLong = j.value("sphereLong", p.sphereLong);
		p.ringDivide = j.value("ringDivide", p.ringDivide);
		p.ringOuter = j.value("ringOuter", p.ringOuter);
		p.ringInner = j.value("ringInner", p.ringInner);
		p.cylinderDivide = j.value("cylinderDivide", p.cylinderDivide);
		p.cylinderTop = j.value("cylinderTop", p.cylinderTop);
		p.cylinderBottom = j.value("cylinderBottom", p.cylinderBottom);
		p.cylinderHeight = j.value("cylinderHeight", p.cylinderHeight);
		p.cylinderReverseY = j.value("cylinderReverseY", p.cylinderReverseY);
		return p;
	}

	std::string MakeUniqueName(std::set<std::string>& used, const std::string& base) {
		std::string name = base;
		for (int n = 1; used.count(name); ++n) name = base + "_" + std::to_string(n);
		used.insert(name);
		return name;
	}
}

MapMakingEditor::MapMakingEditor(kEngine* system) {
	system_ = system;
	debugText_ = "";
	auto& roomMap = currentMapInfo_.tileMapData;
}

MapMakingEditor::~MapMakingEditor() {}

void MapMakingEditor::Update() {
	DeletePart();
}

void MapMakingEditor::Draw() {
	ImGuiPart();
}

#ifdef USE_IMGUI
void MapMakingEditor::ImGuiPart() {

	ImGuiIO& io = ImGui::GetIO();
	menuBarHeight_ = ImGui::GetFrameHeight();

	/// 左右の幅は画面の割合から（最小幅あり）
	leftInspectorWidth_ = (std::max)(kMinPanelW, io.DisplaySize.x * leftWidthRatio_);
	rightInspectorWidth_ = (std::max)(kMinPanelW, io.DisplaySize.x * rightWidthRatio_);

	/// ============== メニューバー =============== ///
	if (ImGui::BeginMainMenuBar()) {

		if (ImGui::BeginMenu("File")) {
			if (ImGui::MenuItem("New")) RequestAction(PendingAction::NewProject);
			if (ImGui::MenuItem("Load Project...")) {
				const std::string path = FileManager::OpenFileDialog(kProjectFilter, "Load Project");
				if (!path.empty()) LoadProject(path);
			}
			if (ImGui::MenuItem("Save Project")) {
				if (projectFilePath_.empty()) SaveProjectAs();
				else SaveProject(projectFilePath_);
			}
			if (ImGui::MenuItem("Save Project As...")) SaveProjectAs();
			ImGui::Separator();
			ImGui::MenuItem("Relative Paths", nullptr, &useRelativePath_);
			ImGui::SetItemTooltip("ON : 保存するファイルから見た相対パス（フォルダごと移動しても読める）\n"
				"OFF: 絶対パス（別ドライブの素材など）");
			if (ImGui::MenuItem("Exit")) {
				outcome_ = SceneOutcome::EXIT;
				isSceneEnd_ = true;
			}
			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}
	/// ============ 未保存確認 ============= ///
	ImGuiUnsavedWindow();

	/// ============ 左側のウィンドウ群 ============= ///

	ImGuiLeftMenuBar();

	/// ============ 右側のウィンドウ群 ============= ///

	ImGuiRightMenuBar();

	/// ========== 中央のマップウィンドウ ============ ///

	ImGuiMidWindow();


	/// ============ Popup Window ============= ///
	ImGuiLoadWindow();
	ImGuiSaveWindow();
	ImGuiDoubleCheckWindow();
	ImGuiMapNewWindow();
	ImGuiNewVariablesWindow();
	ImGuiPickVariablesWindow();
	ImGuiEngineModelWindow();
}


void MapMakingEditor::DeletePart() {
	if (!isDelete_) return;
	switch (selectMode_) {
	case SelectModeForMME::TileMap:
		if (currentMapIndex_ >= 0 && currentMapIndex_ < (int)mapList_.size()) {
			mapList_.erase(mapList_.begin() + currentMapIndex_);
			currentMapIndex_ = -1;
		} else {
			debugText_ += "Error: Invalid currentMapIndex_ for delete.\n";
		}
		break;
	case SelectModeForMME::MapMaker:
		if (CurrentMaker()) {
			makerStore_.RemoveMaker(currentMakerIndex_);   // プロジェクトの一覧から外す（ファイルは消さない）
			SelectMaker(-1);
		} else {
			debugText_ += "Error: Invalid currentMakerIndex_ for delete.\n";
		}
		break;
	case SelectModeForMME::Variable:
	{
		/// 今の函數の Variables
		MapVariablesAsset* vs = CurrentVariables();
		if (!vs) {
			debugText_ += "Error: No variables set for delete.\n";
			break;
		}
		auto& list = vs->vars.variableList;
		// Variable index 安全檢查
		if (currentVariableIndex_ < 0 || currentVariableIndex_ >= list.size()) {
			debugText_ += "Error: Invalid currentVariableIndex_ for delete.\n";
			break;
		}
		// 執行刪除
		list.erase(list.begin() + currentVariableIndex_);
		vs->isSaved = false;
		// 刪除後修正 index
		if (currentVariableIndex_ >= list.size())
			currentVariableIndex_ = (int)list.size() - 1;

		if (list.empty())
			currentVariableIndex_ = -1;
		break;
	}
	case SelectModeForMME::MapData:
		if (currentMapDataIndex_ >= 0 && currentMapDataIndex_ < (int)mapDataList_.size()) {
			mapDataList_.erase(mapDataList_.begin() + currentMapDataIndex_);
			currentMapDataIndex_ = -1;
			currentUnitIndex_ = -1;
		} else {
			debugText_ += "Error: Invalid currentMapDataIndex_ for delete.\n";
		}
		break;

	case SelectModeForMME::MapUnit:
	{
		if (currentMapDataIndex_ < 0 || currentMapDataIndex_ >= (int)mapDataList_.size()) {
			debugText_ += "Error: Invalid currentMapDataIndex_ for unit delete.\n";
			break;
		}
		auto& units = mapDataList_[currentMapDataIndex_].units;
		if (currentUnitIndex_ < 0 || currentUnitIndex_ >= (int)units.size()) {
			debugText_ += "Error: Invalid currentUnitIndex_ for delete.\n";
			break;
		}
		units.erase(units.begin() + currentUnitIndex_);
		if (currentUnitIndex_ >= (int)units.size()) currentUnitIndex_ = (int)units.size() - 1;
		mapDataList_[currentMapDataIndex_].isSaved = false;
		break;
	}
	default:
		debugText_ += "Error: No Selection for delete.\n";
		break;
	}
	isDelete_ = false;
}

void MapMakingEditor::MapInfoLoadJson() {
	/// Compile タブの表示：選んでいる函數（無ければ MapMaker）のファイルの中身
	if (MapFunctionAsset* f = CurrentFunction()) {

		currentMapInfo_.jsonData = makerStore_.FunctionToJson(*f).dump(2);

	} else if (MapMakerAsset* m = CurrentMaker()) {

		currentMapInfo_.jsonData = makerStore_.MakerToJson(*m).dump(2);

	} else {
		currentMapInfo_.jsonData.clear();
	}
}

void MapMakingEditor::SyncUnitObject(std::unique_ptr<Object>& obj, const MapUnit& unit) {

	/// モデルが無い → プレビューしない
	if (unit.modelHandle < 0) {
		obj.reset();
		return;
	}

	/// まだ無い / モデルが変わった → 作り直す（CreateModelData は重いので必要な時だけ）
	if (!obj || obj->modelHandle_ != unit.modelHandle) {
		obj = std::make_unique<Object>();
		obj->IntObject(system_);
		if (unit.engineModel == EngineModelType::None) {
			obj->CreateModelData(unit.modelHandle);
		} else {
			obj->CreateDefaultData();            // 内蔵モデルは ModelData が無いので CreateModelData は使えない
			obj->modelHandle_ = unit.modelHandle;
		}
	}

	/// Transform / Material は値をコピーするだけなので毎フレームでOK（Detail の変更が即反映）
	obj->mainPosition.transform = unit.transform;

	for (int p = 0; p < (int)obj->objectParts_.size(); ++p) {
		MaterialConfig& mat = *obj->objectParts_[p].materialConfig;
		mat = unit.material;
		if (unit.material.useModelTexture && unit.engineModel == EngineModelType::None) {
			mat.textureHandle = system_->GetModelTextureHandle(unit.modelHandle, p);
		}
	}

}

void MapMakingEditor::FocusPreviewCamera(const MapUnit& unit) {
	const Vector3 target = unit.transform.translate;
	const float dist = 4.0f, height = 1.0f;
	previewCamPos_ = Vector3{ target.x, target.y + height, target.z - dist };
	previewCamRot_ = Vector3{ atan2f(height, dist), 0.0f, 0.0f };
}

bool MapMakingEditor::UpdateFreeCamera(Vector3& pos, Vector3& rot, float speed) {
	ImGuiIO& io = ImGui::GetIO();
	const bool hovered = ImGui::IsItemHovered();
	const bool active = ImGui::IsItemActive();
	if (!(hovered || active)) return false;

	bool focus = false;
	Vector3 move{ 0.0f, 0.0f, 0.0f };

	/// キーボード
	if (!io.WantTextInput) {
		const float step = 0.6f * speed * io.DeltaTime;
		if (ImGui::IsKeyDown(ImGuiKey_Q)) move.z += step;
		if (ImGui::IsKeyDown(ImGuiKey_E)) move.z -= step;
		if (ImGui::IsKeyDown(ImGuiKey_A)) move.x -= step;
		if (ImGui::IsKeyDown(ImGuiKey_D)) move.x += step;
		if (ImGui::IsKeyDown(ImGuiKey_W)) move.y += step;
		if (ImGui::IsKeyDown(ImGuiKey_S)) move.y -= step;
		if (ImGui::IsKeyPressed(ImGuiKey_R, false)) focus = true;
	}
	/// 右ドラッグ：視点回転
	if (active && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
		rot.x += io.MouseDelta.y * 0.005f;
		rot.y += io.MouseDelta.x * 0.005f;
		rot.x = std::clamp(rot.x, -1.55f, 1.55f);
	}
	/// 中ドラッグ：平行移動
	if (active && ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
		move.x += io.MouseDelta.x * -0.005f * speed;
		move.y += io.MouseDelta.y * 0.005f * speed;
	}
	/// ホイール：前後
	move.z += io.MouseWheel * 0.5f * speed;

	/// ローカル移動をカメラの向きでワールドに変換
	Matrix4x4 handle = MakeTranslateMatrix4x4(move) * MakeRotateMatrix4x4(rot);
	pos = pos + MakeTranslateVector3(handle);
	return focus;
}

void MapMakingEditor::ImGuiObjectPreview(MapData* data) {
	const bool valid = data && currentUnitIndex_ >= 0 && currentUnitIndex_ < (int)data->units.size();
	if (!valid) {
		previewObject_.reset();
		previewFocusIndex_ = -2;
		ImGui::TextDisabled(data ? "Select an object from Object List." : "Select a MapData from MapData List.");
		return;
	}

	MapUnit& unit = data->units[currentUnitIndex_];

	SyncUnitObject(unit);

	/// 対象が変わったらカメラを移す
	if (currentUnitIndex_ != previewFocusIndex_ || currentMapDataIndex_ != previewMapDataIndex_) {
		previewFocusIndex_ = currentUnitIndex_;
		previewMapDataIndex_ = currentMapDataIndex_;
		FocusPreviewCamera(unit);
	}

	if (!previewObject_) {
		ImGui::TextDisabled("This object has no model. Load a model in Object Detail.");
		return;
	}

	/// 表示サイズ：previewRT_ は 512x384（4:3）→ ウィンドウに収まる最大の 4:3 を中央に
	const ImVec2 avail = ImGui::GetContentRegionAvail();
	float w = avail.x;
	float h = w * 0.75f;
	if (h > avail.y) { h = avail.y; w = h / 0.75f; }
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - w) * 0.5f);

	const ImVec2 p = ImGui::GetCursorScreenPos();
	DrawEngine* de = system_->GetDrawEngine();

	ImGui::Image((ImTextureID)de->GetPreviewTextureID(), ImVec2(w, h));
	ImGui::SetCursorScreenPos(p);
	ImGui::InvisibleButton("##objectPreview", ImVec2(w, h),
		ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
	if (UpdateFreeCamera(previewCamPos_, previewCamRot_, 1.0f)) FocusPreviewCamera(unit);  // ← InvisibleButton の直後に呼ぶ

	/// 左上：物件名、左下：操作説明
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddText(ImVec2(p.x + 8.0f, p.y + 6.0f), IM_COL32(170, 180, 198, 255), unit.name.c_str());
	dl->AddText(ImVec2(p.x + 8.0f, p.y + h - 20.0f), IM_COL32(120, 130, 150, 255),
		"RMB: look   MMB: pan   Wheel: zoom   WASDQE: move   R: focus");

	/// DrawEngine に描画を申請（フレームの最後に previewRT_ へ描かれる）
	DrawEngine::PreviewRequest req;
	req.active = true;
	req.object = previewObject_.get();
	req.partIndex = -1;                              // 全パーツ
	req.view.view = Inverse(MakeAffineMatrix(Vector3{ 1.0f, 1.0f, 1.0f }, previewCamRot_, previewCamPos_));
	req.view.proj = MakePerspectiveFovMatrix(0.7f, 512.0f / 384.0f, 0.05f, 500.0f);
	req.view.position = previewCamPos_;
	de->SetPreviewRequest(req);
}

/// MapData の ID を変える + 開いているマップのマスも同じように入れ替える（見た目が変わらないように）
void MapMakingEditor::ChangeUnitId(MapData& data, int oldId, int newId) {
	if (newId < 0 || oldId == newId) return;
	data.ChangeId(oldId, newId);
	data.isSaved = false;

	for (auto& m : mapList_) {
		if (m.mapDataName != data.dataName) continue;
		bool touched = false;
		for (auto& row : m.tileMapData.cells) {
			for (Cell& c : row) {
				int& v = c.id;
				if (v == oldId) { v = newId; touched = true; } else if (v == newId) { v = oldId; touched = true; }
			}
		}
		if (touched) m.isSaved = false;
	}
	if (paintUnitId_ == oldId) paintUnitId_ = newId;
	else if (paintUnitId_ == newId) paintUnitId_ = oldId;
}

void MapMakingEditor::FocusMapCamera(const MapGrid& map, const Vector2& sp) {
	const float w = map.Width() * sp.x;
	const float h = map.Height() * sp.y;
	const float dist = (std::max)(w * 1.03f, h * 1.37f) * 1.05f + (std::max)(sp.x, sp.y);
	mapCamPos_ = Vector3{ w * 0.5f, h * 0.5f, -dist };
	mapCamRot_ = Vector3{ 0.0f, 0.0f, 0.0f };
}

void MapMakingEditor::ImGuiMapListWindow(ImVec2 size, ImVec2* outputSize, ImVec2 pos, ImVec2* outputPos, float colimenH) {
	SetNextWindowPosLocal(ImVec2(0, size.y + pos.y));
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, colimenH));      // MapData List + Object List と同じ高さ

	ImGui::Begin("Map List", nullptr, ImGuiWindowFlags_NoMove);
	ReadLeftPanelDrag(0.0f, 0.0f);

	const bool hasMap = currentMapIndex_ >= 0 && currentMapIndex_ < (int)mapList_.size();

	switch (ImGuiWidgets::ListToolbar()) {
	case ImGuiWidgets::ListButton::New: {
		MapInfo m{};
		m.tileMapData.name = "new_Map";
		if (newMapCounter_ != 0) m.tileMapData.name += "_" + std::to_string(newMapCounter_);
		newMapCounter_++;

		int w = kDefaultMapW, h = kDefaultMapH, blank = 0;
		if (currentMapDataIndex_ >= 0 && currentMapDataIndex_ < (int)mapDataList_.size()) {
			const MapData& d = mapDataList_[currentMapDataIndex_];      // 今選んでいる MapData を使う
			m.mapDataName = d.dataName;
			if (d.xSize > 0) w = d.xSize;
			if (d.ySize > 0) h = d.ySize;
			blank = d.blankId;
		}
		m.tileMapData.Resize(w, h, 0);
		if (hasMap) m.savePath = mapList_[currentMapIndex_].savePath;
		mapList_.push_back(m);
		SelectMap((int)mapList_.size() - 1);
		break;
	}
	case ImGuiWidgets::ListButton::Double:
		if (hasMap) {
			MapInfo copy = mapList_[currentMapIndex_];
			copy.tileMapData.name += "_copy";
			copy.isSaved = false;
			mapList_.push_back(copy);
			SelectMap((int)mapList_.size() - 1);
		} else debugText_ += "Error: No map selected for doubling.\n";
		break;

	case ImGuiWidgets::ListButton::Save: {
		if (!hasMap) { debugText_ += "Error: No map selected for save.\n"; break; }

		MapInfo& m = mapList_[currentMapIndex_];
		std::string path = m.savePath;

		if (path.empty()) path = FileManager::SaveFileDialog("CSV (*.csv)\0*.csv\0", "csv",
			FileManager::ToSafeFileName(m.tileMapData.name) + ".csv", "Save Map CSV");
		if (path.empty()) break;

		m.tileMapData.mapDataName = m.mapDataName;
		if (MapReader::WriteMapGrid(path, m.tileMapData)) {
			m.savePath = path;
			m.isSaved = true;
			debugText_ += "Map saved: " + path + "\n";
		} else {
			debugText_ += "Save Error: " + path + "\n";
		}

		break;
	}
	case ImGuiWidgets::ListButton::Load: {
		const std::string path = FileManager::OpenFileDialog("CSV (*.csv)\0*.csv\0", "Load Map CSV");
		if (path.empty()) break;

		MapInfo m{};
		MapGrid grid;
		if (!MapReader::ReadMapGrid(path, grid)) {
			debugText_ += "Load Error: " + path + "\n";
			break;
		}
		m.tileMapData = grid;
		m.tileMapData.name = std::filesystem::path(path).stem().string();

		/// csv に名前が無ければ、今選んでいる MapData を使う
		std::string dataName = grid.mapDataName;
		if (dataName.empty() && currentMapDataIndex_ >= 0 && currentMapDataIndex_ < (int)mapDataList_.size()) {
			dataName = mapDataList_[currentMapDataIndex_].dataName;
		}
		m.mapDataName = dataName;
		if (!dataName.empty() && !FindMapData(dataName)) {
			debugText_ += "Warning: MapData '" + dataName + "' is not loaded. Load it to see the map.\n";
		}
		m.savePath = path;
		m.isSaved = true;
		mapList_.push_back(m);
		SelectMap((int)mapList_.size() - 1);
		break;
	}
	case ImGuiWidgets::ListButton::Delete:
		doubleCheck_ = true;
		selectMode_ = SelectModeForMME::TileMap;
		break;
	default: break;
	}

	/// ファイルごとにまとめて表示（出てきた順）
	ImGui::BeginChild("MapList", ImVec2(0, ImGui::GetContentRegionAvail().y), true);
	std::vector<std::string> files;

	for (int i = 0; i < (int)mapList_.size(); ++i) {
		const MapInfo& m = mapList_[i];
		std::string label = m.tileMapData.name + (m.isSaved ? "" : " *");
		if (!m.mapDataName.empty()) label += "  [" + m.mapDataName + "]";
		ImGui::PushID(i);
		if (ImGui::Selectable(label.c_str(), currentMapIndex_ == i)) SelectMap(i);
		ImGui::PopID();
	}

	ImGui::EndChild();

	isMapDataSelected_ = false;          // 右側パネルは Map Detail を出す
	isMakerSelected_ = false;

	*outputPos = GetWindowPosLocal();
	*outputSize = ImGui::GetWindowSize();
	ImGui::End();
}

void MapMakingEditor::SelectMap(int index) {
	currentMapIndex_ = index;
	selectMode_ = SelectModeForMME::TileMap;
	const MapGrid& map = mapList_[index].tileMapData;
	mapResizeBuf_[0] = map.Width();
	mapResizeBuf_[1] = map.Height();
}

MapData* MapMakingEditor::FindMapData(const std::string& name) {
	for (auto& d : mapDataList_) if (d.dataName == name) return &d;
	return nullptr;
}

int MapMakingEditor::GetEngineModelHandle(EngineModelType type, const EngineModelParams& p) {
	const EngineModelParams def{};

	switch (type) {
	case EngineModelType::Plane:    return config::default_Plane_MeshBufferHandle_;
	case EngineModelType::Triangle: return config::default_Triangle_MeshBufferHandle_;
	case EngineModelType::Cube:     return config::default_Cube_MeshBufferHandle_;

	case EngineModelType::Sphere: {
		if (p.sphereLat == def.sphereLat && p.sphereLong == def.sphereLong) return config::default_Sphere_MeshBufferHandle_;
		const std::string key = "Sphere_" + std::to_string(p.sphereLat) + "_" + std::to_string(p.sphereLong);
		if (auto it = engineModelCache_.find(key); it != engineModelCache_.end()) return it->second;
		SphereBuildMaterial m;
		m.LatitudeSegments = p.sphereLat;
		m.LongitudeSegments = p.sphereLong;
		return engineModelCache_[key] = system_->CreateEngineModel(m);
	}
	case EngineModelType::Ring: {
		if (p.ringDivide == def.ringDivide && p.ringOuter == def.ringOuter && p.ringInner == def.ringInner)
			return config::default_Ring_MeshBufferHandle_;
		const std::string key = "Ring_" + std::to_string(p.ringDivide) + "_" + std::to_string(p.ringOuter) + "_" + std::to_string(p.ringInner);
		if (auto it = engineModelCache_.find(key); it != engineModelCache_.end()) return it->second;
		RingBuildMaterial m;
		m.Subdivision = p.ringDivide;
		m.OuterRadius = p.ringOuter;
		m.InnerRadius = p.ringInner;
		return engineModelCache_[key] = system_->GetResourceManager()->CreateEngineModel(m);   // kEngine に Ring 版が無い
	}
	case EngineModelType::Cylinder: {
		if (p.cylinderDivide == def.cylinderDivide && p.cylinderTop == def.cylinderTop &&
			p.cylinderBottom == def.cylinderBottom && p.cylinderHeight == def.cylinderHeight && !p.cylinderReverseY)
			return config::default_Cylinder_MeshBufferHandle_;
		const std::string key = "Cylinder_" + std::to_string(p.cylinderDivide) + "_" + std::to_string(p.cylinderTop) + "_" +
			std::to_string(p.cylinderBottom) + "_" + std::to_string(p.cylinderHeight) + "_" + std::to_string(p.cylinderReverseY);
		if (auto it = engineModelCache_.find(key); it != engineModelCache_.end()) return it->second;
		CylinderBuildMaterial m;
		m.Division = p.cylinderDivide;
		m.TopRadius = p.cylinderTop;
		m.BottomRadius = p.cylinderBottom;
		m.Height = p.cylinderHeight;
		m.isReverseY = p.cylinderReverseY;
		return engineModelCache_[key] = system_->CreateEngineModel(m);
	}
	default: return -1;
	}
}

void MapMakingEditor::ImGuiEngineModelWindow() {

	/// 予約されていたら開く（OpenPopup と BeginPopupModal は同じ ID スタックで呼ぶ必要がある）
	if (showEngineModelWindow_) {
		ImGui::OpenPopup("Engine Model");
		showEngineModelWindow_ = false;
	}

	if (!ImGui::BeginPopupModal("Engine Model", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		enginePreviewObject_.reset();          // 閉じている間はプレビュー用 Object も持たない
		return;
	}

	EngineModelParams& p = engineEditParams_;
	bool commit = false;                       // 入力を確定した（ドラッグを離した / Enter）

	/// ================= 左：種類と数値 ================= ///
	ImGui::BeginGroup();
	ImGui::SeparatorText("Model");
	for (const auto& [type, name] : EnumNameMap<EngineModelType>) {
		if (ImGui::RadioButton(name.c_str(), engineSelectType_ == type)) engineSelectType_ = type;
	}

	ImGui::SeparatorText("Parameters");
	ImGui::PushItemWidth(160.0f);
	switch (engineSelectType_) {
	case EngineModelType::Sphere:
		ImGui::DragInt("Latitude", &p.sphereLat, 1, 3, 128);       commit |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::DragInt("Longitude", &p.sphereLong, 1, 3, 128);     commit |= ImGui::IsItemDeactivatedAfterEdit();
		break;
	case EngineModelType::Ring:
		ImGui::DragInt("Divide", &p.ringDivide, 1, 3, 256);        commit |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::DragFloat("Outer", &p.ringOuter, 0.01f, 0.01f, 100.0f);         commit |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::DragFloat("Inner", &p.ringInner, 0.01f, 0.0f, p.ringOuter);     commit |= ImGui::IsItemDeactivatedAfterEdit();
		break;
	case EngineModelType::Cylinder:
		ImGui::DragInt("Divide", &p.cylinderDivide, 1, 3, 256);    commit |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::DragFloat("Top", &p.cylinderTop, 0.01f, 0.0f, 100.0f);          commit |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::DragFloat("Bottom", &p.cylinderBottom, 0.01f, 0.0f, 100.0f);    commit |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::DragFloat("Height", &p.cylinderHeight, 0.01f, 0.01f, 100.0f);   commit |= ImGui::IsItemDeactivatedAfterEdit();
		commit |= ImGui::Checkbox("Reverse Y", &p.cylinderReverseY);
		break;
	default:
		ImGui::TextDisabled("No parameters (engine default mesh).");
		break;
	}
	ImGui::PopItemWidth();
	if (ImGui::Button("Reset Parameters")) {
		p = EngineModelParams{};
		commit = true;
	}
	if (commit) enginePreviewParams_ = p;      // 確定した値だけをプレビュー・作成に使う
	ImGui::EndGroup();

	ImGui::SameLine();

	/// ================= 右：小さいプレビュー ================= ///
	ImGui::BeginGroup();
	const int handle = GetEngineModelHandle(engineSelectType_, enginePreviewParams_);

	/// モデルが変わったら作り直す（内蔵モデルは CreateModelData ではなく CreateDefaultData）
	if (!enginePreviewObject_ || enginePreviewObject_->modelHandle_ != handle) {
		enginePreviewObject_ = std::make_unique<Object>();
		enginePreviewObject_->IntObject(system_);
		enginePreviewObject_->CreateDefaultData();
		enginePreviewObject_->modelHandle_ = handle;
		enginePreviewObject_->objectParts_[0].materialConfig->textureHandle = config::default_White5x5_TextureHandle_;
		enginePreviewObject_->objectParts_[0].materialConfig->lightModelType = LightModelType::Lambert;
	}
	/// 片面しかないモデル（裏から見ると消える）は回さず、正面（-Z = カメラ側）を向けたまま
	const bool singleSided = (engineSelectType_ == EngineModelType::Plane || engineSelectType_ == EngineModelType::Ring);
	if (engineSelectType_ == EngineModelType::Ring) {
		enginePreviewObject_->mainPosition.transform.rotate.y = 0.0f;
	} else {
		enginePreviewObject_->mainPosition.transform.rotate.y += ImGui::GetIO().DeltaTime * 0.8f;
	}

	DrawEngine* de = system_->GetDrawEngine();
	ImGui::Image((ImTextureID)de->GetPreviewTextureID(), ImVec2(256.0f, 192.0f));

	const float dist = (engineSelectType_ == EngineModelType::Cylinder) ? 6.0f : 4.0f;
	const Vector3 camPos{ 0.0f, 1.5f, -dist };
	const Vector3 camRot{ atan2f(1.5f, dist), 0.0f, 0.0f };

	DrawEngine::PreviewRequest req;
	req.active = true;
	req.object = enginePreviewObject_.get();
	req.partIndex = -1;
	req.view.view = Inverse(MakeAffineMatrix(Vector3{ 1.0f, 1.0f, 1.0f }, camRot, camPos));
	req.view.proj = MakePerspectiveFovMatrix(0.7f, 512.0f / 384.0f, 0.05f, 500.0f);
	req.view.position = camPos;
	de->SetPreviewRequest(req);              // 中央プレビューより後に呼ばれるので、こちらが優先される
	ImGui::EndGroup();

	/// ================= 下：決定 / キャンセル ================= ///
	ImGui::Separator();
	if (ImGui::Button("Use", ImVec2(120.0f, 0.0f))) {
		enginePreviewParams_ = p;            // 確定前の入力も反映してから使う
		const bool valid = engineTargetMapData_ >= 0 && engineTargetMapData_ < (int)mapDataList_.size() &&
			engineTargetUnit_ >= 0 && engineTargetUnit_ < (int)mapDataList_[engineTargetMapData_].units.size();
		if (valid) {
			MapUnit& unit = mapDataList_[engineTargetMapData_].units[engineTargetUnit_];
			unit.modelHandle = GetEngineModelHandle(engineSelectType_, enginePreviewParams_);
			unit.engineModel = engineSelectType_;
			unit.engineParams = enginePreviewParams_;
			unit.material.useModelTexture = (unit.engineModel == EngineModelType::None);
			unit.material.textureHandle = config::default_White5x5_TextureHandle_;
			mapDataList_[engineTargetMapData_].isSaved = false;
		}
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();

}

std::string MapMakingEditor::GetModelPath(int modelHandle) const {
	auto& groups = system_->GetResourceManager()->modelGroupList_;
	if (modelHandle < 0 || modelHandle >= (int)groups.size()) return "";
	return groups[modelHandle]->GetFilePath();
}

nlohmann::json MapMakingEditor::UnitToJson(const MapUnit& u, const std::string& baseDir) const {
	nlohmann::json j;
	j["id"] = u.id;
	j["name"] = u.name;
	j["isDirectTile"] = u.isDirectTile;
	j["previewColor"] = JsonHelper::V4ToJson(u.previewColor);

	/// 種類の標識
	j["props"] = nlohmann::json::array();
	for (const auto& p : u.props) {
		if (p.name.empty()) continue;                                         // 名前の無い物は書かない
		j["props"].push_back({ { "name", p.name },{ "value", p.value },{ "autoAdd", p.autoAdd } });
	}

	nlohmann::json model;                       // handle は保存しない（起動ごとに変わる）
	if (u.engineModel != EngineModelType::None) {
		model["type"] = "engine";
		model["engine"] = GetEnumName(u.engineModel);
		model["params"] = EngineParamsToJson(u.engineParams);
	} else if (u.modelHandle >= 0) {
		model["type"] = "file";
		model["path"] = ToSavePath(GetModelPath(u.modelHandle), baseDir);
	} else {
		model["type"] = "none";
	}
	j["model"] = model;

	j["transform"] = JsonHelper::TransformToJson(u.transform);

	/// material は1回だけ作って、texture のパスを後から差し替える
	j["material"] = JsonHelper::MaterialConfigToJson(u.material, system_);
	if (u.material.useModelTexture) {
		j["material"]["textureHandle"] = "";                                  // モデル付属 → 持たない
	} else {
		j["material"]["textureHandle"] = ToSavePath(j["material"].value("textureHandle", std::string()), baseDir);
	}
	return j;
}

MapUnit MapMakingEditor::JsonToUnit(const nlohmann::json& j, const std::string& baseDir) {
	MapUnit u{};
	u.id = j.value("id", 1);
	u.name = j.value("name", std::string("NewUnit"));
	u.isDirectTile = j.value("isDirectTile", true);
	if (j.contains("previewColor")) u.previewColor = JsonHelper::JsonToV4(j["previewColor"]);
	/// 種類の標識（古いファイルには無い → 空のまま）
	for (const auto& pj : j.value("props", nlohmann::json::array())) {
		UnitProp p;
		p.name = pj.value("name", std::string());
		p.value = pj.value("value", 0.0f);
		p.autoAdd = pj.value("autoAdd", false);
		if (!p.name.empty()) u.props.push_back(p);
	}
	if (j.contains("transform"))    u.transform = JsonHelper::JsonToTransform(j["transform"]);
	bool texturePathEmpty = true;
	if (j.contains("material")) {
		nlohmann::json mat = j["material"];
		// 相対路径を元のパスに変換
		std::string texPath = FileManager::ResolveFrom(mat.value("textureHandle", std::string()), baseDir);
		mat["textureHandle"] = texPath;
		/// ファイルが無い texture を読むと TextureManager が assert で止まる → 空にして白で代用
		if (!texPath.empty() && !std::filesystem::exists(texPath)) {
			debugText_ += "Load Warning: texture not found " + texPath + "\n";
			mat["textureHandle"] = "";
			texPath.clear();
		}
		texturePathEmpty = texPath.empty();
		u.material = JsonHelper::JsonToMaterialConfig(mat, system_);
	}

	const nlohmann::json model = j.value("model", nlohmann::json::object());
	const std::string type = model.value("type", std::string("none"));

	if (type == "file") {
		const std::string path = FileManager::ResolveFrom(model.value("path", std::string()), baseDir);
		if (!path.empty()) {
			const int handle = system_->SetModelObj(path);
			if (system_->GetMutiModelNum(handle) > 0) u.modelHandle = handle;
			else debugText_ += "Load Warning: cannot load model " + path + "\n";
		}
	} else if (type == "engine") {
		const std::string engineName = model.value("engine", std::string());
		for (const auto& [t, name] : EnumNameMap<EngineModelType>) {
			if (name == engineName) u.engineModel = t;
		}
		u.engineParams = JsonToEngineParams(model.value("params", nlohmann::json::object()));
		if (u.engineModel != EngineModelType::None) u.modelHandle = GetEngineModelHandle(u.engineModel, u.engineParams);
	}

	/// texture の後始末
	if (u.material.useModelTexture && u.engineModel == EngineModelType::None && u.modelHandle >= 0) {
		u.material.textureHandle = system_->GetModelTextureHandle(u.modelHandle, 0);   // モデル付属を取り直す
	} else if (texturePathEmpty) {
		u.material.textureHandle = config::default_White5x5_TextureHandle_;           // パスが空だった → 白
	}
	return u;
}

nlohmann::json MapMakingEditor::MapDataToJson(const MapData& d, const std::string& baseDir) const {
	nlohmann::json j;
	j["kind"] = "MapData";
	j["version"] = kFileVersion;
	j["name"] = d.dataName;
	j["xSize"] = d.xSize;
	j["ySize"] = d.ySize;
	j["startX"] = d.startX;
	j["startY"] = d.startY;
	j["units"] = nlohmann::json::array();
	j["blankId"] = d.blankId;
	j["cellSpacing"] = { d.cellSpacing.x, d.cellSpacing.y };
	for (const auto& u : d.units) j["units"].push_back(UnitToJson(u, baseDir));
	return j;
}

MapData MapMakingEditor::JsonToMapData(const nlohmann::json& j, const std::string& baseDir) {
	MapData d{};
	d.dataName = j.value("name", std::string("new_MapData"));
	d.xSize = j.value("xSize", 0);
	d.ySize = j.value("ySize", 0);
	d.startX = j.value("startX", 0);
	d.startY = j.value("startY", 0);
	d.blankId = j.value("blankId", 0);
	if (j.contains("cellSpacing") && j["cellSpacing"].size() >= 2) {
		d.cellSpacing = { j["cellSpacing"][0].get<float>(), j["cellSpacing"][1].get<float>() };
	}
	for (const auto& uj : j.value("units", nlohmann::json::array())) d.units.push_back(JsonToUnit(uj, baseDir));
	d.SortUnitsById();
	d.isSaved = true;
	return d;
}

bool MapMakingEditor::SaveProject(const std::string& projectPath) {
	namespace fs = std::filesystem;
	CommitCode();

	const fs::path root = fs::path(projectPath).parent_path();
	std::error_code ec;
	fs::create_directories(root / "MapData", ec);
	if (ec) debugText_ += "Folder Error: " + ec.message() + "\n";

	nlohmann::json project;
	project["kind"] = "MapEditorProject";
	project["version"] = kFileVersion;
	project["mapData"] = nlohmann::json::array();
	project["relativePaths"] = useRelativePath_;

	std::set<std::string> usedData;

	for (auto& d : mapDataList_) {
		const std::string file = "MapData/" + MakeUniqueName(usedData, FileManager::ToSafeFileName(d.dataName)) + ".json";
		if (!WriteJsonFile((root / file).string(), MapDataToJson(d, (root / "MapData").string()))) {
			debugText_ += "Save Error: " + file + "\n";
			return false;
		}
		d.isSaved = true;
		project["mapData"].push_back(file);
	}

	fs::create_directories(root / "Maps", ec);
	project["maps"] = nlohmann::json::array();
	std::set<std::string> usedMap;
	for (auto& m : mapList_) {
		const std::string file = "Maps/" + MakeUniqueName(usedMap, FileManager::ToSafeFileName(m.tileMapData.name)) + ".csv";
		m.tileMapData.mapDataName = m.mapDataName;
		if (!MapReader::WriteMapGrid((root / file).string(), m.tileMapData)) {
			debugText_ += "Save Error: " + file + "\n";
			return false;
		}
		m.savePath = (root / file).string();
		m.isSaved = true;
		project["maps"].push_back(file);
	}

	/// MapMaker / Function / Variables（3 つのフォルダに 1 ファイルずつ。一覧は project に入る）
	makerStore_.SetRoot(root.string());
	const bool makerOk = makerStore_.WriteToProject(project);
	FlushStoreLog();
	if (!makerOk) return false;

	if (!WriteJsonFile(projectPath, project)) {
		debugText_ += "Save Error: " + projectPath + "\n";
		return false;
	}
	projectFilePath_ = projectPath;
	debugText_ += "Project saved: " + projectPath + "\n";
	return true;
}

bool MapMakingEditor::LoadProject(const std::string& projectPath) {
	namespace fs = std::filesystem;

	nlohmann::json project;
	if (!ReadJsonFile(projectPath, project) || project.value("kind", std::string()) != "MapEditorProject") {
		debugText_ += "Load Error: not a project file: " + projectPath + "\n";
		return false;
	}
	const fs::path root = fs::path(projectPath).parent_path();

	std::vector<MapData> datas;          // 一旦別の入れ物に（途中で失敗しても今のデータを壊さない）
	std::vector<MapInfo> maps;

	for (const auto& f : project.value("maps", nlohmann::json::array())) {
		const std::string full = (root / f.get<std::string>()).string();
		MapInfo m{};
		MapGrid grid;
		if (MapReader::ReadMapGrid(full, grid)) {
			m.tileMapData = grid;
			m.mapDataName = grid.mapDataName;
			m.savePath = full;
			m.isSaved = true;
			maps.push_back(std::move(m));
		} else {
			debugText_ += "Load Warning: cannot read " + full + "\n";
		}
	}
	for (const auto& f : project.value("mapData", nlohmann::json::array())) {
		const std::string file = f.get<std::string>();
		nlohmann::json j;
		if (ReadJsonFile((root / file).string(), j)) datas.push_back(JsonToMapData(j, (root / "MapData").string()));
		else debugText_ += "Load Warning: cannot read " + file + "\n";
	}
	/// MapMaker → Function → Variables（ここも一旦別の入れ物に）
	MapMakerStore store;
	store.SetRoot(root.string());
	store.ReadFromProject(project);
	for (const auto& l : store.Log()) debugText_ += l + "\n";
	store.Log().clear();

	mapDataList_ = std::move(datas);
	makerStore_ = std::move(store);
	mapList_ = std::move(maps);									 // mapDataList_ / makerStore_ と一緒に入れ替え
	ResetEditingState();
	if (const auto makers = makerStore_.MakerHandles(); !makers.empty()) SelectMaker(makers.front());
	useRelativePath_ = project.value("relativePaths", true);     // 古いプロジェクトは相対

	projectFilePath_ = projectPath;
	debugText_ += "Project loaded: " + projectPath + "\n";
	return true;
}

bool MapMakingEditor::SaveProjectAs() {
	const std::string path = FileManager::SaveFileDialog(kProjectFilter, "mmproj", "project.mmproj", "Save Project (choose folder)");
	if (path.empty()) return false;          // キャンセル
	return SaveProject(path);
}

/// ====================== 新規・未保存確認 ====================== ///

void MapMakingEditor::ResetEditingState() {
	currentMapIndex_ = -1;
	currentMapDataIndex_ = -1;
	currentUnitIndex_ = -1;
	currentMakerIndex_ = -1;
	currentFunctionSlot_ = -1;
	currentVariableIndex_ = -1;
	codeingText_.clear();
	previewObject_.reset();
	selectMode_ = SelectModeForMME::None;
}

void MapMakingEditor::NewProject() {
	mapList_.clear();
	mapDataList_.clear();
	makerStore_.Clear();
	makerStore_.SetRoot("");           // まだ保存先が無い
	ResetEditingState();

	projectFilePath_.clear();          // まだどこにも保存していない → 次の Save は Save As
	useRelativePath_ = true;
	debugText_ += "New project\n";
}

bool MapMakingEditor::HasUnsavedChanges() const {
	for (const auto& m : mapList_)      if (!m.isSaved)					    return true;
	for (const auto& d : mapDataList_)  if (!d.isSaved)					    return true;
	if (makerStore_.HasUnsaved())       return true;
	return false;
}

void MapMakingEditor::RequestAction(PendingAction action, const std::string& path) {
	pendingAction_ = action;
	pendingLoadPath_ = path;

	if (HasUnsavedChanges()) {
		showUnsavedWindow_ = true;     // 確認してから（OpenPopup は外側で）
	} else {
		RunPendingAction();            // 未保存なし → すぐ
	}
}

void MapMakingEditor::RunPendingAction() {
	switch (pendingAction_) {
	case PendingAction::NewProject:  NewProject(); break;
	case PendingAction::LoadProject: LoadProject(pendingLoadPath_); break;
	default: break;
	}
	pendingAction_ = PendingAction::None;
	pendingLoadPath_.clear();
}

void MapMakingEditor::ImGuiUnsavedWindow() {
	/// 予約されていたら開く（OpenPopup と BeginPopupModal は同じ ID スタックで呼ぶ）
	if (showUnsavedWindow_) {
		ImGui::OpenPopup("Unsaved Changes");
		showUnsavedWindow_ = false;
	}

	if (!ImGui::BeginPopupModal("Unsaved Changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

	ImGui::Text("Thers is un saved changes。");
	ImGui::Text("Do you want to save them?");
	ImGui::Separator();

	if (ImGui::Button("Save", ImVec2(100, 0))) {
		/// 保存できた時だけ続行（Save As でキャンセルしたら中止）
		const bool saved = projectFilePath_.empty() ? SaveProjectAs() : SaveProject(projectFilePath_);
		if (saved) RunPendingAction();
		else pendingAction_ = PendingAction::None;
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Discard", ImVec2(100, 0))) {
		RunPendingAction();            // 保存せずに続行
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel", ImVec2(100, 0))) {
		pendingAction_ = PendingAction::None;
		pendingLoadPath_.clear();
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
}

std::string MapMakingEditor::ToSavePath(const std::string& path, const std::string& baseDir) const {
	return useRelativePath_ ? FileManager::MakeRelativeTo(path, baseDir)
		: FileManager::ToAbsolutePath(path);
}

void MapMakingEditor::ImGuiLeftMenuBar() {

	ImGuiIO& io = ImGui::GetIO();

	float selectorH = menuBarHeight_;
	float lineH = ImGui::GetTextLineHeightWithSpacing();
	float titleH = ImGui::GetFrameHeight();

	float templateLines = 1;
	float templateH = templateLines * lineH + 20.0f + titleH;

	float selectorPosY = menuBarHeight_;
	float templatePosY = io.DisplaySize.y - templateH;

	ImVec2 w1Pos{};
	ImVec2 w1Size{};

	/// =========================
	/// 1. Mode Selector
	/// =========================
	SetNextWindowPosLocal(ImVec2(0, selectorPosY));
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, selectorH));

	ImGui::Begin("##LeftSelector",
		nullptr,
		ImGuiWindowFlags_NoTitleBar |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoCollapse);

	if (ImGui::Selectable("MakerEditor", modeEditing_ == 0, 0, ImVec2(80, selectorH - 4)))
		modeEditing_ = 0;
	ImGui::SameLine();
	if (ImGui::Selectable("RoomEditor", modeEditing_ == 1, 0, ImVec2(80, selectorH - 4)))
		modeEditing_ = 1;
	ImGui::SameLine();
	if (ImGui::Selectable("MapGenerator", modeEditing_ == 2, 0, ImVec2(80, selectorH - 4)))
		modeEditing_ = 2;
	ImGui::SameLine();

	w1Pos = GetWindowPosLocal();
	w1Size = ImGui::GetWindowSize();

	ImGui::End();

	/// =========================
	/// 2. Combo MapData \ MapMaker（補償用選擇器）
	/// =========================
	float window2Y = w1Pos.y + w1Size.y;
	ImVec2 w2Pos;
	ImVec2 w2Size;

	SetNextWindowPosLocal(ImVec2(0, window2Y));
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, 0)); // AutoResize

	isMapDataWindowOpen_ = ImGui::Begin("##LeftDataSelector",
		nullptr,
		ImGuiWindowFlags_NoTitleBar |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::SetNextItemWidth(leftInspectorWidth_ - 20);

	/// ------------------------------------------------------------
	/// 如果 Tag 選的是 MapData → 這裡顯示 MapMaker 的 list
	/// ------------------------------------------------------------
	if (!IsGeneratorMode() && selectModeForLeftData_ == SelectModeForLeftData::MapData) {
		// 目前選擇的 MapMaker 名稱
		const char* preview = "None";
		if (MapMakerAsset* cm = CurrentMaker()) {
			preview = cm->name.c_str();
		}

		if (ImGui::BeginCombo("##MakerSelector", preview)) {
			for (int h : makerStore_.MakerHandles()) {
				ImGui::PushID(h);
				if (ImGui::Selectable(makerStore_.GetMaker(h)->name.c_str(), currentMakerIndex_ == h)) {
					SelectMaker(h);
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
	} else {
		/// ------------------------------------------------------------
		/// 如果 Tag 選的是 MapMaker → 這裡顯示 MapData 的 list
		/// ------------------------------------------------------------
		const char* preview = "None";
		if (currentMapDataIndex_ >= 0 && currentMapDataIndex_ < mapDataList_.size())
			preview = mapDataList_[currentMapDataIndex_].dataName.c_str();

		if (ImGui::BeginCombo("##DataSelector", preview)) {
			for (int i = 0; i < mapDataList_.size(); i++) {
				auto& data = mapDataList_[i];
				bool selected = (currentMapDataIndex_ == i);

				if (ImGui::Selectable(data.dataName.c_str(), selected)) {
					currentMapDataIndex_ = i;
					// 同樣不改 selectModeForLeftData_
					// 因為 Tag 決定下方視窗顯示 MapMaker
				}
			}
			ImGui::EndCombo();
		}
	}

	w2Pos = GetWindowPosLocal();
	w2Size = ImGui::GetWindowSize();

	ImGui::End();


	/// =========================
	/// Tag 控制視窗（無標題）
	/// =========================

	ImVec2 wTPos;
	ImVec2 wTSize;

	SetNextWindowPosLocal(ImVec2(0, w2Pos.y + w2Size.y));   // 放在 Mode Selector 下方
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, 0));

	ImGui::Begin("##TagController",
		nullptr,
		ImGuiWindowFlags_NoTitleBar |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_AlwaysAutoResize |
		ImGuiWindowFlags_NoCollapse);

	if (IsGeneratorMode()) {
		if (ImGui::BeginTabBar("LeftTagBarGen")) {
			if (ImGui::BeginTabItem("MapData")) {
				selectModeForLeftData_ = SelectModeForLeftData::MapData;
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("MapList")) {
				selectModeForLeftData_ = SelectModeForLeftData::MapList;
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
	} else if (ImGui::BeginTabBar("LeftTagBar")) {
		if (ImGui::BeginTabItem("MapMaker")) {
			selectModeForLeftData_ = SelectModeForLeftData::MapMaker;
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("MapData")) {
			selectModeForLeftData_ = SelectModeForLeftData::MapData;
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}

	wTPos = GetWindowPosLocal();
	wTSize = ImGui::GetWindowSize();

	ImGui::End();


	ImVec2 w4Pos;
	ImVec2 w4Size;

	//float colimenH = (io.DisplaySize.y - wTSize.y - selectorH - templateH - titleH * 2);
	float colimenH = (io.DisplaySize.y - templateH - wTPos.y - wTSize.y);

	if (selectModeForLeftData_ == SelectModeForLeftData::MapData) {
		ImGuiMapDataWindow(wTPos, &w4Pos, wTSize, &w4Size, colimenH);
	} else if (selectModeForLeftData_ == SelectModeForLeftData::MapMaker) {
		ImGuiMapMakerWindow(wTPos, &w4Pos, wTSize, &w4Size, colimenH);
	} else if (selectModeForLeftData_ == SelectModeForLeftData::MapList) {
		ImGuiMapListWindow(wTPos, &w4Pos, wTSize, &w4Size, colimenH);
	}


	// =========================
	// 4. Template Info（獨立視窗）
	// =========================

	if (isMapDataSelected_ == 0 && isMakerSelected_ == 0 && isVariableSelected_ == 0) {
		templatePosY = w4Pos.y + w4Size.y;
		templateH = io.DisplaySize.y - templatePosY;
	}
	SetNextWindowPosLocal(ImVec2(0, templatePosY));
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, templateH));

	ImGui::Begin("Engine Info",
		nullptr,
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoCollapse);

	ImGui::Text("Fps/s: %.2f", system_->GetFPSPerSecond());

	ImGui::End();
}


void MapMakingEditor::ImGuiMapDataWindow(ImVec2 size, ImVec2* outputSize, ImVec2 pos, ImVec2* outputPos, float colimenH) {

	float windowY = size.y + pos.y;
	ImVec2 wSize;
	ImVec2 wPos;

	const float upperH = colimenH * leftUpperRatio_;
	const float lowerH = colimenH - upperH;

	float titleH = ImGui::GetFrameHeight();

	SetNextWindowPosLocal(ImVec2(0, windowY));
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, upperH));

	isMapMakerWindowOpen_ = ImGui::Begin("MapData List",
		nullptr,
		ImGuiWindowFlags_NoMove);
	ReadLeftPanelDrag(upperH, colimenH, &leftUpperRatio_);

	if (ImGuiWidgets::WrapButton("New", true)) {
		MapData newData{};
		newData.dataName = "new_MapData";
		if (newMapDataCounter_ != 0) newData.dataName += "_" + std::to_string(newMapDataCounter_);
		newMapDataCounter_++;
		mapDataList_.push_back(newData);
		currentMapDataIndex_ = (int)mapDataList_.size() - 1;
		currentUnitIndex_ = -1;
	}

	/// Double
	if (ImGuiWidgets::WrapButton("Double")) {
		if (isMapDataSelected_) {
			MapData copy = mapDataList_[currentMapDataIndex_];
			copy.dataName += "_copy";
			copy.isSaved = false;
			mapDataList_.push_back(copy);
		} else {
			debugText_ += "Error: No MapData selected for doubling.\n";
		}
	}

	/// Save
	if (ImGuiWidgets::WrapButton("Save")) {
		if (isMapDataSelected_) {
			MapData& d = mapDataList_[currentMapDataIndex_];
			const std::string path = FileManager::SaveFileDialog(kJsonFilter, "json",
				FileManager::ToSafeFileName(d.dataName) + ".json", "Save MapData");
			if (!path.empty()) {
				const std::string baseDir = std::filesystem::path(path).parent_path().string();
				if (WriteJsonFile(path, MapDataToJson(d, baseDir))) d.isSaved = true;
				else debugText_ += "Save Error: " + path + "\n";
			}
		} else {
			debugText_ += "Error: No MapData selected for save.\n";
		}
	}

	/// Load
	if (ImGuiWidgets::WrapButton("Load")) {
		const std::string path = FileManager::OpenFileDialog(kJsonFilter, "Load MapData");
		nlohmann::json j;
		if (!path.empty()) {
			if (ReadJsonFile(path, j) && j.value("kind", std::string()) == "MapData") {
				const std::string baseDir = std::filesystem::path(path).parent_path().string();
				mapDataList_.push_back(JsonToMapData(j, baseDir));
				currentMapDataIndex_ = (int)mapDataList_.size() - 1;
				currentUnitIndex_ = -1;
				selectMode_ = SelectModeForMME::MapData;
			} else {
				debugText_ += "Load Error: not a MapData file: " + path + "\n";
			}
		}
	}

	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.60f, 0.20f, 0.20f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.80f, 0.30f, 0.30f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.40f, 0.10f, 0.10f, 1.0f));
	if (ImGuiWidgets::WrapButton("Delete")) {
		doubleCheck_ = true;
		selectMode_ = SelectModeForMME::MapData;
	}
	ImGui::PopStyleColor(3);

	ImGui::BeginChild("MapDataList", ImVec2(0, ImGui::GetContentRegionAvail().y), true);
	for (int i = 0; i < (int)mapDataList_.size(); i++) {
		auto& data = mapDataList_[i];
		std::string label = data.dataName + (data.isSaved ? "" : " *");

		ImGui::PushID(i);
		if (ImGui::Selectable(label.c_str(), currentMapDataIndex_ == i)) {
			if (currentMapDataIndex_ != i) currentUnitIndex_ = -1;   // 別の MapData に移ったら物件選択を解除
			currentMapDataIndex_ = i;
			selectMode_ = SelectModeForMME::MapData;
		}
		ImGui::PopID();
	}
	ImGui::EndChild();

	/// 右側パネルの表示切り替え用
	isMapDataSelected_ = (currentMapDataIndex_ >= 0 && currentMapDataIndex_ < (int)mapDataList_.size());
	isMakerSelected_ = false;

	wPos = GetWindowPosLocal();
	wSize = ImGui::GetWindowSize();

	ImGui::End();


	// =========================
	// 4. Variable List（獨立視窗）
	// =========================

	float window2Y = wPos.y + wSize.y;

	SetNextWindowPosLocal(ImVec2(0, window2Y));
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, lowerH));

	isVariablesWindowOpen_ = ImGui::Begin("Object List",
		nullptr,
		ImGuiWindowFlags_NoMove);
	ReadLeftPanelDrag(0.0f, 0.0f);

	MapData* data = isMapDataSelected_ ? &mapDataList_[currentMapDataIndex_] : nullptr;
	const bool hasUnit = data && currentUnitIndex_ >= 0 && currentUnitIndex_ < (int)data->units.size();

	/// New
	if (ImGuiWidgets::WrapButton("New", true)) {
		if (data) {
			MapUnit unit{};
			unit.id = data->NextUnitId();
			unit.name = "NewUnit" + std::to_string(unit.id);
			data->units.push_back(unit);
			currentUnitIndex_ = (int)data->units.size() - 1;
			data->isSaved = false;
			data->SortUnitsById(&currentUnitIndex_);
		} else {
			debugText_ += "Error: No MapData selected for adding unit.\n";
		}
	}

	/// Double
	if (ImGuiWidgets::WrapButton("Double")) {
		if (hasUnit) {
			MapUnit copy = data->units[currentUnitIndex_];
			copy.id = data->NextUnitId();        // 代號は重複させない
			copy.name += "_copy";
			data->units.push_back(copy);
			data->isSaved = false;
			data->SortUnitsById(&currentUnitIndex_);
		} else {
			debugText_ += "Error: No unit selected for doubling.\n";
		}
	}

	/// Save
	if (ImGuiWidgets::WrapButton("Save")) {
		if (hasUnit) {
			const MapUnit& u = data->units[currentUnitIndex_];
			const std::string path = FileManager::SaveFileDialog(kJsonFilter, "json",
				FileManager::ToSafeFileName(u.name) + ".json", "Save Object");
			if (!path.empty()) {
				nlohmann::json j = UnitToJson(u, std::filesystem::path(path).parent_path().string());
				j["kind"] = "MapObject";
				j["version"] = kFileVersion;
				if (!WriteJsonFile(path, j)) debugText_ += "Save Error: " + path + "\n";
			}
		} else {
			debugText_ += "Error: No object selected for save.\n";
		}
	}

	/// Load（選択中の MapData に追加、代號は振り直す）
	if (ImGuiWidgets::WrapButton("Load")) {
		if (data) {
			const std::string path = FileManager::OpenFileDialog(kJsonFilter, "Load Object");
			nlohmann::json j;
			if (!path.empty()) {
				if (ReadJsonFile(path, j) && j.value("kind", std::string()) == "MapObject") {
					const std::string baseDir = std::filesystem::path(path).parent_path().string();
					MapUnit unit = JsonToUnit(j, baseDir);
					unit.id = data->NextUnitId();
					data->units.push_back(unit);
					currentUnitIndex_ = (int)data->units.size() - 1;
					data->isSaved = false;
					data->SortUnitsById(&currentUnitIndex_);
				} else {
					debugText_ += "Load Error: not an Object file: " + path + "\n";
				}
			}
		} else {
			debugText_ += "Error: No MapData selected for loading object.\n";
		}
	}

	if (ImGuiWidgets::WrapButton("Sort")) {
		if (data && data->SortUnitsById(&currentUnitIndex_)) data->isSaved = false;
	}

	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.60f, 0.20f, 0.20f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.80f, 0.30f, 0.30f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.40f, 0.10f, 0.10f, 1.0f));
	if (ImGuiWidgets::WrapButton("Delete")) {
		if (currentUnitIndex_ == kBlankUnitIndex) {
			debugText_ += "Blank cannot be deleted.\n";
		} else {
			doubleCheck_ = true;
			selectMode_ = SelectModeForMME::MapUnit;
		}
	}
	ImGui::PopStyleColor(3);

	ImGui::BeginChild("UnitList", ImVec2(0, ImGui::GetContentRegionAvail().y), true);
	if (data) {
		const std::string blankLabel = "[" + std::to_string(data->blankId) + "] Blank";
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		if (ImGui::Selectable(blankLabel.c_str(), currentUnitIndex_ == kBlankUnitIndex)) {
			currentUnitIndex_ = kBlankUnitIndex;
			selectMode_ = SelectModeForMME::MapUnit;
		}
		ImGui::PopStyleColor();
		ImGui::Separator();
		for (int i = 0; i < (int)data->units.size(); i++) {
			const MapUnit& u = data->units[i];
			std::string label = "[" + std::to_string(u.id) + "] " + u.name + (u.isDirectTile ? "" : "  (Logic)");

			ImGui::PushID(i);
			if (ImGui::Selectable(label.c_str(), currentUnitIndex_ == i)) {
				currentUnitIndex_ = i;
				selectMode_ = SelectModeForMME::MapUnit;
			}
			ImGui::PopID();
		}
	} else {
		ImGui::TextDisabled("Select a MapData first.");
	}
	ImGui::EndChild();


	*outputPos = GetWindowPosLocal();
	*outputSize = ImGui::GetWindowSize();

	ImGui::End();
}

void MapMakingEditor::ImGuiMapMakerWindow(ImVec2 size, ImVec2* outputSize, ImVec2 pos, ImVec2* outputPos, float colimenH) {

	float windowY = size.y + pos.y;
	ImVec2 wSize;
	ImVec2 wPos;

	const float upperH = colimenH * leftUpperRatio_;                        // MapMaker List
	const float midH = colimenH * leftMidRatio_;                          // Function List
	const float lowerH = (std::max)(60.0f, colimenH - upperH - midH);        // Variables List

	// =========================
	// MapMaker List（函數の並べ方 = 地図の作り方）
	// =========================
	SetNextWindowPosLocal(ImVec2(0, windowY));
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, upperH));

	isMapMakerWindowOpen_ = ImGui::Begin("MapMaker List",
		nullptr,
		ImGuiWindowFlags_NoMove);
	ReadLeftPanelDrag(upperH, colimenH, &leftUpperRatio_);

	if (ImGuiWidgets::WrapButton("New", true)) {
		std::string newName = "new_MapMakerData";
		if (newMapMakerDataCounter_ != 0) newName += "_" + std::to_string(newMapMakerDataCounter_);
		newMapMakerDataCounter_++;
		SelectMaker(makerStore_.CreateMaker(newName));
		selectMode_ = SelectModeForMME::MapMaker;
	}

	/// Double：MapMaker のコピー（函數は同じものを共有したまま）
	if (ImGuiWidgets::WrapButton("Double")) {
		if (CurrentMaker()) SelectMaker(makerStore_.DuplicateMaker(currentMakerIndex_));
		else debugText_ += "Error: No MapMaker selected for doubling.\n";
	}

	/// Save：プロジェクトごと（MapMaker / Function / Variables はつながっているので一緒に保存）
	if (ImGuiWidgets::WrapButton("Save")) {
		CommitCode();
		if (projectFilePath_.empty()) SaveProjectAs();
		else SaveProject(projectFilePath_);
	}

	/// Load
	if (ImGuiWidgets::WrapButton("Load")) {
		const std::string path = FileManager::OpenFileDialog(kJsonFilter, "Load MapMaker");
		if (!path.empty()) {
			const std::string path = FileManager::OpenFileDialog(kJsonFilter, "Load MapMaker");
			const std::string rel = path.empty() ? std::string() : ToProjectRelative(path);
			if (!rel.empty()) {
				const int h = makerStore_.LoadMaker(rel);
				FlushStoreLog();
				if (h >= 0) {
					SelectMaker(h);
					selectMode_ = SelectModeForMME::MapMaker;
				}
			}
		}
	}

	if (ImGuiWidgets::RedButton("Delete")) {
		doubleCheck_ = true;
		selectMode_ = SelectModeForMME::MapMaker;
	}

	ImGui::BeginChild("GeneratorList", ImVec2(0, ImGui::GetContentRegionAvail().y), true);
	for (int h : makerStore_.MakerHandles()) {
		const MapMakerAsset* mk = makerStore_.GetMaker(h);
		ImGui::PushID(h);
		const std::string label = mk->name + (mk->isSaved ? "" : " *");
		if (ImGui::Selectable(label.c_str(), currentMakerIndex_ == h)) {
			SelectMaker(h);
			selectMode_ = SelectModeForMME::MapMaker;
		}
		ImGui::PopID();
	}
	ImGui::EndChild();

	isMakerSelected_ = (CurrentMaker() != nullptr);
	isMapDataSelected_ = false;

	wPos = GetWindowPosLocal();
	wSize = ImGui::GetWindowSize();
	ImGui::End();

	// =========================
	// Function List（この MapMaker の実行順。Function は他の MapMaker と共有できる）
	// =========================

	SetNextWindowPosLocal(ImVec2(0, wPos.y + wSize.y));
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, midH));
	ImGui::Begin("Function List", nullptr, ImGuiWindowFlags_NoMove);
	ReadLeftPanelDrag(midH, colimenH, &leftMidRatio_);

	if (MapMakerAsset* maker = CurrentMaker()) {
		auto& slots = maker->functions;
		const int cur = currentFunctionSlot_;
		const bool hasCur = cur >= 0 && cur < (int)slots.size();
		const int insertAt = hasCur ? cur + 1 : (int)slots.size();   // 選んでいる所のすぐ下（無ければ最後）

		/// New：空の Function か、Preset から作る（コピー。直しても Preset は変わらない）
		if (ImGuiWidgets::WrapButton("New", true)) ImGui::OpenPopup("NewFunction");
		if (ImGui::BeginPopup("NewFunction")) {
			int made = -1;
			if (ImGui::Selectable("(Empty)")) made = makerStore_.CreateFunction("Function" + std::to_string(slots.size()));

			ImGui::SeparatorText("Preset");
			if (functionPresets_.empty()) ImGui::TextDisabled("(none in %s)", kPresetFolder);
			for (size_t p = 0; p < functionPresets_.size(); ++p) {
				const FunctionPreset& pr = functionPresets_[p];
				ImGui::PushID(static_cast<int>(p));
				if (ImGui::Selectable(pr.name.c_str())) {
					/// 同じ名前があれば _2, _3 ...
					std::string name = pr.name;
					for (int n = 2; makerStore_.FindFunction(name) >= 0; ++n) name = pr.name + "_" + std::to_string(n);
					made = makerStore_.CreateFunction(name);
					makerStore_.SetFunctionCode(made, pr.code);   // コンパイルもここで
				}
				ImGui::PopID();
			}
			ImGui::Separator();
			if (ImGui::Selectable("Reload Presets", false, ImGuiSelectableFlags_DontClosePopups)) LoadFunctionPresets();

			if (made >= 0) {
				slots.insert(slots.begin() + insertAt, MapMakerAsset::Entry{ made, true });
				maker->isSaved = false;
				SelectFunctionSlot(insertAt);                  // code 欄に中身が出る
			}
			ImGui::EndPopup();
		}

		/// Add：既にある Function を入れる（共有。直すと使っている全部の MapMaker に効く）
		if (ImGuiWidgets::WrapButton("Add")) ImGui::OpenPopup("AddFunction");
		if (ImGui::BeginPopup("AddFunction")) {
			for (int fh : makerStore_.FunctionHandles()) {
				const MapFunctionAsset* f = makerStore_.GetFunction(fh);
				ImGui::PushID(fh);
				if (ImGui::Selectable((f->name + "  (" + f->path + ")").c_str())) {
					slots.insert(slots.begin() + insertAt, MapMakerAsset::Entry{ fh, true });
					maker->isSaved = false;
					SelectFunctionSlot(insertAt);

				}
				ImGui::PopID();

			}
			ImGui::EndPopup();
		}

		/// Load：Function ファイルを読んで、選んでいる所の下に入れる（読み込み済みなら同じもの = 共有）
		if (ImGuiWidgets::WrapButton("Load")) {
			const std::string path = FileManager::OpenFileDialog(kJsonFilter, "Load Function");
			const std::string rel = path.empty() ? std::string() : ToProjectRelative(path);
			if (!rel.empty()) {
				const int fh = makerStore_.LoadFunction(rel);   // 使っている Variables も一緒に読む
				FlushStoreLog();
				if (fh >= 0) {
					slots.insert(slots.begin() + insertAt, MapMakerAsset::Entry{ fh, true });
					maker->isSaved = false;
					SelectFunctionSlot(insertAt);
				}
			}
		}

		/// Double：コピーを新しいファイルとして作る（元とは別物になる）
		if (ImGuiWidgets::WrapButton("Double") && hasCur) {
			CommitCode();
			const int fh = makerStore_.DuplicateFunction(slots[cur].functionHandle);
			slots.insert(slots.begin() + cur + 1, MapMakerAsset::Entry{ fh, true });
			maker->isSaved = false;
			SelectFunctionSlot(cur + 1);

		}

		/// Up / Down：実行順を入れ替え（選択も付いていく）
		if (ImGuiWidgets::WrapButton("Up") && hasCur && cur > 0) {
			CommitCode();
			std::swap(slots[cur], slots[cur - 1]);
			currentFunctionSlot_ = cur - 1;
			maker->isSaved = false;

		}
		if (ImGuiWidgets::WrapButton("Down") && hasCur && cur + 1 < (int)slots.size()) {
			CommitCode();
			std::swap(slots[cur], slots[cur + 1]);
			currentFunctionSlot_ = cur + 1;
			maker->isSaved = false;

		}

		/// Remove：この MapMaker から外すだけ（Function ファイルは残る。他の MapMaker は使い続ける）
		if (ImGuiWidgets::RedButton("Remove") && hasCur) {
			CommitCode();
			slots.erase(slots.begin() + cur);
			maker->isSaved = false;
			currentFunctionSlot_ = -1;                       // 外した函數に腳本を書き戻さないように
			SelectFunctionSlot((std::min)(cur, (int)slots.size() - 1));

		}

		ImGui::Separator();

		for (int i = 0; i < (int)slots.size(); ++i) {
			const MapFunctionAsset* f = makerStore_.GetFunction(slots[i].functionHandle);
			if (!f) continue;
			ImGui::PushID(i);
			/// ON/OFF + 実行順の番号 + 名前（OFF は灰色）
			if (ImGui::Checkbox("##on", &slots[i].enabled)) maker->isSaved = false;
			ImGui::SameLine();
			if (!slots[i].enabled) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
			/// 2 個以上の MapMaker で使われている = 共有中（直すと全部に効く）
			const int users = (int)makerStore_.MakersUsingFunction(slots[i].functionHandle).size();
			std::string label = std::to_string(i + 1) + ". " + f->name + (f->isSaved ? "" : " *");
			if (users > 1) label += "  [shared x" + std::to_string(users) + "]";
			if (ImGui::Selectable(label.c_str(), i == currentFunctionSlot_)) SelectFunctionSlot(i);
			if (!slots[i].enabled) ImGui::PopStyleColor();
			ImGui::PopID();
		}
	} else {
		ImGui::TextDisabled("No MapMaker selected.");
	}

	wPos = GetWindowPosLocal();
	wSize = ImGui::GetWindowSize();
	ImGui::End();

	// =========================
	// Variables List（この MapMaker の設定。全部の函數が同じものを読む）
	// =========================

	SetNextWindowPosLocal(ImVec2(0, wPos.y + wSize.y));
	ImGui::SetNextWindowSize(ImVec2(leftInspectorWidth_, isMapMakerWindowOpen_ ? lowerH : colimenH));

	isVariablesWindowOpen_ = ImGui::Begin("Variables List",
		nullptr,
		ImGuiWindowFlags_NoMove);
	ReadLeftPanelDrag(0.0f, 0.0f);

	if (MapVariablesAsset* vs = CurrentVariables()) {
		/// 選択中の番号が範囲外にならないように
		currentVariableIndex_ = (std::min)(currentVariableIndex_, (int)vs->vars.variableList.size() - 1);

		/// New：Variables が無ければ New の時に作る（ImGuiNewVariablesWindow）
		if (ImGuiWidgets::WrapButton("New", true)) showNewVariablesWindow_ = true;

		/// Load：ファイルを読んで、入れる変数を選ぶ（コピーなのでプロジェクトの外のファイルでも OK）
		if (ImGuiWidgets::WrapButton("Load")) {
			const std::string path = FileManager::OpenFileDialog(kJsonFilter, "Load Variables");
			if (!path.empty()) {
				std::ifstream in(path);
				const nlohmann::json file = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json();
				if (file.is_object() && file.contains("variables")) {          // Variables ファイル / 古い MapMaker ファイル
					pickVars_ = MapProgramAdapter::JsonToVariables(file);
					pickChecked_.assign(pickVars_.variableList.size(), 1);    // 最初は全部チェック
					pickSourceName_ = std::filesystem::path(path).filename().string();
					showPickVariablesWindow_ = true;
				} else {
					debugText_ += "Load Error: no variables in " + path + "\n";
				}
			}
		}

		if (ImGuiWidgets::WrapButton("Double") && vs) {
			auto& list = vs->vars.variableList;
			if (currentVariableIndex_ >= 0 && currentVariableIndex_ < (int)list.size()) {
				Variable copy = list[currentVariableIndex_];
				copy.name += "_copy";
				list.push_back(copy);
				vs->isSaved = false;

			} else {
				debugText_ += "Error: No variable selected for duplication.\n";
			}
		}

		if (ImGuiWidgets::RedButton("Delete")) {
			doubleCheck_ = true;
			selectMode_ = SelectModeForMME::Variable;
		}

		/// 共用 Variables（掛ける・外す・並び替え）
		if (MapMakerAsset* mk = CurrentMaker()) ImGuiSharedVariablesSection(*mk);

		ImGui::BeginChild("VariableList", ImVec2(0, ImGui::GetContentRegionAvail().y), true);
		{
			MapMakerAsset* mk = CurrentMaker();
			auto& list = vs->vars.variableList;

			/// ループの中では消したり移したりしない（後でまとめて）
			int moveIndex = -1, moveTarget = -1;          // 自分 → 共用組
			int delShared = -1, delSharedIndex = -1;      // 共用組の変数を消す

			/// ---- 自分の変数 ----
			for (int i = 0; i < (int)list.size(); i++) {
				auto& v = list[i];
				ImGui::PushID(i);

				/// Type（左）と 選択用 checkbox（右）
				ImGui::Text("Type: %s", VarTypeToString(v.type).c_str());
				/// 共用組へ移す（掛けている組から選ぶ）
				if (mk && !mk->sharedVariables.empty()) {
					ImGui::SameLine();
					if (ImGui::SmallButton("Move to Shared")) ImGui::OpenPopup("##moveTo");
					if (ImGui::BeginPopup("##moveTo")) {
						for (int sh : mk->sharedVariables) {
							if (MapVariablesAsset* s = makerStore_.GetSharedVariables(sh)) {
								if (ImGui::MenuItem(s->name.c_str())) { moveIndex = i; moveTarget = sh; }
							}
						}
						ImGui::EndPopup();
					}
				}
				ImGui::SameLine(ImGui::GetContentRegionAvail().x - 20);
				bool selected = (currentVariableIndex_ == i);
				if (ImGui::Checkbox("##select", &selected)) currentVariableIndex_ = selected ? i : -1;

				/// Name / Value（直したら未保存に）
				if (InputTextString("Name", v.name)) vs->isSaved = false;
				if (ImGuiVariableValue(v)) vs->isSaved = false;

				ImGui::Separator();
				ImGui::PopID();
			}

			/// ---- 共用 Variables（自分 → 上の組 → 下の組 の順で優先。負けた物は灰色）----
			if (mk) {
				std::set<std::string> taken;
				for (const auto& v : list) taken.insert(v.name);

				ImGui::PushID("shared");
				for (int sh : mk->sharedVariables) {
					MapVariablesAsset* s = makerStore_.GetSharedVariables(sh);
					if (!s) continue;
					ImGui::PushID(sh);
					ImGui::SeparatorText(("[" + s->name + "]").c_str());
					if (s->vars.variableList.empty()) ImGui::TextDisabled("(empty)  New -> Add to: %s / Move to Shared", s->name.c_str());

					for (int i = 0; i < (int)s->vars.variableList.size(); ++i) {
						Variable& v = s->vars.variableList[i];
						ImGui::PushID(i);
						const bool overridden = taken.count(v.name) > 0;

						/// Type（共用は色付き）+ Override / 消す
						ImGui::TextColored(overridden ? ImVec4(0.5f, 0.5f, 0.5f, 1.0f) : ImVec4(0.4f, 0.8f, 1.0f, 1.0f),
							"Type: %s  [%s]", VarTypeToString(v.type).c_str(), s->name.c_str());
						ImGui::SameLine();
						if (overridden) {
							ImGui::TextDisabled("overridden");
						} else if (ImGui::SmallButton("Override")) {
							/// 自分の Variables にコピー（この MapMaker だけ違う値にする）
							vs->vars.variableList.push_back(v);
							vs->isSaved = false;
						}
						ImGui::SameLine(ImGui::GetContentRegionAvail().x - 20);
						if (ImGui::SmallButton("x")) { delShared = sh; delSharedIndex = i; }

						/// Name / Value（ここで直すと、この組を掛けている全部の MapMaker に効く）
						if (InputTextString("Name", v.name)) s->isSaved = false;
						ImGui::BeginDisabled(overridden);
						if (ImGuiVariableValue(v)) s->isSaved = false;
						ImGui::EndDisabled();

						taken.insert(v.name);
						ImGui::Separator();
						ImGui::PopID();
					}
					ImGui::PopID();
				}
				ImGui::PopID();
			}

			/// ---- まとめて反映 ----
			if (moveIndex >= 0) {
				if (MapVariablesAsset* s = makerStore_.GetSharedVariables(moveTarget)) {
					const Variable v = list[moveIndex];
					if (Variable* exist = s->vars.FindVariable(v.name)) *exist = v;   // 同じ名前は上書き
					else s->vars.variableList.push_back(v);
					list.erase(list.begin() + moveIndex);
					s->isSaved = false;
					vs->isSaved = false;
					currentVariableIndex_ = -1;
				}
			}
			if (delShared >= 0) {
				if (MapVariablesAsset* s = makerStore_.GetSharedVariables(delShared)) {
					auto& sl = s->vars.variableList;
					if (delSharedIndex >= 0 && delSharedIndex < (int)sl.size()) {
						sl.erase(sl.begin() + delSharedIndex);
						s->isSaved = false;
					}
				}
			}
		}
		ImGui::EndChild();
	} else {
		ImGui::TextDisabled("No MapMaker selected.");
	}

	*outputPos = GetWindowPosLocal();
	*outputSize = ImGui::GetWindowSize();

	ImGui::End();
}

bool MapMakingEditor::ImGuiVariableValue(Variable& v) {
	switch (v.type) {
	case VarType::Bool:    if (auto val = std::get_if<bool>(&v.value))        InputCheckbox("Value", *val); break;
	case VarType::Int:     if (auto val = std::get_if<int>(&v.value))         InputInt("Value", *val); break;
	case VarType::Float:   if (auto val = std::get_if<float>(&v.value))       InputFloat("Value", *val); break;
	case VarType::Double:  if (auto val = std::get_if<double>(&v.value))      InputDouble("Value", *val); break;
	case VarType::String:  if (auto val = std::get_if<std::string>(&v.value)) InputTextString("Value", *val); break;
	case VarType::Vector2: if (auto val = std::get_if<Vector2>(&v.value))     InputVector2("Value", *val); break;
	case VarType::Vector3: if (auto val = std::get_if<Vector3>(&v.value))     InputVector3("Value", *val); break;
	case VarType::Vector4: if (auto val = std::get_if<Vector4>(&v.value))     InputVector4("Value", *val); break;
	}
	return ImGui::IsItemEdited();
}

void MapMakingEditor::ImGuiCellProperties(MapInfo& info) {
	MapGrid& map = info.tileMapData;
	if (!map.InBounds(selCellX_, selCellY_)) {
		ImGui::TextDisabled("Click a cell (no tool) to select.");
		return;
	}
	Cell& cell = map.cells[selCellY_][selCellX_];
	ImGui::Text("Cell (%d, %d)   id = %d", selCellX_, selCellY_, cell.id);
	ImGui::Separator();

	/// 標識の一覧：名前 / 値 / 消す
	const float nameW = ImGui::GetContentRegionAvail().x * 0.5f;
	int removeIndex = -1;
	for (int i = 0; i < (int)cell.props.size(); ++i) {
		auto& [name, value] = cell.props[i];
		ImGui::PushID(i);
		ImGui::SetNextItemWidth(nameW);
		if (ImGui::InputText("##name", &name)) {
			name.erase(std::remove(name.begin(), name.end(), ','), name.end());   // csv の区切りなので ',' は使えない
			info.isSaved = false;
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 30.0f);
		if (ImGui::InputFloat("##value", &value)) info.isSaved = false;
		ImGui::SameLine();
		if (ImGui::SmallButton("x")) removeIndex = i;
		ImGui::PopID();
	}
	/// ループの外で消す（回している途中で消さない）
	if (removeIndex >= 0) {
		cell.props.erase(cell.props.begin() + removeIndex);
		info.isSaved = false;
	}

	/// 追加：名前は prop, prop2, prop3 ...（被らないように）
	if (ImGui::Button("Add")) {
		std::string name = "prop";
		for (int n = 2; std::any_of(cell.props.begin(), cell.props.end(), [&](const auto& p) { return p.first == name; }); ++n) {
			name = "prop" + std::to_string(n);
		}
		cell.props.emplace_back(name, 0.0f);
		info.isSaved = false;
	}

	/// 同じ名前が 2 つあると、読む時は前の方しか使われない → 警告
	for (size_t i = 0; i < cell.props.size(); ++i) {
		for (size_t j = i + 1; j < cell.props.size(); ++j) {
			if (cell.props[i].first == cell.props[j].first) {
				ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Duplicate name: %s", cell.props[i].first.c_str());
			}
		}
	}
}

void MapMakingEditor::ImGuiSharedVariablesSection(MapMakerAsset& maker) {
	if (!ImGui::CollapsingHeader("Shared", ImGuiTreeNodeFlags_DefaultOpen)) return;

	/// ---- 掛けている組（上が優先）----
	auto& list = maker.sharedVariables;
	int moveFrom = -1, moveTo = -1, detach = -1;
	for (int i = 0; i < (int)list.size(); ++i) {
		MapVariablesAsset* s = makerStore_.GetSharedVariables(list[i]);
		if (!s) continue;
		ImGui::PushID(i);

		/// 並び替え
		ImGui::BeginDisabled(i == 0);
		if (ImGui::ArrowButton("##up", ImGuiDir_Up)) { moveFrom = i; moveTo = i - 1; }
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(i == (int)list.size() - 1);
		if (ImGui::ArrowButton("##down", ImGuiDir_Down)) { moveFrom = i; moveTo = i + 1; }
		ImGui::EndDisabled();

		/// 名前（変えたら Save の時にファイル名も変わる）
		ImGui::SameLine();
		ImGui::SetNextItemWidth(110.0f);
		if (ImGui::InputText("##name", &s->name)) s->isSaved = false;
		if (ImGui::BeginPopupContextItem("##ctx")) {           // 右クリック：組ごと削除
			if (ImGui::MenuItem("Delete set (all MapMakers)")) { sharedToDelete_ = list[i]; openDeleteShared_ = true; }
			ImGui::EndPopup();
		}

		/// 何個の MapMaker が使っているか / 外す
		ImGui::SameLine();
		ImGui::TextDisabled("(x%d)%s", (int)makerStore_.MakersUsingVariables(list[i]).size(), s->isSaved ? "" : " *");
		ImGui::SameLine();
		if (ImGui::SmallButton("x")) detach = list[i];

		ImGui::PopID();
	}
	/// ループの外で変える（回している途中で list を変えない）
	if (moveFrom >= 0) { std::swap(list[moveFrom], list[moveTo]); maker.isSaved = false; }
	if (detach >= 0) makerStore_.DetachShared(currentMakerIndex_, detach);

	/// ---- 掛ける：まだ掛けていない組から選ぶ ----
	ImGui::SetNextItemWidth(110.0f);
	if (ImGui::BeginCombo("##attach", "Attach...")) {
		for (int h : makerStore_.SharedVariablesHandles()) {
			if (std::find(list.begin(), list.end(), h) != list.end()) continue;
			if (ImGui::Selectable(makerStore_.GetSharedVariables(h)->name.c_str())) makerStore_.AttachShared(currentMakerIndex_, h);
		}
		ImGui::EndCombo();
	}

	/// ---- 新しく作って掛ける ----
	ImGui::SameLine();
	ImGui::SetNextItemWidth(90.0f);
	ImGui::InputText("##newShared", &newSharedName_);
	ImGui::SameLine();
	if (ImGui::Button("New Shared") && !newSharedName_.empty()) {
		const int h = makerStore_.CreateSharedVariables(newSharedName_);
		makerStore_.AttachShared(currentMakerIndex_, h);
	}

	/// ---- 削除の確認（OpenPopup と BeginPopupModal は同じ ID スタックで）----
	if (openDeleteShared_) { ImGui::OpenPopup("Delete Shared Variables"); openDeleteShared_ = false; }
	if (ImGui::BeginPopupModal("Delete Shared Variables", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		MapVariablesAsset* s = makerStore_.GetSharedVariables(sharedToDelete_);
		ImGui::Text("Delete \"%s\" ?", s ? s->name.c_str() : "?");
		ImGui::Text("Used by %d MapMaker(s). They will lose these variables.",
			(int)makerStore_.MakersUsingVariables(sharedToDelete_).size());
		if (ImGuiWidgets::RedButton("Delete")) { makerStore_.RemoveSharedVariables(sharedToDelete_); sharedToDelete_ = -1; ImGui::CloseCurrentPopup(); }
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) { sharedToDelete_ = -1; ImGui::CloseCurrentPopup(); }
		ImGui::EndPopup();
	}
}


void MapMakingEditor::ImGuiRightMenuBar() {
	ImGuiIO& io = ImGui::GetIO();

	ImVec2 w1Pos{};
	ImVec2 w1Size{};

	float selectorH = menuBarHeight_;
	float lineH = ImGui::GetTextLineHeightWithSpacing();
	float titleH = ImGui::GetFrameHeight();

	float lastLineNum = 5;
	float debugLogH = io.DisplaySize.y * rightLogRatio_;
	float debugLogY = io.DisplaySize.y - debugLogH;

	// ===== Camera =====
	SetNextWindowPosLocal(ImVec2(io.DisplaySize.x - rightInspectorWidth_, menuBarHeight_));
	ImGui::SetNextWindowSize(ImVec2(rightInspectorWidth_, 0));
	ImGui::Begin("Camera",
		nullptr,
		ImGuiWindowFlags_NoMove);

	if (ImGui::Button("BackTo(0,0)")) {
		//debugCamera_.lock()->SetCamera(debugCamera_.lock()->GetDefaultTransform());
	}

	//ImGui::Checkbox("Use Debug Camera", &useDebugCamera);

	w1Pos = GetWindowPosLocal();
	w1Size = ImGui::GetWindowSize();

	ImGui::End();

	// ===== Info =====
	float window2Y = w1Pos.y + w1Size.y;
	ImVec2 w2Pos;
	ImVec2 w2Size;

	SetNextWindowPosLocal(ImVec2(io.DisplaySize.x - rightInspectorWidth_, window2Y));
	ImGui::SetNextWindowSize(ImVec2(rightInspectorWidth_, 0));

	const bool showMapDetail = IsGeneratorMode() && selectModeForLeftData_ == SelectModeForLeftData::MapList;
	const char* detailTitle = showMapDetail ? "Map Detail###Details"
		: isMapDataSelected_ ? "Object Detail###Details" : "Variable Details###Details";

	if (isMapDataSelected_) {
		ImGui::Begin("MapData Info",
			nullptr,
			ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_AlwaysAutoResize);

		if (currentMapDataIndex_ >= 0 && currentMapDataIndex_ < (int)mapDataList_.size()) {
			MapData& data = mapDataList_[currentMapDataIndex_];
			ImGuiMapDataShowing(data);
		}

		w2Pos = GetWindowPosLocal();
		w2Size = ImGui::GetWindowSize();
	} else if (isMakerSelected_) {

		ImGui::Begin("Map Maker Info",
			nullptr,
			ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_AlwaysAutoResize);

		if (MapMakerAsset* sm = CurrentMaker()) ImGuiMapMakerShowing(*sm);

		w2Pos = GetWindowPosLocal();
		w2Size = ImGui::GetWindowSize();

	} else {
		ImGui::SetNextWindowSize(ImVec2(rightInspectorWidth_, 0));
		ImGui::Begin("Info",
			nullptr,
			ImGuiWindowFlags_NoMove);
	}

	w2Pos = GetWindowPosLocal();
	w2Size = ImGui::GetWindowSize();

	ImGui::End();

	// ===== Object Details =====
	float window3Y = w2Pos.y + w2Size.y;
	ImVec2 w3Pos;
	ImVec2 w3Size;
	w3Size.y = io.DisplaySize.y - window3Y - debugLogH - titleH - cellPropsH_;
	const float detailTargetH = w3Size.y;

	SetNextWindowPosLocal(ImVec2(io.DisplaySize.x - rightInspectorWidth_, window3Y));
	ImGui::SetNextWindowSize(ImVec2(rightInspectorWidth_, w3Size.y));

	/// "表示名###ID"：### 以降が ID。タブに合わせてタイトルだけ切り替える
	const char* detailTitle2 = isMapDataSelected_ ? "Object Detail###Details" : "Variable Details###Details";
	ImGui::Begin(detailTitle2,
		nullptr,
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_AlwaysAutoResize);
	ReadRightPanelDrag(w3Size.y, window3Y);

	w3Pos = GetWindowPosLocal();
	w3Size = ImGui::GetWindowSize();

	MapVariablesAsset* rightVars = isMakerSelected_ ? CurrentVariables() : nullptr;
	if (rightVars) {
		auto& dataBase = rightVars->vars.variableList;
		for (int i = 0; i < dataBase.size(); i++) {

			Variable* v = &dataBase[i];

			ImGui::SetNextItemWidth(120.0f);
			ImGui::InputText(("##Name%s" + std::to_string(i)).c_str(), &v->name);
			if (ImGui::IsItemEdited()) rightVars->isSaved = false;

			ImGui::SameLine();

			ImGui::SetNextItemWidth(150.0f);
			switch (v->type) {
			case VarType::Bool:
				ImGui::Checkbox(("##Bool%s" + std::to_string(i)).c_str(), &GetValueRef<bool>(*v));
				break;
			case VarType::Int:
				ImGui::InputInt(("##Int%s" + std::to_string(i)).c_str(), &GetValueRef<int>(*v));
				break;
			case VarType::Float:
				ImGui::InputFloat(("##Float%s" + std::to_string(i)).c_str(), &GetValueRef<float>(*v));
				break;
			case VarType::Double:
				ImGui::InputDouble(("##Double%s" + std::to_string(i)).c_str(), &GetValueRef<double>(*v));
				break;
			case VarType::String:
				ImGui::InputText(("##String%s" + std::to_string(i)).c_str(), &GetValueRef<std::string>(*v));
				break;
			case VarType::Vector2:
				ImGui::InputFloat2(("##Vector2%s" + std::to_string(i)).c_str(), &GetValueRef<Vector2>(*v).x);
				break;
			case VarType::Vector3:
				ImGui::InputFloat3(("##Vector3%s" + std::to_string(i)).c_str(), &GetValueRef<Vector3>(*v).x);
				break;
			case VarType::Vector4:
				ImGui::InputFloat4(("##Vector4%s" + std::to_string(i)).c_str(), &GetValueRef<Vector4>(*v).x);
				break;
			}
			if (ImGui::IsItemEdited()) rightVars->isSaved = false;
		}
	} else if (isMapDataSelected_) {
		ImGuiMapUnitDetail(mapDataList_[currentMapDataIndex_], detailTargetH);
	} else if (showMapDetail && currentMapIndex_ >= 0 && currentMapIndex_ < (int)mapList_.size()) {
		ImGuiMapDetail(mapList_[currentMapIndex_]);
	}

	ImGui::End();

	// ===== Cell Properties（Map Detail の下）=====
	float window4Y = w3Pos.y + w3Size.y;
	float newCellPropsH = 0.0f;
	if (showMapDetail && currentMapIndex_ >= 0 && currentMapIndex_ < (int)mapList_.size()) {
		SetNextWindowPosLocal(ImVec2(io.DisplaySize.x - rightInspectorWidth_, window4Y));
		ImGui::SetNextWindowSize(ImVec2(rightInspectorWidth_, 0));
		ImGui::Begin("Cell Properties", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
		ImGuiCellProperties(mapList_[currentMapIndex_]);
		cellPropsH_ = ImGui::GetWindowSize().y;
		ImGui::End();
		newCellPropsH = cellPropsH_;
	} else {
		cellPropsH_ = 0.0f;                  // 出していない時は場所を取らない
	}

	// ===== Inspector Details =====
	float window5Y = window4Y + newCellPropsH;
	float mainBottomY = io.DisplaySize.y;
	float secondHeight = mainBottomY - window5Y;
	if (secondHeight < 0) secondHeight = 0;

	SetNextWindowPosLocal(ImVec2(io.DisplaySize.x - rightInspectorWidth_, window5Y));
	ImGui::SetNextWindowSize(ImVec2(rightInspectorWidth_, secondHeight));
	ImGui::Begin("Debug Log",
		nullptr,
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::Text("Debug Log:");
	ImGui::SameLine();
	if (ImGui::Button("Clear")) {
		debugText_ = "";
	}

	ImGui::Text("%s", debugText_.c_str());

	ImGui::End();
}

void MapMakingEditor::ImGuiMidWindow() {
	ImGuiIO& io = ImGui::GetIO();

	float lineH = ImGui::GetTextLineHeightWithSpacing();
	float titleH = ImGui::GetFrameHeight();;

	// 中間視窗寬度
	float centerWidth = io.DisplaySize.x - leftInspectorWidth_ - rightInspectorWidth_;
	if (centerWidth < 0) centerWidth = 0;

	float centerPosX = leftInspectorWidth_;
	float centerPosY = menuBarHeight_;

	const bool generator = IsGeneratorMode() && selectModeForLeftData_ == SelectModeForLeftData::MapList;
	const float toolbarH = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y * 2.0f;

	// 下のウィンドウの高さ
	int lineCount = 15; // 下のウィンドウに表示する
	float bottomH;
	float bottomWindowY;
	if (generator) {
		bottomH = toolbarH;
		bottomWindowY = io.DisplaySize.y - toolbarH;
	} else if (isMTWindowOpen_) {
		bottomH = (io.DisplaySize.y - menuBarHeight_) * midBottomRatio_;
		if (isMBWindowOpen_) bottomWindowY = io.DisplaySize.y - bottomH;
		else bottomWindowY = io.DisplaySize.y - titleH;
	} else {
		bottomH = io.DisplaySize.y - menuBarHeight_ - titleH;
		bottomWindowY = menuBarHeight_ + titleH;
	}

	// 中間視窗高度
	float centerTotalH;
	if (generator)          centerTotalH = io.DisplaySize.y - menuBarHeight_ - toolbarH;
	else if (isMBWindowOpen_) centerTotalH = io.DisplaySize.y - menuBarHeight_ - bottomH;
	else                    centerTotalH = io.DisplaySize.y - menuBarHeight_ - menuBarHeight_;

	// ===== Top Window（跟 Maps / Template Info 一樣的寫法）=====
	SetNextWindowPosLocal(ImVec2(centerPosX, centerPosY));
	ImGui::SetNextWindowSize(ImVec2(centerWidth, centerTotalH));

	const bool showMapPreview = generator && selectModeForLeftData_ == SelectModeForLeftData::MapList;
	const bool showPreview = !showMapPreview && selectModeForLeftData_ == SelectModeForLeftData::MapData;

	/// タイトルだけ切り替え（### 以降が ID。位置・サイズの計算はそのまま使える）
	const char* midTitle = generator ? "Map Preview###MidTop"
		: showPreview ? "Object Preview###MidTop" : "Map###MidTop";
	ImGuiWindowFlags midFlags = ImGuiWindowFlags_NoMove;
	if (!generator && selectModeForLeftData_ == SelectModeForLeftData::MapMaker) midFlags |= ImGuiWindowFlags_NoScrollWithMouse;
	if (showMapPreview || showPreview) midFlags |= ImGuiWindowFlags_NoScrollWithMouse;

	isMTWindowOpen_ = ImGui::Begin(midTitle, nullptr, midFlags);

	/// 下の端を引っ張った → 下のウィンドウとの比率に
	if (!generator && isMBWindowOpen_) {
		const float midH = io.DisplaySize.y - menuBarHeight_;
		const float nowH = ImGui::GetWindowSize().y;
		if (std::fabs(nowH - centerTotalH) > 0.5f) midBottomRatio_ = std::clamp(1.0f - nowH / midH, 0.1f, 0.8f);
	}

	if (showMapPreview) {

		if (currentMapIndex_ >= 0 && currentMapIndex_ < (int)mapList_.size()) {
			ImGuiMapPreview(mapList_[currentMapIndex_], currentMapIndex_, true);
		} else {
			ImGui::TextDisabled("Select a map from MapList.");
		}

	} else if (showPreview) {
		MapData* data = isMapDataSelected_ ? &mapDataList_[currentMapDataIndex_] : nullptr;

		ImGuiObjectPreview(data);

	} else if (ImGui::BeginTabBar("##MapTabs")) {

		if (ImGui::BeginTabItem("Map")) {
			ImGuiMapPreview(GetMakerOutputMap(), kMakerFocusKey, false);
			ImGui::EndTabItem();
		}

		if (ImGui::BeginTabItem("Compile")) {
			ImGui::Text("Compile Result:");

			ImGui::Text("%s", currentMapInfo_.jsonData.c_str());

			ImGui::EndTabItem();
		}

		ImGui::EndTabBar();
	}

	ImGui::End();


	// ===== Bottom Window =====
	SetNextWindowPosLocal(ImVec2(centerPosX, bottomWindowY));
	ImGui::SetNextWindowSize(ImVec2(centerWidth, bottomH));

	ImGuiWindowFlags bottomFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
	if (generator) bottomFlags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar;

	isMBWindowOpen_ = ImGui::Begin("Inspector Details", nullptr, bottomFlags);

	if (generator) {
		ImGuiMapToolbar();
	} else if (ImGui::BeginTabBar("##InspectorTabs")) {

		/// ===== スクリプト =====
		if (ImGui::BeginTabItem("Code")) {

			/// 今の函數の名前（この函數を使う全部の MapMaker で変わる）
			if (MapFunctionAsset* f = CurrentFunction()) {
				if (ImGui::InputText("Function Name", &f->name)) f->isSaved = false;
				ImGui::TextDisabled("%s", f->path.c_str());
			}

			InputBigTextString("Codeing Text", codeingText_);

			/// Apply：腳本 → 函數（AST も作り直す）
			if (ImGui::Button("Apply")) {

				if (CurrentFunction()) {
					CommitCode();
					MapInfoLoadJson();
					debugText_ += "Apply: Script updated and recompiled.\n";
				} else {
					debugText_ += "Error: No function selected.\n";
				}
			}

			ImGui::SameLine();

			/// Save：プロジェクトごと保存（MapMaker / Function / Variables はつながっているので一緒に）
			if (ImGui::Button("Save Project")) {
				CommitCode();
				if (projectFilePath_.empty()) SaveProjectAs();
				else SaveProject(projectFilePath_);

			}

			ImGui::SameLine();
			ImGui::EndTabItem();
		}

		/// ===== 使える書き方の一覧 =====
		if (ImGui::BeginTabItem("ReadMe")) {
			ImGuiScriptReadMe();
			ImGui::EndTabItem();
		}

		ImGui::EndTabBar();
	}
	ImGui::End();
}

void MapMakingEditor::ImGuiLoadWindow() {
	if (showLoadWindow_) {
		float lineHeight = ImGui::GetTextLineHeightWithSpacing();
		float padding = ImGui::GetStyle().WindowPadding.y * 2;
		float titleBar = ImGui::GetFrameHeight();
		float fixedHeight = lineHeight * 3 + padding + titleBar;
		ImGui::SetNextWindowSize(ImVec2(0, fixedHeight));
		ImGui::SetNextWindowFocus();
		ImGui::Begin("Load Window", &showLoadWindow_, ImGuiWindowFlags_NoResize);

		InputTextString("Load File Path", loadFilePath_);

		bool isButtonClicked = false;
		if (ImGui::Button("Load")) {
			isButtonClicked = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Close")) {
			isButtonClicked = true;
		}
		if (isButtonClicked) {
			showLoadWindow_ = false;
		}
		ImGui::End();
	}
}


void MapMakingEditor::ImGuiSaveWindow() {
	if (showSaveWindow_) {
		float lineHeight = ImGui::GetTextLineHeightWithSpacing();
		float padding = ImGui::GetStyle().WindowPadding.y * 2;
		float titleBar = ImGui::GetFrameHeight();
		float fixedHeight = lineHeight * 3 + padding + titleBar;
		ImGui::SetNextWindowSize(ImVec2(0, fixedHeight));
		ImGui::SetNextWindowFocus();
		ImGui::Begin("Save Window", &showSaveWindow_, ImGuiWindowFlags_NoResize);

		InputTextString("Save File Path", saveFilePath_);

		bool isButtonClicked = false;
		if (ImGui::Button("Save")) {
			isButtonClicked = true;
			isSave_ = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Close")) {
			isButtonClicked = true;
			selectMode_ = SelectModeForMME::None;
		}
		if (isButtonClicked) {
			showSaveWindow_ = false;
		}
		ImGui::End();
	}
}

void MapMakingEditor::ImGuiDoubleCheckWindow() {
	if (doubleCheck_) {
		float lineHeight = ImGui::GetTextLineHeightWithSpacing();
		float padding = ImGui::GetStyle().WindowPadding.y * 2;
		float titleBar = ImGui::GetFrameHeight();
		float fixedHeight = lineHeight * 3 + padding + titleBar;
		ImGui::SetNextWindowSize(ImVec2(0, fixedHeight));
		ImGui::SetNextWindowFocus();
		ImGui::Begin("Double Check Window", &doubleCheck_, ImGuiWindowFlags_NoResize);

		ImGui::Text("Are you sure you want to delete this item?");

		bool isButtonClicked = false;
		if (ImGui::Button("Delete")) {
			isButtonClicked = true;
			isDelete_ = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Close")) {
			isButtonClicked = true;
			selectMode_ = SelectModeForMME::None;
		}
		if (isButtonClicked) {
			doubleCheck_ = false;
		}
		ImGui::End();
	}
}

void MapMakingEditor::ImGuiMapNewWindow() {

	/// 最後の時だけOpenPopupをする、ついでに名前を初期化する
	if (showNewWindow_) {
		ImGui::OpenPopup("New Map");

		std::string newNumber = std::to_string(newVariableCounter_);
		if (newVariableCounter_ == 0)newNumber = "";
		newName_ = "NewMap" + newNumber;

		showNewWindow_ = false;
	}

	/// ウィンドウのサイズを計算、固定する
	float lineHeight = ImGui::GetTextLineHeightWithSpacing();
	float padding = ImGui::GetStyle().WindowPadding.y * 2;
	float titleBar = ImGui::GetFrameHeight();
	float fixedHeight = lineHeight * 5 + padding + titleBar;
	ImGui::SetNextWindowSize(ImVec2(0, fixedHeight));

	if (ImGui::BeginPopupModal("New Map", NULL, ImGuiWindowFlags_NoResize)) {

		/// セーブパース
		InputTextString("Save File Path", saveFilePath_);
		/// 名前
		InputTextString("Map Name", newName_);

		/// サイズ

		/// サイズ
		ImGui::Text("Size(x, y):");
		ImGui::SameLine();
		ImGui::InputInt2("##Size", &newMapSize_[0]);

		bool isButtonClicked = false;
		if (ImGui::Button("New")) {

			// Add Map 動作
			MapInfo newMap{};

			newMap.tileMapData = MapGrid{};
			newMap.tileMapData.name = newName_;
			newMap.tileMapData.Resize(newMapSize_[0], newMapSize_[1], 0);

			newMap.isSaved = false;
			newMap.savePath = saveFilePath_;
			mapList_.push_back(newMap);


			std::string newNumber = std::to_string(newVariableCounter_);
			if (newVariableCounter_ == 0)newNumber = "";
			if (newName_ == "NewMap" + newNumber) {
				newMapCounter_++;
			}

			isButtonClicked = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Close")) {
			isButtonClicked = true;
		}
		if (isButtonClicked) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

void MapMakingEditor::ImGuiScriptReadMe() {
	struct Entry { const char* syntax; const char* desc; };

	/// 出力
	static const Entry kOutput[] = {
		{ "result[y][x] = v",  "save v to the map at (x, y). ignored outside the map" },
		{ "setTile(x, y, v)",  "same as result[y][x] = v" },
	};
	/// 読み取り
	static const Entry kRead[] = {
		{ "result[y][x]",      "value at (x, y). blank outside the map" },
		{ "getTile(x, y)",     "same as result[y][x]" },
	};
	/// 組み込みの値
	static const Entry kBuiltin[] = {
		{ "width / height",    "map size (Size in Maker Info)" },
		{ "blank",             "blank id of the target MapData (0 if none)" },
	};
	/// 構文
	static const Entry kSyntax[] = {
		{ "int a = 1;  float f = 0.5;",  "declare a local variable (must declare before use)" },
		{ "a = expr;",                   "assign (local, or a variable in Variables List)" },
		{ "pos.x / pos.y",               "member of a Vector variable (read / write)" },
		{ "a += n / a -= n / a++ / a--", "" },
		{ "for (int i = 0; i < n; i++) { }", "loop (nesting OK, the counter is declared automatically)" },
		{ "if (cond) { } else { }",      "no 'else if' yet: use else { if ... }" },
		{ "+ - * / %   < > <= >= == !=", "int / float (int / int = int). && || not supported yet" },
		{ "// comment   /* comment */",  "ignored by the compiler" },
	};

	auto table = [](const char* title, const Entry* list, size_t count) {
		ImGui::SeparatorText(title);
		if (ImGui::BeginTable(title, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
			for (size_t i = 0; i < count; ++i) {
				ImGui::TableNextRow();
				ImGui::TableNextColumn(); ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, 1.0f), "%s", list[i].syntax);
				ImGui::TableNextColumn(); ImGui::TextUnformatted(list[i].desc);
			}
			ImGui::EndTable();
		}
		};

	table("Output", kOutput, std::size(kOutput));
	table("Read", kRead, std::size(kRead));
	table("Built-in", kBuiltin, std::size(kBuiltin));
	ImGui::SeparatorText("Function");
	if (ImGui::BeginTable("##builtins", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
		for (const BuiltinFunc& f : ScriptBuiltins::All()) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn(); ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, 1.0f), "%s", f.usage.c_str());
			ImGui::TableNextColumn(); ImGui::TextUnformatted(f.desc.c_str());
		}
		ImGui::EndTable();
	}
	table("Syntax", kSyntax, std::size(kSyntax));
}

void MapMakingEditor::ImGuiPickVariablesWindow() {
	/// 予約されていたら開く（OpenPopup と BeginPopupModal は同じ ID スタックで）
	if (showPickVariablesWindow_) {
		ImGui::OpenPopup("Load Variables");
		showPickVariablesWindow_ = false;
	}
	if (!ImGui::BeginPopupModal("Load Variables", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

	MapVariablesAsset* target = CurrentVariables();

	ImGui::Text("From: %s", pickSourceName_.c_str());
	ImGui::Text("To  : %s", target ? target->name.c_str() : "(no MapMaker)");
	ImGui::Separator();

	/// 全部 / 無し
	if (ImGui::SmallButton("All"))  std::fill(pickChecked_.begin(), pickChecked_.end(), 1);
	ImGui::SameLine();
	if (ImGui::SmallButton("None")) std::fill(pickChecked_.begin(), pickChecked_.end(), 0);

	/// 1 行 = チェック + 名前 + 型（同じ名前があれば上書きと表示）
	ImGui::BeginChild("PickList", ImVec2(360, 240), true);
	for (int i = 0; i < (int)pickVars_.variableList.size(); ++i) {
		const Variable& v = pickVars_.variableList[i];
		ImGui::PushID(i);
		bool on = pickChecked_[i] != 0;
		if (ImGui::Checkbox("##pick", &on)) pickChecked_[i] = on ? 1 : 0;
		ImGui::SameLine();
		ImGui::Text("%s  (%s)", v.name.c_str(), VarTypeToString(v.type).c_str());
		if (target && target->vars.FindVariable(v.name)) {
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "overwrite");
		}
		ImGui::PopID();
	}
	ImGui::EndChild();

	/// Add：チェックしたものをコピー（同じ名前は上書き、無ければ追加）
	ImGui::BeginDisabled(target == nullptr);
	if (ImGui::Button("Add", ImVec2(100, 0))) {
		/// 函數に Variables が無ければ、函數と同じ名前で作る
		int added = 0;
		for (int i = 0; i < (int)pickVars_.variableList.size(); ++i) {
			if (!pickChecked_[i]) continue;
			const Variable& v = pickVars_.variableList[i];
			if (Variable* exist = target->vars.FindVariable(v.name)) *exist = v;
			else target->vars.variableList.push_back(v);
			++added;
		}
		if (added > 0) target->isSaved = false;
		debugText_ += "Variables loaded: " + std::to_string(added) + " from " + pickSourceName_ + "\n";
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel", ImVec2(100, 0))) ImGui::CloseCurrentPopup();

	ImGui::EndPopup();
}


void MapMakingEditor::ImGuiMapUnitDetail(MapData& data, float targetHeight) {

	if (data.units.empty()) {
		ImGui::TextDisabled("No unit. Press New in Variables List.");
		return;
	}

	/// 番号 + 代號 + 名前でリンク（Variables List と同じ currentUnitIndex_）
	auto makeLabel = [](int i, const MapUnit& u) {
		return "#" + std::to_string(i) + "  [" + std::to_string(u.id) + "] " + u.name;
		};
	const bool valid = currentUnitIndex_ >= 0 && currentUnitIndex_ < (int)data.units.size();
	std::string preview = valid ? makeLabel(currentUnitIndex_, data.units[currentUnitIndex_])
		: (currentUnitIndex_ == kBlankUnitIndex ? "[" + std::to_string(data.blankId) + "] Blank" : "(select unit)");

	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::BeginCombo("##UnitSelect", preview.c_str())) {
		if (ImGui::Selectable(("[" + std::to_string(data.blankId) + "] Blank").c_str(), currentUnitIndex_ == kBlankUnitIndex)) {
			currentUnitIndex_ = kBlankUnitIndex;
		}
		for (int i = 0; i < (int)data.units.size(); ++i) {
			const bool selected = (i == currentUnitIndex_);
			ImGui::PushID(i);
			if (ImGui::Selectable(makeLabel(i, data.units[i]).c_str(), selected)) currentUnitIndex_ = i;
			if (selected) ImGui::SetItemDefaultFocus();
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	if (currentUnitIndex_ == kBlankUnitIndex) {
		int idEdit = data.blankId;
		ImGui::InputInt("ID", &idEdit, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue);
		if (ImGui::IsItemDeactivatedAfterEdit() && idEdit != data.blankId) ChangeUnitId(data, data.blankId, idEdit);
		ImGui::SetItemTooltip("Enter で確定。既存の番号なら入れ替え");
		ImGui::TextDisabled("空きマス（モデル無し・削除不可）");
		return;
	}
	if (!valid) return;

	/// ================= 中身は固定サイズの子ウィンドウ（全体の排版を保つため） ================= ///
	const ImGuiStyle& style = ImGui::GetStyle();
	float bodyH = targetHeight
		- ImGui::GetFrameHeight()              // タイトルバー
		- style.WindowPadding.y * 2.0f         // 上下の余白
		- ImGui::GetFrameHeightWithSpacing();  // 上の Combo の行
	if (bodyH < 60.0f) bodyH = 60.0f;
	const float bodyW = rightInspectorWidth_ - style.WindowPadding.x * 2.0f;

	ImGui::BeginChild("##ObjectDetailBody", ImVec2(bodyW, bodyH), false);

	MapUnit& unit = data.units[currentUnitIndex_];
	bool changed = false;
	ImGui::PushID(currentUnitIndex_);

	/// ---------------- Basic ---------------- ///
	if (ImGui::CollapsingHeader("Basic", ImGuiTreeNodeFlags_DefaultOpen)) {
		int idEdit = unit.id;
		ImGui::InputInt("ID", &idEdit, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue);
		if (ImGui::IsItemDeactivatedAfterEdit() && idEdit != unit.id) ChangeUnitId(data, unit.id, idEdit);
		ImGui::SetItemTooltip("Enter で確定。既存の番号なら入れ替え");

		changed |= InputTextString("Name", unit.name);
		changed |= ImGui::Checkbox("Direct Tile", &unit.isDirectTile);
		ImGui::SetItemTooltip("ON : 石塊・磚塊のように置くだけ\nOFF: 特殊ロジックあり");
		changed |= ImGui::ColorEdit4("Preview Color", &unit.previewColor.x);

		/// ---- Model（handle だけ持ち、パスはエンジンに問い合わせる） ----
		auto modelTexture = [this, &unit](int handle) -> int {
			/// ファイルのモデルだけが自分の texture を持っている（内蔵モデルは -1 なので使えない）
			if (unit.engineModel == EngineModelType::None && handle >= 0 && system_->GetMutiModelNum(handle) > 0) {
				return system_->GetModelTextureHandle(handle, 0);
			}
			return config::default_White5x5_TextureHandle_;
			};

		/// 内蔵モデルなら "[Engine] Sphere" のように表示
		const std::string modelLabel = (unit.engineModel != EngineModelType::None)
			? "[Engine] " + GetEnumName(unit.engineModel)
			: GetModelPath(unit.modelHandle);

		std::string newPath;
		switch (ImGuiWidgets::FileSlot("Model", modelLabel, kModelFilter, newPath, "Engine")) {
		case ImGuiWidgets::FileSlotAction::Load: {
			const int handle = system_->SetModelObj(newPath);
			if (system_->GetMutiModelNum(handle) == 0) {
				debugText_ += "Model Error: cannot load " + newPath + "\n";
				break;
			}
			unit.modelHandle = handle;
			unit.engineModel = EngineModelType::None;          // ファイルのモデルに戻る
			if (unit.material.useModelTexture) unit.material.textureHandle = modelTexture(handle);
			changed = true;
			break;
		}
		case ImGuiWidgets::FileSlotAction::Extra:              // 「Engine」ボタン → 選択ウィンドウを開く
			showEngineModelWindow_ = true;
			engineTargetMapData_ = currentMapDataIndex_;
			engineTargetUnit_ = currentUnitIndex_;
			if (unit.engineModel != EngineModelType::None) {    // 内蔵モデルなら今の設定から始める
				engineSelectType_ = unit.engineModel;
				engineEditParams_ = enginePreviewParams_ = unit.engineParams;
			}
			break;
		case ImGuiWidgets::FileSlotAction::Delete:
			unit.modelHandle = -1;
			unit.engineModel = EngineModelType::None;
			if (unit.material.useModelTexture) unit.material.textureHandle = modelTexture(-1);
			changed = true;
			break;
		default: break;
		}

		/// ---- Texture（自分で選んだ時だけファイル名を出す） ----
		const std::string texPath = unit.material.useModelTexture
			? ""
			: system_->GetTextureManager()->GetTextureFilePath(unit.material.textureHandle);

		switch (ImGuiWidgets::FileSlot("Texture", texPath, kTextureFilter, newPath, "Engine")) {
		case ImGuiWidgets::FileSlotAction::Load:
			unit.material.textureHandle = system_->LoadTexture(newPath);
			unit.material.useModelTexture = false;
			changed = true;
			break;
		case ImGuiWidgets::FileSlotAction::Delete:
			unit.material.useModelTexture = true;
			unit.material.textureHandle = modelTexture(unit.modelHandle);
			changed = true;
			break;
		case ImGuiWidgets::FileSlotAction::Extra:
			debugText_ += "Engine Texture: not implemented yet.\n";    // 将来ここで内蔵 texture 選択を開く
			break;
		default: break;
		}
	}

	/// ---------------- Transform ---------------- ///
	if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
		changed |= ImGuiWidgets::TransformEditor(unit.transform);
	}

	/// ---------------- Material（Texture は上で出したので隠す） ---------------- ///
	if (ImGui::CollapsingHeader("Material")) {
		changed |= ImGuiWidgets::MaterialConfigEditor(unit.material, true, false);
	}

	/// ---------------- Properties（種類の標識） ---------------- ///
	///  Auto：ON ならこの物件を塗ったマスに自動で付く（看板の番号など）/ OFF は種類だけ（硬さなど）
	if (ImGui::CollapsingHeader("Properties", ImGuiTreeNodeFlags_DefaultOpen)) {
		int removeIndex = -1;
		for (int i = 0; i < (int)unit.props.size(); ++i) {
			UnitProp& p = unit.props[i];
			ImGui::PushID(i);
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.4f);
			if (ImGui::InputText("##name", &p.name)) {
				p.name.erase(std::remove(p.name.begin(), p.name.end(), ','), p.name.end());   // csv の区切りなので ',' は使えない
				changed = true;
			}
			ImGui::SameLine();
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 80.0f);
			changed |= ImGui::InputFloat("##value", &p.value);
			ImGui::SameLine();
			changed |= ImGui::Checkbox("Auto", &p.autoAdd);
			ImGui::SetItemTooltip("ON : 塗ったマスに自動で付く\nOFF: 種類だけに持つ");
			ImGui::SameLine();
			if (ImGui::SmallButton("x")) removeIndex = i;
			ImGui::PopID();
		}
		/// ループの外で消す
		if (removeIndex >= 0) {
			unit.props.erase(unit.props.begin() + removeIndex);
			changed = true;
		}

		/// 追加：名前は prop, prop2, prop3 ...（被らないように）
		if (ImGui::Button("Add##unitProp")) {
			std::string name = "prop";
			for (int n = 2; unit.FindProp(name); ++n) name = "prop" + std::to_string(n);
			unit.props.push_back({ name, 0.0f, false });
			changed = true;
		}

		/// 同じ名前：読む時は後ろの方が使われる → 警告
		for (size_t i = 0; i < unit.props.size(); ++i) {
			for (size_t j = i + 1; j < unit.props.size(); ++j) {
				if (unit.props[i].name == unit.props[j].name) {
					ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Duplicate name: %s", unit.props[i].name.c_str());
				}
			}
		}
	}

	ImGui::PopID();
	ImGui::EndChild();       // PushID → BeginChild の逆順で閉じる

	if (changed) data.isSaved = false;
}

void MapMakingEditor::ImGuiMapDataShowing(MapData& data) {

	ImGui::Text("Selected Map: %s", data.dataName.c_str());
	if (InputTextString("Map Name", data.dataName)) data.isSaved = false;
	InputInt("Max Size X", data.xSize);
	InputInt("Max Size Y", data.ySize);
	if (ImGui::DragFloat2("Cell Spacing", &data.cellSpacing.x, 0.01f, 0.01f, 100.0f, "%.2f")) data.isSaved = false;
	ImGui::SetItemTooltip("マスの間隔（ゲーム側の BlockWidth / BlockHeight）");
	ImGui::Text("Units: %d", (int)data.units.size());

}

void MapMakingEditor::ImGuiMapMakerShowing(MapMakerAsset& maker) {

	/// 名前は表示用（ファイル名 = 参照のキーは変わらない）
	if (InputTextString("Map Name", maker.name)) maker.isSaved = false;
	ImGui::TextDisabled("File: %s", maker.path.c_str());
	ImGui::Text("Functions: %d", static_cast<int>(maker.functions.size()));

	/// ============== 生成設定 ============== ///
	ImGui::SeparatorText("Generate");
	MapMakerAsset& gs = maker;     // width / height / seed / targetMapName
	bool changed = false;

	/// 大きさ（固定）
	int size[2] = { gs.width, gs.height };
	if (ImGui::InputInt2("Size (W,H)", size)) {
		gs.width = (std::max)(1, size[0]);
		gs.height = (std::max)(1, size[1]);
		changed = true;
	}

	/// seed
	if (ImGui::InputInt("Seed", &gs.seed)) changed = true;
	ImGui::SameLine();
	if (ImGui::Button("Random")) {
		gs.seed = randomMaker_.randomInt(0, INT_MAX);
		changed = true;
	}

	/// 出力先（既定は Editor 内のマップ）
	const char* kEditorLabel = "(Editor Map)";
	const char* targetPreview = gs.targetMapName.empty() ? kEditorLabel : gs.targetMapName.c_str();
	if (ImGui::BeginCombo("Target", targetPreview)) {
		if (ImGui::Selectable(kEditorLabel, gs.targetMapName.empty())) { gs.targetMapName.clear(); changed = true; }
		for (const MapInfo& m : mapList_) {
			if (ImGui::Selectable(m.tileMapData.name.c_str(), m.tileMapData.name == gs.targetMapName)) {
				gs.targetMapName = m.tileMapData.name;
				changed = true;
			}
		}
		ImGui::EndCombo();
	}
	ImGui::SetItemTooltip("(Editor Map)：保存しない確認用\nマップを選ぶ：生成するとそのマップを上書き（大きさも Size に変わる）");

	/// Editor Map の時：表示と blank に使う MapData を選べる（Map List のマップは Map Detail 側で設定済み）
	if (gs.targetMapName.empty()) {
		const char* dataPreview = currentMapInfo_.mapDataName.empty() ? "(none: color only)" : currentMapInfo_.mapDataName.c_str();
		if (ImGui::BeginCombo("MapData", dataPreview)) {
			if (ImGui::Selectable("(none: color only)", currentMapInfo_.mapDataName.empty())) currentMapInfo_.mapDataName.clear();
			for (const MapData& d : mapDataList_) {
				if (ImGui::Selectable(d.dataName.c_str(), d.dataName == currentMapInfo_.mapDataName)) {
					currentMapInfo_.mapDataName = d.dataName;
				}
			}
			ImGui::EndCombo();
		}
	}

	if (changed) maker.isSaved = false;

	/// 実行
	if (ImGui::Button("Generate", ImVec2(-1, 0))) GenerateCurrentMaker();
}

void MapMakingEditor::ReadLeftPanelDrag(float setH, float totalH, float* heightRatio) {
	const ImVec2 now = ImGui::GetWindowSize();
	const float screenW = ImGui::GetIO().DisplaySize.x;
	if (std::fabs(now.x - leftInspectorWidth_) > 0.5f) leftWidthRatio_ = std::clamp(now.x / screenW, 0.1f, 0.45f);
	/// 高さ：下の端を引っ張った → 渡された割合に
	if (heightRatio && setH > 0.0f && totalH > 0.0f && std::fabs(now.y - setH) > 0.5f) *heightRatio = std::clamp(now.y / totalH, 0.1f, 0.8f);
}

void MapMakingEditor::ReadRightPanelDrag(float setH, float topY) {
	const ImVec2 now = ImGui::GetWindowSize();
	const ImGuiIO& io = ImGui::GetIO();
	/// 幅：左の端を引っ張った（右列は右に張り付いているので、幅だけ見ればいい）
	if (std::fabs(now.x - rightInspectorWidth_) > 0.5f) rightWidthRatio_ = std::clamp(now.x / io.DisplaySize.x, 0.1f, 0.45f);
	/// 高さ：Details の下の端 → 残りが Debug Log
	if (std::fabs(now.y - setH) > 0.5f) {
		const float logH = io.DisplaySize.y - topY - now.y - cellPropsH_ - ImGui::GetFrameHeight();
		rightLogRatio_ = std::clamp(logH / io.DisplaySize.y, 0.05f, 0.6f);
	}
}

void MapMakingEditor::ImGuiNewVariablesWindow() {
	/// 最後の時だけOpenPopupをする、ついでに名前を初期化する
	if (showNewVariablesWindow_) {
		ImGui::OpenPopup("New Variables");

		std::string newNumber = std::to_string(newVariableCounter_);
		if (newVariableCounter_ == 0)newNumber = "";
		newName_ = "NewVariable" + newNumber;

		showNewVariablesWindow_ = false;
	}

	/// ウィンドウのサイズを計算、固定する
	float lineHeight = ImGui::GetTextLineHeightWithSpacing();
	float padding = ImGui::GetStyle().WindowPadding.y * 2;
	float titleBar = ImGui::GetFrameHeight();
	float fixedHeight = lineHeight * 5 + padding + titleBar;
	ImGui::SetNextWindowSize(ImVec2(0, fixedHeight));

	/// Popup Window開始
	if (ImGui::BeginPopupModal("New Variables", NULL,
		ImGuiWindowFlags_NoResize)) {


		/// 名前
		InputTextString("Variables Name", newName_);

		/// タイプ
		ImGui::Text("Type:");
		ImGui::SameLine();
		const char* types[] = {
			"Bool\0", "Int\0", "Float\0", "Double\0",
			"String\0", "Vector2\0", "Vector3\0", "Vector4\0"
		};
		ImGui::Combo("##VariableType", &variableType_, types, IM_ARRAYSIZE(types));


		switch (variableType_) {
		case (int)VarType::Bool:
			InputCheckbox("Bool Value", newBoolValue_);
			break;
		case (int)VarType::Int:
			InputInt("Int Value", newIntValue_);
			break;
		case (int)VarType::Float:
			InputFloat("Float Value", newFloatValue_);
			break;
		case (int)VarType::Double:
			InputDouble("Double Value", newDoubleValue_);
			break;
		case (int)VarType::String:
			InputTextString("String Value", newStringValue_);
			break;
		case (int)VarType::Vector2:
			InputVector2("Vector2 Value", newVector2Value_);
			break;
		case (int)VarType::Vector3:
			InputVector3("Vector3 Value", newVector3Value_);
			break;
		case (int)VarType::Vector4:
			InputVector4("Vector4 Value", newVector4Value_);
			break;
		}

		/// 追加先：自分 / 掛けている共用組
		if (MapMakerAsset* mk = CurrentMaker()) {
			/// 外された組を指していたら自分に戻す
			auto& sl = mk->sharedVariables;
			if (newVarTarget_ >= 0 && std::find(sl.begin(), sl.end(), newVarTarget_) == sl.end()) newVarTarget_ = -1;

			MapVariablesAsset* t = newVarTarget_ >= 0 ? makerStore_.GetSharedVariables(newVarTarget_) : nullptr;
			if (ImGui::BeginCombo("Add to", t ? t->name.c_str() : "Own")) {
				if (ImGui::Selectable("Own", newVarTarget_ < 0)) newVarTarget_ = -1;
				for (int sh : sl) {
					if (MapVariablesAsset* s = makerStore_.GetSharedVariables(sh)) {
						if (ImGui::Selectable(s->name.c_str(), newVarTarget_ == sh)) newVarTarget_ = sh;
					}
				}
				ImGui::EndCombo();
			}
		}

		bool isButtonClicked = false;
		if (ImGui::Button("New")) {

			if (MapVariablesAsset* nvs = (newVarTarget_ >= 0 ? makerStore_.GetSharedVariables(newVarTarget_) : CurrentVariables())) {
				// Add VariableUnit 動作
				Variable newVariable{};

				// 初始化 value
				switch ((VarType)variableType_) {
				case VarType::Bool: newVariable = CreateVariable(newName_, newBoolValue_);			break;
				case VarType::Int: newVariable = CreateVariable(newName_, newIntValue_);			break;
				case VarType::Float: newVariable = CreateVariable(newName_, newFloatValue_);			break;
				case VarType::Double: newVariable = CreateVariable(newName_, newDoubleValue_);		break;
				case VarType::String: newVariable = CreateVariable(newName_, newStringValue_);		break;
				case VarType::Vector2: newVariable = CreateVariable(newName_, newVector2Value_);		break;
				case VarType::Vector3: newVariable = CreateVariable(newName_, newVector3Value_);		break;
				case VarType::Vector4: newVariable = CreateVariable(newName_, newVector4Value_);		break;
				}

				/// この MapMaker の Variables に追加
				nvs->vars.variableList.push_back(newVariable);
				nvs->isSaved = false;

				std::string newNumber = std::to_string(newVariableCounter_);
				if (newVariableCounter_ == 0)newNumber = "";
				if (newName_ == "NewVariable" + newNumber) {
					newVariableCounter_++;
				}
				isButtonClicked = true;
			} else {
				/// 後でエラーウィンドウに変わる
				Logger::Log("No MapMaker selected.");
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Close")) {
			isButtonClicked = true;
		}
		if (isButtonClicked) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

// --- 專用 Callback ---
static int InputTextCallback(ImGuiInputTextCallbackData* data) {
	if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
		auto* str = reinterpret_cast<std::string*>(data->UserData);
		str->resize(data->BufTextLen);
		data->Buf = const_cast<char*>(str->c_str());
	}
	return 0;
}

bool MapMakingEditor::InputTextString(const char* label, std::string& str, ImGuiInputTextFlags flags) {
	flags |= ImGuiInputTextFlags_CallbackResize;

	ImGui::Text("%s:", label);
	ImGui::SameLine();

	std::string newLabel = std::string("##") + label; // 隐藏标签

	if (str.capacity() == 0)
		str.reserve(16);

	return ImGui::InputText(
		newLabel.c_str(),
		const_cast<char*>(str.c_str()),
		str.capacity() + 1,
		flags,
		InputTextCallback,
		&str);
}

bool MapMakingEditor::InputBigTextString(const char* label, std::string& str, ImGuiInputTextFlags flags) {
	flags |= ImGuiInputTextFlags_CallbackResize;

	ImGui::Text("%s:", label);

	std::string newLabel = std::string("##") + label; // 隐藏标签

	if (str.capacity() == 0)
		str.reserve(16);

	// 取得視窗內容區域大小（扣掉 Text 的高度）
	ImVec2 avail = ImGui::GetContentRegionAvail();

	// 行の高さを取得
	float lineHeight = ImGui::GetTextLineHeightWithSpacing();

	// 下方 padding
	avail.y -= ImGui::GetTextLineHeight();
	avail.y -= lineHeight * 2;

	// 字一個分の左右 padding を追加
	float padX = ImGui::GetFontSize();
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padX, ImGui::GetStyle().FramePadding.y));

	bool result = ImGui::InputTextMultiline(
		newLabel.c_str(),
		const_cast<char*>(str.c_str()),
		str.capacity() + 1,
		avail,
		flags,
		InputTextCallback,
		&str);

	ImGui::PopStyleVar();

	// 下方 padding
	ImGui::Dummy(ImVec2(0, ImGui::GetTextLineHeight()));

	return result;
}

void MapMakingEditor::InputCheckbox(const char* label, bool& value) {
	ImGui::Text("%s:", label);
	ImGui::SameLine();
	std::string newLabel = std::string("##") + label;
	ImGui::Checkbox(newLabel.c_str(), &value);
}

void MapMakingEditor::InputInt(const char* label, int& value) {
	ImGui::Text("%s:", label);
	ImGui::SameLine();
	std::string newLabel = std::string("##") + label;
	ImGui::InputInt(newLabel.c_str(), &value);
}

void MapMakingEditor::InputFloat(const char* label, float& value) {
	ImGui::Text("%s:", label);
	ImGui::SameLine();
	std::string newLabel = std::string("##") + label;
	ImGui::InputFloat(newLabel.c_str(), &value);
}

void MapMakingEditor::InputDouble(const char* label, double& value) {
	ImGui::Text("%s:", label);
	ImGui::SameLine();
	std::string newLabel = std::string("##") + label;
	ImGui::InputDouble(newLabel.c_str(), &value);
}

void MapMakingEditor::InputVector2(const char* label, Vector2& vec) {

	ImGui::Text("%s:", label);
	ImGui::SameLine();
	std::string newLabel = std::string("##") + label;
	ImGui::InputFloat2(newLabel.c_str(), &vec.x);
}

void MapMakingEditor::InputVector3(const char* label, Vector3& vec) {

	ImGui::Text("%s:", label);
	ImGui::SameLine();
	std::string newLabel = std::string("##") + label;
	ImGui::InputFloat3(newLabel.c_str(), &vec.x);
}

void MapMakingEditor::InputVector4(const char* label, Vector4& vec) {

	ImGui::Text("%s:", label);
	ImGui::SameLine();
	std::string newLabel = std::string("##") + label;
	ImGui::InputFloat4(newLabel.c_str(), &vec.x);
}

#endif

/// ImDrawList* draw = ImGui::GetWindowDrawList();
/// ImVec2 p = ImGui::GetCursorScreenPos();
/// draw->AddRectFilled(ImVec2(p.x, p.y), ImVec2(p.x + 100, p.y + 50), IM_COL32(0, 255, 0, 255));

void MapMakingEditor::ImGuiMapDetail(MapInfo& info) {
	const MapData* pd = FindMapData(info.mapDataName);
	const int blank = pd ? pd->blankId : 0;
	MapGrid& map = info.tileMapData;

	if (InputTextString("Name", map.name)) info.isSaved = false;

	/// 使う MapData（名前で紐づけ）
	const char* preview = info.mapDataName.empty() ? "(none)" : info.mapDataName.c_str();
	if (ImGui::BeginCombo("MapData", preview)) {
		for (const auto& d : mapDataList_) {
			if (ImGui::Selectable(d.dataName.c_str(), d.dataName == info.mapDataName)) {
				info.mapDataName = d.dataName;
				info.isSaved = false;
			}
		}
		ImGui::EndCombo();
	}
	if (!info.mapDataName.empty() && !FindMapData(info.mapDataName)) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "MapData not found!");
	}

	/// サイズは Apply で反映（縮めると消えるので、打つたびには変えない）
	ImGui::InputInt2("Size (W,H)", mapResizeBuf_);
	if (ImGui::Button("Apply Size")) {
		map.Resize((std::max)(1, mapResizeBuf_[0]), (std::max)(1, mapResizeBuf_[1]), blank);
		info.isSaved = false;
		mapFocusIndex_ = -2;                 // カメラを全体に合わせ直す
	}
	ImGui::SameLine();
	if (ImGui::Button("Clear")) { map.Fill(blank); info.isSaved = false; }

	ImGui::TextDisabled("File: %s", info.savePath.empty() ? "(Unsaved)" : info.savePath.c_str());
}

void MapMakingEditor::ImGuiMapPreview(MapInfo& info, int focusKey, bool editable) {
	MapGrid& map = info.tileMapData;
	if (map.Height() == 0 || map.Width() == 0) {
		ImGui::TextDisabled(editable ? "Select a map from MapList." : "Press Generate.");
		return;
	}
	MapData* palette = FindMapData(info.mapDataName);
	const Vector2 sp = palette ? palette->cellSpacing : Vector2{ 1.0f, 1.0f };
	const int H = map.Height();

	if (focusKey != mapFocusIndex_) {
		mapFocusIndex_ = focusKey;
		FocusMapCamera(map, sp);
	}

	/// ===== 1. 見本 Object を物件ごとに用意 =====
	std::unordered_map<int, Object*> live;                    // 今の MapData にある物件だけ（消した物件は描かない）
	if (palette) {
		for (const MapUnit& unit : palette->units) {
			auto& obj = mapTileTemplates_[unit.id];
			SyncUnitObject(obj, unit);                            // モデルが変わった時だけ作り直す
			if (obj) live[unit.id] = obj.get();
		}
	}

	/// ===== 2. マスごとに見本をコピーして位置だけずらす =====
	mapPreviewCells_.clear();
	mapPreviewPtrs_.clear();
	int instanceCount = 0;
	bool overflow = false;
	for (int y = 0; y < H && !overflow; ++y) {
		for (int x = 0; x < map.Width(); ++x) {
			auto it = live.find(map.cells[y][x].id);
			if (it == live.end()) continue;                       // 0（空き）/ 未定義 / モデル無し
			const int parts = (int)it->second->objectParts_.size();
			if (instanceCount + parts > kMaxPreviewInstances) { overflow = true; break; }

			ObjectData cell = *it->second;                        // Object の ObjectData 部分だけコピー
			const Vector3 c = CellToWorld(x, y, H, sp);
			Vector3& t = cell.mainPosition.transform.translate;
			t = Vector3{ t.x + c.x, t.y + c.y, t.z + c.z };       // Object Detail の Translate はオフセットとして残る
			mapPreviewCells_.push_back(std::move(cell));
			instanceCount += parts;
		}
	}
	for (auto& c : mapPreviewCells_) mapPreviewPtrs_.push_back(&c);   // push_back が全部終わってからポインタを取る

	/// ===== 3. 画像 + 入力 =====
	const ImVec2 avail = ImGui::GetContentRegionAvail();
	float w = avail.x;
	float h = w * 0.75f;
	if (h > avail.y) { h = avail.y; w = h / 0.75f; }
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - w) * 0.5f);

	const ImVec2 p = ImGui::GetCursorScreenPos();
	const ImVec2 size(w, h);
	DrawEngine* de = system_->GetDrawEngine();

	ImGui::Image((ImTextureID)de->GetPreviewTextureID(), size);
	ImGui::SetCursorScreenPos(p);
	ImGui::InvisibleButton("##mapPreview", size,
		ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);

	const float camSpeed = (std::max)(1.0f, (std::max)(sp.x, sp.y) * (std::max)(map.Width(), H) * 0.25f);
	if (UpdateFreeCamera(mapCamPos_, mapCamRot_, camSpeed)) FocusMapCamera(map, sp);   // ← InvisibleButton の直後
	const bool hovered = ImGui::IsItemHovered();
	const bool active = ImGui::IsItemActive();

	Matrix4x4 view = Inverse(MakeAffineMatrix(Vector3{ 1.0f, 1.0f, 1.0f }, mapCamRot_, mapCamPos_));
	Matrix4x4 proj = MakePerspectiveFovMatrix(0.7f, 512.0f / 384.0f, 0.05f, 2000.0f);
	Matrix4x4 viewProj = view * proj;
	const Matrix4x4 toScreen = MakeScreenMatrix(viewProj, p, size);

	/// ===== 4. 道具ごとの入力 =====
	ImGuiIO& io = ImGui::GetIO();
	int cx = -1, cy = -1;
	const bool onCell = (hovered || active) && ScreenToCell(io.MousePos, toScreen, map, sp, cx, cy);
	const int blank = palette ? palette->blankId : 0;
	const MapTool tool = editable ? mapTool_ : MapTool::None;

	auto apply = [&](const CellList& cells, int value) {
		bool changed = false;
		for (const auto& [x, y] : cells) {
			if (map.InBounds(x, y) && PlaceUnit(map.cells[y][x], value, palette)) changed = true;
		}
		if (changed) info.isSaved = false;
		};

	/// ペン / 消しゴム：押している間ずっと
	if ((tool == MapTool::Paint || tool == MapTool::Erase) && onCell && active && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		apply({ { cx, cy } }, tool == MapTool::Paint ? paintUnitId_ : blank);
		selCellX_ = cx;
		selCellY_ = cy;
	}

	/// 塗りつぶし：クリックした瞬間に1回だけ
	if (tool == MapTool::Fill && onCell && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		if (FloodFill(map, cx, cy, paintUnitId_, palette) > 0) info.isSaved = false;
	}

	/// 選択：道具なしでクリックしたマスを選ぶ（生成結果のプレビューでは選ばない）
	if (editable && tool == MapTool::None && onCell && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		selCellX_ = cx;
		selCellY_ = cy;
	}

	/// 四角 / 円：押したマス 〜 離したマス
	const bool shapeTool = (tool == MapTool::Rect || tool == MapTool::Circle);
	if (!shapeTool) shapeDragging_ = false;
	CellList shapeCells;
	if (shapeTool) {
		if (onCell && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
			shapeDragging_ = true;
			shapeX0_ = shapeX1_ = cx;
			shapeY0_ = shapeY1_ = cy;
		}
		if (shapeDragging_) {
			/// マップの外に出ても端に寄せて追いかける（ScreenToCell は範囲外でも座標は入れてくれる）
			int ex = shapeX1_, ey = shapeY1_;
			ScreenToCell(io.MousePos, toScreen, map, sp, ex, ey);
			ex = std::clamp(ex, 0, map.Width() - 1);
			ey = std::clamp(ey, 0, H - 1);

			/// Shift：正方形 / 正円
			if (io.KeyShift) {
				const int side = (std::max)(std::abs(ex - shapeX0_), std::abs(ey - shapeY0_));
				ex = shapeX0_ + (ex >= shapeX0_ ? side : -side);
				ey = shapeY0_ + (ey >= shapeY0_ ? side : -side);
			}
			shapeX1_ = ex;
			shapeY1_ = ey;

			shapeCells = (tool == MapTool::Rect)
				? RectCells(shapeX0_, shapeY0_, shapeX1_, shapeY1_, shapeFilled_)
				: EllipseCells(shapeX0_, shapeY0_, shapeX1_, shapeY1_, shapeFilled_);

			if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {             // キャンセル
				shapeDragging_ = false;
				shapeCells.clear();
			} else if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
				apply(shapeCells, paintUnitId_);
				shapeDragging_ = false;
			}
		}
	}

	/// ===== 5. 重ね描き（外枠・カーソルのマス・文字） =====
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->PushClipRect(p, ImVec2(p.x + w, p.y + h), true);

	auto project = [&](float x, float y, ImVec2& out) {
		const Vector3 s = viewFinalTransform(Vector3{ x, y, 0.0f }, toScreen);
		if (s.z < 0.0f || s.z > 1.0f) return false;
		out = ImVec2(s.x, s.y);
		return true;
		};
	auto worldRect = [&](float x0, float y0, float x1, float y1, ImU32 col, float thickness) {
		ImVec2 a, b, c, d;
		if (project(x0, y0, a) && project(x1, y0, b) && project(x1, y1, c) && project(x0, y1, d)) {
			dl->AddQuad(a, b, c, d, col, thickness);
		}
		};
	auto worldFill = [&](float x0, float y0, float x1, float y1, ImU32 col) {
		ImVec2 a, b, c, d;
		if (project(x0, y0, a) && project(x1, y0, b) && project(x1, y1, c) && project(x0, y1, d)) {
			dl->AddQuadFilled(a, b, c, d, col);
		}
		};

	/// モデルが無いマス（MapData 無し・未定義の ID）は色で塗る → 生成結果が見えるように
	for (int y = 0; y < H; ++y) {
		for (int x = 0; x < map.Width(); ++x) {
			const int id = map.cells[y][x].id;
			if (id == blank || live.count(id)) continue;           // 空き / モデルで描いている
			const unsigned h = static_cast<unsigned>(id) * 2654435761u;   // ID ごとに違う色
			const ImU32 col = IM_COL32(80 + (h & 0x7F), 80 + ((h >> 8) & 0x7F), 80 + ((h >> 16) & 0x7F), 200);
			const Vector3 c = CellToWorld(x, y, H, sp);
			worldFill(c.x - sp.x * 0.5f, c.y - sp.y * 0.5f, c.x + sp.x * 0.5f, c.y + sp.y * 0.5f, col);
		}
	}

	worldRect(0.0f, 0.0f, map.Width() * sp.x, H * sp.y, IM_COL32(255, 255, 255, 90), 1.0f);
	/// 四角・円：離すと塗られるマスを半透明で表示
	for (const auto& [x, y] : shapeCells) {
		const Vector3 c = CellToWorld(x, y, H, sp);
		worldFill(c.x - sp.x * 0.5f, c.y - sp.y * 0.5f, c.x + sp.x * 0.5f, c.y + sp.y * 0.5f, IM_COL32(90, 200, 255, 90));
	}

	/// 選んだマス：黄色の枠（道具に関係なく、編集できる時は出す）
	if (editable && map.InBounds(selCellX_, selCellY_)) {
		const Vector3 c = CellToWorld(selCellX_, selCellY_, H, sp);
		worldRect(c.x - sp.x * 0.5f, c.y - sp.y * 0.5f, c.x + sp.x * 0.5f, c.y + sp.y * 0.5f, IM_COL32(255, 220, 60, 255), 3.0f);
	}

	if (onCell) {
		const Vector3 c = CellToWorld(cx, cy, H, sp);
		const ImU32 col = (tool == MapTool::Erase) ? IM_COL32(255, 90, 90, 255)
			: (tool == MapTool::Paint) ? IM_COL32(90, 255, 140, 255) : IM_COL32(255, 255, 255, 160);
		worldRect(c.x - sp.x * 0.5f, c.y - sp.y * 0.5f, c.x + sp.x * 0.5f, c.y + sp.y * 0.5f, col, 2.0f);
	}

	char buf[128];
	snprintf(buf, sizeof(buf), "%s  (%d x %d)", map.name.c_str(), map.Width(), H);
	dl->AddText(ImVec2(p.x + 8.0f, p.y + 6.0f), IM_COL32(170, 180, 198, 255), buf);
	if (onCell) {
		snprintf(buf, sizeof(buf), "(%d, %d)  id = %d", cx, cy, map.cells[cy][cx].id);
		dl->AddText(ImVec2(p.x + 8.0f, p.y + 24.0f), IM_COL32(170, 180, 198, 255), buf);
	}
	if (!palette) dl->AddText(ImVec2(p.x + 8.0f, p.y + 42.0f), IM_COL32(255, 120, 120, 255), "No MapData linked (Map Detail)");
	if (overflow) dl->AddText(ImVec2(p.x + 8.0f, p.y + 60.0f), IM_COL32(255, 200, 80, 255), "Too many blocks: preview truncated");
	dl->AddText(ImVec2(p.x + 8.0f, p.y + h - 20.0f), IM_COL32(120, 130, 150, 255), editable
		? "LMB: tool (Shift: square/circle, Esc: cancel)   RMB: look   MMB: pan   Wheel: zoom   R: focus"
		: "RMB: look   MMB: pan   Wheel: zoom   R: focus");
	dl->PopClipRect();

	/// ===== 6. 描画申請 =====
	DrawEngine::PreviewRequest req;
	req.active = true;
	req.objects = mapPreviewPtrs_;
	req.view.view = view;
	req.view.proj = proj;
	req.view.position = mapCamPos_;
	de->SetPreviewRequest(req);
}

void MapMakingEditor::ImGuiMapToolbar() {
	/// 押されている道具はボタンの色を変える。もう一度押すと解除
	auto toolButton = [this](const char* label, MapTool tool) {
		const bool on = (mapTool_ == tool);
		if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
		if (ImGui::Button(label)) mapTool_ = on ? MapTool::None : tool;
		if (on) ImGui::PopStyleColor();
		};

	toolButton("Paint", MapTool::Paint);
	ImGui::SameLine();
	toolButton("Erase", MapTool::Erase);
	ImGui::SameLine();
	toolButton("Fill", MapTool::Fill);
	ImGui::SameLine();
	toolButton("Rect", MapTool::Rect);
	ImGui::SameLine();
	toolButton("Circle", MapTool::Circle);
	ImGui::SameLine();
	ImGui::Checkbox("Filled", &shapeFilled_);
	ImGui::SetItemTooltip("四角・円：ON = 塗りつぶし / OFF = 外周だけ");
	ImGui::SameLine();
	ImGui::TextDisabled("|");
	ImGui::SameLine();

	/// 塗る物件（選択中のマップが使う MapData から）
	MapInfo* info = (currentMapIndex_ >= 0 && currentMapIndex_ < (int)mapList_.size()) ? &mapList_[currentMapIndex_] : nullptr;
	MapData* palette = info ? FindMapData(info->mapDataName) : nullptr;
	const MapUnit* cur = palette ? palette->FindUnit(paintUnitId_) : nullptr;
	const std::string preview = cur ? "[" + std::to_string(cur->id) + "] " + cur->name
		: (palette && paintUnitId_ == palette->blankId ? "[" + std::to_string(paintUnitId_) + "] Blank" : "(none)");

	ImGui::SetNextItemWidth(180.0f);
	ImGui::BeginDisabled(palette == nullptr);
	if (ImGui::BeginCombo("##PaintTile", preview.c_str())) {
		if (ImGui::Selectable(("[" + std::to_string(palette->blankId) + "] Blank").c_str(), paintUnitId_ == palette->blankId)) {
			paintUnitId_ = palette->blankId;
		}
		for (const auto& u : palette->units) {
			const std::string label = "[" + std::to_string(u.id) + "] " + u.name;
			if (ImGui::Selectable(label.c_str(), u.id == paintUnitId_)) paintUnitId_ = u.id;
		}
		ImGui::EndCombo();
	}
	ImGui::EndDisabled();

	ImGui::SameLine();
	ImGui::SetNextItemWidth(80.0f);
}

MapMakingEditor::MapInfo& MapMakingEditor::GetMakerOutputMap() {
	if (MapMakerAsset* m = CurrentMaker()) {
		for (MapInfo& info : mapList_) {
			if (!m->targetMapName.empty() && info.tileMapData.name == m->targetMapName) return info;
		}
	}
	return currentMapInfo_;     // 選んでいない / 見つからない → Editor Map
}

void MapMakingEditor::GenerateCurrentMaker() {
	MapMakerAsset* maker = CurrentMaker();
	if (!maker) {
		debugText_ += "Generate Error: No map maker selected.\n";
		return;
	}

	/// 1. 編集中の腳本を函數に入れる（Apply と同じ）
	CommitCode();
	MapInfoLoadJson();

	/// 2. 出力先を探す
	MapInfo& out = GetMakerOutputMap();
	const bool toEditorMap = (&out == &currentMapInfo_);
	const MapData* data = FindMapData(out.mapDataName);
	const int blank = data ? data->blankId : 0;

	/// 3. 生成（エンジン側：MapMaker → Function → Variables をたどって実行。ゲームと同じ）
	std::vector<std::string> errors;
	MapGrid result = ToMapGrid(makerStore_.Generate(currentMakerIndex_, blank, -1, &errors), out.mapDataName);
	for (const auto& e : errors) debugText_ += "Script Error: " + e + "\n";

	/// 4. 出力（名前は出力先のものを残す）
	result.name = toEditorMap ? maker->name : out.tileMapData.name;
	/// 標識：種類が同じマスは前の標識を残す / 変わったマス・新しいマスは autoAdd を付ける
	const MapData* genData = FindMapData(out.mapDataName);
	for (int y = 0; y < result.Height(); ++y) {
		for (int x = 0; x < result.Width(); ++x) {
			Cell& c = result.cells[y][x];
			if (out.tileMapData.InBounds(x, y) && out.tileMapData.cells[y][x].id == c.id) {
				c.props = std::move(out.tileMapData.cells[y][x].props);
			} else {
				AddAutoProps(c, genData);
			}
		}
	}
	out.tileMapData = std::move(result);
	if (!toEditorMap) out.isSaved = false;
	mapFocusIndex_ = -2;                         // 大きさが変わるのでカメラを合わせ直す
	debugText_ += "Generate: " + out.tileMapData.name + "\n";
}

void MapMakingEditor::SelectMaker(int handle) {
	CommitCode();                                              // 編集中の腳本を今の函數に戻す
	currentMakerIndex_ = makerStore_.GetMaker(handle) ? handle : -1;
	currentVariableIndex_ = -1;

	/// 最初の函數を開く
	MapMakerAsset* m = CurrentMaker();
	currentFunctionSlot_ = (m && !m->functions.empty()) ? 0 : -1;
	MapFunctionAsset* f = CurrentFunction();
	codeingText_ = f ? f->code : std::string();
	MapInfoLoadJson();

}

/// ====================== MapMaker（Store）の小道具 ====================== ///

MapMakerAsset* MapMakingEditor::CurrentMaker() {
	return makerStore_.GetMaker(currentMakerIndex_);

}

MapFunctionAsset* MapMakingEditor::CurrentFunction() {
	MapMakerAsset* m = CurrentMaker();
	if (!m || currentFunctionSlot_ < 0 || currentFunctionSlot_ >= (int)m->functions.size()) return nullptr;
	return makerStore_.GetFunction(m->functions[currentFunctionSlot_].functionHandle);

}

MapVariablesAsset* MapMakingEditor::CurrentVariables() {
	return makerStore_.GetMakerVariables(currentMakerIndex_);
}

void MapMakingEditor::CommitCode() {
	MapMakerAsset* m = CurrentMaker();
	if (!m || currentFunctionSlot_ < 0 || currentFunctionSlot_ >= (int)m->functions.size()) return;
	const int fh = m->functions[currentFunctionSlot_].functionHandle;
	MapFunctionAsset* f = makerStore_.GetFunction(fh);
	if (f && f->code != codeingText_) makerStore_.SetFunctionCode(fh, codeingText_);   // 変わった時だけ（AST も作り直す）

}

void MapMakingEditor::SelectFunctionSlot(int slot) {
	CommitCode();                                              // 前の函數に書いてから切り替える
	MapMakerAsset* m = CurrentMaker();
	currentFunctionSlot_ = (m && slot >= 0 && slot < (int)m->functions.size()) ? slot : -1;
	currentVariableIndex_ = -1;
	MapFunctionAsset* f = CurrentFunction();
	codeingText_ = f ? f->code : std::string();
	MapInfoLoadJson();
}

void MapMakingEditor::LoadFunctionPresets() {
	functionPresets_.clear();
	std::error_code ec;
	if (!std::filesystem::exists(kPresetFolder, ec)) return;

	for (const auto& e : std::filesystem::directory_iterator(kPresetFolder, ec)) {
		if (e.path().extension() != ".json") continue;
		std::ifstream in(e.path());
		const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);   // 壊れたファイルは飛ばす
		if (j.is_discarded() || !j.contains("code")) continue;               // Function ファイルだけ
		functionPresets_.push_back({ j.value("name", e.path().stem().string()), j.value("code", std::string()) });
	}
	/// 名前順
	std::sort(functionPresets_.begin(), functionPresets_.end(),
		[](const FunctionPreset& a, const FunctionPreset& b) { return a.name < b.name; });
}

void MapMakingEditor::FlushStoreLog() {
	for (const auto& l : makerStore_.Log()) debugText_ += l + "\n";
	makerStore_.Log().clear();

}

std::string MapMakingEditor::ToProjectRelative(const std::string& path) {
	namespace fs = std::filesystem;
	/// まだプロジェクトが無い → ファイルのフォルダの親（MapMakerData の下なら、さらにその親）をプロジェクトにする
	if (makerStore_.GetRoot().empty()) {
		fs::path root = fs::path(path).parent_path().parent_path();
		if (root.filename() == "MapMakerData") root = root.parent_path();
		makerStore_.SetRoot(root.string());
	}
	std::error_code ec;
	const std::string rel = fs::relative(path, makerStore_.GetRoot(), ec).generic_string();
	if (ec || rel.empty() || rel.rfind("..", 0) == 0) {
		debugText_ += "Load Error: the file must be inside the project folder: " + makerStore_.GetRoot() + "\n";
		return {};
	}
	return rel;
}
