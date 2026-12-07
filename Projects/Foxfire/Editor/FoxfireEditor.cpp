#include "Components/CameraController.h"
#include "Components/FoxController.h"
#include "Koi/Editor/Core/EditorContext.h"
#include "Koi/Editor/Core/EditorExtension.h"
#include "Koi/Editor/Inspectors/InspectorRegistry.h"
#include "Koi/Editor/Inspectors/ReflectInspector.h"

namespace
{
	class FoxfireEditor final : public koi::editor::EditorExtension
	{
	public:
		void OnStartup(koi::editor::EditorContext& ctx) override
		{
			koi::editor::InspectorRegistry* inspectors = ctx.Get<koi::editor::InspectorRegistry>();
			inspectors->Emplace<koi::editor::ReflectedInspector<ff::FoxController>>();
			inspectors->Emplace<koi::editor::ReflectedInspector<ff::CameraController>>();
		}
	};
}

KOI_EDITOR_EXTENSION(FoxfireEditor);
