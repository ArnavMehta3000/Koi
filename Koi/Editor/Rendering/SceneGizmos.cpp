#include "Koi/Editor/Rendering/SceneGizmos.h"

#include "Koi/Editor/Core/EditorContext.h"
#include "Koi/Editor/Panels/SceneViewport.h"
#include "Koi/Editor/Rendering/Grid.h"
#include "Koi/Editor/Selection.h"
#include "Koi/Engine/Animation/AnimationPlayer.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/ECS/World.h"
#include "Koi/Engine/Graphics/DebugDraw.h"
#include "Koi/Engine/Graphics/GPUMesh.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/Graphics/RenderPasses/ShadowPass.h"
#include "Koi/Engine/Runtime/AppBase.h"
#include "Koi/Engine/Runtime/Engine.h"

#include <imgui.h>

namespace koi::editor
{
	SceneGizmos::SceneGizmos(EditorContext* ctx)
		: m_ctx(ctx)
		, m_grid(ctx->Get<Grid>())
	{
	}

	void SceneGizmos::Queue(const SceneViewport& viewport)
	{
		KOI_SCOPE("Editor Gizmos");
		if (m_options.SelectionBounds) DrawSelectionBounds();
		if (m_options.Lights)          DrawLights();
		if (m_options.CameraFrustum)   DrawCameraFrustum(viewport);
		if (m_options.ShadowVolume)    DrawShadowVolume();
		if (m_options.Skeletons)       DrawSkeletons();
	}

	void SceneGizmos::DrawMenu()
	{
		if (!ImGui::BeginMenu("Gizmos")) return;

		ImGui::MenuItem("Grid",             nullptr, &m_grid->GetSettings().Enabled);

		ImGui::MenuItem("Selection Bounds", nullptr, &m_options.SelectionBounds);
		ImGui::MenuItem("Lights",           nullptr, &m_options.Lights);
		ImGui::MenuItem("Camera Frustum",   nullptr, &m_options.CameraFrustum);
		ImGui::MenuItem("Shadow Volume",    nullptr, &m_options.ShadowVolume);
		ImGui::MenuItem("Skeletons",        nullptr, &m_options.Skeletons);

		ImGui::EndMenu();
	}

	void SceneGizmos::DrawSelectionBounds()
	{
		World& world = m_ctx->GetGame()->GetWorld();
		// A tag has no storage, so it filters the query rather than appearing as an argument
		world.GetECS()
			.Query<const WorldTransform, const MeshRef>()
			.With<Selected>()
			.Each([&](const WorldTransform& xform, const MeshRef& meshRef)
			{
				const GPUMesh* mesh = world.GetMesh(meshRef.GetHandle());
				if (!mesh) return;

				DebugDraw::Box(mesh->Bounds, xform.World, Color(1.0f, 0.6f, 0.1f, 1.0f));
			});
	}

	void SceneGizmos::DrawSkeletons()
	{
		World& world = m_ctx->GetGame()->GetWorld();
		world.GetECS()
			.Query<const WorldTransform, const Animator>()
			.With<Selected>()
			.Each([&](const WorldTransform& xform, const Animator& animator)
			{
				const Skeleton* skeleton = world.GetAnimation().FindSkeleton(animator);
				const std::vector<Matrix>& pose = *animator.Pose;
				if (!skeleton || pose.size() != skeleton->JointCount()) return;

				// Axes as well as bones: a joint that only spins in place doesn't move its point
				const auto Axis = [](const Vector3& from, const Matrix& m, const Vector3& axis, const Color& color)
				{
					Vector3 direction = Vector3::TransformNormal(axis, m);
					direction.Normalize();
					DebugDraw::Overlay().Line(from, from + direction * 0.15f, color);
				};

				for (u32 j = 0; j < pose.size(); ++j)
				{
					const Matrix  jointWorld = pose[j] * xform.World;
					const Vector3 joint = Vector3::Transform(Vector3::Zero, jointWorld);
					DebugDraw::Overlay().Sphere(joint, 0.02f, Color(0.3f, 1.0f, 0.5f, 1.0f));
					Axis(joint, jointWorld, Vector3::UnitX, Color(1.0f, 0.2f, 0.2f, 1.0f));
					Axis(joint, jointWorld, Vector3::UnitY, Color(0.2f, 1.0f, 0.2f, 1.0f));
					Axis(joint, jointWorld, Vector3::UnitZ, Color(0.3f, 0.5f, 1.0f, 1.0f));

					if (const i32 parent = skeleton->Parents[j]; parent >= 0)
					{
						DebugDraw::Overlay().Line(Vector3::Transform(Vector3::Zero, pose[parent] * xform.World), joint, Color(0.3f, 1.0f, 0.5f, 1.0f));
					}
				}
			});
	}

	void SceneGizmos::DrawLights()
	{
		m_ctx->GetGame()->GetWorld().GetECS().Each<const WorldTransform, const Light>([](const WorldTransform& xform, const Light& light)
		{
			const Color color(light.Color.x, light.Color.y, light.Color.z, 1.0f);

			if (light.Type == LightType::Point)
			{
				DebugDraw::Sphere(xform.Position, light.Range, color);
				return;
			}

			// Directional: a short shaft along the entity's forward says which way it points
			Vector3 forward = Matrix::CreateFromQuaternion(xform.Rotation).Forward();
			forward.Normalize();

			DebugDraw::Sphere(xform.Position, 0.25f, color);
			DebugDraw::Line(xform.Position, xform.Position + forward * 2.0f, color);
		});
	}

	void SceneGizmos::DrawCameraFrustum(const SceneViewport& viewport)
	{
		// Pointless while the viewport is already looking through it
		if (viewport.IsGameCamera()) return;

		const ViewportTarget* target = viewport.GetTarget();
		if (!target || target->Height == 0) return;

		const f32 aspect = static_cast<f32>(target->Width) / static_cast<f32>(target->Height);
		if (const Camera* camera = m_ctx->GetGame()->GetWorld().ResolveCamera(aspect))
		{
			DebugDraw::Frustum(camera->ViewProjection, Color(0.2f, 0.8f, 1.0f, 1.0f));
		}
	}

	void SceneGizmos::DrawShadowVolume()
	{
		FeatureList& features = GEngine->GetSubsystem<Renderer>().GetMainViewRenderer().GetFeatures();

		const ShadowPass* shadow = features.Find<ShadowPass>();
		if (!shadow || !shadow->HasShadow()) return;

		// The ortho volume the caster was fitted to, as the box its matrix maps to clip space
		DebugDraw::Frustum(shadow->GetLightViewProjection(), Color(1.0f, 0.9f, 0.2f, 1.0f));
	}
}
