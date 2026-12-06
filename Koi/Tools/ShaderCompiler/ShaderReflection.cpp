#include "Koi/Tools/ShaderCompiler/ShaderReflection.h"
#include "Koi/Engine/Core/Config.h"
#include <d3d12shader.h>
#include <algorithm>
#include <cctype>
#include <format>

namespace koi
{
	namespace
	{
		constexpr std::pair<u64, std::string_view> kFeatures[]
		{
			{ D3D_SHADER_REQUIRES_DOUBLES,                                                        "Doubles" },
			{ D3D_SHADER_REQUIRES_EARLY_DEPTH_STENCIL,                                            "EarlyDepthStencil" },
			{ D3D_SHADER_REQUIRES_UAVS_AT_EVERY_STAGE,                                            "UAVsAtEveryStage" },
			{ D3D_SHADER_REQUIRES_64_UAVS,                                                        "64UAVs" },
			{ D3D_SHADER_REQUIRES_MINIMUM_PRECISION,                                              "MinimumPrecision" },
			{ D3D_SHADER_REQUIRES_11_1_DOUBLE_EXTENSIONS,                                         "DoubleExtensions" },
			{ D3D_SHADER_REQUIRES_11_1_SHADER_EXTENSIONS,                                         "ShaderExtensions" },
			{ D3D_SHADER_REQUIRES_LEVEL_9_COMPARISON_FILTERING,                                   "Level9ComparisonFiltering" },
			{ D3D_SHADER_REQUIRES_TILED_RESOURCES,                                                "TiledResources" },
			{ D3D_SHADER_REQUIRES_STENCIL_REF,                                                    "StencilRef" },
			{ D3D_SHADER_REQUIRES_INNER_COVERAGE,                                                 "InnerCoverage" },
			{ D3D_SHADER_REQUIRES_TYPED_UAV_LOAD_ADDITIONAL_FORMATS,                              "TypedUAVLoadAdditionalFormats" },
			{ D3D_SHADER_REQUIRES_ROVS,                                                           "ROVs" },
			{ D3D_SHADER_REQUIRES_VIEWPORT_AND_RT_ARRAY_INDEX_FROM_ANY_SHADER_FEEDING_RASTERIZER, "ViewportAndRTArrayIndex" },
			{ D3D_SHADER_REQUIRES_WAVE_OPS,                                                       "WaveOps" },
			{ D3D_SHADER_REQUIRES_INT64_OPS,                                                      "Int64Ops" },
			{ D3D_SHADER_REQUIRES_VIEW_ID,                                                        "ViewID" },
			{ D3D_SHADER_REQUIRES_BARYCENTRICS,                                                   "Barycentrics" },
			{ D3D_SHADER_REQUIRES_NATIVE_16BIT_OPS,                                               "Native16BitOps" },
			{ D3D_SHADER_REQUIRES_SHADING_RATE,                                                   "ShadingRate" },
			{ D3D_SHADER_REQUIRES_RAYTRACING_TIER_1_1,                                            "RaytracingTier1_1" },
			{ D3D_SHADER_REQUIRES_SAMPLER_FEEDBACK,                                               "SamplerFeedback" },
			{ D3D_SHADER_REQUIRES_ATOMIC_INT64_ON_TYPED_RESOURCE,                                 "AtomicInt64OnTypedResource" },
			{ D3D_SHADER_REQUIRES_ATOMIC_INT64_ON_GROUP_SHARED,                                   "AtomicInt64OnGroupShared" },
			{ D3D_SHADER_REQUIRES_DERIVATIVES_IN_MESH_AND_AMPLIFICATION_SHADERS,                  "DerivativesInMeshAndAmplification" },
			{ D3D_SHADER_REQUIRES_RESOURCE_DESCRIPTOR_HEAP_INDEXING,                              "ResourceDescriptorHeapIndexing" },
			{ D3D_SHADER_REQUIRES_SAMPLER_DESCRIPTOR_HEAP_INDEXING,                               "SamplerDescriptorHeapIndexing" },
			{ D3D_SHADER_REQUIRES_WAVE_MMA,                                                       "WaveMMA" },
			{ D3D_SHADER_REQUIRES_ATOMIC_INT64_ON_DESCRIPTOR_HEAP_RESOURCE,                       "AtomicInt64OnDescriptorHeapResource" },
		};

		std::string ComponentName(D3D_REGISTER_COMPONENT_TYPE type)
		{
			switch (type)
			{
				case D3D_REGISTER_COMPONENT_UINT32:  return "uint";
				case D3D_REGISTER_COMPONENT_SINT32:  return "int";
				case D3D_REGISTER_COMPONENT_FLOAT32: return "float";
				default:                             return std::format("component_{}", static_cast<int>(type));
			}
		}

		std::string ResourceName(D3D_SHADER_INPUT_TYPE type)
		{
			switch (type)
			{
				case D3D_SIT_CBUFFER:                       return "cbuffer";
				case D3D_SIT_TBUFFER:                       return "tbuffer";
				case D3D_SIT_TEXTURE:                       return "texture";
				case D3D_SIT_SAMPLER:                       return "sampler";
				case D3D_SIT_UAV_RWTYPED:                   return "rw_typed";
				case D3D_SIT_STRUCTURED:                    return "structured";
				case D3D_SIT_UAV_RWSTRUCTURED:              return "rw_structured";
				case D3D_SIT_BYTEADDRESS:                   return "byte_address";
				case D3D_SIT_UAV_RWBYTEADDRESS:             return "rw_byte_address";
				case D3D_SIT_UAV_APPEND_STRUCTURED:         return "append_structured";
				case D3D_SIT_UAV_CONSUME_STRUCTURED:        return "consume_structured";
				case D3D_SIT_UAV_RWSTRUCTURED_WITH_COUNTER: return "rw_structured_with_counter";
				case D3D_SIT_RTACCELERATIONSTRUCTURE:       return "acceleration_structure";
				default:                                    return std::format("type_{}", static_cast<int>(type));
			}
		}

		std::string DimensionName(D3D_SRV_DIMENSION dimension)
		{
			switch (dimension)
			{
				case D3D_SRV_DIMENSION_BUFFER:           return "buffer";
				case D3D_SRV_DIMENSION_TEXTURE1D:        return "texture1d";
				case D3D_SRV_DIMENSION_TEXTURE1DARRAY:   return "texture1d_array";
				case D3D_SRV_DIMENSION_TEXTURE2D:        return "texture2d";
				case D3D_SRV_DIMENSION_TEXTURE2DARRAY:   return "texture2d_array";
				case D3D_SRV_DIMENSION_TEXTURE2DMS:      return "texture2d_ms";
				case D3D_SRV_DIMENSION_TEXTURE2DMSARRAY: return "texture2d_ms_array";
				case D3D_SRV_DIMENSION_TEXTURE3D:        return "texture3d";
				case D3D_SRV_DIMENSION_TEXTURECUBE:      return "texture_cube";
				case D3D_SRV_DIMENSION_TEXTURECUBEARRAY: return "texture_cube_array";
				case D3D_SRV_DIMENSION_BUFFEREX:         return "buffer_ex";
				default:                                 return "";
			}
		}

		std::string MaskName(u8 mask)
		{
			std::string name;
			for (u32 i = 0; i < 4; ++i)
			{
				if (mask & (1u << i))
					name += "xyzw"[i];
			}
			return name;
		}

		bool StartsWithNoCase(std::string_view text, std::string_view prefix)
		{
			return text.size() >= prefix.size() && std::ranges::equal(text.substr(0, prefix.size()), prefix,
				[](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); });
		}

		// Struct members get their own entries, so a layout check can compare field by field
		void AddVariable(std::vector<ShaderReflection::Variable>& out, ID3D12ShaderReflectionType* type, const std::string& name, u32 offset, u32 size)
		{
			D3D12_SHADER_TYPE_DESC desc{};
			if (!type || FAILED(type->GetDesc(&desc))) return;

			out.push_back({ .Name = name, .Type = desc.Name ? desc.Name : "", .Offset = offset, .Size = size, .Elements = desc.Elements });
			if (desc.Class != D3D_SVC_STRUCT) return;

			for (u32 i = 0; i < desc.Members; ++i)
			{
				ID3D12ShaderReflectionType* member = type->GetMemberTypeByIndex(i);
				D3D12_SHADER_TYPE_DESC memberDesc{};
				if (!member || FAILED(member->GetDesc(&memberDesc))) continue;

				const char* memberName = type->GetMemberTypeName(i);
				AddVariable(out, member, std::format("{}.{}", name, memberName ? memberName : ""), offset + memberDesc.Offset, 0);
			}
		}

		toml::array ParametersToToml(const std::vector<ShaderReflection::Parameter>& parameters)
		{
			toml::array array;
			for (const ShaderReflection::Parameter& p : parameters)
			{
				array.push_back(toml::table
				{
					{ "semantic", p.Semantic },
					{ "index",    i64(p.Index) },
					{ "register", i64(p.Register) },
					{ "mask",     p.Mask },
					{ "type",     p.Type },
				});
			}
			return array;
		}
	}

	std::string_view ShaderReflection::GetStageName(ShaderStage stage)
	{
		constexpr std::array<std::string_view, 6> kNames{ "Vertex", "Hull", "Domain", "Geometry", "Pixel", "Compute" };
		return kNames[static_cast<size_t>(stage)];
	}

	void ShaderReflection::Read(ID3D12ShaderReflection& reflector)
	{
		D3D12_SHADER_DESC desc{};
		if (FAILED(reflector.GetDesc(&desc))) return;

		reflector.GetThreadGroupSize(&NumThreads[0], &NumThreads[1], &NumThreads[2]);

		const u64 flags = reflector.GetRequiresFlags();
		for (const auto& [flag, name] : kFeatures)
		{
			if (flags & flag)
				Features.emplace_back(name);
		}

		auto readParameters = [&](u32 count, auto getter, std::vector<Parameter>& out)
		{
			for (u32 i = 0; i < count; ++i)
			{
				D3D12_SIGNATURE_PARAMETER_DESC parameter{};
				if (FAILED((reflector.*getter)(i, &parameter))) continue;

				out.push_back(
				{
					.Semantic = parameter.SemanticName ? parameter.SemanticName : "",
					.Index    = parameter.SemanticIndex,
					.Register = parameter.Register,
					.Mask     = MaskName(parameter.Mask),
					.Type     = ComponentName(parameter.ComponentType),
				});
			}
		};
		readParameters(desc.InputParameters, &ID3D12ShaderReflection::GetInputParameterDesc, Inputs);
		readParameters(desc.OutputParameters, &ID3D12ShaderReflection::GetOutputParameterDesc, Outputs);

		for (u32 i = 0; i < desc.ConstantBuffers; ++i)
		{
			ID3D12ShaderReflectionConstantBuffer* buffer = reflector.GetConstantBufferByIndex(i);
			D3D12_SHADER_BUFFER_DESC bufferDesc{};
			if (!buffer || FAILED(buffer->GetDesc(&bufferDesc))) continue;

			// Structured buffers show up here too, as their element layout
			if (bufferDesc.Type != D3D_CT_CBUFFER && bufferDesc.Type != D3D_CT_TBUFFER) continue;

			ConstantBuffer& out = ConstantBuffers.emplace_back(ConstantBuffer{ .Name = bufferDesc.Name ? bufferDesc.Name : "", .Size = bufferDesc.Size });

			D3D12_SHADER_INPUT_BIND_DESC bind{};
			if (bufferDesc.Name && SUCCEEDED(reflector.GetResourceBindingDescByName(bufferDesc.Name, &bind)))
			{
				out.Space    = bind.Space;
				out.Register = bind.BindPoint;
			}

			for (u32 v = 0; v < bufferDesc.Variables; ++v)
			{
				ID3D12ShaderReflectionVariable* variable = buffer->GetVariableByIndex(v);
				D3D12_SHADER_VARIABLE_DESC variableDesc{};
				if (!variable || FAILED(variable->GetDesc(&variableDesc))) continue;

				AddVariable(out.Variables, variable->GetType(), variableDesc.Name ? variableDesc.Name : "", variableDesc.StartOffset, variableDesc.Size);
			}
		}

		for (u32 i = 0; i < desc.BoundResources; ++i)
		{
			D3D12_SHADER_INPUT_BIND_DESC bind{};
			if (FAILED(reflector.GetResourceBindingDesc(i, &bind))) continue;

			Resources.push_back(
			{
				.Name      = bind.Name ? bind.Name : "",
				.Type      = ResourceName(bind.Type),
				.Dimension = DimensionName(bind.Dimension),
				.Space     = bind.Space,
				.Register  = bind.BindPoint,
				.Count     = bind.BindCount,
			});
		}
	}

	toml::table ShaderReflection::ToToml() const
	{
		toml::table table
		{
			{ "stage", GetStageName(Stage) },
			{ "entry", Entry },
			{ "model", Model },
			{ "hash",  Hash },
		};

		if (Stage == ShaderStage::Compute)
		{
			table.insert("numthreads", toml::array{ i64(NumThreads[0]), i64(NumThreads[1]), i64(NumThreads[2]) });
		}

#if KOI_WITH_EDITOR
		toml::array features;
		for (const std::string& feature : Features)
		{
			features.push_back(feature);
		}
		table.insert("features", std::move(features));

		if (!Inputs.empty())  table.insert("input", ParametersToToml(Inputs));
		if (!Outputs.empty()) table.insert("output", ParametersToToml(Outputs));

		if (Stage == ShaderStage::Pixel)
		{
			u32 targets = 0;
			bool depth = false;
			for (const Parameter& output : Outputs)
			{
				if (StartsWithNoCase(output.Semantic, "SV_Target")) targets = std::max(targets, output.Index + 1);
				if (StartsWithNoCase(output.Semantic, "SV_Depth"))  depth = true;
			}
			table.insert("render_targets", i64(targets));
			table.insert("depth_output", depth);
		}

		toml::array cbuffers;
		for (const ConstantBuffer& buffer : ConstantBuffers)
		{
			toml::array variables;
			for (const Variable& variable : buffer.Variables)
			{
				toml::table entry{ { "name", variable.Name }, { "type", variable.Type }, { "offset", i64(variable.Offset) } };
				if (variable.Size != 0)     entry.insert("size", i64(variable.Size));
				if (variable.Elements != 0) entry.insert("elements", i64(variable.Elements));
				variables.push_back(std::move(entry));
			}

			cbuffers.push_back(toml::table
			{
				{ "name",     buffer.Name },
				{ "space",    i64(buffer.Space) },
				{ "register", i64(buffer.Register) },
				{ "size",     i64(buffer.Size) },
				{ "variable", std::move(variables) },
			});
		}
		if (!cbuffers.empty()) table.insert("cbuffer", std::move(cbuffers));

		toml::array resources;
		for (const Resource& resource : Resources)
		{
			toml::table entry
			{
				{ "name",     resource.Name },
				{ "type",     resource.Type },
				{ "space",    i64(resource.Space) },
				{ "register", i64(resource.Register) },
				{ "count",    i64(resource.Count) },
			};
			if (!resource.Dimension.empty()) entry.insert("dimension", resource.Dimension);
			resources.push_back(std::move(entry));
		}
		if (!resources.empty()) table.insert("resource", std::move(resources));
#endif
		return table;
	}
}
