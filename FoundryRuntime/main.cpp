#include "RuntimeApplication.h"

#include <Foundry/Core/Base.h>
#include <Foundry/Core/Log.h>

#include <cstdlib>
#include <string>

namespace
{
	void PrintUsage(const char* executable)
	{
		Foundry::Log::Info("Foundry Runtime {} — usage:", FZ_VERSION_STRING);
		Foundry::Log::Info("  {} [options]", executable);
		Foundry::Log::Info("    --project <path>   Project file or directory to run");
		Foundry::Log::Info("    --script  <path>   Lua file to run once the project is loaded");
		Foundry::Log::Info("    --width   <pixels> Window width  (default 1280)");
		Foundry::Log::Info("    --height  <pixels> Window height (default 720)");
		Foundry::Log::Info("    --headless         Hidden window; for automation and CI");
		Foundry::Log::Info("    --frames  <count>  Exit after this many frames (0 = until closed)");
		Foundry::Log::Info("    --help, -h         Print this message");
	}
}

int main(int argc, char** argv)
{
	std::string projectPath;
	std::string scriptPath;
	int width = 1280;
	int height = 720;
	int frameLimit = 0;
	bool headless = false;

	for (int i = 1; i < argc; ++i)
	{
		const std::string argument = argv[i];
		const bool hasValue = (i + 1) < argc;

		if (argument == "--project" && hasValue)
			projectPath = argv[++i];
		else if (argument == "--script" && hasValue)
			scriptPath = argv[++i];
		else if (argument == "--width" && hasValue)
			width = std::atoi(argv[++i]);
		else if (argument == "--height" && hasValue)
			height = std::atoi(argv[++i]);
		else if (argument == "--frames" && hasValue)
			frameLimit = std::atoi(argv[++i]);
		else if (argument == "--headless")
			headless = true;
		else if (argument == "--help" || argument == "-h")
		{
			PrintUsage(argv[0]);
			return 0;
		}
		else
		{
			// An unrecognised argument is worth reporting rather than silently
			// swallowing it: a typo'd --project would otherwise look like a
			// project that failed to load.
			Foundry::Log::Warn("Ignoring unrecognised argument \"{}\"", argument);
		}
	}

	Foundry::Application::Specification specification;
	specification.m_Name = "Foundry Runtime";
	specification.m_Width = width;
	specification.m_Height = height;
	specification.m_VSync = true;
	specification.m_Headless = headless;

	FoundryRuntime::RuntimeApplication runtime(specification);
	runtime.SetFrameLimit(frameLimit);

	if (!projectPath.empty() && !runtime.OpenProject(projectPath))
		Foundry::Log::Warn("Could not open \"{}\"; running with an empty scene", projectPath);

	if (!scriptPath.empty())
		runtime.RunScript(scriptPath);

	runtime.Run();
	return 0;
}