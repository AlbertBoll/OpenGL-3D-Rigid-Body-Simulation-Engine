-- The bundled generator predates C++23. VS2022 v143 exposes its fixed C++23
-- mode as stdcpp23 (/std:c++23preview); do not select the moving c++latest mode.
premake.api.addAllowed("cppdialect", "C++23")
if _ACTION == "vs2022" then
	require("vstudio")
	premake.override(premake.vstudio.vc2010, "languageStandard", function(base, cfg)
		if cfg.cppdialect == "C++23" then
			premake.vstudio.vc2010.element("LanguageStandard", nil, "stdcpp23")
		else
			base(cfg)
		end
	end)
	-- This bundled generator predates Premake's external-header APIs. Keep /W3
	-- for project code, while identifying only vendor/STL roots as external.
	premake.override(premake.vstudio.vc2010.elements, "clCompile", function(base, cfg)
		local calls = base(cfg)
		if cfg.language == "C++" then
			table.insert(calls, function()
				premake.vstudio.vc2010.element("ExternalWarningLevel", nil, "TurnOffAllWarnings")
				-- Retain diagnostics when project code instantiates external templates.
				premake.vstudio.vc2010.element("ExternalTemplatesDiagnostics", nil, "true")
			end)
		end
		return calls
	end)
end

newoption { trigger = "with-jolt", description = "Build the pinned optional Jolt Physics backend" }

workspace "GEngine"
	startproject(_ACTION == "vs2022" and "GEngineEditor" or "Breakout")
	architecture "x64"

	configurations
	{
		"Debug",
		"Release"
	}
	filter { "action:vs2022", "language:C++" }
		buildoptions
		{
			'/external:I"' .. path.getabsolute("external") .. '"',
			'/external:I"' .. path.getabsolute("GEngine/include/external") .. '"',
			'/external:I"$(VCToolsInstallDir)include"'
		}
	filter {}

newoption
{
	trigger = "physics-profiling",
	description = "Enable physics profiling counters and timers"
}

newoption
{
	trigger = "render-baseline",
	description = "Enable the opt-in frozen rendering baseline and consistent diagnostic counters"
}
if _OPTIONS["render-baseline"] then
	filter { "language:C++" }
		defines { "GENGINE_RENDER_BASELINE", "GENGINE_RENDER_COUNTERS=1", "GE_ENABLE_PHYSICS_PROFILING" }
		includedirs { path.getabsolute("external/glad/include"), path.getabsolute("external/sdl2/include") }
	filter {}
end

-- Keep Debug's project-relative paths (including external/glad). All Windows
-- Release projects share a private root so their assets resolve beside the apps.
local releaseBin = path.getabsolute("bin/Development/Release")
local releaseInt = path.getabsolute("bin-int/Development/Release")
function projectOutputDirectories()
    targetdir "bin/%{cfg.buildcfg}/%{prj.name}"
    objdir "bin-int/%{cfg.buildcfg}/%{prj.name}"
    filter { "system:windows", "configurations:Release" }
        targetdir(releaseBin .. "/%{prj.name}")
        objdir(releaseInt .. "/%{prj.name}")
    filter {}
end


-- External Dependencies
externals = {}
externals["sdl2"] = "external/sdl2"
externals["spdlog"] = "external/spdlog"
externals["glad"] = "external/glad"
externals["tbb"] = "external/tbb"
externals["rttr"] = "external/rttr"
externals["reflection"] = "external/reflection"
externals["entt"] = "external/entt"
externals["assimp"] = "external/assimp"
externals["fmod"] = "external/fmod"
--externals["imguizmo"] = "external/imguizmo"


include "external/glad"

project "RuntimeAssets"
    location "tools/runtime-assets"
    kind "Utility"
    language "C++"
    projectOutputDirectories()
    prebuildcommands { 'python "' .. path.getabsolute("tools/postbuild.py") .. '" --stage-shared %{cfg.buildcfg}' }

--process glad before anything

project "GEngine"
	location "GEngine"
	kind "StaticLib"
	language "C++"
	cppdialect "C++23"
	staticruntime "on"

	projectOutputDirectories()

	pchheader "gepch.h"
	pchsource "%{prj.name}/src/gepch.cpp"


	files
	{
		"%{prj.name}/include/**.h",
		"%{prj.name}/include/**.cpp",
		"%{prj.name}/include/**.hpp",
		"%{prj.name}/src/**.inl",
		"%{prj.name}/src/**.h",
		"%{prj.name}/src/**.cpp",
		"external/yyjson/src/yyjson.c",
		"%{prj.name}/**.natvis"
		--"%{externals.imguizmo}/include/ImGuizmo.h",
		--"%{externals.imguizmo}/include/ImGuizmo.cpp"
	}

	sysincludedirs
	{
		"%{prj.name}/include/%{prj.name}",
		"%{prj.name}/include/external",
		"%{externals.sdl2}/include",
		"%{externals.spdlog}/include",
		"%{externals.glad}/include",
		"%{externals.tbb}/include",
		"%{externals.rttr}/include",
		"%{externals.reflection}/include",
		"%{externals.entt}/include",
		"%{externals.assimp}/include",
		"%{externals.fmod}/include"
		--"%{externals.imguizmo}/include"
		--"%{prj.name}/src"

	}


	defines
	{
		--Ensures glad doesn't include glfw
		"GLFW_INCLUDE_NONE"
	}

	if _OPTIONS["physics-profiling"] then
		defines { "GE_ENABLE_PHYSICS_PROFILING" }
	end

	-- Windows
	filter
	{
		"system:windows",
		"configurations:*"
	}





	systemversion "10.0"
	-- The engine archive carries the Windows CNG import library for its hash calls.
	links { "Bcrypt" }

	defines
	{
		"GENGINE_PLATFORM_WINDOWS",
		"GENGINE_WINDOW_SDL",
		"_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING"
	}

	filter "files:external/yyjson/src/yyjson.c"
		flags { "NoPCH" }
		compileas "C"
	filter { "files:GEngine/src/Project/**.cpp or GEngine/src/Mesh/GltfStaticImport.cpp" }
		includedirs { "external", "external/cgltf" }
	filter { "files:GEngine/include/external/imguizmo/**.cpp or GEngine/include/external/imgui/imgui_stdlib.cpp" }
	flags {"NoPCH"}

	-- Linux
	filter
	{
		"system:linux",
		"configurations:*"
	}

		defines
		{
			"GENGINE_PLATFORM_LINUX"
		}


	-- MACOS
	filter
	{
		"system:macosx",
		"configurations:*"
	}

		xcodebuildsettings
		{
			["MACOSX_DEPLOYMENT_TARGET"] = "10.15",
			["UseModernBuildSystem"] = "NO"

		}

		defines
		{
			"GENGINE_PLATFORM_MAC"
		}

	-- DEBUG
	filter "configurations:Debug"
		defines
		{
			"GENGINE_CONFIG_DEBUG"
		}

		runtime "Debug"
		symbols "on"

	-- RELEASE
	filter "configurations:Release"
		defines
		{
			"GENGINE_CONFIG_RELEASE"
		}

		runtime "Release"
		symbols "off"
		optimize "on"



project "GEngineEditorCore"
    location "GEngineEditorCore"
    kind "StaticLib"
    language "C++"
    cppdialect "C++23"
    staticruntime "on"
    projectOutputDirectories()
    -- Both executables resolve GEngine at their final link. Keep the engine
    -- and its ImGui implementation out of the common Editor archive.
    dependson { "GEngine" }
    files { "GEngineEditorCore/include/**.h", "GEngineEditorCore/src/**.cpp" }
    includedirs {
        "GEngineEditorCore/include", "GEngine/include", "GEngine/include/GEngine",
        "GEngine/include/external", "external/entt/include", "external/spdlog/include",
        "external/tbb/include", "external/rttr/include", "external/reflection/include",
        "external/assimp/include", "external/fmod/include", "external/sdl2/include", "external/glad/include"
    }
    filter "system:windows"
        systemversion "10.0"
        defines { "GENGINE_PLATFORM_WINDOWS", "_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING" }
        buildoptions { "/bigobj" }
    filter "configurations:Debug"
        defines { "GENGINE_CONFIG_DEBUG" }
        runtime "Debug"
        symbols "on"
    filter "configurations:Release"
        defines { "GENGINE_CONFIG_RELEASE" }
        runtime "Release"
        symbols "off"
        optimize "on"
    filter {}

project "GEngineEditor"
	location "GEngineEditor"
	kind "ConsoleApp"
	language "C++"
	cppdialect "C++23"
	staticruntime "on"
	links { "GEngineEditorCore", "GEngine" }
	includedirs { "GEngineEditorCore/include", "%{externals.sdl2}/include", "%{externals.glad}/include" }

	projectOutputDirectories()



	files
	{
		"GEngineEditor/src/main.cpp",
		"GEngineEditor/src/ProjectEditorHost.h", "GEngineEditor/src/ProjectEditorHost.cpp",
		"GEngineEditor/src/SceneOpening.inl", "GEngineEditor/src/DerivedMipTransfer.h",
		"GEngineEditor/src/BrowserMetadataIndex.h",
		"GEngineEditor/src/ProjectBrowser.cpp", "GEngineEditor/src/ProjectAssetBrowser.cpp",
		"GEngineEditor/src/ThumbnailService.h", "GEngineEditor/src/ThumbnailService.cpp",
		"GEngineEditor/src/ThumbnailPreparation.h", "GEngineEditor/src/ThumbnailDiskCache.h", "GEngineEditor/src/ThumbnailTransfers.h"
	}

	-- Debug template sections in the standalone Editor host exceed standard COFF.
	filter { "system:windows", "configurations:Debug", "files:**/ProjectEditorHost.cpp" }
		buildoptions { "/bigobj" }
	filter {}
	
	sysincludedirs
	{
		
		"%{externals.rttr}/include",
		"%{externals.tbb}/include",
		"GEngine/include",
		"GEngine/include/external",
		"GEngine/include/GEngine",
		"%{externals.reflection}/include",
		"%{externals.spdlog}/include",
		"%{externals.entt}/include",
		"%{externals.assimp}/include",
		"%{externals.fmod}/include"
		--"%{externals.imguizmo}/include"
		--"%{externals.tbb}/include"
		--"%{externals.glad}/include"

	}

	
	dependson { "RuntimeAssets" }
	if _ACTION == "vs2022" then
		filter "configurations:Debug"
	end
	postbuildcommands
	{
		'python "' .. path.getabsolute("%{prj.name}/postbuild.py") .. '" config=%{cfg.buildcfg} prj=%{prj.name} solution=$(BuildingSolutionFile)'
	}

	-- Windows
	filter
	{
		"system:windows",
		"configurations:*"
	}


	systemversion "10.0"

	defines
	{
		"GENGINE_PLATFORM_WINDOWS",
		"_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING"
	}

	libdirs
	{
		"%{externals.sdl2}/lib",
		"%{externals.tbb}/lib",
		"%{externals.rttr}/lib",
		"%{externals.assimp}/lib",
		"%{externals.fmod}/lib"
	}

	links
	{
		"SDL2main",
		"SDL2",
		"SDL2test",
		"glad",
		"tbb12",
		"tbb12_debug",
		"tbb",
		"tbb_debug",
		"SDL2_ttf",
		"assimp",
		"fmod64_vc",
		"fmodL64_vc",
		"fmodstudio64_vc",
		"fmodstudioL64_vc"
		--"assimp-vc143-mtd",
		--"assimp-vc143-mt",
		

	}

	-- Linux
	filter
	{
		"system:linux",
		"configurations:*"
	}

		defines
		{
			"GENGINE_PLATFORM_LINUX"
		}

		links
		{
			"SDL2",
			"glad"
		}

	-- MACOS
	filter
	{
		"system:macosx",
		"configurations:*"
	}

		xcodebuildsettings
		{
			["MACOSX_DEPLOYMENT_TARGET"] = "10.15",
			["UseModernBuildSystem"] = "NO"

		}

		defines
		{
			"GENGINE_PLATFORM_MAC"
		}

		links
		{
			"SDL2.framework",
			"glad"
		}

	filter "configurations:Debug"
		defines
		{
			"GENGINE_CONFIG_DEBUG"
		}
		runtime "Debug"
		symbols "on"

	filter "configurations:Release"
		defines
		{
			"GENGINE_CONFIG_RELEASE"
		}
		runtime "Release"
		symbols "off"
		optimize "on"



	filter { "action:vs2022", "configurations:Release" }
		debugcommand "$(TargetPath)"
		debugdir "$(TargetDir)"
		prebuildcommands { 'python "' .. path.getabsolute("GEngineEditor/postbuild.py") .. '" config=Release prj=GEngineEditor' }
	filter {}

project "Breakout"
	location "Breakout"
	kind "ConsoleApp"
	language "C++"
	cppdialect "C++23"
	staticruntime "on"
	links "GEngine"

	projectOutputDirectories()



	files
	{
		"%{prj.name}/src/**.h",
		"%{prj.name}/src/**.cpp",
		"%{prj.name}/include/**.h"
	}

	
	sysincludedirs
	{
		
		"%{externals.rttr}/include",
		"%{externals.tbb}/include",
		"GEngine/include",
		"GEngine/include/external",
		"GEngine/include/GEngine",
		"%{externals.reflection}/include",
		"%{externals.spdlog}/include",
		"%{externals.entt}/include",
		"%{externals.assimp}/include",
		"%{externals.fmod}/include",
		"%{prj.name}/include"

		--"%{externals.imguizmo}/include"
		--"%{externals.tbb}/include"
		--"%{externals.glad}/include"

	}

	
	dependson { "RuntimeAssets" }
	postbuildcommands
	{
		'python "' .. path.getabsolute("%{prj.name}/postbuild.py") .. '" config=%{cfg.buildcfg} prj=%{prj.name} solution=$(BuildingSolutionFile)'
	}

	-- Windows
	filter
	{
		"system:windows",
		"configurations:*"
	}


	systemversion "10.0"

	defines
	{
		"GENGINE_PLATFORM_WINDOWS",
		"_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING"
	}

	libdirs
	{
		"%{externals.sdl2}/lib",
		"%{externals.tbb}/lib",
		"%{externals.rttr}/lib",
		"%{externals.assimp}/lib",
		"%{externals.fmod}/lib"
	}

	links
	{
		"SDL2main",
		"SDL2",
		"SDL2test",
		"glad",
		"tbb12",
		"tbb12_debug",
		"tbb",
		"tbb_debug",
		"SDL2_ttf",
		"assimp",
		"fmod64_vc",
		"fmodL64_vc",
		"fmodstudio64_vc",
		"fmodstudioL64_vc"
		--"assimp-vc143-mtd",
		--"assimp-vc143-mt",
		

	}

	-- Linux
	filter
	{
		"system:linux",
		"configurations:*"
	}

		defines
		{
			"GENGINE_PLATFORM_LINUX"
		}

		links
		{
			"SDL2",
			"glad"
		}

	-- MACOS
	filter
	{
		"system:macosx",
		"configurations:*"
	}

		xcodebuildsettings
		{
			["MACOSX_DEPLOYMENT_TARGET"] = "10.15",
			["UseModernBuildSystem"] = "NO"

		}

		defines
		{
			"GENGINE_PLATFORM_MAC"
		}

		links
		{
			"SDL2.framework",
			"glad"
		}

	filter "configurations:Debug"
		defines
		{
			"GENGINE_CONFIG_DEBUG"
		}
		runtime "Debug"
		symbols "on"

	filter "configurations:Release"
		defines
		{
			"GENGINE_CONFIG_RELEASE"
		}
		runtime "Release"
		symbols "off"
		optimize "on"


	project "RayTracing"
	location "RayTracing"
	kind "ConsoleApp"
	language "C++"
	cppdialect "C++23"
	staticruntime "on"
	links "GEngine"

	projectOutputDirectories()



	files
	{
		"%{prj.name}/src/**.h",
		"%{prj.name}/src/**.cpp",
		"%{prj.name}/include/**.h"
	}

	
	sysincludedirs
	{
		
		"%{externals.rttr}/include",
		"%{externals.tbb}/include",
		"GEngine/include",
		"GEngine/include/external",
		"GEngine/include/GEngine",
		"%{externals.reflection}/include",
		"%{externals.spdlog}/include",
		"%{externals.entt}/include",
		"%{externals.assimp}/include",
		"%{externals.fmod}/include",
		"%{prj.name}/include"

		--"%{externals.imguizmo}/include"
		--"%{externals.tbb}/include"
		--"%{externals.glad}/include"

	}

	
	dependson { "RuntimeAssets" }
	postbuildcommands
	{
		'python "' .. path.getabsolute("%{prj.name}/postbuild.py") .. '" config=%{cfg.buildcfg} prj=%{prj.name} solution=$(BuildingSolutionFile)'
	}

	-- Windows
	filter
	{
		"system:windows",
		"configurations:*"
	}


	systemversion "10.0"

	defines
	{
		"GENGINE_PLATFORM_WINDOWS",
		"_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING"
	}

	libdirs
	{
		"%{externals.sdl2}/lib",
		"%{externals.tbb}/lib",
		"%{externals.rttr}/lib",
		"%{externals.assimp}/lib",
		"%{externals.fmod}/lib"
	}

	links
	{
		"SDL2main",
		"SDL2",
		"SDL2test",
		"glad",
		"tbb12",
		"tbb12_debug",
		"tbb",
		"tbb_debug",
		"SDL2_ttf",
		"assimp",
		"fmod64_vc",
		"fmodL64_vc",
		"fmodstudio64_vc",
		"fmodstudioL64_vc"
		--"assimp-vc143-mtd",
		--"assimp-vc143-mt",
		

	}

	-- Linux
	filter
	{
		"system:linux",
		"configurations:*"
	}

		defines
		{
			"GENGINE_PLATFORM_LINUX"
		}

		links
		{
			"SDL2",
			"glad"
		}

	-- MACOS
	filter
	{
		"system:macosx",
		"configurations:*"
	}

		xcodebuildsettings
		{
			["MACOSX_DEPLOYMENT_TARGET"] = "10.15",
			["UseModernBuildSystem"] = "NO"

		}

		defines
		{
			"GENGINE_PLATFORM_MAC"
		}

		links
		{
			"SDL2.framework",
			"glad"
		}

	filter "configurations:Debug"
		defines
		{
			"GENGINE_CONFIG_DEBUG"
		}
		runtime "Debug"
		symbols "on"

	filter "configurations:Release"
		defines
		{
			"GENGINE_CONFIG_RELEASE"
		}
		runtime "Release"
		symbols "off"
		optimize "on"
		
		
		
		
		
		
		
	project "RigidBodySimulation"
	location "RigidBodySimulation"
    includedirs { "GEngineEditorCore/include", "external/sdl2/include", "external/glad/include" }
	kind "ConsoleApp"
	language "C++"
	cppdialect "C++23"
	staticruntime "on"
	links { "GEngineEditorCore", "GEngine" }

	filter { "action:vs2022", "system:windows" }
		buildoptions { "/bigobj" }
	filter {}

	-- Only these measured consumers use the stable-library PCH. New C++ files
	-- remain opted out until their build and qualification coverage is established.
	filter { "action:vs2022", "system:windows" }
		pchheader "RbsPch.h"
		pchsource "RigidBodySimulation/src/RbsPch.cpp"
	filter { "action:vs2022", "system:windows", "files:**.cpp" }
		flags { "NoPCH" }
	for _, name in ipairs({ "RbsEditorViews", "RbsResources", "RbsStartup", "RigidBodySimulation" }) do
		filter { "action:vs2022", "system:windows", "files:**/" .. name .. ".cpp" }
			removeflags { "NoPCH" }
			forceincludes { "RbsPch.h" }
	end
	filter { "action:vs2022", "system:windows", "files:**/RbsPch.cpp" }
		removeflags { "NoPCH" }
	filter {}

	projectOutputDirectories()



	files
	{
		"%{prj.name}/src/**.h",
		"%{prj.name}/src/**.cpp",
		"%{prj.name}/include/**.h"
	}

	
	sysincludedirs
	{
		
		"%{externals.rttr}/include",
		"%{externals.tbb}/include",
		"GEngine/include",
		"GEngine/include/external",
		"GEngine/include/GEngine",
		"%{externals.reflection}/include",
		"%{externals.spdlog}/include",
		"%{externals.entt}/include",
		"%{externals.assimp}/include",
		"%{externals.fmod}/include",
		"%{prj.name}/include"

		--"%{externals.imguizmo}/include"
		--"%{externals.tbb}/include"
		--"%{externals.glad}/include"

	}

	
	dependson { "RuntimeAssets" }
	postbuildcommands
	{
		'python "' .. path.getabsolute("%{prj.name}/postbuild.py") .. '" config=%{cfg.buildcfg} prj=%{prj.name} solution=$(BuildingSolutionFile)'
	}

	-- Windows
	filter
	{
		"system:windows",
		"configurations:*"
	}


	systemversion "10.0"

	defines
	{
		"GENGINE_PLATFORM_WINDOWS",
		"_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING"
	}

	libdirs
	{
		"%{externals.sdl2}/lib",
		"%{externals.tbb}/lib",
		"%{externals.rttr}/lib",
		"%{externals.assimp}/lib",
		"%{externals.fmod}/lib"
	}

	links
	{
		"SDL2main",
		"SDL2",
		"SDL2test",
		"glad",
		"tbb12",
		"tbb12_debug",
		"tbb",
		"tbb_debug",
		"SDL2_ttf",
		"assimp",
		"fmod64_vc",
		"fmodL64_vc",
		"fmodstudio64_vc",
		"fmodstudioL64_vc"
		--"assimp-vc143-mtd",
		--"assimp-vc143-mt",
		

	}

	-- Linux
	filter
	{
		"system:linux",
		"configurations:*"
	}

		defines
		{
			"GENGINE_PLATFORM_LINUX"
		}

		links
		{
			"SDL2",
			"glad"
		}

	-- MACOS
	filter
	{
		"system:macosx",
		"configurations:*"
	}

		xcodebuildsettings
		{
			["MACOSX_DEPLOYMENT_TARGET"] = "10.15",
			["UseModernBuildSystem"] = "NO"

		}

		defines
		{
			"GENGINE_PLATFORM_MAC"
		}

		links
		{
			"SDL2.framework",
			"glad"
		}

	filter "configurations:Debug"
		defines
		{
			"GENGINE_CONFIG_DEBUG"
		}
		runtime "Debug"
		symbols "on"

	filter "configurations:Release"
		defines
		{
			"GENGINE_CONFIG_RELEASE"
		}
		runtime "Release"
		symbols "off"
		optimize "on"


filter {}

project "PhysicsBenchmark"
	location "PhysicsBenchmark"
	kind "ConsoleApp"
	language "C++"
	cppdialect "C++23"
	staticruntime "on"
	links "GEngine"

	projectOutputDirectories()

	files
	{
		"%{prj.name}/src/**.cpp",
		"%{prj.name}/README.md"
	}

	sysincludedirs
	{
		"GEngine/include",
		"GEngine/include/external",
		"GEngine/include/GEngine",
		"%{externals.spdlog}/include",
		"%{externals.entt}/include"
	}

	if _OPTIONS["physics-profiling"] then
		defines { "GE_ENABLE_PHYSICS_PROFILING" }
	end

	filter "system:windows"
		systemversion "10.0"
		defines
		{
			"GENGINE_PLATFORM_WINDOWS",
			"SDL_MAIN_HANDLED",
			"_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING"
		}

	filter "configurations:Debug"
		defines { "GENGINE_CONFIG_DEBUG" }
		runtime "Debug"
		symbols "on"

	filter "configurations:Release"
		defines { "GENGINE_CONFIG_RELEASE" }
		runtime "Release"
		symbols "off"
		optimize "on"

filter {}

project "PhysicsTests"
	location "PhysicsTests"
	kind "ConsoleApp"
	language "C++"
	cppdialect "C++23"
	staticruntime "on"
	links { "GEngine", "glad" }

	projectOutputDirectories()

	files
	{
		"%{prj.name}/src/**.cpp",
		"%{prj.name}/README.md",
		"GEngine/include/GEngine/Physics/ShapeConvex.cpp"
	}

	sysincludedirs
	{
		"GEngine/include",
		"GEngine/include/external",
		"GEngine/include/GEngine",
		"%{externals.sdl2}/include",
		"%{externals.glad}/include",
		"%{externals.spdlog}/include",
		"%{externals.entt}/include"
	}

	filter "system:windows"
		systemversion "10.0"
		defines
		{
			"GENGINE_PLATFORM_WINDOWS",
			"SDL_MAIN_HANDLED",
			"_SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING"
		}

	filter { "system:windows", "configurations:Debug" }
		-- Scene ownership pulls the same render-resource imports in Debug and Release.
		-- Delay existing native dependencies so CPU-only tests remain headless.
		libdirs { "%{externals.sdl2}/lib", "%{externals.assimp}/lib" }
		links { "SDL2", "SDL2_ttf", "assimp", "delayimp" }
		linkoptions { "/DELAYLOAD:SDL2.dll", "/DELAYLOAD:SDL2_ttf.dll", "/DELAYLOAD:assimp-vc140-mt.dll" }

	filter { "system:windows", "configurations:Release" }
		-- Scene ownership pulls GEngine's render-resource object into CPU tests.
		-- Resolve its native imports without loading them during headless use.
		libdirs { "%{externals.sdl2}/lib", "%{externals.assimp}/lib" }
		links { "SDL2", "SDL2_ttf", "assimp", "delayimp" }
		linkoptions { "/DELAYLOAD:SDL2.dll", "/DELAYLOAD:SDL2_ttf.dll", "/DELAYLOAD:assimp-vc140-mt.dll" }

	filter "configurations:Debug"
		defines { "GENGINE_CONFIG_DEBUG" }
		runtime "Debug"
		symbols "on"

	filter "configurations:Release"
		defines { "GENGINE_CONFIG_RELEASE" }
		runtime "Release"
		symbols "off"
		optimize "on"

filter {}

-- Small rendering validation entry point; no engine/application dependency.
project "RenderingValidation"
	location "RenderingValidation"
	kind "ConsoleApp"
	language "C++"
	cppdialect "C++23"
	staticruntime "on"
	projectOutputDirectories()
	files { "RenderingValidation/src/**.cpp", "RenderingValidation/README.md" }
	sysincludedirs { "%{externals.sdl2}/include", "%{externals.glad}/include", "GEngine/include/GEngine" }
	links { "glad" }
	-- Compatible with opt-in MSBuild /p:EnableASAN=true in either configuration.
	flags { "NoRuntimeChecks", "NoIncrementalLink" }
	editandcontinue "Off"
	symbols "on"
	filter "system:windows"
		systemversion "10.0"
		defines { "SDL_MAIN_HANDLED", "NOMINMAX" }
		libdirs { "%{externals.sdl2}/lib" }
		links { "SDL2", "delayimp" }
		-- CPU tests must run without loading SDL or requiring a display/driver.
		linkoptions { "/DELAYLOAD:SDL2.dll" }
	filter "configurations:Debug"
		runtime "Debug"
		optimize "Off"
		defines { "GENGINE_CONFIG_DEBUG" }
	filter "configurations:Release"
		runtime "Release"
		optimize "on"
		defines { "GENGINE_CONFIG_RELEASE" }
filter {}


-- The optional backend is a static dependency in the existing Premake solution.
-- Public GEngine headers contain no Jolt types or conditional class layouts.
if _OPTIONS["with-jolt"] then
    local manifest = io.open("external/jolt/Jolt/Jolt.cmake", "r")
    if not manifest then error("Run python tools/setup_jolt.py before --with-jolt") end
    local content = manifest:read("*a"); manifest:close()
    local core = content:match("set%(JOLT_PHYSICS_SRC_FILES%s*(.-)\n%)")
    if not core then error("Pinned Jolt source manifest is unavailable") end
    local sources = {}
    for relative in core:gmatch("%${JOLT_PHYSICS_ROOT}/([%w_./]+)") do
        table.insert(sources, "external/jolt/Jolt/" .. relative)
    end
    project "Jolt"
        location "external/jolt-build"
        kind "StaticLib"
        language "C++"
        cppdialect "C++23"
        staticruntime "on"
        projectOutputDirectories()
        files(sources)
        prebuildcommands { 'python "' .. path.getabsolute("tools/setup_jolt.py") .. '" --verify-only' }
        includedirs { "external/jolt" }
        defines { "JPH_CROSS_PLATFORM_DETERMINISTIC", "JPH_OBJECT_LAYER_BITS=16" }
        floatingpoint "Strict"
        filter "system:windows"
            systemversion "10.0.26100.0"
            buildoptions { "/bigobj" }
        filter "configurations:Debug"
            runtime "Debug"
            symbols "on"
        filter "configurations:Release"
            runtime "Release"
            optimize "on"
            defines { "JPH_NO_DEBUG" }
        filter {}
    project "GEngine"
        links { "Jolt" }
        includedirs { "external/jolt" }
        defines { "GENGINE_WITH_JOLT", "JPH_CROSS_PLATFORM_DETERMINISTIC", "JPH_OBJECT_LAYER_BITS=16" }
        filter "configurations:Release"
            defines { "JPH_NO_DEBUG" }
        filter {}
    for _, consumer in ipairs({"RigidBodySimulation", "GEngineEditor", "Breakout", "RayTracing", "PhysicsTests", "PhysicsBenchmark"}) do
        project(consumer)
            links { "Jolt" }
    end
    filter {}
end
