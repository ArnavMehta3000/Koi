package("vma")
	set_kind("library", { headeronly = true })
	set_homepage("https://gpuopen.com/vulkan-memory-allocator/")
	set_description("Vulkan Memory Allocator")
	set_license("MIT")

	add_urls("https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git")

	on_install("windows", function (package)
		os.cp("include/vk_mem_alloc.h", package:installdir("include"))
	end)

	on_test(function (package)
		assert(os.isfile(path.join(package:installdir("include"), "vk_mem_alloc.h")))
	end)
package_end()
