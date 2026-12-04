#include "Koi/Tools/ShaderCompiler/ShaderBuild.h"
#include <CLI/CLI.hpp>
#include <cstdio>
#include <exception>
#include <print>

int main(int argc, char* argv[])
{
	koi::ShaderBuildDesc desc;

	CLI::App app("Compiles the shaders a Shaders.toml lists, skipping what hasn't changed", "ksc");
	app.add_option("shaders", desc.ShadersToml, "The Shaders.toml to build")->required()->check(CLI::ExistingFile);
	app.add_option("--scheme", desc.Scheme, "VFS scheme of its tree")->required()->check(CLI::IsMember({ "engine", "project" }));
	app.add_option("--root", desc.Root, "Folder the scheme points at")->required()->check(CLI::ExistingDirectory);
	app.add_option("--engine", desc.EngineDir, "Koi/Engine, for includes")->required()->check(CLI::ExistingDirectory);
	app.add_option("--out", desc.OutDir, "Output folder")->required();
	app.add_option("-j,--jobs", desc.Jobs, "Parallel compiles, 0 = one per hardware thread");
	app.add_flag("--force", desc.Force, "Recompile every variant");
	CLI11_PARSE(app, argc, argv);

	try
	{
		const auto report = koi::ShaderBuild::Run(desc, [](std::string_view name)
		{
			std::println("ksc.compiling.shader {}", name);
			std::fflush(stdout);
		});

		if (!report)
		{
			std::println(stderr, "error: {}", report.error().Message);
			return 1;
		}

		for (const auto& failure : report->Failures)
		{
			std::println(stderr, "{} didn't compile:\n{}", failure.Name, failure.Message);
		}

		if (!report->Failures.empty())
		{
			std::println(stderr, "{} shader variant(s) failed to compile", report->Failures.size());
			return 1;
		}
	}
	catch (const std::exception& e)
	{
		std::println(stderr, "error: {}", e.what());
		return 1;
	}
	return 0;
}
