#include "Koi/Tools/ShaderCompiler/BentoCompiler.h"
#include "Koi/Engine/Core/Win32.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include <bto_compile.h>
#include <skd_gen.h>
#include <skd_ir.h>
#include <skd_ir_image.h>
#include <skd_ir_verify.h>
#include <skd_opt.h>
#include <algorithm>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <list>
#include <malloc.h>
#include <process.h>
#include <random>
#include <span>

namespace koi
{
	namespace
	{
		constexpr u32 kStackSize = 8 * 1024 * 1024;  // Shokado recurses, and its own tools reserve this much

		SKDString ToSkd(std::string_view text)
		{
			return ::skd_string_make(reinterpret_cast<SKDUint8*>(const_cast<char*>(text.data())), text.size());
		}

		std::string_view FromSkd(SKDString text)
		{
			return { reinterpret_cast<const char*>(skd_slice_data(text)), skd_string_length(text) };
		}

		std::optional<std::vector<byte>> ReadFile(const fs::path& path)
		{
			std::ifstream in(path, std::ios::binary | std::ios::ate);
			if (!in) return std::nullopt;

			std::vector<byte> bytes(static_cast<size_t>(in.tellg()));
			in.seekg(0);
			in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
			return in ? std::optional(std::move(bytes)) : std::nullopt;
		}

		// Shokado's paltform context
		class Context : public NonCopyable, public NonMovable
		{
		public:
			Context(std::string file, std::string& messages)
				: m_file(std::move(file)), m_messages(messages)
			{
				m_allocator =
				{
					.alloc   = [](void*, SKDLength size, SKDLength alignment) { return ::_aligned_malloc(size, alignment); },
					.realloc = [](void*, void* data, SKDLength, SKDLength size, SKDLength alignment) { return ::_aligned_realloc(data, size, alignment); },
					.free    = [](void*, void* data, SKDLength, SKDLength) { ::_aligned_free(data); },
					.udata   = nullptr
				};

				m_random =
				{
					.fill = []([[maybe_unused]] void* udata, void* data, SKDLength size) -> SKDBool
					{
						std::random_device device;
						std::ranges::generate(std::span(static_cast<u8*>(data), size), [&] { return static_cast<u8>(device()); });
						return true;
					},
					.udata = nullptr
				};

				m_system.allocator = &m_allocator;
				m_system.random    = &m_random;
				m_reporter         = { .display = &Context::Display, .udata = this };
				m_ready            = ::skd_context_init(&m_context, &m_system, &m_reporter);

				if (!m_ready)
				{
					Report("Shokado failed to start");
				}
			}

			~Context()
			{
				if (m_ready)
				{
					::skd_context_fini(&m_context);
				}
			}

			[[nodiscard]] bool IsReady() const      { return m_ready;       }
			[[nodiscard]] SKDContext* Get()         { return &m_context;    }
			[[nodiscard]] SKDString GetFile() const { return ToSkd(m_file); }

			void Report(std::string_view message) { m_messages += std::format("{}: error: {}\n", m_file, message); }

		private:
			static void Display(void* self, const SKDDiagnostic* diagnostic)
			{
				Context& context = *static_cast<Context*>(self);

				const std::string_view file = FromSkd(diagnostic->file);
				context.m_messages += file.empty() ? std::string_view(context.m_file) : file;

				if (diagnostic->line != 0)
				{
					context.m_messages += std::format(":{}:{}", diagnostic->line, diagnostic->column);
				}
				context.m_messages += std::format(": {}: {}\n", FromSkd(::skd_diagnostic_kind_name(diagnostic->kind)), FromSkd(diagnostic->message));
			}

		private:
			std::string  m_file;
			std::string& m_messages;
			SKDAllocator m_allocator{};
			SKDRandom    m_random{};
			SKDSystem    m_system{};
			SKDReporter  m_reporter{};
			SKDContext   m_context{};
			bool         m_ready = false;
		};

		// An IR module that is always finalized
		struct Module : NonCopyable, NonMovable
		{
			SKDIRModule Ir;

			explicit Module(SKDContext* ctx) { ::skd_ir_module_init(&Ir, ctx); }
			~Module() { ::skd_ir_module_fini(&Ir); }

			// Images load in place, so the bytes are copied into the module's own memory
			[[nodiscard]] bool Load(std::span<const byte> image, SKDContext* ctx)
			{
				auto* copy = static_cast<SKDUint8*>(::skd_alloc(ctx, &Ir.arena.allocator, image.size(), 16, false));
				if (!copy) return false;

				std::ranges::copy(image, reinterpret_cast<byte*>(copy));
				return ::skd_ir_image_read(&Ir, ::skd_string_make(copy, image.size()), ctx) == SKD_STATUS_OK;
			}
		};

		// Collects what a Shokado writer produces
		template <typename Fn>
		std::optional<std::vector<byte>> Capture(SKDContext* ctx, Fn&& write)
		{
			SKDBufferStream buffer;
			SKDString bytes{};
			::skd_buffer_stream_init(&buffer, nullptr, ctx->system->allocator);

			std::optional<std::vector<byte>> result;
			if (write(&buffer.stream) == ::SKD_STATUS_OK && ::skd_buffer_stream_result(&buffer, &bytes) == ::SKD_STATUS_OK)
			{
				const byte* first = reinterpret_cast<const byte*>(skd_slice_data(bytes));
				result.emplace(first, first + skd_string_length(bytes));
			}
			::skd_buffer_stream_fini(&buffer);
			return result;
		}

		std::optional<ShaderStage> ToStage(u8 stage)
		{
			switch (stage)
			{
			case SKD_IR_STAGE_VERTEX:   return ShaderStage::Vertex;
			case SKD_IR_STAGE_FRAGMENT: return ShaderStage::Pixel;
			case SKD_IR_STAGE_COMPUTE:  return ShaderStage::Compute;
			default:                    return std::nullopt;
			}
		}

		class Session
		{
		public:
			Session(const std::vector<fs::path>& importDirs, BentoOutput& output)
				: m_importDirs(importDirs), m_output(output) {}

			// The optimized module as a Shokado image. Imports go through here too, each in a context of its own
			[[nodiscard]] std::optional<std::vector<byte>> CompileModule(const fs::path& path)
			{
				if (!std::ranges::contains(m_output.Dependencies, path))
					m_output.Dependencies.push_back(path);

				Context context(path.generic_string(), m_output.Messages);
				if (!context.IsReady()) return std::nullopt;

				if (std::ranges::contains(m_open, path))
				{
					context.Report("the file imports itself");
					return std::nullopt;
				}

				const std::optional<std::vector<byte>> source = ReadFile(path);
				if (!source)
				{
					context.Report("couldn't read the file");
					return std::nullopt;
				}

				m_open.push_back(path);
				std::optional<std::vector<byte>> image = Build(context, path, *source);
				m_open.pop_back();
				return image;
			}

			[[nodiscard]] bool Generate(const fs::path& path, std::span<const byte> image)
			{
				Context context(path.generic_string(), m_output.Messages);
				if (!context.IsReady()) return false;

				Module module(context.Get());
				if (!module.Load(image, context.Get())) return false;

				for (const SKDIRFunction* function : std::span(module.Ir.functions.buffer, module.Ir.functions.length))
				{
					if (const std::optional<ShaderStage> stage = ToStage(function->stage))
					{
						m_output.Entries.push_back(
						{
							.Name       = std::string(FromSkd(function->symbol.name)),
							.Stage      = *stage,
							.NumThreads = { function->workgroup[0], function->workgroup[1], function->workgroup[2] },
						});
					}
				}
				if (m_output.Entries.empty()) return true;

				// Buffer registers shift with what the file declares, so every file must declare the same
				const SKDIRBindCounts counts = ::skd_ir_bind_counts(&module.Ir);
				if (counts.immediates != 1 || counts.constants != 1)
				{
					context.Report("a file with entry points must declare [[immediate(...)]] root constants and the view as [[constant(0)]], even if unused");
					return false;
				}

				for (BentoEntry& entry : m_output.Entries)
				{
					// Lowering rewrites the module, so each entry point starts from a fresh copy
					Module copy(context.Get());
					if (!copy.Load(image, context.Get())) return false;

					SKDGenOptions options = ::skd_gen_default_options();
					options.target      = SKD_STRING("dxil");
					options.environment = SKD_STRING("sm6.9");
					options.entry       = ToSkd(entry.Name);
					options.opt         = SKD_OPT_ALL;

					std::optional<std::vector<byte>> bytecode = Capture(context.Get(), [&](SKDStream* stream)
					{
						return ::skd_gen(&options, &copy.Ir, stream, context.Get());
					});
					if (!bytecode) return false;
					entry.Bytecode = std::move(*bytecode);
				}
				return true;
			}

		private:
			struct Importer
			{
				Session*          Owner;
				Context*          Into;
				fs::path          Folder;
				std::list<Module> Modules;  // the AST points into these
			};

			[[nodiscard]] std::optional<std::vector<byte>> Build(Context& context, const fs::path& path, const std::vector<byte>& source)
			{
				SKDContext* ctx = context.Get();
				Importer importer{ .Owner = this, .Into = &context, .Folder = path.parent_path() };

				BTOParseOptions parse = ::bto_parse_default_options();
				parse.name   = context.GetFile();
				parse.source = ToSkd({ reinterpret_cast<const char*>(source.data()), source.size() });
				parse.import = { &Session::Import, &importer };

				BTOAST ast;
				std::optional<std::vector<byte>> image;
				if (::bto_parse(&parse, &ast, ctx) == SKD_STATUS_OK)
				{
					BTOCompileOptions compile = ::bto_compile_default_options();
					compile.ast = &ast;

					SKDIRModule module;
					if (::bto_compile(&compile, &module, ctx) == SKD_STATUS_OK
						&& ::skd_opt(nullptr, &module, nullptr, ctx) == SKD_STATUS_OK)
					{
						image = Capture(ctx, [&](SKDStream* stream) { return ::skd_ir_image_write(&module, stream, ctx); });
					}
					::skd_ir_module_fini(&module);
				}
				::bto_ast_fini(&ast);
				return image;
			}

			static SKDStatus Import(void* self, SKDString name, SKDDiagnostic at, const SKDIRModule** outModule)
			{
				auto& importer = *static_cast<Importer*>(self);
				SKDContext* ctx = importer.Into->Get();

				for (const Module& loaded : importer.Modules)
				{
					if (FromSkd(loaded.Ir.name) == FromSkd(name))
					{
						*outModule = &loaded.Ir;
						return SKD_STATUS_OK;
					}
				}

				const std::optional<std::vector<byte>> image = importer.Owner->LoadImport(FromSkd(name), importer.Folder);
				if (!image)
				{
					::skd_report(ctx, at, "couldn't import '{}'", name);
					return SKD_STATUS_INVALID;
				}

				Module& module = importer.Modules.emplace_back(ctx);
				if (!module.Load(*image, ctx) || ::skd_ir_verify(&module.Ir, ctx) != SKD_STATUS_OK) return SKD_STATUS_INVALID;

				if (FromSkd(module.Ir.name) != FromSkd(name))
				{
					::skd_report(ctx, at, "{}.bento declares module '{}'", name, module.Ir.name);
					return SKD_STATUS_INVALID;
				}
				*outModule = &module.Ir;
				return SKD_STATUS_OK;
			}

			[[nodiscard]] std::optional<std::vector<byte>> LoadImport(std::string_view name, const fs::path& folder)
			{
				if (name == "std")
				{
					return ReadFile(KOI_BENTO_STD);
				}

				const std::string file = std::string(name) + ".bento";
				if (fs::exists(folder / file))
				{
					return CompileModule((folder / file).lexically_normal());
				}

				for (const fs::path& dir : m_importDirs)
				{
					if (fs::exists(dir / file))
					{
						return CompileModule((dir / file).lexically_normal());
					}
				}
				return std::nullopt;
			}

		private:
			const std::vector<fs::path>& m_importDirs;
			BentoOutput&                 m_output;
			std::vector<fs::path>        m_open;  // being compiled, outermost first
		};

		void RunWithStack(auto&& fn)
		{
			using Fn = std::remove_reference_t<decltype(fn)>;

			struct Job
			{
				Fn* Run;
				std::exception_ptr Error;
			} job{ &fn, nullptr };

			// With using std::thread/std::async there is no way to set the stack size of the created thread
			// Using `_beginthreadex` becuase Shokado/Bento's docs say that the the tool recurses deeply and needs a larger stack frame
			// [NOTE]: `_beginthreadex` is a Microsoft specific C runtime (UCRT) function similar to `_aligned_alloc`
			//			If I plan to do a linux port, I need to handle that in a platform specific way
			const auto thread = reinterpret_cast<HANDLE>(::_beginthreadex(
				nullptr,  // Security
				kStackSize,
				[](void* data) -> unsigned
				{
					Job& job = *static_cast<Job*>(data);
					try
					{
						(*job.Run)();
					}
					catch (...)
					{
						job.Error = std::current_exception();
					}

					return 0;
				},
				&job,  // Argument (void* data)
				STACK_SIZE_PARAM_IS_A_RESERVATION,
				nullptr));

			if (!thread) throw std::runtime_error("Couldn't start a thread to compile Bento on");

			// Block until done
			::WaitForSingleObject(thread, INFINITE);
			::CloseHandle(thread);

			// If there was an error running, rethrow the exception
			if (job.Error)
			{
				std::rethrow_exception(job.Error);
			}
		}
	}

	BentoOutput BentoCompiler::Compile(const fs::path& source, const std::vector<fs::path>& importDirs)
	{
		ZoneScoped;

		BentoOutput output;
		RunWithStack([&]
		{
			Session session(importDirs, output);
			const fs::path path = source.lexically_normal();
			const std::optional<std::vector<byte>> image = session.CompileModule(path);
			output.Succeeded = image && session.Generate(path, *image);
		});
		if (output.Succeeded) return output;

		output.Entries.clear();
		if (output.Messages.empty())
		{
			output.Messages = source.generic_string() + ": error: Shokado failed without saying why\n";
		}
		return output;
	}
}
