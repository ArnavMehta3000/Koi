package("agility-sdk")
	set_homepage("https://devblogs.microsoft.com/directx/directx12agility/")
	set_description("The D3D12 Agility SDK runtime DLLs. The headers come from directx-headers")

	set_urls("https://www.nuget.org/api/v2/package/Microsoft.Direct3D.D3D12/$(version)/#AgilitySDK-$(version).zip")
	add_versions("1.619.5", "0e9bcf32aac9a79343ede9b21e4864950ee54577e3d8e19bfcdf002bb4e9bfd6")

	on_install("windows|x64", function (package)
		os.cp("build/native/bin/x64/D3D12Core.dll", package:installdir("bin"))
		os.cp("build/native/bin/x64/d3d12SDKLayers.dll", package:installdir("bin"))
	end)

	on_test(function (package)
		assert(os.isfile(path.join(package:installdir("bin"), "D3D12Core.dll")))
	end)
package_end()
