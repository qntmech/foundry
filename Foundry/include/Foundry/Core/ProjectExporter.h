#pragma once

#include "Foundry/Core/Base.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace Foundry
{
	// One export request. Every path is supplied by the caller and is
	// expected to resolve; the exporter deliberately never reads or writes
	// FileSystem's project path, so exporting one project does not disturb
	// the project currently being edited.
	struct ExportSpecification
	{
		// The project manifest whose directory anchors the export layout.
		std::filesystem::path m_ProjectFile;

		// Directory the distributable is written into. Created when missing.
		std::filesystem::path m_OutputDirectory;

		// Directories the game reads at runtime — the manifest's assetPaths,
		// resolved. Each is copied preserving its position relative to the
		// project, which is what keeps project-relative paths working.
		std::vector<std::filesystem::path> m_ContentDirectories;

		// Optional game executable placed in the output root together with the
		// DLLs it needs beside it. Leaving it empty exports content only.
		std::filesystem::path m_RuntimeExecutable;
	};

	struct ExportResult
	{
		bool m_Success = false;

		// Where the manifest landed inside the output directory; empty on
		// failure. This is what FoundryRuntime --project is pointed at.
		std::filesystem::path m_ProjectFile;

		// Total files written, including the executable and any DLLs.
		std::size_t m_FileCount = 0;

		std::string m_Error;
	};

	// Bakes a project into a distributable folder: the runtime executable plus
	// every directory the game reads, laid out exactly as the project expects.
	//
	// The layout rule is the whole design. Each source directory is copied to
	// <output>/<its path relative to the common root of the project and its
	// content directories>. That is why not one path has to be rewritten:
	// an assetPath of "../../assets" means the same thing after the move as
	// it did before, because the geometry between the two is preserved.
	//
	// Rewriting instead — flattening the project to the output root and
	// patching every reference — would have to know which JSON keys hold
	// paths, duplicating knowledge the component type table already owns,
	// and would silently break any path written by hand.
	class ProjectExporter
	{
	public:
		static ExportResult Export(const ExportSpecification& specification);
	};
}