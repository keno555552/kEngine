#pragma once
#include <vector>
#include <string>
#include "Object\Object.h"
#include "config.h"

/// マスの標識：[(x, y)][名前] = 値（csv の「#prop,x,y,名前,値」）
struct Cell {
	int id = 0;
	std::vector<std::pair<std::string, float>> props;   // 名前:値（空なら allocation なし）

	/// 標識を設定（同じ名前があれば上書き）
	void SetProp(const std::string& name, float value);
	/// 標識の値（無ければ def）
	float GetProp(const std::string& name, float def = 0.0f) const;
	/// 標識を探す（無ければ nullptr）。同じ名前が 2 つあれば後ろの方
	const float* FindProp(const std::string& name) const;
	/// 標識を消す
	void RemoveProp(const std::string& name);
};

/// 物件の種類に付ける標識（名前＋値）
///  - autoAdd = true ：この物件を塗ったマスに自動で付く（看板の番号など）
///  - autoAdd = false：種類にだけ持つ（硬さなど）。必要な人が unit から探す
struct UnitProp {
	std::string name;
	float value = 0.0f;
	bool autoAdd = false;
};

/// Mapに置く1種類の物の定義
struct MapUnit {
	int id = 1;                                             // csv に書かれる番号
	std::string name = "NewUnit";                           // 生成時に名前で見分ける（"Player" など）
	bool isDirectTile = true;                               // true : 置くだけ（石・土）/ false : ロジック物（生成は登録した関数で）
	int modelHandle = -1;
	Vector4 previewColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	EngineModelType engineModel = EngineModelType::None;
	EngineModelParams engineParams{};                       // engineModel が None 以外の時だけ意味がある

	Transform transform = CreateDefaultTransform();
	MaterialConfig material = InitMaterialConfig();
	std::vector<UnitProp> props{};                          // この物件の種類に付ける標識（autoAdd = true のものはマスに自動で付く）
	/// 標識を探す（無ければ nullptr）。同じ名前が 2 つあれば後ろの方
	const UnitProp* FindProp(const std::string& name) const;
};

/// Mapの大定義
struct MapData {
	std::string dataName{};
	int xSize{};
	int ySize{};
	int startX{};
	int startY{};
	int blankId = 0;                                        // 空白マスの番号
	Vector2 cellSpacing = { 1.0f, 1.0f };                   // マスの間隔（x = 横 / y = 縦）
	std::vector<MapUnit> units{};

	bool isSaved = false;
	std::string savePath;

	/// 検索（見つからなければ nullptr）
	const MapUnit* FindUnit(const std::string& name) const;
	const MapUnit* FindUnit(int id) const;
	MapUnit* FindUnit(const std::string& name);
	MapUnit* FindUnit(int id);
	/// 次に使える番号（空白とも被らない）
	int NextUnitId() const;
	/// id を newId に。newId を使っている物（空白も含む）があれば入れ替え
	void ChangeId(int oldId, int newId);
	/// units を id の小さい順に並べる（同じ id は今の順番のまま）
	/// trackIndex：選択中の index を渡すと、並べ替え後もその物件を指すように直す
	/// 戻り値：順番が変わったら true
	bool SortUnitsById(int* trackIndex = nullptr);
};

/// Mapの資料(csvから読み込みの資料)
struct MapGrid {
	std::string name;													// ファイル名（拡張子なし）
	std::string mapDataName;											// csv 最後の「#mapData,名前」（無ければ空）
	std::vector<std::vector<Cell>> cells;								// [y][x]、y = 0 が一番上の行

	int Width() const { return cells.empty() ? 0 : (int)cells[0].size(); }
	int Height() const { return (int)cells.size(); }

	/// (x, y) が地図の中か
	bool InBounds(int x, int y) const;
	/// サイズ変更（今の内容・標識は残す、増えた分は fillId）
	void Resize(int width, int height, int fillId);
	/// 全マスを fillId に（標識も消す）
	void Fill(int fillId);
};