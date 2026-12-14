#pragma once
#include "Data/Render/GPUData/RenderCommandGPU.h"
#include "Data/Render/GPUData/BlurDataGPU.h"

class DrawEngine;
class PostProcessPass
{
public:
	virtual void Run(DrawEngine* engine) = 0;
	virtual void SetCommandGPU(const RenderCommandGPU& commandGPU) {};
	virtual void SetKernel(const KernelDataGPU& kernelData) {};
	std::string GetPassName() { return passName_; }

public:
	/// 最終的にBackBufferにコピーするためのPass
	static void FinalCopy(DrawEngine* engine);

protected:
	void RunCopy(
		DrawEngine* engine);

	void RunColorGrading(
		DrawEngine* engine,
		const RenderCommandGPU& command);

	void RunVignette(
		DrawEngine* engine,
		const RenderCommandGPU& command);

	void RunBlur(
		DrawEngine* engine,
		const RenderCommandGPU& command,
		const KernelDataGPU& kernelData);

	void RunOutline(
		DrawEngine* engine,
		const RenderCommandGPU& command);

	void RunOutlinePrewittDepth(
		DrawEngine* engine,
		const RenderCommandGPU& command);

	void RunDissolve(
		DrawEngine* engine,
		const RenderCommandGPU& command,
		int dissolveTextureIndex);

	void RunNoise(
		DrawEngine* engine,
		const RenderCommandGPU& commandGPU);

	std::string passName_{ "defaultPass" };
};

/// ==================  調試中　================== ///
class CopyPass : public PostProcessPass {
public:
	CopyPass(const RenderCommandGPU& commandGPU);
	void Run(DrawEngine* engine)override;
};

class ColorGradingPass : public PostProcessPass {
public:
	ColorGradingPass(const RenderCommandGPU& commandGPU);
	void Run(DrawEngine* engine)override;
	void SetCommandGPU(const RenderCommandGPU& commandGPU)override;
public:
	RenderCommandGPU commandGPU_{};
};

class VignettePass : public PostProcessPass {
public:
	VignettePass(const RenderCommandGPU& commandGPU);
	void Run(DrawEngine* engine)override;
	void SetCommandGPU(const RenderCommandGPU& commandGPU)override;
public:
	RenderCommandGPU commandGPU_{};
};

class BlurPass : public PostProcessPass {
public:
	BlurPass(const RenderCommandGPU& commandGPU);
	void Run(DrawEngine* engine)override;
	void SetCommandGPU(const RenderCommandGPU& commandGPU)override;
	void SetKernel(const KernelDataGPU& kernelData)override;
public:
	RenderCommandGPU commandGPU_{};
	KernelDataGPU kernelData_{};
};
//TODO: 今BOXしか確認してない、他のはまだ確認してない

class OutlinePass : public PostProcessPass {
public:
	OutlinePass(const RenderCommandGPU& commandGPU);
	void Run(DrawEngine* engine)override;
	void SetCommandGPU(const RenderCommandGPU& commandGPU)override;
	void SetKernel(const KernelDataGPU& kernelData)override;
public:
	RenderCommandGPU commandGPU_{};
	KernelDataGPU kernelData_{};
};
//TODO: 今また確認してない

class OutlinePrewittDepthPass : public PostProcessPass {
public:
	OutlinePrewittDepthPass(const RenderCommandGPU& commandGPU);
	void Run(DrawEngine* engine)override;
	void SetCommandGPU(const RenderCommandGPU& commandGPU)override;
public:
	RenderCommandGPU commandGPU_{};
};

class DissolvePass : public PostProcessPass {
public:
	DissolvePass(const RenderCommandGPU& commandGPU, int dissolveTextureIndex);
	void Run(DrawEngine* engine)override;
	void SetCommandGPU(const RenderCommandGPU& commandGPU)override;
public:
	RenderCommandGPU commandGPU_{};
	int dissolveTextureIndex_{};
};

class NoisePass : public PostProcessPass {
public:
	NoisePass(const RenderCommandGPU& commandGPU);
	void Run(DrawEngine* engine)override;
	void SetCommandGPU(const RenderCommandGPU& commandGPU)override;
public:
	RenderCommandGPU commandGPU_{};
};