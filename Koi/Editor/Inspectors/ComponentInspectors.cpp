#include "Koi/Editor/Inspectors/ComponentInspectors.h"
#include "Koi/Editor/Inspectors/ReflectInspector.h"
#include "Koi/Editor/UI/UI.h"
#include "Koi/Engine/Core/Patterns/Match.h"
#include "Koi/Engine/Graphics/RenderPasses/AutoExposurePass.h"
#include "Koi/Engine/Resources/AssetRegistry.h"
#include "Koi/Engine/Assets/AssetTypes.h"
#include "Koi/Engine/Resources/MeshAsset.h"
#include "Koi/Engine/ECS/Components.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Math/Transform.h"
#include "Koi/Engine/Runtime/Engine.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <optional>

namespace koi::editor
{
	namespace
	{
		constexpr f32 kRadToDeg = 180.0f / static_cast<f32>(std::numbers::pi);
		constexpr f32 kDegToRad = static_cast<f32>(std::numbers::pi) / 180.0f;

		AssetCache<GPUMesh>&  Meshes()    { return Engine::Get().GetSubsystem<AssetRegistry>().Cache<GPUMesh>(); }
		AssetCache<Material>& Materials() { return Engine::Get().GetSubsystem<AssetRegistry>().Cache<Material>(); }

		// Bins 1..N-1 as bars (bin 0 is the excluded black pixels), with a line at the average the exposure targets
		void DrawExposureHistogram(const AutoExposurePass::Stats& stats)
		{
			constexpr u32 kBars = HISTOGRAM_BIN_COUNT - 1;
			std::array<f32, kBars> bars{};
			f32 peak = 1.0f;
			for (u32 i = 0; i < kBars; ++i)
			{
				bars[i] = static_cast<f32>(stats.Bins[i + 1]);
				peak    = std::max(peak, bars[i]);
			}

			const ImVec2 size(ImGui::GetContentRegionAvail().x, 90.0f);
			ImGui::PlotHistogram("##histogram", bars.data(), static_cast<int>(kBars), 0, nullptr, 0.0f, peak, size);

			const AutoExposureSettings& s = stats.Settings;
			const f32 range   = std::max(s.MaxLogLuminance - s.MinLogLuminance, 0.01f);
			const f32 target  = s.KeyValue * std::exp2(s.ExposureCompensation);
			const f32 avgLum  = target / std::max(stats.Exposure, 1e-6f);
			const f32 t       = std::clamp((std::log2(avgLum) - s.MinLogLuminance) / range, 0.0f, 1.0f);

			const ImVec2 min = ImGui::GetItemRectMin();
			const ImVec2 max = ImGui::GetItemRectMax();
			const f32    x   = min.x + (t * (kBars - 1) + 0.5f) / kBars * (max.x - min.x);
			ImGui::GetWindowDrawList()->AddLine(ImVec2(x, min.y), ImVec2(x, max.y), ImGui::GetColorU32(ImGuiCol_PlotLinesHovered), 2.0f);
			ImGui::SetItemTooltip("Log luminance from %.1f to %.1f. The line is the frame's average", s.MinLogLuminance, s.MaxLogLuminance);

			ui::TextHint("Exposure x%.3f (%+.2f EV)   Avg luminance %.4f   Black pixels %u",
				stats.Exposure, std::log2(std::max(stats.Exposure, 1e-6f)), avgLum, stats.Bins[0]);
		}

		// A property row holding an asset slot; returns the dropped path when it is the right kind
		static std::optional<std::string> AssetRow(const char* label, std::string_view current, AssetKind kind)
		{
			ui::PropertyLabel(label);

			const std::string name = fs::path(current).stem().string();
			std::string dropped;
			if (!ui::AssetField(label, ui::AssetKindIcon(kind), name, current, dropped)) return std::nullopt;

			if (const AssetTypeInfo* type = koi::utils::FindAssetTypeForFile(dropped); type && type->Kind == kind)
				return dropped;

			KOI_LOG(Editor, Warn, "Dropped asset is not a {}: {}", koi::utils::FindAssetTypeByKind(kind)->Name, dropped);
			return std::nullopt;
		}
	}

	void TransformInspector::Draw(Entity e)
	{
		Transform* local = e.TryGet<Transform>();
		if (!local) return;

		// Also re-derive when something else moved the entity (the viewport gizmo), or the widget would keep showing the angles from before the drag
		if (m_eulerFor != e.GetId() || m_eulerRot != local->Rotation)
		{
			m_eulerDeg = local->Rotation.ToEuler() * kRadToDeg;
			m_eulerFor = e.GetId();
			m_eulerRot = local->Rotation;
		}

		if (!ui::BeginPropertyGrid("##transform")) return;

		ui::PropertyLabel("Position");
		ui::DragAxes("##Position", &local->Position.x, 3, 0.05f);

		ui::PropertyLabel("Rotation", "Euler angles in degrees");
		if (ui::DragAxes("##Rotation", &m_eulerDeg.x, 3, 0.5f, "%.1f"))
		{
			local->Rotation = Quaternion::CreateFromYawPitchRoll(
				m_eulerDeg.y * kDegToRad, m_eulerDeg.x * kDegToRad, m_eulerDeg.z * kDegToRad);
			m_eulerRot = local->Rotation;
		}

		ui::PropertyLabel("Scale");
		ui::DragAxes("##Scale", &local->Scale.x, 3, 0.05f);

		ui::EndPropertyGrid();
	}

	void MeshInspector::Draw(Entity e)
	{
		const MeshRef* meshRef = e.TryGet<const MeshRef>();
		if (!meshRef) return;

		if (!ui::BeginPropertyGrid("##mesh")) return;

		// The old handle was just released, so meshRef is stale - resume next frame
		if (const auto dropped = AssetRow("Mesh", Meshes().GetPath(meshRef->Handle), AssetKind::Mesh))
		{
			ComponentOf<MeshRef>(e).Write(AssetKey(*dropped));
			ui::EndPropertyGrid();
			return;
		}

		if (const GPUMesh* mesh = Meshes().Get(meshRef->Handle))
		{
			ui::ReadOnlyProperty("Draw Calls", "%d", static_cast<i32>(mesh->DrawItems.size()));
			ui::ReadOnlyProperty("Materials", "%d", static_cast<i32>(mesh->Materials.size()));
		}
		ui::EndPropertyGrid();
	}

	void MaterialRefInspector::Draw(Entity e)
	{
		const MaterialRef* ref = e.TryGet<const MaterialRef>();
		if (!ref) return;

		if (!ui::BeginPropertyGrid("##material")) return;

		const auto dropped = AssetRow("Material", Materials().GetPath(ref->Handle), AssetKind::Material);
		ui::EndPropertyGrid();

		if (dropped)
		{
			ComponentOf<MaterialRef>(e).Write(AssetKey(*dropped));
			return;
		}

		ui::TextHint("Select the .kmat in the Assets panel to edit it");
	}

	void AnimatorInspector::Draw(Entity e)
	{
		Animator* animator = e.TryGet<Animator>();
		if (!animator) return;

		if (!ui::BeginPropertyGrid("##animator")) return;

		const AssetIndex& index = Engine::Get().GetSubsystem<AssetRegistry>().Index();
		const auto ClipField = [&](const char* id, UUID& clip)
		{
			const AssetIndexEntry* bound = index.Find(clip);
			const std::string path = bound ? bound->VirtualPath : std::string();
			const std::string name = bound ? fs::path(path).stem().string() : (clip.is_nil() ? std::string() : std::string("Missing"));

			std::string dropped;
			if (!ui::AssetField(id, ui::AssetKindIcon(AssetKind::Animation), name, path, dropped, true)) return false;

			const AssetIndexEntry* entry = dropped.empty() ? nullptr : index.FindByPath(dropped);
			if (!dropped.empty() && (!entry || entry->Type != AssetFileType::Animation))
			{
				KOI_LOG(Editor, Warn, "Dropped asset is not an animation: {}", dropped);
				return false;
			}
			clip = entry ? entry->Id : UUID{};
			return true;
		};

		if (utils::DrawVariantPicker("Mode", animator->Source))
		{
			*animator->Time = 0.0f;
		}

		std::visit(Match
		{
			[&](AnimatorClip& source)
			{
				ui::PropertyLabel("Clip", "A .kanim, imported with its model");
				if (ClipField("##Clip", source.Clip))
				{
					*animator->Time = 0.0f;
				}
			},
			[&](AnimatorBlend1D& source)
			{
				ui::Property("Parameter", source.Parameter, { .Speed = 0.01f, .Tooltip = "Set by game code" });

				// Each row: the threshold its clip plays alone at, remove, then the clip
				std::optional<size_t> removed;
				for (size_t i = 0; i < source.Entries.size(); ++i)
				{
					AnimatorBlendEntry& entry = source.Entries[i];
					ImGui::PushID(static_cast<i32>(i));
					ui::PropertyLabel("Clip at", "The Parameter at which this clip plays alone");
					ImGui::SetNextItemWidth(60.0f);
					ImGui::DragFloat("##Threshold", &entry.Threshold, 0.01f, 0.0f, 0.0f, "%.2f");
					ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
					if (ui::IconButton(ICON_FA_TRASH, "Remove this clip")) removed = i;
					ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
					ClipField("##Clip", entry.Clip);
					ImGui::PopID();
				}
				if (removed) source.Entries.erase(source.Entries.begin() + static_cast<std::ptrdiff_t>(*removed));

				ui::PropertyLabel("");
				if (ImGui::Button(ICON_FA_PLUS "  Add Clip", ImVec2(-FLT_MIN, 0.0f)))
				{
					const f32 next = source.Entries.empty() ? 0.0f : source.Entries.back().Threshold + 1.0f;
					source.Entries.push_back({ .Threshold = next });
				}
			},
		}, animator->Source);

		ui::Property("Speed", animator->Speed, { .Speed = 0.01f, .Min = -10.0f, .Max = 10.0f, .Format = "%.2fx" });
		ui::Property("Loop", animator->Loop);
		ui::Property("Playing", animator->Playing, { .Tooltip = "Time only moves during Play" });

		// Blend1D keeps a 0-1 phase shared by its clips, so the slider shows that instead of seconds
		const bool blend    = std::holds_alternative<AnimatorBlend1D>(animator->Source);
		const f32  duration = *animator->Duration;
		ui::PropertyLabel(blend ? "Phase" : "Time", "Drag to pose the skeleton, in Edit too");
		ImGui::BeginDisabled(duration <= 0.0f);
		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::SliderFloat("##Time", &*animator->Time, 0.0f, blend ? 1.0f : std::max(duration, 0.001f), blend ? "%.2f" : "%.2f s");
		ImGui::EndDisabled();

		if (duration > 0.0f)
		{
			ui::ReadOnlyProperty("Duration", "%.2f s", duration);
			ui::ReadOnlyProperty("Joints", "%d", static_cast<i32>(animator->Pose->size()));
		}
		if (!animator->FadeFrom->empty())
		{
			ui::ReadOnlyProperty("Fading", "%.2f / %.2f s", *animator->FadeElapsed, *animator->FadeLength);
		}
		ui::EndPropertyGrid();
	}

	void CameraInspector::Draw(Entity e)
	{
		CameraComponent* cam = e.TryGet<CameraComponent>();
		if (!cam) return;

		if (!ui::BeginPropertyGrid("##camera")) return;

		f32 fovDeg = cam->FovY * kRadToDeg;
		if (ui::Property("Field of View", fovDeg, { .Speed = 0.5f, .Min = 1.0f, .Max = 179.0f, .Format = "%.1f", .Tooltip = "Vertical, in degrees" }))
		{
			cam->FovY = fovDeg * kDegToRad;
		}

		ui::Property("Near", cam->Near, { .Speed = 0.01f, .Min = 0.001f, .Max = cam->Far });
		ui::Property("Far", cam->Far, { .Speed = 1.0f, .Min = cam->Near, .Max = 100000.0f });
		ui::Property("Primary", cam->Primary, { .Tooltip = "The camera the game renders from" });

		ui::EndPropertyGrid();
	}

	void LightInspector::Draw(Entity e)
	{
		Light* light = e.TryGet<Light>();
		if (!light) return;

		if (!ui::BeginPropertyGrid("##light")) return;

		ui::Property("Type", light->Type);
		ui::ColorProperty("Color", light->Color);
		ui::Property("Intensity", light->Intensity, { .Speed = 0.1f, .Min = 0.0f, .Max = 1000.0f });
		if (light->Type == LightType::Point)
		{
			ui::Property("Range", light->Range, { .Speed = 0.1f, .Min = 0.0f, .Max = 1000.0f });
		}

		if (light->Type == LightType::Directional)
		{
			ui::Property("Casts Shadows", light->CastsShadows);
			if (light->CastsShadows)
			{
				ui::Property("Shadow Bias", light->ShadowBias, { .Speed = 0.0001f, .Min = 0.0f, .Max = 0.05f, .Format = "%.4f" });
				ui::Property("Shadow Extent", light->ShadowExtent, { .Speed = 0.5f, .Min = 0.0f, .Max = 10000.0f, .Format = "%.1f",
					.Tooltip = "Half-size of the shadow box around this entity. 0 fits the whole scene" });
			}
		}

		ui::EndPropertyGrid();
	}

	void SkyInspector::Draw(Entity e)
	{
		Sky* sky = e.TryGet<Sky>();
		if (!sky) return;

		if (!ui::BeginPropertyGrid("##sky")) return;

		const AssetIndex& index = Engine::Get().GetSubsystem<AssetRegistry>().Index();
		const AssetIndexEntry* bound = index.Find(sky->Image);
		const std::string path = bound ? bound->VirtualPath : std::string();
		const std::string name = bound ? fs::path(path).stem().string() : (sky->Image.is_nil() ? std::string() : std::string("Missing"));

		ui::PropertyLabel("Image", "An equirectangular (2:1) HDR texture. Empty leaves a flat color");
		std::string dropped;
		if (ui::AssetField("##Image", ui::AssetKindIcon(AssetKind::Texture), name, path, dropped, true))
		{
			const AssetIndexEntry* entry = dropped.empty() ? nullptr : index.FindByPath(dropped);
			if (dropped.empty())
			{
				sky->Image = {};
			}
			else if (entry && entry->Type == AssetFileType::Texture)
			{
				sky->Image = entry->Id;
			}
			else
			{
				KOI_LOG(Editor, Warn, "Dropped asset is not a texture: {}", dropped);
			}
		}

		ui::ColorProperty("Color", sky->Color, { .Tooltip = "Multiplies the image" });
		ui::Property("Intensity", sky->Intensity, { .Speed = 0.01f, .Min = 0.0f, .Max = 1000.0f });

		f32 degrees = sky->Rotation * kRadToDeg;
		if (ui::Property("Rotation", degrees, { .Speed = 0.5f, .Min = -360.0f, .Max = 360.0f, .Format = "%.1f", .Tooltip = "Around world up, in degrees" }))
		{
			sky->Rotation = degrees * kDegToRad;
		}

		ui::EndPropertyGrid();
	}

	void PostProcessInspector::Draw(Entity e)
	{
		PostProcess* post = e.TryGet<PostProcess>();
		if (!post) return;

		ImGui::SeparatorText("Auto Exposure");
		if (!ui::BeginPropertyGrid("##autoexposure")) return;

		AutoExposureSettings& ae = post->AutoExposure;
		ui::Property("Enabled", ae.Enabled, { .Tooltip = "Off leaves the image at exposure 1" });

		ImGui::BeginDisabled(!ae.Enabled);
		ui::Property("Min Log Luminance", ae.MinLogLuminance, { .Speed = 0.05f, .Min = -20.0f, .Max = ae.MaxLogLuminance - 0.1f, .Format = "%.2f EV",
			.Tooltip = "Darker pixels are left out of the average" });
		ui::Property("Max Log Luminance", ae.MaxLogLuminance, { .Speed = 0.05f, .Min = ae.MinLogLuminance + 0.1f, .Max = 20.0f, .Format = "%.2f EV",
			.Tooltip = "Brighter pixels count as this bright" });
		ui::Property("Key Value", ae.KeyValue, { .Speed = 0.005f, .Min = 0.01f, .Max = 1.0f, .Format = "%.3f",
			.Tooltip = "The average luminance the frame is exposed to. 0.18 is middle grey" });
		ui::Property("Compensation", ae.ExposureCompensation, { .Speed = 0.05f, .Min = -10.0f, .Max = 10.0f, .Format = "%+.2f EV" });
		ImGui::EndDisabled();
		ui::EndPropertyGrid();

		if (ae.Enabled)
		{
			if (AutoExposurePass* pass = Engine::Get().GetSubsystem<Renderer>().GetMainSceneRenderer().GetFeatures().Find<AutoExposurePass>())
			{
				pass->RequestStats();
				if (auto stats = pass->GetStats(); stats.Valid)
				{
					DrawExposureHistogram(stats);
				}
				else
				{
					ui::TextHint("Waiting for the GPU...");
				}
			}
		}

		ImGui::SeparatorText("Tonemapping");
		if (!ui::BeginPropertyGrid("##tonemap")) return;

		ui::Property("Operator", post->Tonemap.Operator, { .Tooltip = "None clamps, to judge exposure on its own" });

		ui::EndPropertyGrid();
	}
}
