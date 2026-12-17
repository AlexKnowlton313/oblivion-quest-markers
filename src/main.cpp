// ShowAllActiveQuestMarkersOnMap: shows map markers for every current quest in Oblivion Remastered.
//
// The map screens call PlayerCharacter::GetQuestTargets() and draw one quest icon per entry.
// This plugin redirects only those two calls (world map, local map) to a list of its own.
// The player's active quest and own target list are never changed, so the compass and
// the game's quest logic behave as before.

#include "Hover.h"

namespace
{
	using TargetList = RE::BSSimpleList<RE::TESQuestTarget*>;
	using GetTargets_t = void*(RE::PlayerCharacter*);
	using BuildTargets_t = void(RE::TESQuest*, void*);

	// Game version 1.512.105 (Address Library IDs)
	constexpr REL::ID kGetQuestTargets{ 406821 };    // returns the active quest's list
	constexpr REL::ID kBuildQuestTargets{ 409287 };  // clears a list, then fills it with a quest's valid targets
	constexpr REL::ID kGetTargetRef{ 409243 };       // target -> the object or person it points at
	constexpr REL::ID kAddIcon{ 404904 };
	constexpr REL::ID kGrowIcons{ 404894 };
	constexpr REL::ID kConstructString{ 135224 };    // std::string(text, length), game's allocator
	constexpr REL::ID kReceiveIcons{ 304048 };            // interface side: turns MapIcons into widgets' properties
	constexpr REL::ID kMakeName{ 112051 };                // FName(const wchar_t*, find type)
	constexpr REL::ID kRefreshLocalMap{ 404993 };
	constexpr REL::ID kRefreshWorldMap{ 404996 };
	constexpr std::size_t kLocalMapCall = 0x8E5;
	constexpr std::size_t kWorldMapCall = 0xC40;
	constexpr std::size_t kStageItemQuest = 0xB0;  // TESQuestStageItem -> its TESQuest
	constexpr std::size_t kStageItemDate = 0xA8;   // -> day of the year, year; null if not in the journal
	constexpr REL::ID kGetLogText{ 409234 };       // the journal text of a TESQuestStageItem

	// Inside the world map's loop over quest targets
	constexpr std::size_t kTargetRefCall = 0xC7F;  // looks up the target being drawn
	constexpr std::size_t kAddIconCall = 0x1056;   // adds the finished icon to the list
	constexpr std::size_t kGrowIconsCall = 0x1073;  // same, when the list has to grow

	constexpr std::size_t kIconKeyCall = 0x14C;     // in kReceiveIcons: makes the widget's internal name

	// One icon as the game hands it to the map screen
	struct MapIcon
	{
		float         x, y;               // 00
		std::uint64_t name[4];            // 08 std::string owned by the game
		std::int32_t  type;               // 28
		bool          fastTravelEnabled;  // 2C
		std::int32_t  depth;              // 30
		bool          hoverable;          // 34
		bool          throughDoor;        // 35
		float         rotation;           // 38
		std::uint64_t address[4];         // 40 std::string; empty means clicks are ignored
	};
	static_assert(sizeof(MapIcon) == 0x60);
	static_assert(offsetof(MapIcon, hoverable) == 0x34);
	static_assert(offsetof(MapIcon, address) == 0x40);
	constexpr std::int32_t kQuestIcon = 13;
	constexpr std::size_t  kQuestTitle = 0x68;

	struct Node
	{
		void* item;
		Node* next;
	};
	static_assert(sizeof(Node) == sizeof(TargetList));

	constexpr std::size_t kMaxTargets = 256;
	constexpr std::size_t kMaxLog = 4000;

	Node scratch{};                      // filled and freed by the game's own function
	Node combined[kMaxTargets]{};        // ours; the map only reads it

	std::unordered_map<const void*, RE::TESQuest*> questOf;  // target -> its quest
	const void*                                    drawing{ nullptr };
	std::set<std::wstring, std::less<>>            titles;  // every title we've put on an icon
	std::mutex                                     titlesLock;

	template <class T>
	T ReadAt(const void* a_base, std::size_t a_offset)
	{
		return *reinterpret_cast<const T*>(static_cast<const std::byte*>(a_base) + a_offset);
	}

	void* BuildCombinedList(RE::PlayerCharacter* a_player, std::string_view a_map)
	{
		static REL::Relocation<BuildTargets_t*> build{ kBuildQuestTargets };
		const auto                              start = std::chrono::steady_clock::now();

		// Every quest with a journal entry, the active one first.
		std::vector<RE::TESQuest*> quests;
		if (a_player->activeQuest) {
			quests.push_back(a_player->activeQuest);
		}
		std::size_t entries = 0;
		for (auto node = reinterpret_cast<const Node*>(&a_player->listQuestLog); node && entries < kMaxLog; node = node->next, ++entries) {
			const auto quest = node->item ? ReadAt<RE::TESQuest*>(node->item, kStageItemQuest) : nullptr;
			if (quest && std::ranges::find(quests, quest) == quests.end()) {
				quests.push_back(quest);
			}
		}

		std::vector<void*> targets;
		questOf.clear();
		drawing = nullptr;
		std::string        details;
		for (const auto quest : quests) {
			if (quest->GetFormType() != RE::FormType::Quest) {
				REX::ERROR("journal entry doesn't lead to a quest; layout differs, using the game's own list");
				return nullptr;
			}
			build(quest, &scratch);
			std::size_t found = 0;
			for (auto node = &scratch; node && node->item && targets.size() < kMaxTargets; node = node->next) {
				if (std::ranges::find(targets, node->item) == targets.end()) {
					targets.push_back(node->item);
					questOf.emplace(node->item, quest);
					++found;
				}
			}
			if (found) {
				const auto id = reinterpret_cast<const char* const*>(&quest->formEditorID);
				details += std::format("\n      {}{} stage {}: {} marker(s)", *id ? *id : "?", quest == a_player->activeQuest ? " [active]" : "", quest->currentStage, found);
			}
		}

		combined[0] = {};
		for (std::size_t i = 0; i < targets.size(); ++i) {
			combined[i] = { targets[i], i + 1 < targets.size() ? &combined[i + 1] : nullptr };
		}

		static std::string last;
		if (details != last) {
			const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
			REX::INFO("{}: {} journal entries, {} quests, {} markers, {:.1f} ms{}", a_map, entries, quests.size(), targets.size(), ms, details);
			last = std::move(details);
		}
		return combined;
	}

	void* GetTargetsFor(RE::PlayerCharacter* a_player, std::string_view a_map)
	{
		static REL::Relocation<GetTargets_t*> original{ kGetQuestTargets };
		const auto                            own = original(a_player);
		if (!a_player) {
			return own;
		}
		const auto list = BuildCombinedList(a_player, a_map);
		return list ? list : own;
	}

	void* WorldMapTargets(RE::PlayerCharacter* a_player) { return GetTargetsFor(a_player, "world map"); }
	void* LocalMapTargets(RE::PlayerCharacter* a_player) { return GetTargetsFor(a_player, "local map"); }

	// ---- hover labels: name each quest icon after its quest, just before it's added
	void* DrawingTarget(void* a_target, bool a_resolve)
	{
		static REL::Relocation<void*(void*, bool)> original{ kGetTargetRef };
		drawing = a_target;
		return original(a_target, a_resolve);
	}

	// A quest's newest journal entry. The game puts new entries first; go by date in case that changes.
	std::string LatestLogText(RE::TESQuest* a_quest)
	{
		const auto player = RE::PlayerCharacter::GetSingleton();
		void*      latest = nullptr;
		int        latestDate = -1;
		std::size_t entries = 0;
		for (auto node = player ? reinterpret_cast<const Node*>(&player->listQuestLog) : nullptr; node && entries < kMaxLog; node = node->next, ++entries) {
			if (!node->item || ReadAt<RE::TESQuest*>(node->item, kStageItemQuest) != a_quest) {
				continue;
			}
			if (const auto when = ReadAt<const std::uint16_t*>(node->item, kStageItemDate)) {
				const auto date = when[1] * 1000 + when[0];
				if (date > latestDate) {
					latest = node->item;
					latestDate = date;
				}
			}
		}
		static REL::Relocation<const char*(void*, RE::TESQuest*)> getText{ kGetLogText };
		const auto text = latest ? getText(latest, a_quest) : nullptr;
		return text ? text : "";
	}

	void Label(MapIcon* a_icon)
	{
		const auto it = questOf.find(std::exchange(drawing, nullptr));
		if (!a_icon || it == questOf.end() || a_icon->type != kQuestIcon || a_icon->name[2] != 0 || a_icon->name[3] != 15) {
			return;
		}
		const auto title = ReadAt<const char*>(it->second, kQuestTitle);
		if (!title || !*title) {
			return;
		}
		// Let the game allocate the text, since the game frees it.
		static REL::Relocation<void(void*, const char*, std::size_t)> construct{ kConstructString };
		std::memset(a_icon->name, 0, sizeof(a_icon->name));
		construct(a_icon->name, title, std::strlen(title));
		const std::scoped_lock lock{ titlesLock };
		titles.emplace(title, title + std::strlen(title));
		// Quest icons don't use the rotation, so it can carry which quest this is.
		a_icon->rotation = Objective::Remember(it->second, LatestLogText(it->second));
		a_icon->hoverable = true;
		a_icon->fastTravelEnabled = false;
	}

	void* AddIcon(void* a_where, MapIcon* a_icon)
	{
		static REL::Relocation<void*(void*, MapIcon*)> original{ kAddIcon };
		Label(a_icon);
		return original(a_where, a_icon);
	}

	void* GrowIcons(void* a_list, void* a_where, MapIcon* a_icon)
	{
		static REL::Relocation<void*(void*, void*, MapIcon*)> original{ kGrowIcons };
		Label(a_icon);
		return original(a_list, a_where, a_icon);
	}

	// The interface names each icon widget after its label. Quest icons normally have none, so
	// they get unique names; keep it that way, or two targets of one quest would share a widget.
	void* IconKey(void* a_name, const wchar_t* a_text, std::int32_t a_type)
	{
		static REL::Relocation<void*(void*, const wchar_t*, std::int32_t)> original{ kMakeName };
		bool ours = false;
		if (a_text && *a_text) {
			const std::scoped_lock lock{ titlesLock };
			ours = titles.contains(std::wstring_view{ a_text });
		}
		if (ours) {
			Hover::Install();  // runs on the interface's side, just before the widgets are made
		}
		return original(a_name, ours ? L"" : a_text, a_type);
	}

	// Patch a call only if it's exactly the call we expect.
	bool IsExpectedCall(std::uintptr_t a_site, REL::ID a_target)
	{
		const auto site = reinterpret_cast<const std::uint8_t*>(a_site);
		return site[0] == 0xE8 && a_site + 5 + *reinterpret_cast<const std::int32_t*>(site + 1) == a_target.address();
	}
}

OBSE_PLUGIN_LOAD(const OBSE::LoadInterface* a_obse)
{
	OBSE::Init(a_obse, { .trampoline = true, .trampolineSize = 128 });

	REL::Relocation<std::uintptr_t> world{ kRefreshWorldMap, kWorldMapCall };
	REL::Relocation<std::uintptr_t> local{ kRefreshLocalMap, kLocalMapCall };
	if (!IsExpectedCall(world.address(), kGetQuestTargets) || !IsExpectedCall(local.address(), kGetQuestTargets)) {
		REX::ERROR("the map code isn't what this plugin was made for; nothing changed");
		return true;
	}
	world.write_call<5>(WorldMapTargets);
	local.write_call<5>(LocalMapTargets);
	REX::INFO("map hooks installed");

	REL::Relocation<std::uintptr_t> target{ kRefreshWorldMap, kTargetRefCall };
	REL::Relocation<std::uintptr_t> add{ kRefreshWorldMap, kAddIconCall };
	REL::Relocation<std::uintptr_t> grow{ kRefreshWorldMap, kGrowIconsCall };
	REL::Relocation<std::uintptr_t> key{ kReceiveIcons, kIconKeyCall };
	if (!IsExpectedCall(key.address(), kMakeName) || !IsExpectedCall(target.address(), kGetTargetRef) || !IsExpectedCall(add.address(), kAddIcon) || !IsExpectedCall(grow.address(), kGrowIcons)) {
		REX::ERROR("icon code differs; markers will show without titles");
		return true;
	}
	key.write_call<5>(IconKey);
	target.write_call<5>(DrawingTarget);
	add.write_call<5>(AddIcon);
	grow.write_call<5>(GrowIcons);
	REX::INFO("hover titles installed");
	return true;
}
