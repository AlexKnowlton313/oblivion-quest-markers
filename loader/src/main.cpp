// Part of Oblivion Quest Markers (Game Pass port)
// Copyright (C) 2026 AlexKnowlton313
// GPL-3.0, with the exceptions in EXCEPTIONS; see LICENSE. Comes with no warranty.

// A minimal OBSE64-compatible plugin loader for the Game Pass (WinGDK) build of
// Oblivion Remastered.
//
// OBSE64 only supports the Steam build. This DLL is installed next to the Game Pass
// executable as dsound.dll (the game imports DirectSound, and dsound.dll isn't one of
// Windows' KnownDLLs, so the copy in the game folder is loaded first). It forwards every
// DirectSound call to the real system DLL, and on the game's main thread, before the game
// starts, it loads the plugins in OBSE\Plugins and calls their OBSEPlugin_Load with the
// interfaces CommonLibOB64 asks for.
//
// The plugins find the game's functions through an Address Library file
// (OBSE\Plugins\versionlib-<version>.bin). Before loading them, this writes that file from
// OBSE\Plugins\addresses.txt by finding each function's byte pattern in the running game, so
// the table follows Game Pass updates (see addresses.h).

#include "addresses.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <ShlObj.h>

#include <format>
#include <fstream>

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
	// ---------------------------------------------------------------- logging

	std::FILE* logFile{ nullptr };
	std::mutex logLock;

	void Log(const char* a_format, ...)
	{
		std::lock_guard lock(logLock);
		if (!logFile) {
			return;
		}
		SYSTEMTIME t;
		GetLocalTime(&t);
		std::fprintf(logFile, "[%02u:%02u:%02u.%03u] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
		va_list args;
		va_start(args, a_format);
		std::vfprintf(logFile, a_format, args);
		va_end(args);
		std::fputc('\n', logFile);
		std::fflush(logFile);
	}

	constexpr const char* kSaveFolderName = "Oblivion Remastered";

	void OpenLog()
	{
		PWSTR docs{ nullptr };
		if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &docs))) {
			fs::path dir = fs::path(docs) / L"My Games" / kSaveFolderName / L"OBSE" / L"Logs";
			CoTaskMemFree(docs);
			std::error_code ec;
			fs::create_directories(dir, ec);
			_wfopen_s(&logFile, (dir / L"obse64_gdk_loader.log").c_str(), L"w");
		}
	}

	// ---------------------------------------------------------------- DirectSound forwarding

	HMODULE realDsound{ nullptr };

	FARPROC Real(const char* a_name)
	{
		static std::once_flag once;
		std::call_once(once, [] {
			wchar_t path[MAX_PATH];
			GetSystemDirectoryW(path, MAX_PATH);
			realDsound = LoadLibraryW((fs::path(path) / L"dsound.dll").c_str());
		});
		return realDsound ? GetProcAddress(realDsound, a_name) : nullptr;
	}

	// On x64 every argument is a 64-bit slot, so one shape forwards all of DirectSound's
	// exports (none takes more than 8 arguments or returns anything but an HRESULT).
	using Forward_t = HRESULT(WINAPI*)(void*, void*, void*, void*, void*, void*, void*, void*);

	HRESULT Forward(const char* a_name, void* a, void* b, void* c, void* d, void* e, void* f, void* g, void* h)
	{
		const auto fn = reinterpret_cast<Forward_t>(Real(a_name));
		return fn ? fn(a, b, c, d, e, f, g, h) : E_NOTIMPL;
	}
}

#define DSOUND_EXPORT(name)                                                                    \
	extern "C" HRESULT WINAPI Proxy_##name(void* a, void* b, void* c, void* d, void* e, void* f, \
		void* g, void* h)                                                                      \
	{                                                                                          \
		return Forward(#name, a, b, c, d, e, f, g, h);                                         \
	}

DSOUND_EXPORT(DirectSoundCreate)
DSOUND_EXPORT(DirectSoundEnumerateA)
DSOUND_EXPORT(DirectSoundEnumerateW)
DSOUND_EXPORT(DllCanUnloadNow)
DSOUND_EXPORT(DllGetClassObject)
DSOUND_EXPORT(DirectSoundCaptureCreate)
DSOUND_EXPORT(DirectSoundCaptureEnumerateA)
DSOUND_EXPORT(DirectSoundCaptureEnumerateW)
DSOUND_EXPORT(GetDeviceID)
DSOUND_EXPORT(DirectSoundFullDuplexCreate)
DSOUND_EXPORT(DirectSoundCreate8)
DSOUND_EXPORT(DirectSoundCaptureCreate8)

namespace
{
	// ---------------------------------------------------------------- OBSE64 interfaces
	// Layouts match CommonLibOB64's OBSE/Interfaces.h (OBSE::Impl).

	constexpr std::uint32_t MakeVersion(std::uint32_t a_major, std::uint32_t a_minor, std::uint32_t a_build)
	{
		return (a_major << 28) | (a_minor << 16) | (a_build << 4);
	}

	struct OBSEInterface
	{
		std::uint32_t obse64Version;
		std::uint32_t runtimeVersion;
		std::uint32_t editorVersion;
		std::uint32_t isEditor;
		std::uint32_t interfaceVersion;
		void*(__cdecl* QueryInterface)(std::uint32_t);
		std::uint32_t(__cdecl* GetPluginHandle)();
		std::uint32_t(__cdecl* GetReleaseIndex)();
		const void*(__cdecl* GetPluginInfo)(const char*);
		const char*(__cdecl* GetSaveFolderName)();
	};

	struct OBSEMessagingInterface
	{
		std::uint32_t interfaceVersion;
		bool(__cdecl* RegisterListener)(std::uint32_t, const char*, void*);
		bool(__cdecl* Dispatch)(std::uint32_t, std::uint32_t, void*, std::uint32_t, const char*);
	};

	struct OBSETrampolineInterface
	{
		std::uint32_t interfaceVersion;
		void*(__cdecl* AllocateFromBranchPool)(std::uint32_t, std::size_t);
		void*(__cdecl* AllocateFromLocalPool)(std::uint32_t, std::size_t);
	};

	struct Message
	{
		const char*   sender;
		std::uint32_t type;
		std::uint32_t dataLen;
		void*         data;
	};
	using EventCallback = void(__cdecl*)(Message*);

	enum : std::uint32_t
	{
		kInterface_Messaging = 1,
		kInterface_Trampoline = 2,
	};

	enum : std::uint32_t
	{
		kMessage_PostLoad = 0,
		kMessage_PostPostLoad = 1,
	};

	struct Plugin
	{
		std::string   name;
		HMODULE       module{ nullptr };
		std::uint32_t handle{ 0 };
	};

	struct Listener
	{
		std::uint32_t handle;
		std::string   sender;
		EventCallback callback;
	};

	std::vector<Plugin>   plugins;
	std::vector<Listener> listeners;
	std::uint32_t         currentHandle{ 0 };

	// Hooks need memory within 2 GB of the code they patch, so the pools sit next to the
	// game's executable.
	struct Pool
	{
		std::byte*  base{ nullptr };
		std::size_t size{ 0 };
		std::size_t used{ 0 };
	};
	Pool       branchPool;
	std::mutex poolLock;

	std::byte* AllocateNear(std::uintptr_t a_target, std::size_t a_size)
	{
		SYSTEM_INFO info;
		GetSystemInfo(&info);
		const std::uintptr_t granularity = info.dwAllocationGranularity;
		const std::uintptr_t lowest = a_target > 0x7FFF0000 ? a_target - 0x7FFF0000 : granularity;
		const std::uintptr_t highest = a_target + 0x7FFF0000;
		for (std::uintptr_t at = (a_target & ~(granularity - 1)); at > lowest; at -= granularity) {
			MEMORY_BASIC_INFORMATION mbi;
			if (VirtualQuery(reinterpret_cast<void*>(at), &mbi, sizeof(mbi)) && mbi.State == MEM_FREE) {
				if (const auto mem = VirtualAlloc(reinterpret_cast<void*>(at), a_size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) {
					return static_cast<std::byte*>(mem);
				}
			}
		}
		for (std::uintptr_t at = (a_target & ~(granularity - 1)) + granularity; at < highest; at += granularity) {
			MEMORY_BASIC_INFORMATION mbi;
			if (VirtualQuery(reinterpret_cast<void*>(at), &mbi, sizeof(mbi)) && mbi.State == MEM_FREE) {
				if (const auto mem = VirtualAlloc(reinterpret_cast<void*>(at), a_size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) {
					return static_cast<std::byte*>(mem);
				}
			}
		}
		return nullptr;
	}

	void* __cdecl AllocateFromBranchPool(std::uint32_t a_handle, std::size_t a_size)
	{
		std::lock_guard lock(poolLock);
		if (!branchPool.base) {
			branchPool.size = 1 << 20;
			branchPool.base = AllocateNear(reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)), branchPool.size);
			if (!branchPool.base) {
				Log("could not reserve branch pool memory near the game");
				return nullptr;
			}
		}
		const auto size = (a_size + 15) & ~std::size_t{ 15 };
		if (branchPool.used + size > branchPool.size) {
			Log("branch pool exhausted (handle %u asked for %zu bytes)", a_handle, a_size);
			return nullptr;
		}
		const auto mem = branchPool.base + branchPool.used;
		branchPool.used += size;
		Log("handle %u: %zu bytes of trampoline at %p", a_handle, a_size, mem);
		return mem;
	}

	bool __cdecl RegisterListener(std::uint32_t a_handle, const char* a_sender, void* a_callback)
	{
		listeners.push_back({ a_handle, a_sender ? a_sender : "", reinterpret_cast<EventCallback>(a_callback) });
		return true;
	}

	bool __cdecl Dispatch(std::uint32_t a_handle, std::uint32_t a_type, void* a_data, std::uint32_t a_len, const char* a_receiver)
	{
		const char* sender = a_handle < plugins.size() ? plugins[a_handle].name.c_str() : "OBSE";
		Message     msg{ sender, a_type, a_len, a_data };
		for (const auto& l : listeners) {
			if (l.sender == sender && (!a_receiver || plugins[l.handle].name == a_receiver)) {
				l.callback(&msg);
			}
		}
		return true;
	}

	void DispatchFromOBSE(std::uint32_t a_type)
	{
		Message msg{ "OBSE", a_type, 0, nullptr };
		for (const auto& l : listeners) {
			if (l.sender == "OBSE") {
				l.callback(&msg);
			}
		}
	}

	OBSEMessagingInterface  messaging{ 1, RegisterListener, Dispatch };
	OBSETrampolineInterface trampoline{ 1, AllocateFromBranchPool, AllocateFromBranchPool };

	void* __cdecl QueryInterface(std::uint32_t a_id)
	{
		switch (a_id) {
		case kInterface_Messaging:
			return &messaging;
		case kInterface_Trampoline:
			return &trampoline;
		default:
			Log("plugin asked for interface %u, which this loader doesn't offer", a_id);
			return nullptr;
		}
	}

	std::uint32_t __cdecl GetPluginHandle() { return currentHandle; }
	std::uint32_t __cdecl GetReleaseIndex() { return 0; }
	const char* __cdecl   GetSaveFolderName() { return kSaveFolderName; }
	const void* __cdecl   GetPluginInfo(const char*) { return nullptr; }

	OBSEInterface obse{
		MakeVersion(0, 3, 0),  // reported OBSE64 version
		0,                     // runtime version: the Game Pass build has its own numbering
		0, 0, 1,
		QueryInterface, GetPluginHandle, GetReleaseIndex, GetPluginInfo, GetSaveFolderName
	};

	// ---------------------------------------------------------------- Address Library

	// The version CommonLibOB64 names its file after: the executable's ProductVersion string.
	bool ProductVersion(const wchar_t* a_exe, std::uint16_t (&a_out)[4])
	{
		DWORD      dummy = 0;
		const auto size = GetFileVersionInfoSizeW(a_exe, &dummy);
		if (!size) {
			return false;
		}
		std::vector<char> buf(size);
		void*             value = nullptr;
		UINT              length = 0;
		if (!GetFileVersionInfoW(a_exe, 0, size, buf.data()) ||
			!VerQueryValueW(buf.data(), L"\\StringFileInfo\\040904B0\\ProductVersion", &value, &length)) {
			return false;
		}
		const std::wstring text(static_cast<const wchar_t*>(value), length);
		std::size_t        at = 0;
		for (auto& part : a_out) {
			part = static_cast<std::uint16_t>(std::wcstoul(text.c_str() + at, nullptr, 10));
			at = text.find(L'.', at);
			at = at == std::wstring::npos ? text.size() : at + 1;
		}
		return true;
	}

	// Rebuilds OBSE\Plugins\versionlib-<version>.bin from addresses.txt when the game or the
	// patterns changed since the last time. False when there's no table for this exact game and
	// these patterns: plugins mustn't load then, because CommonLibOB64 closes the game if there's
	// no table, and an old one could send their hooks to the wrong places.
	bool BuildAddressLibrary(const fs::path& a_dir, const wchar_t* a_exe)
	{
		const auto patterns = a_dir / L"addresses.txt";
		std::error_code ec;
		if (!fs::exists(patterns, ec)) {
			Log("no addresses.txt in the plugins folder");
			return false;
		}
		std::uint16_t version[4]{};
		if (!ProductVersion(a_exe, version)) {
			Log("can't read the game's ProductVersion (error %lu)", GetLastError());
			return false;
		}
		const auto name = std::format(L"versionlib-{}-{}-{}-{}.bin", version[0], version[1], version[2], version[3]);
		const auto table = a_dir / name;

		const auto game = reinterpret_cast<const std::uint8_t*>(GetModuleHandleW(nullptr));
		const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(game + reinterpret_cast<const IMAGE_DOS_HEADER*>(game)->e_lfanew);
		const auto image = Addresses::Describe(game, nt->OptionalHeader.SizeOfImage);

		// Same game and same patterns as last time: keep the table.
		const auto stamp = std::format("{:08X} {}", image.timeDateStamp, fs::last_write_time(patterns, ec).time_since_epoch().count());
		const auto stampFile = fs::path(table).concat(L".source");
		{
			std::ifstream in(stampFile);
			std::string   last;
			if (fs::exists(table, ec) && std::getline(in, last) && last == stamp) {
				Log("%ls is up to date", name.c_str());
				return true;
			}
		}

		const auto log = [](const std::string& a_text) { Log("addresses.txt: %s", a_text.c_str()); };
		std::vector<Addresses::Entry> entries;
		Addresses::Parse(patterns, entries, log);
		const auto start = GetTickCount64();
		const auto offsets = Addresses::Resolve(image, entries, log);
		std::size_t resolved = 0;
		for (const auto o : offsets) {
			resolved += o ? 1 : 0;
		}
		if (!resolved) {
			Log("none of the %zu IDs in addresses.txt were found in this version of the game", entries.size());
			return false;
		}
		// Write a new file and swap it in, so a failure never leaves half a table behind.
		const auto fresh = fs::path(table).concat(L".new");
		if (!Addresses::WriteVersionLib(fresh, version, entries, offsets)) {
			Log("couldn't write %ls", fresh.c_str());
			fs::remove(fresh, ec);
			return false;
		}
		fs::rename(fresh, table, ec);
		if (ec) {
			Log("couldn't replace %ls (error %d)", table.c_str(), ec.value());
			fs::remove(fresh, ec);
			return false;
		}
		std::ofstream(stampFile) << stamp << '\n';
		Log("wrote %ls: %zu of %zu IDs found in %llu ms", name.c_str(), resolved, entries.size(), GetTickCount64() - start);
		return true;
	}

	// ---------------------------------------------------------------- loading

	using Load_t = bool (*)(const OBSEInterface*);

	void LoadPluginsUnguarded()
	{
		wchar_t exe[MAX_PATH];
		GetModuleFileNameW(nullptr, exe, MAX_PATH);
		const auto dir = fs::path(exe).parent_path() / L"OBSE" / L"Plugins";
		Log("OBSE64 mini loader " LOADER_VERSION " for the Game Pass build; game %ls", exe);
		Log("plugins folder %ls", dir.c_str());

		std::error_code ec;
		if (!fs::is_directory(dir, ec)) {
			Log("no plugins folder; nothing to load");
			return;
		}

		if (!BuildAddressLibrary(dir, exe)) {
			Log("no usable address table, so no plugins were loaded; the game runs without them");
			return;
		}

		plugins.push_back({ "OBSE", nullptr, 0 });  // handle 0 is the loader itself
		for (const auto& entry : fs::directory_iterator(dir, ec)) {
			if (entry.path().extension() != L".dll") {
				continue;
			}
			const auto module = LoadLibraryW(entry.path().c_str());
			if (!module) {
				Log("%ls: couldn't load (error %lu)", entry.path().filename().c_str(), GetLastError());
				continue;
			}
			const auto load = reinterpret_cast<Load_t>(GetProcAddress(module, "OBSEPlugin_Load"));
			if (!load) {
				Log("%ls: not an OBSE64 plugin", entry.path().filename().c_str());
				FreeLibrary(module);
				continue;
			}
			currentHandle = static_cast<std::uint32_t>(plugins.size());
			plugins.push_back({ entry.path().stem().string(), module, currentHandle });
			Log("%ls: loading as handle %u", entry.path().filename().c_str(), currentHandle);
			const bool ok = load(&obse);
			Log("%ls: %s", entry.path().filename().c_str(), ok ? "loaded" : "declined to load");
		}
		currentHandle = 0;

		DispatchFromOBSE(kMessage_PostLoad);
		DispatchFromOBSE(kMessage_PostPostLoad);
		Log("done; %zu plugin(s)", plugins.size() - 1);
	}

	// An exception must not get out into the game's start-up code, which would close the game.
	void LoadPlugins()
	{
		try {
			OpenLog();
			LoadPluginsUnguarded();
		} catch (const std::exception& e) {
			Log("stopped loading: %s", e.what());
		} catch (...) {
			Log("stopped loading: unknown error");
		}
	}

	// ---------------------------------------------------------------- start-up hook
	// Plugins can't be loaded from DllMain (the loader lock is held). The game calls
	// GetCommandLineW from its own start-up code on the main thread once every DLL is
	// initialised, so the first such call loads the plugins.

	using GetCommandLineW_t = LPWSTR(WINAPI*)();
	GetCommandLineW_t   originalGetCommandLineW{ nullptr };
	std::atomic_flag    started = ATOMIC_FLAG_INIT;

	LPWSTR WINAPI HookedGetCommandLineW()
	{
		if (!started.test_and_set()) {
			LoadPlugins();
		}
		return originalGetCommandLineW();
	}

	bool PatchImport(HMODULE a_module, const char* a_dll, const char* a_function, void* a_hook, void** a_original)
	{
		const auto base = reinterpret_cast<std::byte*>(a_module);
		const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		const auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
		for (auto desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); desc->Name; ++desc) {
			if (_stricmp(reinterpret_cast<const char*>(base + desc->Name), a_dll) != 0) {
				continue;
			}
			auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + desc->OriginalFirstThunk);
			auto slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + desc->FirstThunk);
			for (; names->u1.AddressOfData; ++names, ++slots) {
				if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
					continue;
				}
				const auto byName = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
				if (std::strcmp(byName->Name, a_function) == 0) {
					DWORD old;
					VirtualProtect(&slots->u1.Function, sizeof(void*), PAGE_READWRITE, &old);
					*a_original = reinterpret_cast<void*>(slots->u1.Function);
					slots->u1.Function = reinterpret_cast<ULONG_PTR>(a_hook);
					VirtualProtect(&slots->u1.Function, sizeof(void*), old, &old);
					return true;
				}
			}
		}
		return false;
	}

	DWORD WINAPI FallbackThread(void*)
	{
		if (!started.test_and_set()) {
			LoadPlugins();
		}
		return 0;
	}
}

BOOL WINAPI DllMain(HINSTANCE a_instance, DWORD a_reason, void*)
{
	if (a_reason == DLL_PROCESS_ATTACH) {
		DisableThreadLibraryCalls(a_instance);
		const auto game = GetModuleHandleW(nullptr);
		if (!PatchImport(game, "KERNEL32.dll", "GetCommandLineW", reinterpret_cast<void*>(HookedGetCommandLineW), reinterpret_cast<void**>(&originalGetCommandLineW))) {
			// Not imported by name: load from a thread instead, once DllMain returns.
			CloseHandle(CreateThread(nullptr, 0, FallbackThread, nullptr, 0, nullptr));
		}
	}
	return TRUE;
}
