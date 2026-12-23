// Part of Oblivion Quest Markers (Game Pass port)
// Copyright (C) 2026 AlexKnowlton313
// GPL-3.0, with the exceptions in EXCEPTIONS; see LICENSE. Comes with no warranty.

// addrcheck <dump.exe> <addresses.txt>
// Resolves addresses.txt against a dump of the game's executable (it needs to be
// one with raw offsets equal to virtual ones) and prints where each ID lands, exactly as the
// loader would in the running game.

#include "addresses.h"

#include <cstdio>
#include <format>
#include <fstream>
#include <iostream>
#include <iterator>

int wmain(int a_argc, wchar_t** a_argv)
{
	if (a_argc == 3 && std::wstring_view{ a_argv[1] } == L"--parse") {
		// Only check the file reads cleanly (for CI, which has no dump of the game).
		std::vector<Addresses::Entry> entries;
		const bool ok = Addresses::Parse(a_argv[2], entries, [](const std::string& a_text) { std::cout << "  ! " << a_text << '\n'; });
		std::printf("%zu ID(s) listed\n", entries.size());
		return ok ? 0 : 1;
	}
	if (a_argc != 3) {
		std::fputs("usage: addrcheck <dump.exe> <addresses.txt>\n       addrcheck --parse <addresses.txt>\n", stderr);
		return 2;
	}
	std::ifstream in(a_argv[1], std::ios::binary);
	const std::vector<std::uint8_t> bytes{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
	if (bytes.size() < 0x1000) {
		std::fputs("can't read the dump\n", stderr);
		return 1;
	}

	bool       problems = false;
	const auto log = [&](const std::string& a_text) {
		problems = true;
		std::cout << "  ! " << a_text << '\n';
	};
	std::vector<Addresses::Entry> entries;
	Addresses::Parse(a_argv[2], entries, log);
	const auto image = Addresses::Describe(bytes.data(), bytes.size());
	std::printf("dump TimeDateStamp %08X, .text 0x%zX bytes\n", image.timeDateStamp, image.code.size());
	const auto offsets = Addresses::Resolve(image, entries, log);
	for (std::size_t i = 0; i < entries.size(); ++i) {
		std::printf("%8llu  %s  (line %d)\n", entries[i].id,
			offsets[i] ? std::format("+0x{:07X}", offsets[i]).c_str() : "--------- ", entries[i].line);
	}
	return problems ? 1 : 0;
}
