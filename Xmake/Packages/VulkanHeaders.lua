package("vulkan-headers")
	set_kind("library", { headeronly = true })
	set_homepage("https://github.com/KhronosGroup/Vulkan-Headers")
	set_description("Vulkan API headers")
	set_license("Apache-2.0")

	add_urls("https://github.com/KhronosGroup/Vulkan-Headers.git")

	-- volk supplies the functions, so vulkan-1.lib is never linked
	add_defines("VK_NO_PROTOTYPES", "VK_USE_PLATFORM_WIN32_KHR")

	on_install("windows", function (package)
		os.cp("include/*", package:installdir("include"))
	end)

	on_test(function (package)
		assert(package:has_ctypes("VkPhysicalDeviceVulkan14Features", { includes = "vulkan/vulkan_core.h" }))
	end)
package_end()
