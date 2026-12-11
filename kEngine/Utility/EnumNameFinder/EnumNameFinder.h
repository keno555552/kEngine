#pragma once
#include <string>
#include <map>
#include <optional>

/// enum class の情報表（名前＋任意のデータ）
/// ・使う enum ごとに EnumInfoMap<T> を特殊化して、1行 = 1つの値の情報を並べる
/// ・名前以外のデータが要る enum は EnumInfo<T> も特殊化する（必ず name を持つこと）
/// ・使用するときは対応の .h を include すること

/// 1つの enum 値の情報（デフォルトは名前だけ）
template <typename T>
struct EnumInfo {
	std::string name;
};

template <typename T>
inline const std::map<T, EnumInfo<T>> EnumInfoMap{};

/// 値 → 名前
template <typename T>
std::string GetEnumName(T value) {
	const auto& infoMap = EnumInfoMap<T>;
	auto it = infoMap.find(value);
	if (it != infoMap.end()) {
		return it->second.name;
	}
	return "Unknown";
}

/// 名前 → 値（見つからなければ std::nullopt）
template <typename T>
std::optional<T> FindEnumByName(const std::string& name) {
	for (const auto& [value, info] : EnumInfoMap<T>) {
		if (info.name == name) return value;
	}
	return std::nullopt;
}