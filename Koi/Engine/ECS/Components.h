#pragma once
#include "Koi/Engine/Animation/JointPose.h"
#include "Koi/Engine/Assets/AssetHandles.h"
#include "Koi/Engine/Content/Shaders/Interop/Lighting.hlsli"
#include "Koi/Engine/Content/Shaders/Interop/PostProcess.hlsli"
#include "Koi/Engine/Core/Reflect.h"
#include "Koi/Engine/Core/UUID.h"
#include "Koi/Engine/Math/MathTypes.h"
#include "Koi/Engine/Resources/AssetRef.h"
#include <string_view>
#include <variant>
#include <vector>

namespace koi
{
	struct MeshRef : AssetRef<GPUMesh>
	{
		static constexpr std::string_view kKey          = "Mesh";
		static constexpr std::string_view kCategory     = "Rendering";
		static constexpr std::string_view kDefaultAsset = "engine://Content/Meshes/Box.kmesh";
	};

	// Position in the scene file, which is also the outliner order
	struct SceneOrder
	{
		u32 Index = 0;
	};

	// Overrides every material slot of the entity's mesh with one material asset
	struct MaterialRef : AssetRef<Material>
	{
		static constexpr std::string_view kKey          = "Material";
		static constexpr std::string_view kCategory     = "Rendering";
		static constexpr std::string_view kDefaultAsset = "engine://Content/Materials/Default.kmat";
	};

	struct AnimatorBlendEntry
	{
		UUID Clip;
		f32  Threshold = 0.0f;  // the Parameter at which this clip plays alone

		bool operator==(const AnimatorBlendEntry&) const = default;

		KOI_REFLECT(AnimatorBlendEntry, Clip, Threshold);
	};

	// Plays one clip
	struct AnimatorClip
	{
		static constexpr std::string_view kKey = "Clip";

		UUID Clip;

		bool operator==(const AnimatorClip&) const = default;

		KOI_REFLECT(AnimatorClip, Clip);
	};

	// Parameter picks a mix of the two entries either side of it
	struct AnimatorBlend1D
	{
		static constexpr std::string_view kKey = "Blend1D";

		std::vector<AnimatorBlendEntry> Entries;
		f32                             Parameter = 0.0f;  // set by game code

		bool operator==(const AnimatorBlend1D&) const = default;

		KOI_REFLECT(AnimatorBlend1D, Entries, Parameter);
	};

	using AnimatorSource = std::variant<AnimatorClip, AnimatorBlend1D>;

	// Poses the entity's skeleton from .kanim clips
	struct Animator
	{
		static constexpr std::string_view kKey = "Animator";
		static constexpr std::string_view kCategory = "Rendering";

		AnimatorSource Source;
		f32            Speed   = 1.0f;
		bool           Loop    = true;
		bool           Playing = true;

		Transient<f32>                    Time;         // seconds into a clip, or the shared 0-1 phase of a blend
		Transient<f32>                    Duration;     // of what plays: the clip, or the blend's mix of lengths
		Transient<std::vector<Matrix>>    Pose;         // model space, one per skeleton joint
		Transient<std::vector<JointPose>> Locals;       // the last pose relative to parents, what a fade starts from
		Transient<std::vector<JointPose>> FadeFrom;
		Transient<f32>                    FadeLength;
		Transient<f32>                    FadeElapsed;

		template <typename T>
		[[nodiscard]] T* GetIf() { return std::get_if<T>(&Source); }

		// Switches to clip, fading out of whatever played before. Asking for what already plays does nothing
		void Play(const UUID& clip, f32 fadeSeconds = 0.2f)
		{
			if (const AnimatorClip* current = GetIf<AnimatorClip>(); current && current->Clip == clip) return;
			Switch(AnimatorClip{ .Clip = clip }, fadeSeconds);
		}

		// Fades into a blend; one already playing keeps its entries and only has its Parameter set
		void PlayBlend(AnimatorBlend1D blend, f32 fadeSeconds = 0.2f)
		{
			if (AnimatorBlend1D* current = GetIf<AnimatorBlend1D>(); current && current->Entries == blend.Entries)
			{
				current->Parameter = blend.Parameter;
				return;
			}
			Switch(std::move(blend), fadeSeconds);
		}

		void Switch(AnimatorSource source, f32 fadeSeconds)
		{
			Source       = std::move(source);
			*Time        = 0.0f;
			*FadeFrom    = *Locals;
			*FadeLength  = fadeSeconds;
			*FadeElapsed = 0.0f;
		}

		KOI_REFLECT(Animator, Source, Speed, Loop, Playing, Time, Duration, Pose, Locals, FadeFrom, FadeLength, FadeElapsed);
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
