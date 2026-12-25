#pragma once
#include "Koi/Engine/Core/Config.h"
#include "Koi/Engine/Graphics/DebugDraw.h"
#include "Koi/Engine/Graphics/MaterialTable.h"
#include "Koi/Engine/Graphics/MaterialTemplateLibrary.h"
#include "Koi/Engine/RHI/PipelineCache.h"
#include "Koi/Engine/RHI/ShaderCache.h"
#include "Koi/Engine/RHI/ShaderLibrary.h"
#include "Koi/Engine/Graphics/RendererOverlay.h"
#include "Koi/Engine/Graphics/RendererResources.h"
#include "Koi/Engine/Graphics/RenderFeature.h"
#include "Koi/Engine/Graphics/ViewRenderer.h"
#include "Koi/Engine/Graphics/RenderWindow.h"
#include "Koi/Engine/RHI/D3D12/CommandAllocator.h"
#include "Koi/Engine/RHI/CommandList.h"
#include "Koi/Engine/RHI/D3D12/CommandQueue.h"
#include "Koi/Engine/Graphics/TargetCapture.h"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace koi
{
	namespace fs = std::filesystem;

	class Window;

	class Renderer
		: NonCopyable
		, NonMovable
	{
		friend class ViewRenderer;

	public:
		using PipelineBuildFunc = void (*)(Renderer&, FeatureList&);

		Renderer();
		~Renderer();

		void Init(Window& window, bool vsync);

		[[nodiscard]] GfxDevice&               GetDevice() noexcept                 { return *m_device;          }
		[[nodiscard]] const GfxDevice&         GetDevice() const noexcept           { return *m_device;          }
		[[nodiscard]] RendererResources&       GetDefaultResources() noexcept       { return m_defaultResources; }
		[[nodiscard]] const RendererResources& GetDefaultResources() const noexcept { return m_defaultResources; }
		[[nodiscard]] RenderWindow*            GetMainRenderWindow() noexcept       { return m_renderWindow ? &*m_renderWindow : nullptr; }
		[[nodiscard]] const RenderWindow*      GetMainRenderWindow() const noexcept { return m_renderWindow ? &*m_renderWindow : nullptr; }
		[[nodiscard]] TargetCapture&           GetTargetCapture() noexcept          { return m_capture;          }
		[[nodiscard]] MaterialTable&           GetMaterialTable() noexcept          { return m_materials;        }
		[[nodiscard]] MaterialTemplateLibrary& GetMaterialTemplates() noexcept      { return m_materialTemplates;}
		[[nodiscard]] ShaderCache&             GetShaderCache() noexcept            { return m_shaderCache;      }
		[[nodiscard]] ShaderLibrary&           GetShaderLibrary() noexcept          { return m_shaderLibrary;    }
		[[nodiscard]] PipelineCache&           GetPipelineCache() noexcept          { return m_pipelineCache;    }
		[[nodiscard]] const PipelineCache&     GetPipelineCache() const noexcept    { return m_pipelineCache;    }
		[[nodiscard]] DebugDrawQueue&          GetDebugDraw() noexcept              { return m_debugDraw;        }
		[[nodiscard]] const DebugDrawQueue&    GetDebugDraw() const noexcept        { return m_debugDraw;        }
		[[nodiscard]] DebugDrawQueue&          GetDebugOverlay() noexcept           { return m_debugOverlay;     }
		[[nodiscard]] ViewRenderer&            GetMainViewRenderer() noexcept       { return *m_mainScene;       }

		[[nodiscard]] CommandList* GetCommandList() noexcept;

		void RegisterPipeline(std::string name, PipelineBuildFunc build);
		[[nodiscard]] PipelineBuildFunc FindPipeline(std::string_view name) const;

		// Placed After<Feature> / Before<Feature> | Every view rebuilds its pipeline when the set changes
		template <FeaturePlacement P>
		u32 AddViewExtension(std::string_view name, ViewExtension add)
		{
			using Anchor = typename P::Anchor;
			return AddViewExtension(name, FeatureList::TypeOf<Anchor>(), Anchor::kName, P::kAfter, std::move(add));
		}
		void RemoveViewExtension(u32 id);
		void ApplyViewExtensions(FeatureList& features, std::string_view pipeline) const;
		[[nodiscard]] u32 GetViewExtensionGeneration() const noexcept { return m_extensionGeneration; }

		void SetOverlay(IRendererOverlay* overlay) noexcept { m_overlay = overlay; }

		void RequestShaderRead(TextureHandle texture);
		void FlushShaderReadRequests(CommandList& cmd);

		void RequestScreenshot(fs::path path = {});

		void BeginFrame();
		void EndFrame();

		// Bumped whenever a reload recompiles something; baked results keyed on it re-bake
		[[nodiscard]] u32 GetShaderGeneration() const noexcept { return m_shaderGeneration; }

#if KOI_WITH_EDITOR
		// Returns how many shaders failed
		u32 ReloadShaders(bool force);
#endif

	private:
		void Enqueue(ViewRenderer& scene);
		void Dequeue(ViewRenderer& scene);
		void TakeScreenshot(TextureHandle target);

		void RegisterMaterialTemplates();
		u32  AddViewExtension(std::string_view name, u32 anchor, std::string_view anchorName, bool after, ViewExtension add);

	private:
		struct FrameContext
		{
			CommandAllocator Allocator;
			CommandList      List;
		};

		struct ViewExtensionEntry
		{
			u32              Id = 0;
			std::string      Name;
			u32              Anchor = 0;
			std::string_view AnchorName;
			bool             After  = true;
			ViewExtension    Add;
		};

		using PipelineMap = std::unordered_map<std::string, PipelineBuildFunc>;

		std::unique_ptr<GfxDevice>       m_device;
		CommandQueue                     m_graphicsQueue;
		std::optional<RenderWindow>      m_renderWindow;
		std::unique_ptr<FrameContext>    m_frameContext;
		ShaderCache                      m_shaderCache;    // HLSL
		ShaderLibrary                    m_shaderLibrary;  // Bento (to eventually replace HLSL)
		PipelineCache                    m_pipelineCache;
		RendererResources                m_defaultResources;
		MaterialTable                    m_materials;
		MaterialTemplateLibrary          m_materialTemplates;
		TargetCapture                    m_capture;
		PipelineMap                      m_pipelines;
		std::vector<ViewExtensionEntry>  m_extensions;
		u32                              m_nextExtensionId     = 1;
		u32                              m_extensionGeneration = 0;
		std::unique_ptr<ViewRenderer>    m_mainScene;
		std::vector<ViewRenderer*>       m_submitted;  // this frame's views, executed in order by EndFrame
		IRendererOverlay*                m_overlay   = nullptr;
		DebugDrawQueue                   m_debugDraw;
		DebugDrawQueue                   m_debugOverlay;
		std::optional<fs::path>          m_screenshot;  // requested for this frame
		std::vector<TextureHandle>       m_shaderReadRequests;  // per-frame, cleared in BeginFrame
		u32                              m_shaderGeneration = 0;
	};
}
