#pragma once
#include "Koi/Engine/Assets/AssetHandles.h"
#include "Koi/Engine/Content/Shaders/Interop/Lighting.hlsli"
#include "Koi/Engine/Content/Shaders/Interop/PostProcess.hlsli"
#include "Koi/Engine/Core/Reflect.h"
#include "Koi/Engine/Core/UUID.h"
#include "Koi/Engine/Math/MathTypes.h"
#include <string_view>
#include <vector>

namespace koi
{
	struct MeshRef
	{
		static constexpr std::string_view kKey = "Mesh";
		static constexpr std::string_view kCategory = "Rendering";

		MeshHandle Handle;  // the source path lives in the mesh AssetCache, not per entity
	};

	// Position in the scene file, which is also the outliner order
	struct SceneOrder
	{
		u32 Index = 0;
	};

	// Overrides every material slot of the entity's mesh with one material asset
	struct MaterialRef
	{
		static constexpr std::string_view kKey = "Material";
		static constexpr std::string_view kCategory = "Rendering";

		MaterialHandle Handle;
	};

	// Plays one .kanim on the entity's skeleton
	struct Animator
	{
		static constexpr std::string_view kKey = "Animator";
		static constexpr std::string_view kCategory = "Rendering";

		UUID Clip;
		f32  Speed   = 1.0f;
		bool Loop    = true;
		bool Playing = true;

		Transient<f32>                 Time;
		Transient<f32>                 Duration;  // of the loaded clip, 0 until it loads
		Transient<std::vector<Matrix>> Pose;      // model space, one per skeleton joint

		KOI_REFLECT(Animator, Clip, Speed, Loop, Playing, Time, Duration, Pose);
	};

	struct CameraComponent
	{
		static constexpr std::string_view kKey = "Camera";
		static constexpr std::string_view kCategory = "Rendering";

		f32  FovY    = 0.8f;     // vertical field of view, radians
		f32  Near    = 0.05f;
		f32  Far     = 1000.0f;
		bool Primary = true;     // the camera the world renders from

		KOI_REFLECT(CameraComponent, FovY, Near, Far, Primary);
	};

	struct AutoExposureSettings
	{
		bool Enabled              = true;
		f32  MinLogLuminance      = -8.0f;
		f32  MaxLogLuminance      = 4.0f;
		f32  KeyValue             = 0.18f;  // the average luminance the frame is exposed to
		f32  ExposureCompensation = 0.0f;   // EV

		bool operator==(const AutoExposureSettings&) const = default;

		KOI_REFLECT(AutoExposureSettings, Enabled, MinLogLuminance, MaxLogLuminance, KeyValue, ExposureCompensation);
	};

	struct TonemapSettings
	{
		Tonemapper Operator = Tonemapper::ACES;

		bool operator==(const TonemapSettings&) const = default;

		KOI_REFLECT(TonemapSettings, Operator);
	};

	struct PostProcess
	{
		static constexpr std::string_view kKey = "PostProcess";
		static constexpr std::string_view kCategory = "Rendering";

		AutoExposureSettings AutoExposure;
		TonemapSettings      Tonemap;

		KOI_REFLECT(PostProcess, AutoExposure, Tonemap);
	};

	struct Sky
	{
		static constexpr std::string_view kKey = "Sky";
		static constexpr std::string_view kCategory = "Rendering";

		UUID    Image;  // equirectangular .ktex; nil leaves a flat Color
		Vector3 Color     = Vector3(1.0f, 1.0f, 1.0f);
		f32     Intensity = 1.0f;
		f32     Rotation  = 0.0f;  // around world up, radians

		KOI_REFLECT(Sky, Image, Color, Intensity, Rotation);
	};

	struct Light
	{
		static constexpr std::string_view kKey = "Light";
		static constexpr std::string_view kCategory = "Rendering";

		LightType Type      = LightType::Point;
		Vector3   Color     = Vector3(1.0f, 1.0f, 1.0f);
		f32       Intensity = 10.0f;
		f32       Range     = 10.0f;  // point lights only (attenuation cutoff)

		// Directional only. The first caster in query order is the one ShadowPass renders
		bool      CastsShadows = false;
		f32       ShadowBias   = 0.0015f;  // constant offset in light-space depth
		f32       ShadowExtent = 0.0f;     // half-size of the ortho box, centered on the entity; 0 fits the scene bounds instead

		KOI_REFLECT(Light, Type, Color, Intensity, Range, CastsShadows, ShadowBias, ShadowExtent);
	};
}
