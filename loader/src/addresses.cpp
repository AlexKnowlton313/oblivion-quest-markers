// Part of Oblivion Quest Markers (Game Pass port)
// Copyright (C) 2026 AlexKnowlton313
// GPL-3.0, with the exceptions in EXCEPTIONS; see LICENSE. Comes with no warranty.

#include "addresses.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <format>
#include <fstream>
#include <functional>
#include <sstream>
#include <unordered_map>

namespace Addresses
{
	namespace
	{
		std::string Trim(std::string a_text)
		{
			const auto first = a_text.find_first_not_of(" \t\r\n");
			const auto last = a_text.find_last_not_of(" \t\r\n");
			return first == std::string::npos ? std::string{} : a_text.substr(first, last - first + 1);
		}

		bool ParsePattern(std::istream& a_in, std::vector<std::int16_t>& a_out)
		{
			std::string token;
			while (a_in >> token) {
				if (token == "??" || token == "?") {
					a_out.push_back(-1);
				} else if (token.size() == 2 && std::isxdigit(static_cast<unsigned char>(token[0])) && std::isxdigit(static_cast<unsigned char>(token[1]))) {
					a_out.push_back(static_cast<std::int16_t>(std::stoi(token, nullptr, 16)));
				} else {
					return false;
				}
			}
			return !a_out.empty();
		}

		// Above every ID CommonLibOB64 uses; a mistyped one would make the table enormous.
		constexpr std::uint64_t kMaxId = 2'000'000;

		// Whether a 32-bit displacement this far into the match is inside the pattern.
		bool InPattern(const Entry& a_entry, std::int64_t a_at)
		{
			const auto size = static_cast<std::int64_t>(a_entry.pattern.size());
			return a_at >= 0 && a_at <= size - 4;
		}

		// Reads the whole of a_text as a number (base 0 also takes 0x...). False if any of it isn't one.
		bool ParseNumber(const std::string& a_text, int a_base, std::int64_t& a_out)
		{
			try {
				std::size_t used = 0;
				a_out = std::stoll(a_text, &used, a_base);
				return used == a_text.size();
			} catch (const std::exception&) {  // not a number, or too big
				return false;
			}
		}

		// Every position where the pattern matches, stopping after a_max.
		constexpr std::size_t kMaxMatches = 16;         // plain patterns
		constexpr std::size_t kMaxConstrained = 4096;  // patterns narrowed by call@ afterwards

		std::vector<std::size_t> Find(std::span<const std::uint8_t> a_code, const std::vector<std::int16_t>& a_pattern, std::size_t a_max)
		{
			// Search for the longest run of fixed bytes, then check the rest around it.
			std::size_t runStart = 0, runLength = 0;
			for (std::size_t i = 0; i < a_pattern.size();) {
				if (a_pattern[i] < 0) {
					++i;
					continue;
				}
				std::size_t j = i;
				while (j < a_pattern.size() && a_pattern[j] >= 0) {
					++j;
				}
				if (j - i > runLength) {
					runStart = i;
					runLength = j - i;
				}
				i = j;
			}
			std::vector<std::uint8_t> anchor;
			for (std::size_t i = runStart; i < runStart + runLength; ++i) {
				anchor.push_back(static_cast<std::uint8_t>(a_pattern[i]));
			}

			std::vector<std::size_t>                                found;
			const std::boyer_moore_horspool_searcher                 searcher(anchor.begin(), anchor.end());
			for (auto it = a_code.begin(); found.size() < a_max;) {
				it = std::search(it, a_code.end(), searcher);
				if (it == a_code.end()) {
					break;
				}
				const auto at = static_cast<std::size_t>(it - a_code.begin());
				if (at >= runStart && at - runStart + a_pattern.size() <= a_code.size()) {
					const auto start = at - runStart;
					bool       match = true;
					for (std::size_t k = 0; k < a_pattern.size() && match; ++k) {
						match = a_pattern[k] < 0 || a_code[start + k] == a_pattern[k];
					}
					if (match) {
						found.push_back(start);
					}
				}
				++it;
			}
			return found;
		}
	}

	bool Parse(const std::filesystem::path& a_file, std::vector<Entry>& a_out, const LogFn& a_log)
	{
		std::ifstream in(a_file);
		if (!in) {
			a_log(std::format("can't open {}", a_file.string()));
			return false;
		}
		std::string raw;
		int         lineNumber = 0;
		bool        ok = true;
		while (std::getline(in, raw)) {
			++lineNumber;
			if (lineNumber == 1 && raw.starts_with("\xEF\xBB\xBF")) {
				raw.erase(0, 3);  // UTF-8 byte order mark
			}
			const auto line = Trim(raw.substr(0, raw.find('#')));
			if (line.empty()) {
				continue;
			}
			std::istringstream words(line);
			Entry              entry;
			entry.line = lineNumber;
			entry.text = line;
			std::string kind;
			if (!(words >> entry.id >> kind) || entry.id >= kMaxId) {
				a_log(std::format("line {}: expected '<id> <kind> ...'", lineNumber));
				ok = false;
				continue;
			}
			// call@N=ID: the call/jump displacement N bytes into the match must lead to ID, which
			// an earlier line resolves. Lets a pattern pick one of many look-alike functions.
			std::string        token;
			std::ostringstream rest;
			bool               good = true;
			while (words >> token) {
				if (token.starts_with("call@")) {
					const auto eq = token.find('=');
					std::int64_t at = 0, id = 0;
					if (eq == std::string::npos || !ParseNumber(token.substr(5, eq - 5), 0, at) || !ParseNumber(token.substr(eq + 1), 10, id)) {
						good = false;
						break;
					}
					entry.calls.emplace_back(at, static_cast<std::uint64_t>(id));
				} else {
					rest << token << ' ';
				}
			}
			std::istringstream wordsLeft(rest.str());
			if (!good) {
				// reported below
			} else if (kind == "offset") {
				std::string  hex;
				std::int64_t fixed = 0;
				good = wordsLeft >> hex && ParseNumber(hex, 16, fixed) && fixed > 0 && fixed <= UINT32_MAX;
				if (good) {
					entry.fixed = static_cast<std::uint32_t>(fixed);
				}
				entry.kind = "offset";
			} else if (kind == "fn" || kind.starts_with("fn+")) {
				entry.kind = "fn";
				good = (kind == "fn" || ParseNumber(kind.substr(3), 0, entry.adjust)) && ParsePattern(wordsLeft, entry.pattern);
			} else if (kind.starts_with("rel@")) {
				entry.kind = "rel";
				const auto spec = kind.substr(4);
				const auto plus = spec.find('+');
				good = ParseNumber(spec.substr(0, plus), 0, entry.adjust) &&
				       (plus == std::string::npos || ParseNumber(spec.substr(plus + 1), 0, entry.trailing)) &&
				       ParsePattern(wordsLeft, entry.pattern) && InPattern(entry, entry.adjust);
			} else {
				good = false;
			}
			for (const auto& [at, id] : entry.calls) {
				good = good && at >= 0;  // may be past the pattern's end
			}
			if (!good) {
				a_log(std::format("line {}: can't read '{}'", lineNumber, line));
				ok = false;
				continue;
			}
			a_out.push_back(std::move(entry));
		}
		return ok;
	}

	Image Describe(const std::uint8_t* a_base, std::size_t a_size)
	{
		Image image{ a_base, a_size };
		const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(a_base);
		const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(a_base + dos->e_lfanew);
		image.timeDateStamp = nt->FileHeader.TimeDateStamp;
		auto section = IMAGE_FIRST_SECTION(nt);
		for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
			if (std::memcmp(section->Name, ".text", 6) == 0) {
				image.code = { a_base + section->VirtualAddress, section->Misc.VirtualSize };
			}
		}
		return image;
	}

	std::vector<std::uint32_t> Resolve(const Image& a_image, const std::vector<Entry>& a_entries, const LogFn& a_log)
	{
		std::vector<std::uint32_t>                       offsets(a_entries.size(), 0);
		std::unordered_map<std::uint64_t, std::uint32_t> resolved;  // for call@ on later lines
		const auto                                       codeStart = static_cast<std::size_t>(a_image.code.data() - a_image.base);
		for (std::size_t i = 0; i < a_entries.size(); ++i) {
			const auto& e = a_entries[i];
			if (e.kind == "offset") {
				if (e.fixed >= a_image.size) {
					a_log(std::format("ID {} (line {}): offset is outside the executable; left out", e.id, e.line));
					continue;
				}
				offsets[i] = e.fixed;
				resolved[e.id] = e.fixed;
				continue;
			}
			const auto limit = e.calls.empty() ? kMaxMatches : kMaxConstrained;
			auto       found = Find(a_image.code, e.pattern, limit);
			bool       missing = false;
			for (const auto& [at, id] : e.calls) {
				const auto it = resolved.find(id);
				if (it == resolved.end()) {
					a_log(std::format("ID {} (line {}): call@ needs ID {}, which no earlier line resolves; left out", e.id, e.line, id));
					missing = true;
					break;
				}
				std::erase_if(found, [&](std::size_t a_found) {
					const auto from = codeStart + a_found + static_cast<std::size_t>(at);
					if (static_cast<std::size_t>(at) >= a_image.size || from + 4 > a_image.size) {
						return true;
					}
					const auto displacement = *reinterpret_cast<const std::int32_t*>(a_image.base + from);
					return static_cast<std::int64_t>(from) + 4 + displacement != static_cast<std::int64_t>(it->second);
				});
			}
			if (missing) {
				continue;
			}
			if (found.empty()) {
				a_log(std::format("ID {} (line {}): pattern matches nowhere; left out", e.id, e.line));
				continue;
			}
			const auto resolve = [&](std::size_t a_found) {
				const auto match = codeStart + a_found;
				if (e.kind == "fn") {
					return static_cast<std::int64_t>(match) + e.adjust;
				}
				const auto at = match + static_cast<std::size_t>(e.adjust);
				const auto displacement = *reinterpret_cast<const std::int32_t*>(a_image.base + at);
				return static_cast<std::int64_t>(at) + 4 + e.trailing + displacement;
			};
			// Several matches are fine when they all lead to the same place, as when inlined code
			// calls one function from more than one spot.
			const auto result = resolve(found[0]);
			if (std::ranges::any_of(found, [&](std::size_t a_found) { return resolve(a_found) != result; })) {
				a_log(std::format("ID {} (line {}): pattern matches {}{} places that lead to different addresses; left out", e.id, e.line, found.size(), found.size() == limit ? "+" : ""));
				continue;
			}
			if (result <= 0 || static_cast<std::size_t>(result) >= a_image.size) {
				a_log(std::format("ID {} (line {}): resolves outside the executable; left out", e.id, e.line));
				continue;
			}
			offsets[i] = static_cast<std::uint32_t>(result);
			resolved[e.id] = offsets[i];
		}
		return offsets;
	}

	bool WriteVersionLib(const std::filesystem::path& a_file, const std::uint16_t (&a_version)[4], const std::vector<Entry>& a_entries, const std::vector<std::uint32_t>& a_offsets)
	{
		// Room for every ID CommonLibOB64 knows, so an unmapped one reads as 0, not past the end.
		std::vector<std::uint32_t> table(kMaxId, 0);
		for (std::size_t i = 0; i < a_entries.size(); ++i) {
			if (a_offsets[i]) {
				table[a_entries[i].id] = a_offsets[i];
			}
		}

		std::ofstream out(a_file, std::ios::binary | std::ios::trunc);
		if (!out) {
			return false;
		}
		const auto put32 = [&](std::uint32_t a_value) { out.write(reinterpret_cast<const char*>(&a_value), 4); };
		put32(5);
		for (const auto v : a_version) {
			put32(v);
		}
		char name[64]{};
		std::memcpy(name, "OblivionRemastered-WinGDK", 25);
		out.write(name, sizeof(name));
		put32(8);  // pointer size
		put32(0);  // data format
		put32(static_cast<std::uint32_t>(table.size()));
		out.write(reinterpret_cast<const char*>(table.data()), static_cast<std::streamsize>(table.size() * 4));
		out.close();  // a full disk can show up only here
		return !out.fail();
	}
}
