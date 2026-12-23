-- dxc wrapper + the Shaders.toml build, shared by the KoiShaders rule (through the CLI) and the editor's F5
target("Koi.ShaderCompiler")
	set_kind("static")
	set_group("Koi/Tools")
	add_options("LogLevel")

	add_deps("Koi.Core", { public = true })
	add_packages("dxc", { public = true })
	add_packages("shokado")  -- Bento
	add_syslinks("dxguid", "ole32", { public = true })

	add_includedirs("$(projectdir)", { public = true })
	add_headerfiles("*.h", { public = true })
	add_files("*.cpp|Main.cpp")
	set_pcxxheader("../../Engine/CorePch.h")

	-- What `import std` loads. Only the editor and ksc compile shaders, and neither leaves this machine
	on_config(function(target)
		local std = path.join(target:pkg("shokado"):installdir(), "bin", "std.sbc")
		target:add("defines", 'KOI_BENTO_STD="' .. path.unix(std) .. '"')
	end)
target_end()

target("ksc")
	set_kind("binary")
	set_group("Koi/Tools")
	add_options("LogLevel")

	add_deps("Koi.ShaderCompiler")
	add_packages("cli11")
	add_files("Main.cpp")
	set_policy("build.fence", true)

	-- Copy DXC dlls
	after_build(function(target)
		for _, dep in ipairs(target:orderdeps()) do
			local dxc = dep:pkg("dxc")
			if dxc then
				for _, dll in ipairs({ "dxcompiler.dll", "dxil.dll" }) do
					os.vcp(path.join(dxc:installdir(), "bin", dll), target:targetdir())
				end
				return
			end
		end
	end)
target_end()
