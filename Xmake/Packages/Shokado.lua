package("shokado")
	set_homepage("https://shokado.org")
	set_description("GPU compiler infrastructure and the Bento shading language")
	set_license("MIT")

	add_urls("https://github.com/ArnavMehta3000/shokado.git")

	add_links("bento", "shokado")

	on_install("windows|x64", function (package)
		import("package.tools.xmake").install(package)
	end)

	on_test(function (package)
		assert(os.isfile(path.join(package:installdir("bin"), "std.sbc")))
		assert(package:check_cxxsnippets({ test = [[
			void test() {
				BTOParseOptions parse = bto_parse_default_options();
				SKDGenOptions gen = skd_gen_default_options();
				(void)parse; (void)gen;
			}
		]]}, { configs = { languages = "c++20" }, includes = { "bto_compile.h", "skd_gen.h" } }))
	end)
package_end()
