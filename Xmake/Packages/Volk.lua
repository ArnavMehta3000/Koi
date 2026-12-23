package("volk")
	set_kind("library", { headeronly = true })
	set_homepage("https://github.com/zeux/volk")
	set_description("Loads vulkan-1.dll and the Vulkan functions at runtime")
	set_license("MIT")

	add_urls("https://github.com/zeux/volk.git")

	on_install("windows", function (package)
		os.cp("volk.h", package:installdir("include"))
		os.cp("volk.c", package:installdir("include"))
	end)

	on_test(function (package)
		assert(os.isfile(path.join(package:installdir("include"), "volk.c")))
	end)
package_end()
