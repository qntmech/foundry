// ---------------------------------------------------------------------------
// Crash attribution for the test binary.
//
// FoundryTests runs headless under ctest, so a fault inside a dependency
// surfaces only as Catch2's "SIGSEGV - Segmentation violation signal" with no
// call stack attached. This TU installs an unhandled-exception filter that
// resolves every frame against the PDB via dbghelp, so a single ctest run names
// the failing function and source line instead of forcing us to bisect the
// dependency by hand.
//
// The walk is seeded from the exception's CONTEXT rather than from
// CaptureStackBackTrace: inside an unhandled-exception filter the latter walks
// the FILTER's own frame, so it only ever reports the SEH trampoline
// (UnhandledExceptionFilter / _C_specific_handler / KiUserExceptionDispatcher)
// and stops short of the frame that actually faulted.
//
// Catch2 installs its own filter from engage_platform(). Because this
// registrar is a static initializer, Catch2's filter chains to ours instead of
// replacing it, so we still get Catch2's summary followed by the stack.
// ---------------------------------------------------------------------------
#if defined(_WIN32)

// clang-format off
// Order matters here: dbghelp.h declares against WINBASEAPI/HANDLE/DECLSPEC_IMPORT
// and does NOT include windows.h itself, so SortIncludes must not reorder these.
#include <windows.h>
#include <dbghelp.h>
// clang-format on

#include <cstdio>
#include <cstdlib>

namespace
{
	void ResolveAndPrint(int inIndex, DWORD64 inAddress)
	{
		SYMBOL_INFO* symbol = static_cast<SYMBOL_INFO*>(std::calloc(1, sizeof(SYMBOL_INFO) + 256));
		symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
		symbol->MaxNameLen = 255;

		DWORD64 displacement = 0;
		if (SymFromAddr(GetCurrentProcess(), inAddress, &displacement, symbol) != FALSE)
		{
			IMAGEHLP_LINE64 line = {};
			line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
			DWORD lineDisplacement = 0;

			if (SymGetLineFromAddr64(GetCurrentProcess(), inAddress, &lineDisplacement, &line) != FALSE)
			{
				std::printf("  [%02d] %s + 0x%llx  (%s:%lu)\n", inIndex, symbol->Name,
				            static_cast<unsigned long long>(displacement), line.FileName,
				            static_cast<unsigned long>(line.LineNumber));
			}
			else
			{
				std::printf("  [%02d] %s + 0x%llx\n", inIndex, symbol->Name, static_cast<unsigned long long>(displacement));
			}
		}
		else
		{
			std::printf("  [%02d] <unresolved 0x%llx>\n", inIndex, static_cast<unsigned long long>(inAddress));
		}

		std::free(symbol);
	}

	void PrintFaultingStack(const CONTEXT* inContext)
	{
		SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
		SymInitialize(GetCurrentProcess(), nullptr, TRUE);

		const HANDLE process = GetCurrentProcess();
		const HANDLE thread = GetCurrentThread();

		DWORD64 seedPc = 0;
		DWORD64 seedSp = 0;
		DWORD64 seedFp = 0;
#ifdef _WIN64
		seedPc = inContext->Rip;
		seedSp = inContext->Rsp;
		seedFp = inContext->Rbp;
		const DWORD machineType = IMAGE_FILE_MACHINE_AMD64;
#else
		seedPc = inContext->Eip;
		seedSp = inContext->Esp;
		seedFp = inContext->Ebp;
		const DWORD machineType = IMAGE_FILE_MACHINE_I386;
#endif

		std::printf("  registers: pc=0x%llx sp=0x%llx fp=0x%llx\n", static_cast<unsigned long long>(seedPc),
		            static_cast<unsigned long long>(seedSp), static_cast<unsigned long long>(seedFp));

		// An execute violation at address 0 leaves the PC at 0, and dbghelp has
		// no function-table entry for a null frame, so the walk cannot be seeded
		// from the fault itself. The call that jumped to 0 pushed its return
		// address, so seed from [SP] and report the caller chain instead.
		if (seedPc == 0 && seedSp != 0)
		{
#ifdef _WIN64
			seedPc = *reinterpret_cast<DWORD64*>(seedSp);
			seedSp += sizeof(DWORD64);
#else
			seedPc = *reinterpret_cast<unsigned int*>(seedSp);
			seedSp += sizeof(unsigned int);
#endif
			std::printf("  null PC - seeding the walk from return address 0x%llx\n", static_cast<unsigned long long>(seedPc));
		}

		STACKFRAME64 frame = {};
		frame.AddrPC.Offset = seedPc;
		frame.AddrStack.Offset = seedSp;
		frame.AddrFrame.Offset = seedFp;
		frame.AddrPC.Mode = AddrModeFlat;
		frame.AddrStack.Mode = AddrModeFlat;
		frame.AddrFrame.Mode = AddrModeFlat;

		for (int i = 0; i < 64; ++i)
		{
			// All four routine slots are null: we walk our own process, so
			// dbghelp's internal defaults apply. ContextRecord is non-const
			// (PVOID) because StackWalk64 advances the frame as it unwinds.
			if (StackWalk64(machineType, process, thread, &frame, const_cast<CONTEXT*>(inContext), nullptr, nullptr, nullptr,
			                nullptr) == FALSE)
			{
				if (i == 0)
				{
					std::printf("  (walk failed: no unwind info for 0x%llx)\n", static_cast<unsigned long long>(seedPc));
				}
				break;
			}

			if (frame.AddrPC.Offset == 0)
			{
				break;
			}

			ResolveAndPrint(i, frame.AddrPC.Offset);
		}

		SymCleanup(GetCurrentProcess());
	}

	LONG WINAPI FoundryUnhandledFilter(EXCEPTION_POINTERS* inExceptionPointers)
	{
		const EXCEPTION_RECORD* record = inExceptionPointers->ExceptionRecord;

		std::printf("\n[CRASH] code 0x%08lx at instruction 0x%llx\n", static_cast<unsigned long>(record->ExceptionCode),
		            reinterpret_cast<unsigned long long>(record->ExceptionAddress));

		// Access violation: ExceptionInformation[0] is 0 = read, 1 = write,
		// 8 = execute; ExceptionInformation[1] is the address that was touched.
		if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2)
		{
			const char* access = "other";
			if (record->ExceptionInformation[0] == 0)
				access = "read";
			else if (record->ExceptionInformation[0] == 1)
				access = "write";
			else if (record->ExceptionInformation[0] == 8)
				access = "execute";

			std::printf("  %s of 0x%llx\n", access, static_cast<unsigned long long>(record->ExceptionInformation[1]));
		}

		PrintFaultingStack(inExceptionPointers->ContextRecord);
		std::fflush(stdout);

		return EXCEPTION_CONTINUE_SEARCH;
	}

	struct CrashFilterRegistrar
	{
		CrashFilterRegistrar() { SetUnhandledExceptionFilter(FoundryUnhandledFilter); }
	};

	CrashFilterRegistrar s_CrashFilterRegistrar;
}

#endif
