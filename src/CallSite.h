// Part of Oblivion Quest Markers (Game Pass port)
// Copyright (C) 2026 AlexKnowlton313
// GPL-3.0, with the exceptions in EXCEPTIONS; see LICENSE. Comes with no warranty.

#pragma once

// Finds where one game function calls another, instead of trusting a fixed offset.
//
// The offsets in this plugin were taken from the Steam build. The Game Pass build is
// compiled separately and updates itself, so the same call can sit a little earlier or later.
// This scans the calling function (its bounds come from the executable's unwind data) for
// calls to the expected target and takes the one nearest the known offset. A call through a
// jump stub (E8 to an E9 jump to the target) counts too.
//
// Returns a Relocation at the call instruction, or one at address 0 if there is no such call;
// callers already treat that as "this part of the game differs" and leave the feature off.

#include <span>
#include <unordered_set>

#include "REL/Offset2ID.h"

namespace CallSite
{
	namespace detail
	{
		struct RuntimeFunction
		{
			std::uint32_t begin;
			std::uint32_t end;
			std::uint32_t unwind;
		};

		extern "C" __declspec(dllimport) RuntimeFunction* __stdcall RtlLookupFunctionEntry(std::uint64_t, std::uint64_t*, void*);

		// Where the function that this piece belongs to begins: follows the chain in its unwind data
		// (UNWIND_INFO: flags in the top 5 bits, then the code count; the parent follows the codes).
		inline std::uint32_t First(std::uint64_t a_base, const RuntimeFunction* a_piece)
		{
			constexpr std::uint8_t kChained = 0x4;
			for (int depth = 0; depth < 32; ++depth) {
				const auto info = reinterpret_cast<const std::uint8_t*>(a_base + a_piece->unwind);
				if (!((info[0] >> 3) & kChained)) {
					break;
				}
				a_piece = reinterpret_cast<const RuntimeFunction*>(info + 4 + ((info[2] + 1) & ~1) * 2);
			}
			return a_piece->begin;
		}

		inline std::span<const std::uint8_t> Body(std::uintptr_t a_function)
		{
			std::uint64_t base = 0;
			const auto    entry = RtlLookupFunctionEntry(a_function, &base, nullptr);
			if (!entry) {
				return {};
			}
			// The compiler can describe one function in several adjoining pieces, each later one
			// chained to the first. Without them the end of the function would be missed.
			auto end = entry->end;
			for (;;) {
				std::uint64_t nextBase = 0;
				const auto    next = RtlLookupFunctionEntry(base + end, &nextBase, nullptr);
				if (!next || nextBase != base || next->begin != end || First(base, next) != entry->begin) {
					break;
				}
				end = next->end;
			}
			return { reinterpret_cast<const std::uint8_t*>(base + entry->begin), end - entry->begin };
		}

		inline std::uintptr_t CallTarget(const std::uint8_t* a_at)
		{
			const auto at = reinterpret_cast<std::uintptr_t>(a_at);
			return at + 5 + *reinterpret_cast<const std::int32_t*>(a_at + 1);
		}

		// The executable's address range, from its headers.
		inline std::pair<std::uintptr_t, std::uintptr_t> Image()
		{
			const auto base = REX::FModule::GetExecutingModule().GetBaseAddress();
			const auto nt = base + *reinterpret_cast<const std::int32_t*>(base + 0x3C);  // e_lfanew
			const auto size = *reinterpret_cast<const std::uint32_t*>(nt + 0x50);       // SizeOfImage
			return { base, base + size };
		}

		inline bool Reaches(std::uintptr_t a_destination, std::uintptr_t a_target)
		{
			if (a_destination == a_target) {
				return true;
			}
			// Most E8 bytes in a function aren't calls but parts of other instructions, and their
			// "destination" can be anywhere; only look for a stub inside the executable.
			static const auto image = Image();
			if (a_destination < image.first || a_destination + 5 > image.second) {
				return false;
			}
			const auto stub = reinterpret_cast<const std::uint8_t*>(a_destination);
			return stub[0] == 0xE9 && CallTarget(stub) == a_target;
		}

		template <class Match>
		REL::Relocation<std::uintptr_t> Nearest(REL::ID a_function, std::size_t a_hint, std::string_view a_what, Match a_match)
		{
			const auto body = Body(a_function.address());
			if (body.empty()) {
				REX::ERROR("no unwind data for function {}; can't find {}", a_function.id(), a_what);
				return REL::Relocation<std::uintptr_t>{ std::uintptr_t{ 0 } };
			}
			std::vector<std::size_t> found;
			for (std::size_t i = 0; i < body.size(); ++i) {
				if (a_match(body, i)) {
					found.push_back(i);
				}
			}
			if (found.empty()) {
				REX::ERROR("function {} (+0x0..+0x{:X}) has no {}", a_function.id(), body.size(), a_what);
				return REL::Relocation<std::uintptr_t>{ std::uintptr_t{ 0 } };
			}
			const auto distance = [&](std::size_t a_at) { return a_at > a_hint ? a_at - a_hint : a_hint - a_at; };
			const auto best = *std::ranges::min_element(found, {}, distance);
			if (found.size() > 1 || best != a_hint) {
				REX::INFO("{} in function {}: +0x{:X} (of {} such; Steam had +0x{:X})", a_what, a_function.id(), best, found.size(), a_hint);
			}
			return REL::Relocation<std::uintptr_t>{ reinterpret_cast<std::uintptr_t>(body.data()) + best };
		}
	}

	// Whether every one of these IDs is in the address table. Looking up a missing ID stops the
	// game with an error, and the Game Pass table is filled in a feature at a time, so each
	// feature checks its IDs first and stays off if any is missing.
	inline bool Mapped(std::string_view a_feature, std::span<const REL::ID> a_ids)
	{
		static const auto mapped = [] {
			std::unordered_set<std::uint64_t> ids;
			auto                              table = REL::Offset2ID::GetSingleton();
			REL::IDDB::GetSingleton();
			table->load_v5();  // one of these two finds the loaded table, the other nothing
			if (!table->size()) {
				table->load_v2();
			}
			for (const auto& entry : *table) {
				if (entry.offset) {
					ids.insert(entry.id);
				}
			}
			return ids;
		}();
		bool all = true;
		for (const auto& id : a_ids) {
			if (!mapped.contains(id.id())) {
				REX::WARN("{}: ID {} isn't in the address table; turned off", a_feature, id.id());
				all = false;
			}
		}
		return all;
	}

	inline bool Mapped(std::string_view a_feature, std::initializer_list<REL::ID> a_ids)
	{
		return Mapped(a_feature, std::span{ a_ids.begin(), a_ids.size() });
	}

	// The call in a_function to a_target nearest a_hint.
	inline REL::Relocation<std::uintptr_t> Call(REL::ID a_function, std::size_t a_hint, REL::ID a_target)
	{
		const auto target = a_target.address();
		return detail::Nearest(a_function, a_hint, std::format("call to {}", a_target.id()), [&](std::span<const std::uint8_t> a_body, std::size_t a_at) {
			return a_at + 5 <= a_body.size() && a_body[a_at] == 0xE8 && detail::Reaches(detail::CallTarget(&a_body[a_at]), target);
		});
	}

	// The instruction with exactly these bytes in a_function nearest a_hint.
	inline REL::Relocation<std::uintptr_t> Bytes(REL::ID a_function, std::size_t a_hint, std::span<const std::uint8_t> a_bytes)
	{
		return detail::Nearest(a_function, a_hint, "expected instruction", [&](std::span<const std::uint8_t> a_body, std::size_t a_at) {
			return a_at + a_bytes.size() <= a_body.size() && std::equal(a_bytes.begin(), a_bytes.end(), a_body.begin() + a_at);
		});
	}
}
