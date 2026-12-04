#include "Koi/Tools/ShaderCompiler/ShaderCompiler.h"
#include "Koi/Engine/Core/Config.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Text/StringUtils.h"
#include <wrl/client.h>
#include <dxcapi.h>
#include <d3d12shader.h>
#include <format>
#include <stdexcept>

namespace koi
{
	using Microsoft::WRL::ComPtr;

	namespace
	{
		struct StageInfo
		{
			std::wstring_view Suffix;
			std::wstring_view Profile;
			std::wstring_view Entry;
		};

		// Indexed by ShaderStage
		constexpr std::array<StageInfo, 6> kStages
		{{
			{ L"VS", L"vs_6_6", L"VSMain" },
			{ L"HS", L"hs_6_6", L"HSMain" },
			{ L"DS", L"ds_6_6", L"DSMain" },
			{ L"GS", L"gs_6_6", L"GSMain" },
			{ L"PS", L"ps_6_6", L"PSMain" },
			{ L"CS", L"cs_6_6", L"CSMain" },
		}};

		// Searches the includer's folder, then the request's include dirs, and records what it found
		class IncludeHandler final : public IDxcIncludeHandler
		{
		public:
			IncludeHandler(IDxcUtils* utils, const ShaderCompileRequest& request)
				: m_utils(utils)
			{
				m_searchDirs.push_back(request.Source.parent_path());
				m_searchDirs.insert(m_searchDirs.end(), request.IncludeDirs.begin(), request.IncludeDirs.end());
			}

			HRESULT STDMETHODCALLTYPE LoadSource(LPCWSTR fileName, IDxcBlob** includeSource) override
			{
				const fs::path requested(fileName);

				std::optional<fs::path> resolved;
				if (requested.is_absolute() && fs::exists(requested))
				{
					resolved = requested;
				}
				else
				{
					for (const fs::path& dir : m_searchDirs)
					{
						fs::path candidate = (dir / requested).lexically_normal();
						if (fs::exists(candidate))
						{
							resolved = std::move(candidate);
							break;
						}
					}
				}

				if (!resolved)
					return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);

				ComPtr<IDxcBlobEncoding> blob;
				if (const HRESULT hr = m_utils->LoadFile(resolved->c_str(), nullptr, &blob); FAILED(hr))
					return hr;

				m_searchDirs.push_back(resolved->parent_path());

				// Include guards don't stop dxc asking twice
				if (std::ranges::find(m_resolved, *resolved) == m_resolved.end())
					m_resolved.push_back(*resolved);

				*includeSource = blob.Detach();
				return S_OK;
			}

			HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
			{
				if (riid == __uuidof(IDxcIncludeHandler) || riid == __uuidof(IUnknown))
				{
					*object = static_cast<IDxcIncludeHandler*>(this);
					return S_OK;
				}
				*object = nullptr;
				return E_NOINTERFACE;
			}

			ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
			ULONG STDMETHODCALLTYPE Release() override { return 1; }

			[[nodiscard]] std::vector<fs::path> TakeResolved() { return std::move(m_resolved); }

		private:
			IDxcUtils*            m_utils;
			std::vector<fs::path> m_searchDirs;
			std::vector<fs::path> m_resolved;
		};

		std::string ToHex(std::span<const u8> bytes)
		{
			std::string hex;
			hex.reserve(bytes.size() * 2);
			for (const u8 b : bytes)
				hex += std::format("{:02x}", b);
			return hex;
		}
	}

	struct ShaderCompiler::Dxc
	{
		ComPtr<IDxcUtils>     Utils;
		ComPtr<IDxcCompiler3> Compiler;
	};

	ShaderCompiler::ShaderCompiler()
		: m_dxc(std::make_unique<Dxc>())
	{
		ZoneScoped;
		if (FAILED(::DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&m_dxc->Utils))) ||
			FAILED(::DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&m_dxc->Compiler))))
		{
			throw std::runtime_error("Couldn't create the dxc compiler. Is dxcompiler.dll beside the exe?");
		}
	}

	ShaderCompiler::~ShaderCompiler() = default;

	std::optional<ShaderStage> ShaderCompiler::StageFromName(const fs::path& source)
	{
		const std::wstring stem = source.stem().wstring();
		if (stem.size() < 2) return std::nullopt;

		const std::wstring_view suffix = std::wstring_view(stem).substr(stem.size() - 2);
		for (size_t i = 0; i < kStages.size(); ++i)
		{
			if (kStages[i].Suffix == suffix)
				return static_cast<ShaderStage>(i);
		}
		return std::nullopt;
	}

	std::vector<std::wstring> ShaderCompiler::BuildArgs(const ShaderCompileRequest& request, ShaderStage stage)
	{
		const StageInfo& info = kStages[static_cast<size_t>(stage)];

		// The bare file name keeps includes relative, so the handler resolves them against the search dirs
		std::vector<std::wstring> args
		{
			request.Source.filename().wstring(),
			L"-E", std::wstring(info.Entry),
			L"-T", std::wstring(info.Profile),
			L"-WX",
			L"-all_resources_bound",
#if KOI_DEBUG
			L"-D", L"KOI_DEBUG=1",
#else
			L"-D", L"KOI_DEBUG=0",
			L"-O3",
#endif
#if !KOI_RELEASE
			L"-Zi", L"-Qembed_debug",  // PIX resolves embedded debug info in place
#endif
			L"-Qstrip_reflect",
		};

		for (const std::string& define : request.Defines)
		{
			args.push_back(L"-D");
			args.push_back(utils::ToWide(define));
		}
		return args;
	}

	std::string ShaderCompiler::GetVersion() const
	{
		std::string version = "unknown";

		ComPtr<IDxcVersionInfo> info;
		if (SUCCEEDED(m_dxc->Compiler.As(&info)))
		{
			u32 major = 0, minor = 0;
			info->GetVersion(&major, &minor);
			version = std::format("{}.{}", major, minor);
		}

		ComPtr<IDxcVersionInfo2> commit;
		char* hash = nullptr;
		u32 count = 0;
		if (SUCCEEDED(m_dxc->Compiler.As(&commit)) && SUCCEEDED(commit->GetCommitInfo(&count, &hash)) && hash)
		{
			version += std::format("+{}.{}", count, hash);
			::CoTaskMemFree(hash);
		}
		return version;
	}

	Result<CompiledShader> ShaderCompiler::Compile(const ShaderCompileRequest& request)
	{
		ZoneScoped;

		const std::optional<ShaderStage> stage = StageFromName(request.Source);
		if (!stage)
			return Error::Make("{}: can't tell the stage. End the name in VS, PS, CS, HS, DS or GS", request.Source.string());

		ComPtr<IDxcBlobEncoding> source;
		if (FAILED(m_dxc->Utils->LoadFile(request.Source.c_str(), nullptr, &source)) || !source)
			return Error::Make("Couldn't read {}", request.Source.string());

		const DxcBuffer buffer
		{
			.Ptr      = source->GetBufferPointer(),
			.Size     = source->GetBufferSize(),
			.Encoding = DXC_CP_ACP,
		};

		const std::vector<std::wstring> args = BuildArgs(request, *stage);
		std::vector<LPCWSTR> argv;
		argv.reserve(args.size());
		for (const std::wstring& arg : args)
			argv.push_back(arg.c_str());

		IncludeHandler includes(m_dxc->Utils.Get(), request);

		ComPtr<IDxcResult> result;
		if (FAILED(m_dxc->Compiler->Compile(&buffer, argv.data(), static_cast<u32>(argv.size()), &includes, IID_PPV_ARGS(&result))))
			return Error::Make("dxc failed to run on {}", request.Source.string());

		HRESULT status = E_FAIL;
		result->GetStatus(&status);

		ComPtr<IDxcBlobUtf8> errors;
		result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
		if (FAILED(status) || (errors && errors->GetStringLength() != 0))
		{
			std::string message = errors ? std::string(errors->GetStringPointer(), errors->GetStringLength()) : "no error output";
			return std::unexpected(Error{ std::move(message) });
		}

		ComPtr<IDxcBlob> object;
		if (FAILED(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr)) || !object || object->GetBufferSize() == 0)
			return Error::Make("{} compiled to nothing", request.Source.string());

		CompiledShader shader;
		const auto* first = static_cast<const byte*>(object->GetBufferPointer());
		shader.Bytecode.assign(first, first + object->GetBufferSize());
		shader.Includes = includes.TakeResolved();

		const StageInfo& info = kStages[static_cast<size_t>(*stage)];
		shader.Reflection.Stage = *stage;
		shader.Reflection.Entry = utils::FromWide(info.Entry);
		shader.Reflection.Model = utils::FromWide(info.Profile);

		ComPtr<IDxcBlob> hash;
		if (SUCCEEDED(result->GetOutput(DXC_OUT_SHADER_HASH, IID_PPV_ARGS(&hash), nullptr)) && hash && hash->GetBufferSize() >= sizeof(DxcShaderHash))
		{
			const auto* digest = static_cast<const DxcShaderHash*>(hash->GetBufferPointer());
			shader.Reflection.Hash = ToHex(digest->HashDigest);
		}

		ComPtr<IDxcBlob> reflection;
		if (SUCCEEDED(result->GetOutput(DXC_OUT_REFLECTION, IID_PPV_ARGS(&reflection), nullptr)) && reflection)
		{
			const DxcBuffer reflBuffer{ .Ptr = reflection->GetBufferPointer(), .Size = reflection->GetBufferSize(), .Encoding = 0 };

			ComPtr<ID3D12ShaderReflection> reflector;
			if (SUCCEEDED(m_dxc->Utils->CreateReflection(&reflBuffer, IID_PPV_ARGS(&reflector))) && *stage == ShaderStage::Compute)
			{
				auto& n = shader.Reflection.NumThreads;
				reflector->GetThreadGroupSize(&n[0], &n[1], &n[2]);
			}
		}

		return shader;
	}
}
