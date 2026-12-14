# kEngine

### Master
|Debug|Release|
|:---|:---|
|[![DebugBuild](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml/badge.svg?branch=master)](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml)|[![ReleaseBuild](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml/badge.svg?branch=master)](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml)|

||GE_master|CG_master|AL_master|
|:---|:---|:---|:---|
|Debug|[![DebugBuild](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml/badge.svg?branch=GE_master)](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml) |[![DebugBuild](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml/badge.svg?branch=CG_master)](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml)|[![DebugBuild](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml/badge.svg?branch=AL_master)](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml)|
|Release|[![ReleaseBuild](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml/badge.svg?branch=GE_master)](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml)|[![ReleaseBuild](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml/badge.svg?branch=CG_master)](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml)|[![ReleaseBuild](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml/badge.svg?branch=AL_master)](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml)|

### AL評価課題1
||Debug|Release|
|:---|:---|:---|
|Build|||
|自分確認|||
|評価課題1|||
|評価課題2|||

### AL確認課題
||AL3-1章|AL3-2章|AL3-3章|
|:---|:---|:---|:---|
|Debug|他のプロジェクト|[![DebugBuild](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml/badge.svg?branch=AL3_02_master)](https://github.com/keno555552/kEngine/actions/workflows/DebugBuild.yml)||
|Release|他のプロジェクト|[![ReleaseBuild](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml/badge.svg?branch=AL3_02_master)](https://github.com/keno555552/kEngine/actions/workflows/ReleaseBuild.yml)||
|完成確認|完成|未完成||

### 調整データの外部ファイル（SR1 02_02）
ゲームの調整データはコードに直接書かず、外部ファイルから読み込んでいます。

| データ | 場所 | 形式 | 読み込むクラス | 編集ツール |
|:---|:---|:---|:---|:---|
| マップ（地形） | `GAME/resources/Stage/1YearGame/Maps/*.csv` | csv | `MapChipManager::LoadLayer` | MapEditor |
| マップのオブジェクト・敵の配置 | マップと同名の `*.json` | json | `MapReader` | MapEditor |
| マップ自動生成スクリプト | ユーザーが選ぶプロジェクトフォルダ（初期値：デスクトップ） | json | `MapMakerData` | MapMaker（MapEditor 内） |
| エフェクト | `GAME/resources/Effect/<名前>/*.json` | json | `EffectAdapter` / `EffectController` | EffectEditor |
| デバッグ・チート設定 | `./cheat_settings.json` | json | `CheatEngine` | ImGui |

- ゲーム側で使うエフェクトは `GAME/EffectController/EffectController.cpp` の `kTable` に「種類 → ファイルパス」を並べるだけで追加できます。
- MapEditor／EffectEditor は単独のエディタとしても起動でき、ゲームを再ビルドせずにデータを調整できます。
