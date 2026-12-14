#pragma once
#include "Koi/Engine/Core/Types.h"

namespace koi::editor
{
	class EditorContext;
	class Grid;
	class SceneViewport;

	struct GizmoOptions
	{
		bool SelectionBounds = true;
		bool Lights          = true;
		bool CameraFrustum   = false;
		bool ShadowVolume    = false;
		bool Skeletons       = true;
	};

	// Debug-draw overlays for the scene viewport
	class SceneGizmos : public NonCopyable
	{
	public:
		explicit SceneGizmos(EditorContext* ctx);

		void Queue(const SceneViewport& viewport);
		void DrawMenu();

		[[nodiscard]] GizmoOptions& GetOptions() noexcept { return m_options; }

	private:
		void DrawSelectionBounds();
		void DrawLights();
		void DrawCameraFrustum(const SceneViewport& viewport);
		void DrawShadowVolume();
		void DrawSkeletons();

	private:
		EditorContext* m_ctx  = nullptr;
		Grid*          m_grid = nullptr;
		GizmoOptions   m_options{};
	};
}
