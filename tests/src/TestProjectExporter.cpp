#include <catch2/catch_test_macros.hpp>

#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/ProjectExporter.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "TestPaths.h"

namespace
{

	// Writes a file, creating parent directories as needed.
	void WriteFile(const std::filesystem::path& path, const std::string& contents)
	{
		std::filesystem::create_directories(path.parent_path());
		std::ofstream file(path);
		file << contents;
	}

	// Builds the shape the real repository has: a project one level below a
	// shared root, and an asset directory that is a sibling of that project's
	// parent. The manifest then refers to assets as "../../assets/...", which
	// is the geometry the exporter has to preserve.
	//
	// Returns the root of the scratch tree so the caller can tear it down.
	std::filesystem::path BuildFixtureTree(const std::filesystem::path& root)
	{
		std::filesystem::remove_all(root);

		const std::filesystem::path projectDirectory = root / "projects" / "test";
		WriteFile(projectDirectory / "project.json", "{\n"
		                                             "  \"name\": \"Test\",\n"
		                                             "  \"assetPaths\": [\"../../assets\"]\n"
		                                             "}\n");
		WriteFile(projectDirectory / "scenes" / "scene.fscene.json", "{\"version\":1}\n");
		WriteFile(projectDirectory / "scripts" / "boot.lua", "-- boot\n");

		WriteFile(root / "assets" / "models" / "cube.gltf", "{}\n");
		WriteFile(root / "assets" / "shaders" / "pbr.frag", "// pbr\n");

		return root;
	}

	Foundry::ExportSpecification MakeSpecification(const std::filesystem::path& root, const std::filesystem::path& output)
	{
		Foundry::ExportSpecification specification;
		specification.m_ProjectFile = root / "projects" / "test" / "project.json";
		specification.m_OutputDirectory = output;
		specification.m_ContentDirectories = {root / "assets"};
		return specification;
	}

}

TEST_CASE("ProjectExporter: preserves the geometry between project and assets", "[exporter]")
{
	const std::filesystem::path root = FoundryTest::ScratchDirectory() / "foundry_exporter_geometry";
	BuildFixtureTree(root);

	const std::filesystem::path output = root / "dist";
	Foundry::ExportSpecification specification = MakeSpecification(root, output);
	specification.m_RuntimeExecutable = std::filesystem::path{};

	const Foundry::ExportResult result = Foundry::ProjectExporter::Export(specification);
	REQUIRE(result.m_Success);

	// The project and the assets share the fixture root, so both are copied
	// relative to it — that is what keeps "../../assets" meaningful.
	const std::filesystem::path exportedProject = output / "projects" / "test" / "project.json";
	REQUIRE(std::filesystem::is_regular_file(exportedProject));
	REQUIRE(std::filesystem::is_regular_file(output / "projects" / "test" / "scenes" / "scene.fscene.json"));
	REQUIRE(std::filesystem::is_regular_file(output / "assets" / "models" / "cube.gltf"));
	REQUIRE(std::filesystem::is_regular_file(output / "assets" / "shaders" / "pbr.frag"));

	// The load-bearing assertion: the relative path written in the manifest
	// still resolves from inside the export, with no rewriting anywhere.
	const std::filesystem::path fromExportedProject =
	    exportedProject.parent_path() / ".." / ".." / "assets" / "models" / "cube.gltf";
	REQUIRE(std::filesystem::weakly_canonical(fromExportedProject) ==
	        std::filesystem::weakly_canonical(output / "assets" / "models" / "cube.gltf"));

	// Every fixture file was carried: 3 project files + 2 asset files.
	REQUIRE(result.m_FileCount == 5);
	REQUIRE(result.m_ProjectFile == exportedProject);

	std::filesystem::remove_all(root);
}

TEST_CASE("ProjectExporter: copies the runtime executable and its DLL neighbours", "[exporter]")
{
	const std::filesystem::path root = FoundryTest::ScratchDirectory() / "foundry_exporter_runtime";
	BuildFixtureTree(root);

	// Stand in for bin/: an executable plus the loader DLL beside it, plus a
	// non-DLL that must NOT be carried.
	const std::filesystem::path binDirectory = root / "bin";
	WriteFile(binDirectory / "FoundryRuntime.exe", "MZ\x00\x00");
	WriteFile(binDirectory / "vulkan-1.dll", "dll");
	WriteFile(binDirectory / "notes.txt", "not shipped");

	Foundry::ExportSpecification specification = MakeSpecification(root, root / "dist");
	specification.m_RuntimeExecutable = binDirectory / "FoundryRuntime.exe";

	const Foundry::ExportResult result = Foundry::ProjectExporter::Export(specification);
	REQUIRE(result.m_Success);

	const std::filesystem::path output = root / "dist";
	REQUIRE(std::filesystem::is_regular_file(output / "FoundryRuntime.exe"));
	REQUIRE(std::filesystem::is_regular_file(output / "vulkan-1.dll"));
	REQUIRE_FALSE(std::filesystem::exists(output / "notes.txt"));

	// 5 content files + the executable + one DLL.
	REQUIRE(result.m_FileCount == 7);

	std::filesystem::remove_all(root);
}

TEST_CASE("ProjectExporter: re-exporting over an existing tree succeeds", "[exporter]")
{
	const std::filesystem::path root = FoundryTest::ScratchDirectory() / "foundry_exporter_idempotent";
	BuildFixtureTree(root);

	const std::filesystem::path output = root / "dist";

	Foundry::ExportSpecification first = MakeSpecification(root, output);
	first.m_RuntimeExecutable = std::filesystem::path{};
	REQUIRE(Foundry::ProjectExporter::Export(first).m_Success);

	// Mutate the source, then export again over the same directory.
	WriteFile(root / "assets" / "models" / "sphere.gltf", "{}\n");
	WriteFile(root / "projects" / "test" / "scripts" / "extra.lua", "-- extra\n");

	Foundry::ExportSpecification second = MakeSpecification(root, output);
	second.m_RuntimeExecutable = std::filesystem::path{};
	const Foundry::ExportResult result = Foundry::ProjectExporter::Export(second);
	REQUIRE(result.m_Success);

	REQUIRE(std::filesystem::is_regular_file(output / "assets" / "models" / "sphere.gltf"));
	REQUIRE(std::filesystem::is_regular_file(output / "projects" / "test" / "scripts" / "extra.lua"));

	std::filesystem::remove_all(root);
}

TEST_CASE("ProjectExporter: reports the failures a caller can actually make", "[exporter]")
{
	const std::filesystem::path root = FoundryTest::ScratchDirectory() / "foundry_exporter_errors";
	BuildFixtureTree(root);

	SECTION("no project file")
	{
		Foundry::ExportSpecification specification = MakeSpecification(root, root / "dist");
		specification.m_ProjectFile = std::filesystem::path{};
		specification.m_RuntimeExecutable = std::filesystem::path{};

		const Foundry::ExportResult result = Foundry::ProjectExporter::Export(specification);
		REQUIRE_FALSE(result.m_Success);
		REQUIRE_FALSE(result.m_Error.empty());
		REQUIRE(result.m_ProjectFile.empty());
	}

	SECTION("a runtime executable that is not there")
	{
		Foundry::ExportSpecification specification = MakeSpecification(root, root / "dist");
		specification.m_RuntimeExecutable = root / "bin" / "FoundryRuntime.exe";

		const Foundry::ExportResult result = Foundry::ProjectExporter::Export(specification);
		REQUIRE_FALSE(result.m_Success);
		REQUIRE_FALSE(result.m_Error.empty());
	}

	SECTION("no output directory")
	{
		Foundry::ExportSpecification specification = MakeSpecification(root, {});
		specification.m_RuntimeExecutable = std::filesystem::path{};

		const Foundry::ExportResult result = Foundry::ProjectExporter::Export(specification);
		REQUIRE_FALSE(result.m_Success);
		REQUIRE_FALSE(result.m_Error.empty());
	}

	// A content directory that does not exist is still copied relative to the
	// common root; the exporter reports it rather than silently skipping it.
	SECTION("a content directory that is missing")
	{
		Foundry::ExportSpecification specification = MakeSpecification(root, root / "dist");
		specification.m_ContentDirectories = {root / "nowhere"};
		specification.m_RuntimeExecutable = std::filesystem::path{};

		const Foundry::ExportResult result = Foundry::ProjectExporter::Export(specification);
		REQUIRE_FALSE(result.m_Success);
		REQUIRE_FALSE(result.m_Error.empty());
	}

	std::filesystem::remove_all(root);
}

TEST_CASE("FileSystem::GetExecutablePath resolves the running binary", "[filesystem]")
{
	const std::filesystem::path path = Foundry::FileSystem::GetExecutablePath();
	REQUIRE_FALSE(path.empty());
	REQUIRE(std::filesystem::is_regular_file(path));

	const std::filesystem::path directory = Foundry::FileSystem::GetExecutableDirectory();
	REQUIRE_FALSE(directory.empty());
	REQUIRE(std::filesystem::is_directory(directory));

	// The directory must be the parent of the path, not an independent guess.
	REQUIRE(std::filesystem::weakly_canonical(directory / path.filename()) == std::filesystem::weakly_canonical(path));
}