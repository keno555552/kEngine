#pragma once
#include <vector>
#include <memory>
#include <map>
#include "externals/nlohmann/json.hpp"
#include "BaseScene.h"
#include "Object/Object.h"
#include "Object/Sprite.h"
#include "Lighting/Light.h"
#include "Camera/DebugCamera.h"
#include "GAME/Object/DetailButton/DetailButton.h"
#include "GameObject/button/button.h"
#include "Tool/DefaultMenu/DefaultMenu.h"
#include "Utility/randomMaker.h"

#include "Tool/MapBulider/TileMap.h"
#include "Tool/MapBulider/Data/GeneratorVariable.h"
#include "Tool/MapBulider/Adapter/ProgramAdapter.h"
#include "Tool/MapBulider/Data/MapMakerData.h"
#include "Tool/MapBulider/Data/MapMakerStore.h"


enum class SelectModeForMME {
	None,
	TileMap,
	MapMaker,
	Variable,
	MapData,
	MapUnit,
};

enum class SelectModeForLeftData {
	MapData,
	MapMaker,
	MapList,
};

class MapMakingEditor : public BaseScene
{
public:
	MapMakingEditor(kEngine* system);
	~MapMakingEditor();

	void Update() override;
	void Draw() override;

	bool IsGeneratorMode() const { return modeEditing_ == 2; }
private:

	/// ============ Data関連 =============///
	struct MapInfo {
		MapGrid tileMapData;
		std::string jsonData;
		std::string savePath;
		bool isSaved = false;
		std::string mapDataName;
	};
	std::vector<MapInfo> mapList_{};

	std::vector<MapData> mapDataList_{};

	/// MapMaker / Function / Variables（ファイルごと。MapMaker → Function → Variables の順につながる）
	MapMakerStore makerStore_;

	/// ============ 選択関連 =============///

	SelectModeForLeftData selectModeForLeftData_ = SelectModeForLeftData::MapData;
	bool isMapDataSelected_ = false;
	bool isMakerSelected_ = false;
	bool isVariableSelected_ = false;
	int currentMapIndex_ = -1;
	int currentMapDataIndex_ = -1;
	int currentMakerIndex_ = -1;          // MapMaker の handle（makerStore_ の番号）
	int currentFunctionSlot_ = -1;        // 今の MapMaker の何番目の函數を編集しているか
	int currentVariableIndex_ = -1;
	int currentUnitIndex_ = -1;

	/// 現在のマップ情報
	MapInfo currentMapInfo_{};

	/// ============= 未保存確認 ==============///
	/// 確認の後に実行する操作
	enum class PendingAction { None, NewProject, LoadProject };
	PendingAction pendingAction_ = PendingAction::None;
	std::string pendingLoadPath_;                 // LoadProject の時の対象

	/// ============= Preview関連 ==============///
	std::unique_ptr<Object> previewObject_;          // 選択中の MapUnit を描くための Object
	int previewFocusIndex_ = -2;                     // 前フレームの対象（変わったらカメラを移す）
	int previewMapDataIndex_ = -1;                   // 前フレームの MapData
	static constexpr int kBlankUnitIndex = -2;

	/// プレビュー用カメラ（ObjectEditor と同じ自由カメラ）
	Vector3 previewCamPos_{ 0.0f, 1.0f, -4.0f };
	Vector3 previewCamRot_{ 0.245f, 0.0f, 0.0f };    // x = pitch（正で下向き）, y = yaw

	/// ====== MapGenerator 関連
	enum class MapTool { 
		None,
		Paint,
		Erase,
		Fill,
		Rect,
		Circle,
	};
	MapTool mapTool_ = MapTool::None;
	int paintUnitId_ = 1;                                   // 塗る物件の代號
	int mapResizeBuf_[2] = { 0, 0 };                        // Map Detail のサイズ入力（Apply で反映）
	bool shapeFilled_ = true;								// 四角・円を塗りつぶすか（false = 外周だけ）
	bool shapeDragging_ = false;							// 四角・円をドラッグ中
	int shapeX0_ = 0, shapeY0_ = 0;							// 押したマス
	int shapeX1_ = 0, shapeY1_ = 0;							// 今のマス
	int selCellX_ = -1, selCellY_ = -1;						// 選択中のマス（道具なしでクリック／単マスで塗った所）

	std::map<int, std::unique_ptr<Object>> mapTileTemplates_;   // 代號 → 見本 Object（モデルが変わった時だけ作り直す）
	std::vector<ObjectData> mapPreviewCells_;               // マスごとの描画データ（毎フレーム作り直す）
	std::vector<ObjectData*> mapPreviewPtrs_;               // ↑のポインタ（DrawEngine に渡す）
	int mapFocusIndex_ = -2;
	Vector3 mapCamPos_{ 0.0f, 0.0f, -20.0f };
	Vector3 mapCamRot_{ 0.0f, 0.0f, 0.0f };

	RandomMaker randomMaker_;

	/// ============ 新規作成関連 =============///
	int newMapCounter_ = 0;
	int newMapDataCounter_ = 0;
	int newMapMakerDataCounter_ = 0;
	int newVariableCounter_ = 0;

	/// 新変数用
	int variableType_ = 0;

	bool newBoolValue_ = false;
	int newIntValue_ = 0;
	float newFloatValue_ = 0.0f;
	double newDoubleValue_ = 0.0;
	std::string newStringValue_ = "";
	Vector2 newVector2Value_ = Vector2(0.0f, 0.0f);
	Vector3 newVector3Value_ = Vector3(0.0f, 0.0f, 0.0f);
	Vector4 newVector4Value_ = Vector4(0.0f, 0.0f, 0.0f, 0.0f);

	std::string newSharedName_ = "Common";    // New Shared の名前
	int sharedToDelete_ = -1;                 // 削除確認中の共用 Variables
	bool openDeleteShared_ = false;           // 確認ウィンドウを開く予約
	int newVarTarget_ = -1;					  // New Variable の追加先（-1 = 自分の Variables、それ以外 = 共用組の handle）

	/// Variables の Load：読んだファイルの変数から選んで、今の函數の Variables にコピーする
	bool showPickVariablesWindow_ = false;
	GeneratorVariable pickVars_;              // 読んだファイルの中身（選ぶ前）
	std::vector<char> pickChecked_;           // チェック（vector<bool> は ImGui に渡せないので char）
	std::string pickSourceName_;              // どのファイルから

	/// save/load 用
	bool useRelativePath_ = true;

	/// TestMap(出力先を選んでいない時の生成先、Map List に入らない・保存しない、プレビュー専用）
	MapInfo generatorScratchMap_{};

	/// ===== エンジン既定 Function（PresetFunction フォルダ） ===== ///
	struct FunctionPreset { std::string name; std::string code; };
	std::vector<FunctionPreset> functionPresets_;
	static constexpr const char* kPresetFolder = "kEngine/EngineAssets/MapMakerEditor/PresetFunction";



	/// ============= UI関連 ==============///
	
	/// ============ レイアウト（画面に対する割合 → ウィンドウを広げると一緒に広がる） =============///
	float leftWidthRatio_  = 0.22f;          // 左列の幅 / 画面の幅
	float rightWidthRatio_ = 0.22f;          // 右列の幅 / 画面の幅
	float leftUpperRatio_  = 1.0f / 3.0f;    // 左の上のリスト / 左のリスト部分の高さ
	float leftMidRatio_	   = 1.0f / 3.0f;		 // 左の真ん中（Function List）/ 左のリスト部分の高さ
	float midBottomRatio_  = 0.30f;          // 中央下（Inspector Details）/ 中央の高さ
	float rightLogRatio_   = 0.20f;          // 右下（Debug Log）/ 画面の高さ
	static constexpr float kMinPanelW = 160.0f;

	/// ============= 左ウィンドウ
	float menuBarHeight_ = 0.0f;

	float leftInspectorWidth_ = 300.0f;
	int modeEditing_ = 0; // 0 = Terrain, 1 = Room
	bool isMapDataWindowOpen_ = true;
	bool isMapMakerWindowOpen_ = true;
	bool isMapDataListWindowOpen_ = true;
	bool isVariablesWindowOpen_ = true;
	bool showNewVariablesWindow_ = false;

	/// ============= 真ん中ウィンドウ
	bool isMTWindowOpen_ = true;
	bool isMBWindowOpen_ = true;

	/// ============= 右ウィンドウ
	float rightInspectorWidth_ = 300.0f;
	float cellPropsH_ = 0.0f;              // Cell Properties の高さ（前のフレーム。出していない時は 0）

	/// ============= 飛び出すウィンドウ
	bool showLoadWindow_ = false;
	bool showSaveWindow_ = false;
	bool showNewWindow_ = false;
	bool showUnsavedWindow_ = false;

	/// ============= Engine Model 選択ウィンドウ ==============///
	bool showEngineModelWindow_ = false;                    // OpenPopup の予約（既存の New 系ウィンドウと同じ方式）
	int engineTargetMapData_ = -1;                          // 開いた時の対象（開いている間に選択が変わっても安全）
	int engineTargetUnit_ = -1;
	EngineModelType engineSelectType_ = EngineModelType::Cube;
	EngineModelParams engineEditParams_{};                  // 入力中の値
	EngineModelParams enginePreviewParams_{};               // 確定した値（プレビュー・作成に使う）
	std::unique_ptr<Object> enginePreviewObject_;           // ウィンドウ内プレビュー用
	std::map<std::string, int> engineModelCache_;           // 作った内蔵モデルの handle（同じ数値で二重に作らない）

	/// 入力データ----------------------(Main!!)
	std::string codeingText_;

	/// セーブパース
	std::string loadFilePath_;
	std::string saveFilePath_;
	std::string projectFilePath_;

	/// NewMapData
	int newMapSize_[2];

	/// DebugData
	std::string debugText_;

	/// 共用
	static constexpr int kMakerFocusKey = -10;
	std::string newName_;
	bool isPause_ = false;
	bool doubleCheck_ = false;

	SelectModeForMME selectMode_ = SelectModeForMME::None;
	bool isSave_ = false;
	bool isLoad_ = false;
	bool isDelete_ = false;


private:
	/// 独立関数
	void DeletePart();

	/// 頼られる関数
	void MapInfoLoadJson();

	/// プレビュー関連
	void SyncUnitObject(std::unique_ptr<Object>& obj, const MapUnit& unit);
	void SyncUnitObject(const MapUnit& unit) { SyncUnitObject(previewObject_, unit); }
	void FocusPreviewCamera(const MapUnit& unit);
	bool UpdateFreeCamera(Vector3& pos, Vector3& rot, float speed);
	void ImGuiObjectPreview(MapData* data);
	void ChangeUnitId(MapData& data, int oldId, int newId);


	/// MapGenerator 関連
	MapData* FindMapData(const std::string& name);
	void SelectMap(int index);
	void FocusMapCamera(const MapGrid& map, const Vector2& sp);
	void ImGuiMapListWindow(ImVec2 size, ImVec2* outputSize, ImVec2 pos, ImVec2* outputPos, float colimenH);
	void ImGuiMapDetail(MapInfo& info);
	void ImGuiMapPreview(MapInfo& info, int focusKey, bool editable);
	void ImGuiMapToolbar();
	MapInfo& GetMakerOutputMap();
	void GenerateCurrentMaker();
	void SelectMaker(int handle);
	/// 今選んでいる MapMaker / 函數 / その函數の Variables（無ければ nullptr）
	MapMakerAsset * CurrentMaker();
	MapFunctionAsset * CurrentFunction();
	MapVariablesAsset * CurrentVariables();
	/// 編集中の腳本を今の函數に入れる（変わっていれば AST も作り直す）
	void CommitCode();
	/// 今の MapMaker の slot 番目の函數を編集する
	void SelectFunctionSlot(int slot);
	/// フォルダの Function ファイルを読む（コンストラクタで 1 回、New の Reload でも）
	void LoadFunctionPresets();
	/// makerStore_ のログを debugText_ に移す
	void FlushStoreLog();
	/// プロジェクトフォルダからの相対パスにする（フォルダの外なら空。まだプロジェクトが無ければ決める）
	std::string ToProjectRelative(const std::string& path);

	/// エンジン内部モデルを呼び出し関連
	int GetEngineModelHandle(EngineModelType type, const EngineModelParams& p);
	void ImGuiEngineModelWindow();

	/// 保存・読み込み関連
	std::string GetModelPath(int modelHandle) const;
	nlohmann::json UnitToJson(const MapUnit& unit, const std::string& baseDir) const;
	MapUnit JsonToUnit(const nlohmann::json& j, const std::string& baseDir);
	nlohmann::json MapDataToJson(const MapData& data, const std::string& baseDir) const;
	MapData JsonToMapData(const nlohmann::json& j, const std::string& baseDir);

	bool SaveProject(const std::string& projectPath);
	bool LoadProject(const std::string& projectPath);
	bool SaveProjectAs();

	void NewProject();                            // 全部空にして新規
	bool HasUnsavedChanges() const;               // どこかに * が付いているか
	void ResetEditingState();                     // 選択・プレビュー等をリセット
	/// 未保存があれば確認してから action を実行（無ければすぐ実行）
	void RequestAction(PendingAction action, const std::string& path = "");
	void RunPendingAction();
	void ImGuiUnsavedWindow();

	std::string ToSavePath(const std::string& path, const std::string& baseDir) const;


	/// ImGui関連
	void ImGuiPart();
	void ImGuiLeftMenuBar();
	void ImGuiRightMenuBar();
	void ImGuiMidWindow();

	void ImGuiMapDataWindow(ImVec2 size, ImVec2* outputSize, ImVec2 pos, ImVec2* outputPos, float colimenH);
	void ImGuiMapMakerWindow(ImVec2 size, ImVec2* outputSize, ImVec2 pos, ImVec2* outputPos, float colimenH);
	void ImGuiSharedVariablesSection(MapMakerAsset& maker);
	bool ImGuiVariableValue(Variable& v);     // 値の入力欄（直したら true）
	void ImGuiCellProperties(MapInfo& info);

	void ImGuiLoadWindow();
	void ImGuiSaveWindow();
	void ImGuiDoubleCheckWindow();
	void ImGuiNewVariablesWindow();
	void ImGuiMapNewWindow();
	void ImGuiScriptReadMe();
	void ImGuiPickVariablesWindow();

	void ImGuiMapUnitDetail(MapData& data, float targetHeight);
	void ImGuiMapDataShowing(MapData& data);
	void ImGuiMapMakerShowing(MapMakerAsset& maker);

	/// 端のドラッグで変わった大きさを割合に戻す（Begin の直後に呼ぶ）
	void ReadLeftPanelDrag(float setH, float totalH, float* heightRatio = nullptr);
	void ReadRightPanelDrag(float setH, float topY);

	bool InputTextString(const char* label, std::string& str, ImGuiInputTextFlags flags = 0);
	bool InputBigTextString(const char* label, std::string& str, ImGuiInputTextFlags flags = 0);
	void InputCheckbox(const char* label, bool& value);
	void InputInt(const char* label, int& value);
	void InputFloat(const char* label, float& value);
	void InputDouble(const char* label, double& value);
	void InputVector2(const char* label, Vector2& vec);
	void InputVector3(const char* label, Vector3& vec);
	void InputVector4(const char* label, Vector4& vec);
};

