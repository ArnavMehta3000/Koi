-- Builds a Shaders.toml into <autogendir>/Built/Shaders by running ksc (Koi/Tools/ShaderCompiler),
rule("KoiShaders")
	set_extensions(".toml")

	on_build_file(function (target, sourcefile, opt)
		import("core.base.option")
		import("utils.progress")

		local scheme = target:fileconfig(sourcefile).koi_scheme
		assert(scheme, "%s: add Shaders.toml with { rule = \"KoiShaders\", koi_scheme = \"engine\" or \"project\" }", target:name())

		local tool = target:dep("ksc")
		assert(tool, "%s builds shaders, so it needs add_deps(\"ksc\")", target:name())

		sourcefile = path.absolute(sourcefile)
		local root = path.directory(path.directory(path.directory(sourcefile)))  -- <root>/Content/Shaders/Shaders.toml

		progress.show(opt.progress, "${color.build.object}building.shaders.$(mode) %s", path.relative(sourcefile, os.projectdir()))

		local args = { sourcefile,
			"--scheme", scheme,
			"--root",   root,
			"--engine", path.join(os.projectdir(), "Koi", "Engine"),
			"--out",    path.absolute(path.join(target:autogendir(), "Built", "Shaders"), os.projectdir()),
			"--jobs",   tostring(option.get("jobs") or os.default_njob()) }
		if option.get("rebuild") then
			table.insert(args, "--force")
		end

		os.execv(path.absolute(tool:targetfile(), os.projectdir()), args)
	end)
rule_end()
