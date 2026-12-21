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

		inline std::span<const std::uint8_t> Body(std::uintptr_t a_function)
		{
			std::uint64_t base = 0;
			const auto    entry = RtlLookupFunctionEntry(a_function, &base, nullptr);
			if (!entry) {
				return {};
			}
			return { reinterpret_cast<const std::uint8_t*>(base + entry->begin), entry->end - entry->begin };
		}

		inline std::uintptr_t CallTarget(const std::uint8_t* a_at)
		{
			const auto at = reinterpret_cast<std::uintptr_t>(a_at);
			return at + 5 + *reinterpret_cast<const std::int32_t*>(a_at + 1);
		}

		inline bool Reaches(std::uintptr_t a_destination, std::uintptr_t a_target)
		{
			if (a_destination == a_target) {
				return true;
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
