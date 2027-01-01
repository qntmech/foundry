#include "fpch.h"

#include "Foundry/Core/ProjectExporter.h"

#include "Foundry/Core/FileSystem.h"
#include "Foundry/Core/Log.h"

#include <algorithm>

namespace
{
	// Whether `root` is a leading run of `path`'s components.
	bool IsComponentPrefix(const std::filesystem::path& path, const std::filesystem::path& root)
	{
		auto component = path.begin();
		for (const auto& part : root)
		{
			if (component == path.end() || *component != part)
				return false;

			++component;
		}

		return true;
	}

	// The longest run of components shared by every path — the directory all
	// of them sit under, and the only anchor that keeps their relative
	// geometry intact. Every input is canonicalised by the caller, so the
	// comparison is component-wise rather than textual.
	//
	// This walks UP from the first path rather than building a root DOWN from
	// its components. On Windows the root-name ("C:") and the root directory
	// are separate path elements, so re-appending components yields "C:Users"
	// — a root-RELATIVE path that matches no absolute path and silently sends
	// every copy to the wrong destination. parent_path() keeps the root-name
	// and root-directory intact at each step and stops at the top.
	std::filesystem::path FindCommonRoot(const std::vector<std::filesystem::path>& paths)
	{
		if (paths.empty())
			return {};

		std::filesystem::path root = paths.front();

		for (const std::filesystem::path& path : paths)
		{
			while (!root.empty() && !IsComponentPrefix(path, root))
			{
				const std::filesystem::path parent = root.parent_path();
				if (parent == root)
					break;

				root = parent;
			}
		}

		return root;
	}

	// Copies `source` into `destination`, skipping `skip` so a project laid
	// out inside its own export cannot recurse into itself. Returns false and
	// fills `error` on the first failure; counting happens here rather than
	// by rescanning the destination, which would recount earlier trees.
	bool CopyTree(const std::filesystem::path& source,
	              const std::filesystem::path& destination,
	              const std::filesystem::path& skip,
	              std::size_t& fileCount,
	              std::string& error)
	{
		std::error_code code;
		if (!std::filesystem::is_directory(source, code))
		{
			error = "directory '" + source.string() + "' does not exist";
			return false;
		}

		std::filesystem::create_directories(destination, code);
		if (code)
		{
			error = code.message();
			return false;
		}

		// Pre-order, so a directory is always created before the files the
		// iterator goes on to yield inside it.
		//
		// An explicit iterator rather than a range-for: the output directory
		// has to be pruned with disable_recursion_pending(), which is only
		// meaningful on the iterator the loop is actually walking.
		for (std::filesystem::recursive_directory_iterator iterator(source), end; iterator != end; ++iterator)
		{
			const std::filesystem::directory_entry entry = *iterator;

			// Mirror the entry's position UNDER the source, not merely its
			// filename: taking filename() alone flattens every subdirectory
			// into the destination root, so scenes/x.json would overwrite a
			// sibling of the same name and the tree's shape would be lost.
			const std::filesystem::path relative = std::filesystem::relative(entry.path(), source, code);
			if (code)
			{
				error = code.message();
				return false;
			}

			const std::filesystem::path target = destination / relative;

			if (entry.is_directory())
			{
				// The export's own output directory sits inside the tree being
				// copied whenever a project is exported into itself;
				// descending into it would copy the export into the export.
				if (entry.path() == skip)
				{
					// `continue` alone still descends — the pending-recursion
					// flag is the only thing that stops the walk.
					iterator.disable_recursion_pending();
					continue;
				}

				std::filesystem::create_directories(target, code);
				if (code)
				{
					error = code.message();
					return false;
				}

				continue;
			}

			// Exporting onto itself would copy a file onto itself, which
			// copy_file reports as an error even with overwrite_existing set.
			if (entry.path() == target)
				continue;

			std::filesystem::copy_file(entry.path(), target, std::filesystem::copy_options::overwrite_existing, code);
			if (code)
			{
				error = code.message();
				return false;
			}

			++fileCount;
		}

		return true;
	}
}

namespace Foundry
{
	ExportResult ProjectExporter::Export(const ExportSpecification& specification)
	{
		ExportResult result;

		if (specification.m_ProjectFile.empty())
		{
			result.m_Error = "no project file was supplied";
			return result;
		}

		const std::filesystem::path projectFile = std::filesystem::weakly_canonical(specification.m_ProjectFile);
		const std::filesystem::path projectDirectory = projectFile.parent_path();

		if (projectDirectory.empty() || !std::filesystem::is_directory(projectDirectory))
		{
			result.m_Error = "project file '" + projectFile.string() + "' has no directory";
			return result;
		}

		if (specification.m_OutputDirectory.empty())
		{
			result.m_Error = "no output directory was supplied";
			return result;
		}

		const std::filesystem::path output = std::filesystem::weakly_canonical(specification.m_OutputDirectory);

		// Every directory the export has to carry: the project itself plus
		// each content directory, de-duplicated so a content directory that
		// happens to be the project directory is copied once.
		std::vector<std::filesystem::path> sources;
		sources.push_back(projectDirectory);

		for (const std::filesystem::path& directory : specification.m_ContentDirectories)
		{
			if (directory.empty())
				continue;

			const std::filesystem::path canonical = std::filesystem::weakly_canonical(directory);
			if (std::find(sources.begin(), sources.end(), canonical) == sources.end())
				sources.push_back(canonical);
		}

		const std::filesystem::path commonRoot = FindCommonRoot(sources);
		if (commonRoot.empty())
		{
			result.m_Error = "the project and its content directories share no root";
			return result;
		}

		std::error_code code;
		std::filesystem::create_directories(output, code);
		if (code)
		{
			result.m_Error = code.message();
			return result;
		}

		for (const std::filesystem::path& source : sources)
		{
			std::filesystem::path relative = std::filesystem::relative(source, commonRoot, code);
			if (code)
			{
				result.m_Error = code.message();
				return result;
			}

			// A source that IS the common root contributes its contents
			// directly to the output rather than to a subdirectory of it.
			// relative() yields "." for that case, not an empty path, so both
			// spellings have to be checked — otherwise the guard below never
			// fires and the tree copies onto itself.
			const std::filesystem::path destination = (relative.empty() || relative == ".") ? output : output / relative;

			if (!CopyTree(source, destination, output, result.m_FileCount, result.m_Error))
				return result;
		}

		if (!specification.m_RuntimeExecutable.empty())
		{
			const std::filesystem::path executable = std::filesystem::weakly_canonical(specification.m_RuntimeExecutable);

			if (!std::filesystem::is_regular_file(executable))
			{
				result.m_Error = "runtime executable '" + executable.string() + "' was not found";
				return result;
			}

			const std::filesystem::path target = output / executable.filename();
			std::filesystem::copy_file(executable, target, std::filesystem::copy_options::overwrite_existing, code);
			if (code)
			{
				result.m_Error = code.message();
				return result;
			}

			++result.m_FileCount;

			// The executable's neighbours travel with it. The Vulkan loader
			// is the DLL that matters here, but naming it would bake one
			// platform's deployment into shared code, so every DLL beside the
			// executable is carried instead — on Linux and macOS that loop
			// simply finds nothing.
			for (const auto& entry : std::filesystem::directory_iterator(executable.parent_path()))
			{
				if (!entry.is_regular_file() || entry.path().extension() != ".dll")
					continue;

				std::filesystem::copy_file(entry.path(), output / entry.path().filename(),
				                           std::filesystem::copy_options::overwrite_existing, code);
				if (code)
				{
					result.m_Error = code.message();
					return result;
				}

				++result.m_FileCount;
			}
		}

		result.m_ProjectFile = output / std::filesystem::relative(projectDirectory, commonRoot) / projectFile.filename();
		result.m_Success = true;

		FZ_LOG_INFO("Exported '{0}' to '{1}' ({2} files).", projectFile.string(), output.string(), result.m_FileCount);

		return result;
	}
}