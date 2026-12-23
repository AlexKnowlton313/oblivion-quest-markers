// Part of Oblivion Quest Markers (Game Pass port)
// Copyright (C) 2026 AlexKnowlton313
// GPL-3.0, with the exceptions in EXCEPTIONS; see LICENSE. Comes with no warranty.

#pragma once

// Address Library IDs resolved by byte patterns, so the table follows Game Pass updates.
//
// addresses.txt, one ID per line ('#' starts a comment):
//
//   <id>  fn      <pattern>         the function starts where the pattern matches
//   <id>  fn+N    <pattern>         ... N bytes after the match
//   <id>  rel@N   <pattern>         the 32-bit RIP-relative displacement N bytes into the match
//                                   (a call, jump, lea or mov operand) points at it
//   <id>  rel@N+K <pattern>         ... same, when K more bytes of the instruction follow the
//                                   displacement (an immediate operand)
//   <id>  offset  <hex>             a fixed offset from the start of the executable (last resort:
//                                   breaks on the next update)
//
// A pattern is hex bytes with ?? for any byte. Its matches in the executable's code must all lead
// to one address; anything else leaves the ID out (offset 0), and the plugin turns off what needs it.
//
// Any kind but offset may add call@N=ID before the pattern: only matches whose 32-bit call or
// jump displacement N bytes in leads to ID count. ID must be resolved by an earlier line. This
// picks one of many look-alike functions by what it calls:
//   405134  fn  call@0x52=404946  48 89 5C 24 08 ... E8 ?? ?? ?? ??

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace Addresses
{
	struct Entry
	{
		std::uint64_t id{ 0 };
		std::string   kind;     // fn, rel or offset
		std::int64_t  adjust{ 0 };  // fn+N, or the displacement's position for rel
		std::int64_t  trailing{ 0 };  // rel: bytes after the displacement
		std::vector<std::int16_t> pattern;  // -1 = any byte
		std::uint32_t fixed{ 0 };  // offset
		std::vector<std::pair<std::int64_t, std::uint64_t>> calls;  // call@N=ID constraints
		int           line{ 0 };
		std::string   text;      // the line, for messages
	};

	struct Image
	{
		const std::uint8_t* base{ nullptr };  // the executable as loaded (or a dump with raw = virtual)
		std::size_t         size{ 0 };
		std::span<const std::uint8_t> code;   // .text
		std::uint32_t       timeDateStamp{ 0 };
	};

	using LogFn = std::function<void(const std::string&)>;

	bool Parse(const std::filesystem::path& a_file, std::vector<Entry>& a_out, const LogFn& a_log);
	Image Describe(const std::uint8_t* a_base, std::size_t a_size);

	// Offset of each entry's address from the image's base; 0 when unresolved.
	std::vector<std::uint32_t> Resolve(const Image& a_image, const std::vector<Entry>& a_entries, const LogFn& a_log);

	// Address Library format 5: a header, then one 32-bit offset per ID, indexed by ID.
	bool WriteVersionLib(const std::filesystem::path& a_file, const std::uint16_t (&a_version)[4], const std::vector<Entry>& a_entries, const std::vector<std::uint32_t>& a_offsets);
}
