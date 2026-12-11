#pragma once
#include "Utility/EnumNameFinder/EnumNameFinder.h"

enum class RenderModelType {

	/// 描画モデルの種類
	Static = 0,
	Skinned,
	DebugLine,
	Environment,
	Sprite2D,
	FlameNeonGlow,
	Liquid,

	/// PostProcess用の描画モデル
	ColorGradient,
	Vignette,
	Blur,
	Outline,
	OutlinePrewittDepth,
	Dissolve,
	Noise,
	FullscreenQuad,

	/// RenderModelの数
	NumOfRenderModels,
};

template <>
inline const std::map<RenderModelType, EnumInfo<RenderModelType>> EnumInfoMap<RenderModelType> = {
	{ RenderModelType::Sprite2D				,{ "Sprite2D" } },
	{ RenderModelType::Static				,{ "Static" } },
	{ RenderModelType::Skinned				,{ "Skinned" } },
	{ RenderModelType::DebugLine			,{ "DebugLine" } },
	{ RenderModelType::Environment			,{ "Environment" } },
	{ RenderModelType::FlameNeonGlow		,{ "FlameNeonGlow" } },
	{ RenderModelType::Liquid				,{ "Liquid" } },

	{ RenderModelType::FullscreenQuad		,{ "FullscreenQuad" } },
	{ RenderModelType::ColorGradient		,{ "ColorGradient" } },
	{ RenderModelType::Vignette				,{ "Vignette" } },
	{ RenderModelType::Blur					,{ "Blur" } },
	{ RenderModelType::Outline				,{ "Outline" } },
	{ RenderModelType::OutlinePrewittDepth	,{ "OutlinePrewittDepth" } },
	{ RenderModelType::Dissolve				,{ "Dissolve" } },
	{ RenderModelType::Noise				,{ "Noise" } }
};
