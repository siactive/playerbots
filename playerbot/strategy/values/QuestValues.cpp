
#include "playerbot/playerbot.h"
#include "QuestValues.h"
#include "SharedValueContext.h"
#include "ItemUsageValue.h"
#include "NearestGameObjects.h"
#include "playerbot/RandomItemMgr.h"
#include "playerbot/RandomPlayerbotMgr.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/strategy/deathknight/DKActions.h"
#include "playerbot/ServerFacade.h"
#include "Server/SQLStorages.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"

using namespace ai;


//What kind of a relation does this entry have with this quest.
EntryQuestRelationMap EntryQuestRelationMapValue::Calculate()
{
	EntryQuestRelationMap rMap;

	//Quest givers takers
	QuestObjectMgr* questObjectMgr = (QuestObjectMgr*)&sObjectMgr;

	for (auto [entry, questId] : questObjectMgr->GetCreatureQuestRelationsMap())
		rMap[entry][questId] |= (uint8)TravelDestinationPurpose::QuestGiver;

	for (auto [entry, questId] : questObjectMgr->GetCreatureQuestInvolvedRelationsMap())
		rMap[entry][questId] |= (uint8)TravelDestinationPurpose::QuestTaker;

	for (auto [entry, questId] : questObjectMgr->GetGOQuestRelationsMap())
		rMap[-(int32)entry][questId] |= (uint8)TravelDestinationPurpose::QuestGiver;

	for (auto [entry, questId] : questObjectMgr->GetGOQuestInvolvedRelationsMap())
		rMap[-(int32)entry][questId] |= (uint8)TravelDestinationPurpose::QuestTaker;

	//Quest objectives
	ObjectMgr::QuestMap const& questMap = sObjectMgr.GetQuestTemplates();

	for (auto& [questId, questPtr] : questMap)
	{
		Quest* quest = questPtr.get();

		for (uint32 objective = 0; objective < QUEST_OBJECTIVES_COUNT; objective++)
		{
			uint32 relationFlag = 1 << (objective+1);

			//Kill objective
			if (quest->ReqCreatureOrGOId[objective])
				rMap[quest->ReqCreatureOrGOId[objective]][questId] |= relationFlag;

			//Loot objective
			if (quest->ReqItemId[objective])
			{
				uint32 itemId = quest->ReqItemId[objective];
				while (itemId)
				{
					ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);

					if (proto)
					{
						for (auto& entry : GAI_VALUE2(std::list<int32>, "item drop list", itemId))
						{
							std::string chanceQualifier = std::to_string(entry) + " " + std::to_string(itemId);
							if (proto->Class == ITEM_CLASS_QUEST || GAI_VALUE2(float, "loot chance", chanceQualifier) > 5.0f)
								rMap[entry][questId] |= relationFlag;
						}
					}

					itemId = ItemUsageValue::ItemCreatedFrom(itemId);
				}
			}

			//Buy from vendor objective
			if (quest->ReqItemId[objective])
			{
				for (auto& entry : GAI_VALUE2(std::list<int32>, "item vendor list", quest->ReqItemId[objective]))
					rMap[entry][questId] |= relationFlag;
			}
		}

		//Target entry of source item of quest. 
		if (quest->GetSrcItemId())
		{
			ItemRequiredTargetMapBounds bounds = sObjectMgr.GetItemRequiredTargetMapBounds(quest->GetSrcItemId());

			if (bounds.first != bounds.second) //Add target of source item to second quest objective.
				for (ItemRequiredTargetMap::const_iterator itr = bounds.first; itr != bounds.second; ++itr)
					rMap[itr->second.m_uiTargetEntry][questId] |= (uint8)TravelDestinationPurpose::QuestObjective2;
		}
	}

	//Hard coded:
#ifdef MANGOSBOT_TWO
	rMap[28406][12733] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Death Knight Initiate][Death's Challenge]
	rMap[28605][12680] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Havenshire Stallion][Grand Theft Palomino]
	rMap[28606][12680] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Havenshire Mare][Grand Theft Palomino]
	rMap[28607][12680] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Havenshire Cotl][Grand Theft Palomino]
	rMap[28653][12680] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Salanar the Horseman][Grand Theft Palomino]	

	rMap[28909][12687] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Dark Rider of Acherus][Into the Realm of Shadows]	
	rMap[28782][12687] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Acherus Deathcharger][Into the Realm of Shadows]	
	rMap[29501][12687] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Scourge Gryphon][Into the Realm of Shadows]	
	
	rMap[28577][12678] |= (uint8)TravelDestinationPurpose::QuestObjective2; //[Citizen of Havenshire][If Chaos Drives, Let Suffering Hold The Reins]
	rMap[28576][12678] |= (uint8)TravelDestinationPurpose::QuestObjective2; //[Citizen of Havenshire][If Chaos Drives, Let Suffering Hold The Reins]

	rMap[28658][12698] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Gothic the Harvester][The Gift That Keeps On Giving]	
	rMap[28819][12698] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Scarlet Miner][The Gift That Keeps On Giving]	

	rMap[-190767][12701] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Inconspicuous mine car][Massacre At Light's Point]	
	rMap[28833][12701] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Scarlet Cannon][Massacre At Light's Point]	

	rMap[28941][12722] |= (uint8)TravelDestinationPurpose::QuestObjective2; //[Citizen of New Avalon][Lambs To The Slaughter]
    rMap[28942][12722] |= (uint8)TravelDestinationPurpose::QuestObjective2; //[Citizen of Havenshire][Lambs To The Slaughter]

	rMap[28912][12727] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Koltira Deathweaver][Bloody Breakout]

	rMap[28936][12754] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Scarlet Commander][Ambush At The Overlook]
    rMap[29076][12754] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Scarlet Courier][Ambush At The Overlook]    


	rMap[29102][12779] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[HearthglenCrusader][An End To All Things]    
	rMap[29103][12779] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Tirisfal Crusader][An End To All Things]    
	rMap[29104][12779] |= (uint8)TravelDestinationPurpose::QuestObjective2; //[Scarlet Ballista][An End To All Things]    

	rMap[29173][12801] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Highlord Darion Mograine][The Light of Dawn]    
	rMap[29175][12801] |= (uint8)TravelDestinationPurpose::QuestObjective1; //[Highlord Tirion Fordring][The Light of Dawn]    
	
#endif
	return rMap;
}


//Get all the objective entries for a specific quest.
void FindQuestObjectData::GetObjectiveEntries()
{
	relationMap = GAI_VALUE(EntryQuestRelationMap, "entry quest relation");
}

//Data worker. Checks for a specific creature what quest they are needed for and puts them in the proper place in the quest map.
bool FindQuestObjectData::operator()(CreatureDataPair const& dataPair)
{
	uint32 entry = dataPair.second.id;

	for (auto& [questId, flag] : relationMap[entry])
	{
		data[questId][flag][entry].push_back(GuidPosition(&dataPair));
	}

	return false;
}

//GameObject data worker. Checks for a specific gameObject what quest they are needed for and puts them in the proper place in the quest map.
bool FindQuestObjectData::operator()(GameObjectDataPair const& dataPair)
{
	int32 entry = dataPair.second.id * -1;

	for (auto& [questId,flag] : relationMap[entry])
	{
		data[questId][flag][entry].push_back(GuidPosition(&dataPair));
	}

	return false;
}

//Goes past all creatures and gameobjects and creatures the full quest guid map.
questGuidpMap QuestGuidpMapValue::Calculate()
{
	FindQuestObjectData worker;
	sObjectMgr.DoCreatureData(worker);
	sObjectMgr.DoGOData(worker);
	return worker.GetResult();
}

//Selects all questgivers for a specific level (range).
questGiverMap QuestGiversValue::Calculate()
{
	uint32 level = 0;
	std::string q = getQualifier();
	bool hasQualifier = !q.empty();

	if (hasQualifier)
		level = stoi(q);

	questGuidpMap questMap = GAI_VALUE(questGuidpMap, "quest guidp map");

	questGiverMap guidps;

	for (auto& [questId, questRelationGuidps]: questMap)
	{
		for (auto& entry : questRelationGuidps[(uint8)TravelDestinationPurpose::QuestGiver])
		{
			for (auto& guidp : entry.second)
			{
				if (hasQualifier)
				{
					Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

					if (quest && (level < quest->GetMinLevel() || (int32)level > quest->GetQuestLevel() + 10))
						continue;
				}

				guidps[questId].push_back(guidp);
			}
		}
	}

	return guidps;
}

std::list<GuidPosition> ActiveQuestGiversValue::Calculate()
{
	questGiverMap qGivers = GAI_VALUE2(questGiverMap, "quest givers", bot->GetLevel());

	std::list<GuidPosition> retQuestGivers;

	for (auto& [questId, guidPs] :qGivers)
	{
		Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

		if (!quest || !quest->IsActive())
		{
			continue;
		}

		if (!bot->CanTakeQuest(quest, false))
			continue;

		if (NeedQuestRewardValue::ShouldAutonomousBotSkipQuest(bot, quest))
			continue;

		QuestStatus status = bot->GetQuestStatus(questId);

		if (status != QUEST_STATUS_NONE)
			continue;

		for (auto& guidp : guidPs)
		{
			CreatureInfo const* creatureInfo = guidp.GetCreatureTemplate();

			if (creatureInfo)
			{
				if (!ai->IsFriendlyTo(creatureInfo->Faction))
					continue;
			}

			if (guidp.isDead(bot->GetInstanceId()))
				continue;

			retQuestGivers.push_back(guidp);
		}
	}

	return retQuestGivers;
}

std::list<GuidPosition> ActiveQuestTakersValue::Calculate()
{
	questGuidpMap questMap = GAI_VALUE(questGuidpMap, "quest guidp map");

	std::list<GuidPosition> retQuestTakers;

	QuestStatusMap& questStatusMap = bot->getQuestStatusMap();

	for (auto& [questId, questStatusData]: questStatusMap)
	{
		Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

		if (!quest || !quest->IsActive())
		{
			continue;
		}

		QuestStatus status = questStatusData.m_status;

		if ((status != QUEST_STATUS_COMPLETE || bot->GetQuestRewardStatus(questId)) && (!quest->IsAutoComplete() || !bot->CanTakeQuest(quest, false)))
			continue;

		auto q = questMap.find(questId);

		if (q == questMap.end())
			continue;

		auto qt = q->second.find((uint8)TravelDestinationPurpose::QuestTaker);

		if (qt == q->second.end())
			continue;		

		for (auto& [entry, guidps] : qt->second)
		{
			if (entry > 0)
			{
				CreatureInfo const* info = sObjectMgr.GetCreatureTemplate(entry);

				if (info)
				{
					if (!ai->IsFriendlyTo(info->Faction))
						continue;
				}
			}

			for (auto& guidp : guidps)
			{
				if (guidp.isDead(bot->GetInstanceId()))
					continue;

				retQuestTakers.push_back(guidp);
			}
		}
	}

	return retQuestTakers;
}

std::list<GuidPosition> ActiveQuestObjectivesValue::Calculate()
{
	questGuidpMap questMap = GAI_VALUE(questGuidpMap, "quest guidp map");

	std::list<GuidPosition> retQuestObjectives;

	QuestStatusMap& questStatusMap = bot->getQuestStatusMap();

	for (auto& [questId, questStatusData] : questStatusMap)
	{		
		Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

		if (!quest || !quest->IsActive())
		{
			continue;
		}

		if (questStatusData.m_status != QUEST_STATUS_INCOMPLETE)
			continue;

		for (uint32 objective = 0; objective < QUEST_OBJECTIVES_COUNT; objective++)
		{
			if (quest->ReqItemCount[objective])
			{
				uint32  reqCount = quest->ReqItemCount[objective];
				uint32  hasCount = questStatusData.m_itemcount[objective];

				if (!reqCount || hasCount >= reqCount)
					continue;
			}

			if (quest->ReqCreatureOrGOCount[objective])
			{
				uint32 reqCount = quest->ReqCreatureOrGOCount[objective];
				uint32 hasCount = questStatusData.m_creatureOrGOcount[objective];

				if (!reqCount || hasCount >= reqCount)
					continue;
			}

			auto q = questMap.find(questId);

			if (q == questMap.end())
				continue;

			auto qt = q->second.find((uint8)TravelDestinationPurpose(1<<(objective+1)));

			if (qt == q->second.end())
				continue;

			for (auto& entry : qt->second)
			{
				for (auto& guidp : entry.second)
				{
					if (guidp.isDead(bot->GetInstanceId()))
						continue;

					retQuestObjectives.push_back(guidp);
				}
			}
		}
	}

	return retQuestObjectives;
}

bool NeedQuestObjectiveValue::IsNeeded(PlayerbotAI* ai, uint32 questId, uint32 objective, int32 entry)
{
	if (objective >= QUEST_OBJECTIVES_COUNT)
		return false;

	Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

	if (!quest || !quest->IsActive() || !ai->GetBot()->IsActiveQuest(questId))
		return false;

	QuestStatusData& questStatus = ai->GetBot()->getQuestStatusMap().at(questId);

	if (questStatus.m_status != QUEST_STATUS_INCOMPLETE)
		return false;

	int32 reqEntry = quest->ReqCreatureOrGOId[objective];
	uint32 reqCount = quest->ReqCreatureOrGOCount[objective];

	if (reqEntry != 0 && entry == reqEntry && reqCount != 0 && questStatus.m_creatureOrGOcount[objective] < reqCount)
		return true;

	uint32 itemReq = quest->ReqItemCount[objective];
	uint32 itemHas = questStatus.m_itemcount[objective];

	if (itemReq && itemHas < itemReq)
	{
		std::list<int32> drops = GAI_VALUE2(std::list<int32>, "item drop list", quest->ReqItemId[objective]);
		if (std::find(drops.begin(), drops.end(), entry) != drops.end())
			return true;
	}

	return false;
}

bool CanUseItemOn::IsQuestItemForEntry(PlayerbotAI* ai, uint32 itemId, int32 entry)
{
	QuestStatusMap& questStatusMap = ai->GetBot()->getQuestStatusMap();

	for (auto& [questId, questStatusData] : questStatusMap)
	{
		Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

		if (!quest || !quest->IsActive() || questStatusData.m_status != QUEST_STATUS_INCOMPLETE)
			continue;

		if (quest->GetSrcItemId() != itemId)
			continue;

		for (uint32 objective = 0; objective < QUEST_OBJECTIVES_COUNT; objective++)
			if (NeedQuestObjectiveValue::IsNeeded(ai, questId, objective, entry))
				return true;
	}

	return false;
}

std::list<Item*> CanUseItemOn::GetQuestSourceItems(PlayerbotAI* ai)
{
	std::list<Item*> sourceItems;
	std::set<uint32> itemIds;

	for (auto& [questId, questStatusData] : ai->GetBot()->getQuestStatusMap())
	{
		if (questStatusData.m_status != QUEST_STATUS_INCOMPLETE)
			continue;

		Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

		if (!quest || !quest->IsActive() || !quest->GetSrcItemId())
			continue;

		if (!itemIds.insert(quest->GetSrcItemId()).second)
			continue;

		Item* item = ai->GetBot()->GetItemByEntry(quest->GetSrcItemId());

		if (item && ai->GetBot()->CanUseItem(item->GetProto()) == EQUIP_ERR_OK)
			sourceItems.push_back(item);
	}

	return sourceItems;
}

bool CanUseItemOn::HasQuestItemForEntry(PlayerbotAI* ai, int32 entry)
{
	std::list<Item*> questItems = GetQuestSourceItems(ai);

	for (Item* item : questItems)
	{
		if (!item)
			continue;

		if (IsQuestItemForEntry(ai, item->GetProto()->ItemId, entry))
			return true;
	}

	return false;
}

float CanUseItemOn::GetScriptTargetRadius(SpellEntry const* spellInfo, Map* map)
{
	float radius = spellInfo->EffectRadiusIndex[EFFECT_INDEX_0]
		? GetSpellRadius(sSpellRadiusStore.LookupEntry(spellInfo->EffectRadiusIndex[EFFECT_INDEX_0]))
		: GetSpellMaxRange(sSpellRangeStore.LookupEntry(spellInfo->rangeIndex));

	if (radius == 50000.f)
		radius = 200.f;
	else if (radius == 0.f)
		radius = map->IsDungeon() ? DEFAULT_VISIBILITY_INSTANCE : DEFAULT_VISIBILITY_DISTANCE;

	return radius;
}

namespace
{
	bool HasSpellFocusNearby(Player* bot, SpellEntry const* spellInfo)
	{
		if (!spellInfo->RequiresSpellFocus)
			return true;

		GameObject* focus = nullptr;
		MaNGOS::GameObjectFocusCheck focusCheck(bot, spellInfo->RequiresSpellFocus);
		MaNGOS::GameObjectSearcher<MaNGOS::GameObjectFocusCheck> focusSearcher(focus, focusCheck);
		Cell::VisitGridObjects(bot, focusSearcher, bot->GetMap()->GetVisibilityDistance());

		return focus != nullptr;
	}

	std::vector<int32> PendingObjectiveEntries(PlayerbotAI* ai, uint32 itemId)
	{
		std::vector<int32> entries;

		for (auto& [questId, questStatusData] : ai->GetBot()->getQuestStatusMap())
		{
			Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

			if (!quest || !quest->IsActive() || questStatusData.m_status != QUEST_STATUS_INCOMPLETE)
				continue;

			if (quest->GetSrcItemId() != itemId)
				continue;

			for (uint32 objective = 0; objective < QUEST_OBJECTIVES_COUNT; objective++)
			{
				int32 entry = quest->ReqCreatureOrGOId[objective];

				if (!entry || !quest->ReqCreatureOrGOCount[objective])
					continue;

				if (questStatusData.m_creatureOrGOcount[objective] >= quest->ReqCreatureOrGOCount[objective])
					continue;

				entries.push_back(entry);
			}
		}

		return entries;
	}

	std::vector<int32> ScriptTargetEntries(PlayerbotAI* ai, uint32 itemId, uint32 spellId, uint32 wantedType)
	{
		std::vector<int32> entries;

		SQLMultiStorage::SQLMSIteratorBounds<SpellTargetEntry> bounds = sSpellScriptTargetStorage.getBounds<SpellTargetEntry>(spellId);

		for (SQLMultiStorage::SQLMultiSIterator<SpellTargetEntry> scriptTarget = bounds.first; scriptTarget != bounds.second; ++scriptTarget)
		{
			if (scriptTarget->type != wantedType || scriptTarget->CanNotHitWithSpellEffect(EFFECT_INDEX_0))
				continue;

			int32 entry = (int32)scriptTarget->targetEntry;

			if (wantedType == SPELL_TARGET_TYPE_GAMEOBJECT)
				entry = -entry;

			if (CanUseItemOn::IsQuestItemForEntry(ai, itemId, entry))
				entries.push_back(entry);
		}

		return entries;
	}

	bool IsHereUseTarget(uint32 target)
	{
		switch (target)
		{
		case TARGET_NONE:
		case TARGET_UNIT_CASTER:
		case TARGET_LOCATION_CASTER_HOME_BIND:
		case TARGET_LOCATION_DATABASE:
		case TARGET_LOCATION_CASTER_DEST:
		case TARGET_LOCATION_CASTER_SRC:
		case TARGET_LOCATION_UNIT_MINION_POSITION:
		case TARGET_LOCATION_SCRIPT_NEAR_CASTER:
		case TARGET_LOCATION_CASTER_FRONT:
		case TARGET_LOCATION_CASTER_BACK:
		case TARGET_LOCATION_CASTER_LEFT:
		case TARGET_LOCATION_CASTER_RIGHT:
		case TARGET_LOCATION_CASTER_FRONT_RIGHT:
		case TARGET_LOCATION_CASTER_BACK_RIGHT:
		case TARGET_LOCATION_CASTER_BACK_LEFT:
		case TARGET_LOCATION_CASTER_FRONT_LEFT:
		case TARGET_LOCATION_CASTER_FRONT_LEAP:
#ifndef MANGOSBOT_ZERO
		case TARGET_LOCATION_CASTER_RANDOM_SIDE:
		case TARGET_LOCATION_CASTER_RANDOM_CIRCUMFERENCE:
		case TARGET_LOCATION_RANDOM_SIDE:
		case TARGET_LOCATION_CURRENT_REFERENCE:
		case TARGET_LOCATION_RANDOM_CIRCUMFERENCE:
#endif
		case TARGET_LOCATION_UNIT_POSITION:
		case TARGET_LOCATION_CASTER_TARGET_POSITION:
			return true;
		}

		return false;
	}

	class NeededEntryUnits
	{
	public:
		NeededEntryUnits(WorldObject const* obj, float range, std::set<uint32> const& entries) :
			i_obj(obj), i_range(range), i_entries(entries) {}

		WorldObject const& GetFocusObject() const { return *i_obj; }

		bool operator()(Unit* unit) const
		{
			return unit && unit->IsAlive() && unit->IsInWorld() && i_entries.count(unit->GetEntry()) &&
				i_obj->IsWithinDistInMap(unit, i_range);
		}

	private:
		WorldObject const* i_obj;
		float i_range;
		std::set<uint32> const& i_entries;
	};

	class NeededEntryObjects
	{
	public:
		NeededEntryObjects(WorldObject const* obj, float range, std::set<uint32> const& entries) :
			i_obj(obj), i_range(range), i_entries(entries) {}

		WorldObject const& GetFocusObject() const { return *i_obj; }

		bool operator()(GameObject* object) const
		{
			return object && object->IsSpawned() && i_entries.count(object->GetEntry()) &&
				i_obj->IsWithinDistInMap(object, i_range);
		}

	private:
		WorldObject const* i_obj;
		float i_range;
		std::set<uint32> const& i_entries;
	};

	Unit* NearestNeededUnit(Player* bot, std::vector<int32> const& entries, float radius,
		std::map<ObjectGuid, time_t> const& usedTargets, time_t now)
	{
		std::set<uint32> wanted;

		for (int32 entry : entries)
			if (entry > 0)
				wanted.insert((uint32)entry);

		if (wanted.empty())
			return nullptr;

		std::list<Unit*> units;
		NeededEntryUnits unitCheck(bot, radius, wanted);
		MaNGOS::UnitListSearcher<NeededEntryUnits> unitSearcher(units, unitCheck);
		Cell::VisitAllObjects(bot, unitSearcher, radius);

		Unit* best = nullptr;
		float bestDistance = radius;

		for (Unit* unit : units)
		{
			auto used = usedTargets.find(unit->GetObjectGuid());

			if (used != usedTargets.end() && used->second > now)
				continue;

			float distance = bot->GetDistance(unit);

			if (distance <= bestDistance)
			{
				best = unit;
				bestDistance = distance;
			}
		}

		return best;
	}

	GameObject* NearestNeededGameObject(Player* bot, std::vector<int32> const& entries, float radius)
	{
		std::set<uint32> wanted;

		for (int32 entry : entries)
			if (entry < 0)
				wanted.insert((uint32)(-entry));

		if (wanted.empty())
			return nullptr;

		std::list<GameObject*> objects;
		NeededEntryObjects objectCheck(bot, radius, wanted);
		MaNGOS::GameObjectListSearcher<NeededEntryObjects> objectSearcher(objects, objectCheck);
		Cell::VisitAllObjects(bot, objectSearcher, radius);

		GameObject* best = nullptr;
		float bestDistance = radius;

		for (GameObject* object : objects)
		{
			float distance = bot->GetDistance(object);

			if (distance <= bestDistance)
			{
				best = object;
				bestDistance = distance;
			}
		}

		return best;
	}
}

CanUseItemOn::ItemUse CanUseItemOn::GetQuestItemUse(PlayerbotAI* ai)
{
	ItemUse result;

	Player* bot = ai->GetBot();

	if (!bot->IsInWorld() || bot->IsBeingTeleported() || bot->IsInCombat())
		return result;

	std::list<Item*> questItems = GetQuestSourceItems(ai);

	if (questItems.empty())
		return result;

	std::map<ObjectGuid, time_t> usedTargets = ai->GetAiObjectContext()->GetValue<std::map<ObjectGuid, time_t>>("quest item used targets")->Get();
	time_t now = time(nullptr);

	for (Item* item : questItems)
	{
		if (!item)
			continue;

		ItemPrototype const* proto = item->GetProto();
		uint32 spellId = proto->Spells[0].SpellId;

		if (!spellId)
			continue;

#ifdef MANGOSBOT_ZERO
		if (proto->Spells[0].SpellTrigger != ITEM_SPELLTRIGGER_ON_USE && proto->Spells[0].SpellTrigger != ITEM_SPELLTRIGGER_ON_NO_DELAY_USE)
#else
		if (proto->Spells[0].SpellTrigger != ITEM_SPELLTRIGGER_ON_USE)
#endif
			continue;

		SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellId);

		if (!spellInfo)
			continue;

		if (!sServerFacade.IsSpellReady(bot, spellId) || !sServerFacade.IsSpellReady(bot, spellId, proto->ItemId))
			continue;

		std::vector<int32> neededEntries = PendingObjectiveEntries(ai, proto->ItemId);

		if (neededEntries.empty())
			continue;

		float radius = GetScriptTargetRadius(spellInfo, bot->GetMap());
		float castRange = GetSpellMaxRange(sSpellRangeStore.LookupEntry(spellInfo->rangeIndex));

		if (castRange > 0.f && castRange < 50000.f && castRange < radius)
			radius = castRange;

		uint32 targetType = spellInfo->EffectImplicitTargetA[EFFECT_INDEX_0];
		uint32 secondType = spellInfo->EffectImplicitTargetB[EFFECT_INDEX_0];

		if (targetType == TARGET_UNIT_SCRIPT_NEAR_CASTER)
		{
			std::vector<int32> scriptEntries = ScriptTargetEntries(ai, proto->ItemId, spellId, SPELL_TARGET_TYPE_CREATURE);

			if (scriptEntries.empty() || !HasSpellFocusNearby(bot, spellInfo))
				continue;

			Unit* unit = NearestNeededUnit(bot, scriptEntries, radius, usedTargets, now);

			if (!unit)
				continue;

			result.item = item;
			result.unit = unit;
			return result;
		}

		if (targetType == TARGET_GAMEOBJECT || targetType == TARGET_GAMEOBJECT_SCRIPT_NEAR_CASTER ||
			secondType == TARGET_GAMEOBJECT || secondType == TARGET_GAMEOBJECT_SCRIPT_NEAR_CASTER)
		{
			if (!HasSpellFocusNearby(bot, spellInfo))
				continue;

			std::vector<int32> objectEntries = neededEntries;

			for (int32 entry : ScriptTargetEntries(ai, proto->ItemId, spellId, SPELL_TARGET_TYPE_GAMEOBJECT))
				objectEntries.push_back(entry);

			GameObject* object = NearestNeededGameObject(bot, objectEntries, radius);

			if (!object)
				continue;

			auto used = usedTargets.find(object->GetObjectGuid());

			if (used != usedTargets.end() && used->second > now)
				continue;

			result.item = item;
			result.gameObject = object;
			return result;
		}

		bool picksUnit = targetType == TARGET_UNIT || targetType == TARGET_UNIT_ENEMY;

		if (!picksUnit && (IsHereUseTarget(targetType) || (spellInfo->Targets & TARGET_FLAG_DEST_LOCATION)))
		{
			if (!HasSpellFocusNearby(bot, spellInfo))
				continue;

			auto usedSelf = usedTargets.find(bot->GetObjectGuid());

			if (usedSelf != usedTargets.end() && usedSelf->second > now)
				continue;

			float hereRadius = std::min(radius, 40.f);

			if (!spellInfo->RequiresSpellFocus &&
				!NearestNeededUnit(bot, neededEntries, hereRadius, usedTargets, now) &&
				!NearestNeededGameObject(bot, neededEntries, hereRadius))
				continue;

			result.item = item;
			return result;
		}
	}

	return result;
}

bool NeedQuestObjectiveValue::HasIncompleteObjective(PlayerbotAI* ai)
{
	QuestStatusMap& questStatusMap = ai->GetBot()->getQuestStatusMap();

	for (auto& [questId, questStatusData] : questStatusMap)
	{
		Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

		if (!quest || !quest->IsActive() || questStatusData.m_status != QUEST_STATUS_INCOMPLETE)
			continue;

		for (uint32 objective = 0; objective < QUEST_OBJECTIVES_COUNT; objective++)
		{
			if (quest->ReqCreatureOrGOId[objective] != 0 && quest->ReqCreatureOrGOCount[objective] != 0 &&
				questStatusData.m_creatureOrGOcount[objective] < quest->ReqCreatureOrGOCount[objective])
				return true;

			if (quest->ReqItemCount[objective] != 0 &&
				questStatusData.m_itemcount[objective] < quest->ReqItemCount[objective])
				return true;
		}
	}

	return false;
}

bool NeedForQuestValue::Calculate()
{
	if (!Qualified::isValidNumberString(getQualifier()))
		return false;

	int32 entry = stoi(getQualifier());

	QuestStatusMap& questStatusMap = bot->getQuestStatusMap();

	for (auto& [questId, questStatusData] : questStatusMap)
	{
		Quest const* quest = sObjectMgr.GetQuestTemplate(questId);

		if (!quest || !quest->IsActive() || questStatusData.m_status != QUEST_STATUS_INCOMPLETE)
			continue;

		for (uint32 objective = 0; objective < QUEST_OBJECTIVES_COUNT; objective++)
		{
			if (!NeedQuestObjectiveValue::IsNeeded(ai, questId, objective, entry))
				continue;

			return true;
		}
	}

	return false;
}

uint8 FreeQuestLogSlotValue::Calculate()
{
	uint8 numQuest = 0;
	for (uint8 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
	{
		uint32 questId = bot->GetQuestSlotQuestId(slot);

		if (!questId)
			continue;

		Quest const* quest = sObjectMgr.GetQuestTemplate(questId);
		if (!quest)
			continue;

		numQuest++;
	}

	return MAX_QUEST_LOG_SIZE - numQuest;
}

uint32 DialogStatusValue::getDialogStatus(Player* bot, int32 questgiver, uint32 questId)
{
	uint32 dialogStatus = DIALOG_STATUS_NONE;

	QuestRelationsMapBounds rbounds;                        // QuestRelations (quest-giver)
	QuestRelationsMapBounds irbounds;                       // InvolvedRelations (quest-finisher)

	if (questgiver > 0)
	{
		rbounds = sObjectMgr.GetCreatureQuestRelationsMapBounds(questgiver);
		irbounds = sObjectMgr.GetCreatureQuestInvolvedRelationsMapBounds(questgiver);
	}
	else
	{
		rbounds = sObjectMgr.GetGOQuestRelationsMapBounds(questgiver * -1);
		irbounds = sObjectMgr.GetGOQuestInvolvedRelationsMapBounds(questgiver * -1);
	}

	// Check markings for quest-finisher
	for (QuestRelationsMap::const_iterator itr = irbounds.first; itr != irbounds.second; ++itr)
	{
		if (questId && itr->second != questId)
			continue;

		Quest const* pQuest = sObjectMgr.GetQuestTemplate(itr->second);

		uint32 dialogStatusNew = DIALOG_STATUS_NONE;

		if (!pQuest || !pQuest->IsActive())
		{
			continue;
		}

		QuestStatus status = bot->GetQuestStatus(itr->second);

		if ((status == QUEST_STATUS_COMPLETE && !bot->GetQuestRewardStatus(itr->second)) ||
			(pQuest->IsAutoComplete() && bot->CanTakeQuest(pQuest, false) && (!pQuest->IsRepeatable() || bot->CanCompleteRepeatableQuest(pQuest))))
		{
			if (pQuest->IsAutoComplete() && pQuest->IsRepeatable())
			{
				dialogStatusNew = DIALOG_STATUS_REWARD_REP;
			}
			else
			{
				dialogStatusNew = DIALOG_STATUS_REWARD2;
			}
		}
		else if (status == QUEST_STATUS_INCOMPLETE)
		{
			dialogStatusNew = DIALOG_STATUS_INCOMPLETE;
		}

		if (dialogStatusNew > dialogStatus)
		{
			dialogStatus = dialogStatusNew;
		}
	}

	// check markings for quest-giver
	for (QuestRelationsMap::const_iterator itr = rbounds.first; itr != rbounds.second; ++itr)
	{
		if (questId && itr->second != questId)
			continue;

		Quest const* pQuest = sObjectMgr.GetQuestTemplate(itr->second);

		uint32 dialogStatusNew = DIALOG_STATUS_NONE;

		if (!pQuest || !pQuest->IsActive())
		{
			continue;
		}

		QuestStatus status = bot->GetQuestStatus(itr->second);

		if (status == QUEST_STATUS_NONE)                    // For all other cases the mark is handled either at some place else, or with involved-relations already
		{
			if (NeedQuestRewardValue::ShouldAutonomousBotSkipQuest(bot, pQuest))
				continue;

			if (bot->CanSeeStartQuest(pQuest))
			{
				if (bot->SatisfyQuestLevel(pQuest, false))
				{
					int32 lowLevelDiff = sWorld.getConfig(CONFIG_INT32_QUEST_LOW_LEVEL_HIDE_DIFF);
					if ((pQuest->IsAutoComplete() && (!pQuest->IsRepeatable() || bot->CanCompleteRepeatableQuest(pQuest))) ||
						(pQuest->IsRepeatable() && bot->getQuestStatusMap()[itr->second].m_rewarded && bot->CanCompleteRepeatableQuest(pQuest)))
					{
						dialogStatusNew = DIALOG_STATUS_REWARD_REP;
					}
                    else if (lowLevelDiff < 0 || bot->GetLevel() <= bot->GetQuestLevelForPlayer(pQuest) + uint32(lowLevelDiff) || pQuest->GetRequiredClasses())
					{
						dialogStatusNew = DIALOG_STATUS_AVAILABLE;
					}
					else
					{
#ifndef MANGOSBOT_TWO
						dialogStatusNew = DIALOG_STATUS_CHAT;
#else
						dialogStatusNew = DIALOG_STATUS_LOW_LEVEL_AVAILABLE;
#endif
					}
				}
				else
				{
					dialogStatusNew = DIALOG_STATUS_UNAVAILABLE;
				}
			}
		}

		if (dialogStatusNew > dialogStatus)
		{
			dialogStatus = dialogStatusNew;
		}
	}

	return dialogStatus;
}

bool CanAcceptQuestValue::CanAcceptAutoCompleteQuest(Player* bot, int32 questgiver)
{
	QuestRelationsMapBounds rbounds;

	if (questgiver > 0)
		rbounds = sObjectMgr.GetCreatureQuestRelationsMapBounds(questgiver);
	else
		rbounds = sObjectMgr.GetGOQuestRelationsMapBounds(questgiver * -1);

	for (QuestRelationsMap::const_iterator itr = rbounds.first; itr != rbounds.second; ++itr)
	{
		Quest const* pQuest = sObjectMgr.GetQuestTemplate(itr->second);

		if (!pQuest || !pQuest->IsActive() || !pQuest->IsAutoComplete())
			continue;

		if (bot->GetQuestStatus(itr->second) != QUEST_STATUS_NONE)
			continue;

		if (bot->CanRewardQuest(pQuest, false))
			continue;

		if (pQuest->IsRepeatable() && bot->getQuestStatusMap()[itr->second].m_rewarded)
			continue;

		if (bot->CanSeeStartQuest(pQuest) && bot->SatisfyQuestLevel(pQuest, false))
			return true;
	}

	return false;
}


bool NeedQuestRewardValue::IsClassicRaidAttunementQuest(uint32 questId)
{
    switch (questId)
    {
    // Molten Core & Blackwing Lair
    case 7848: // Attunement to the Core
    case 7761: // Blackhand's Command
    // Onyxia Alliance chain
    case 4182: case 4183: case 4184: case 4185: case 4186:
    case 4223: case 4224: case 4241: case 4242: case 4264:
    case 4282: case 4322: case 6402: case 6403: case 6501: case 6502:
    // Onyxia Horde chain
    case 4903: case 4941: case 4974: case 6566: case 6567: case 6601: case 6602:
    // Naxxramas
    case 9121: case 9122: case 9123: case 9378:
        return true;
    default:
        return false;
    }
}

bool NeedQuestRewardValue::IsClassicTimelessMilestoneQuest(uint32 questId)
{
    switch (questId)
    {
    case 778:  // This Is Going to Be Hard -> Nifty Stopwatch (2820)
    case 2770: // Gahz'rilla -> Carrot on a Stick (11122)
    case 3962: // It's Dangerous to Go Alone -> Linken's Boomerang (11905)
    case 7862: // Job Opening: Guard Captain of Revantusk Village -> Rune of the Guard Captain (19120)
    case 4974: // For The Horde! -> Blackhand's Breadth / Eye of the Beast / Mark of Tyranny
    case 5102: // General Drakkisath's Demise -> Blackhand's Breadth / Eye of the Beast / Mark of Tyranny
    case 5384: // Kirtonos the Herald -> Mirah's Song / Penelope's Rose
    case 5944: // In Dreams -> Mark of Fordring / Ornate Adamantium Breastplate / Shroud of the Exile
        return true;
    default:
        return false;
    }
}

QuestMilestoneEval NeedQuestRewardValue::EvaluateQuestMilestone(Player* bot, Quest const* quest)
{
    QuestMilestoneEval eval;
    if (!bot || !quest || !bot->GetPlayerbotAI())
        return eval;

    uint32 const questId = quest->GetQuestId();

    // Classic raid attunements always converge at 100% priority & drop protection.
    if (IsClassicRaidAttunementQuest(questId))
    {
        eval.isMilestone = true;
        eval.isGlobalPriority = true;
        eval.protectFromDrop = true;
        return eval;
    }

    auto getEquippedSlotWeight = [bot](ItemPrototype const* proto) -> uint32
    {
        uint16 dest = 0;
        if (RandomPlayerbotMgr::CanEquipUnseenItem(bot, NULL_SLOT, dest, proto->ItemId) != EQUIP_ERR_OK)
            return 0;

        uint8 const defaultSlot = dest & 0xFF;
        uint8 const bestSlot = ItemUsageValue::SelectBestDualEquipSlot(bot, proto, defaultSlot);
        Item* oldItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bestSlot);
        uint32 oldW = oldItem ? sRandomItemMgr.ItemStatWeight(bot, oldItem) : 0;

        if (proto->InventoryType == INVTYPE_2HWEAPON && bestSlot == EQUIPMENT_SLOT_MAINHAND)
        {
            if (Item* curOh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND))
            {
                if (!ItemUsageValue::IsZeroStatNoveltyHoldable(curOh->GetProto(), curOh->GetItemRandomPropertyId()))
                    oldW += sRandomItemMgr.ItemStatWeight(bot, curOh);
            }
        }
        return oldW;
    };

    bool hasTimelessUtility = false;
    bool hasMeaningfulEquip = false;
    bool hasRareWeaponOrTrinket = false;
    bool hasRareArmor = false;
    bool hasUncommonWeapon = false;
    uint32 bestQuality = 0;
    uint32 bestItemLevel = 0;

    auto inspectRewardItem = [&](uint32 itemId)
    {
        if (!itemId)
            return;

        // Timeless utility trinkets (Nifty Stopwatch, Carrot on a Stick, Linken's Boomerang)
        if ((itemId == 2820 || itemId == 11122 || itemId == 11905) && !bot->HasItemCount(itemId, 1, true))
            hasTimelessUtility = true;

        ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);
        if (!proto || (proto->Class != ITEM_CLASS_WEAPON && proto->Class != ITEM_CLASS_ARMOR))
            return;

        ItemQualifier q(itemId);
        if (ItemUsageValue::QueryItemUsageForEquip(q, bot) != ItemUsage::ITEM_USAGE_EQUIP)
            return;

        uint32 const newW = sRandomItemMgr.ItemStatWeight(bot, q);
        uint32 const oldW = getEquippedSlotWeight(proto);

        // Require a meaningful upgrade (+15% stat weight or filling an empty/0-weight slot)
        bool const meaningful = (oldW == 0 && newW > 0) || (newW > oldW && (uint64(newW) * 100ULL >= uint64(oldW) * 115ULL));
        if (!meaningful)
            return;

        hasMeaningfulEquip = true;
        if (proto->Quality > bestQuality)
            bestQuality = proto->Quality;
        if (proto->ItemLevel > bestItemLevel)
            bestItemLevel = proto->ItemLevel;

        bool const isWeaponOrTrinket = (proto->Class == ITEM_CLASS_WEAPON || proto->InventoryType == INVTYPE_TRINKET);
        if (proto->Quality >= ITEM_QUALITY_RARE)
        {
            if (isWeaponOrTrinket)
                hasRareWeaponOrTrinket = true;
            else
                hasRareArmor = true;
        }
        else if (proto->Quality >= ITEM_QUALITY_UNCOMMON && proto->Class == ITEM_CLASS_WEAPON)
        {
            hasUncommonWeapon = true;
        }
    };

    for (uint8 i = 0; i < quest->GetRewItemsCount(); ++i)
        inspectRewardItem(quest->RewItemId[i]);
    for (uint8 i = 0; i < quest->GetRewChoiceItemsCount(); ++i)
        inspectRewardItem(quest->RewChoiceItemId[i]);

    // Timeless Classic milestones (Carrot on a Stick, Nifty Stopwatch, Rune of the Guard Captain, Blackhand's Breadth, Mirah's Song, In Dreams)
    if (IsClassicTimelessMilestoneQuest(questId) && (hasMeaningfulEquip || hasTimelessUtility))
    {
        eval.isMilestone = true;
        eval.isGlobalPriority = true;
        eval.protectFromDrop = true;
        return eval;
    }

    if (!hasMeaningfulEquip)
        return eval;

    uint32 const botLevel = bot->GetLevel();

    // Level 55+ Pre-BiS convergence: 100% affinity for Rare+ meaningful upgrades
    if (botLevel >= 55)
    {
        if (bestQuality >= ITEM_QUALITY_RARE && bestItemLevel >= 52)
        {
            eval.isMilestone = true;
            eval.isGlobalPriority = true;
            eval.protectFromDrop = true;
        }
        return eval;
    }

    // Leveling (< 55): hard outlevel cutoff so bots stop pursuing stale items once they graduate past a bracket
    int32 const qLvl = (quest->GetQuestLevel() > 0) ? static_cast<int32>(quest->GetQuestLevel()) : static_cast<int32>(quest->GetMinLevel());
    int32 const maxOverlevel = hasRareWeaponOrTrinket ? 7 : 5;
    if (qLvl > 0 && static_cast<int32>(botLevel) > qLvl + maxOverlevel)
        return eval;
    if (bestItemLevel + 12 < botLevel)
        return eval;

    // Deterministic per-(botGuid, questId) SplitMix64 affinity roll prevents clone-army bot trains while leveling
    uint64 z = (static_cast<uint64>(bot->GetGUIDLow()) << 32) ^ static_cast<uint64>(questId);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    uint32 const affinityRoll = static_cast<uint32>((z ^ (z >> 31)) % 100ULL);

    if (hasRareWeaponOrTrinket && affinityRoll < 50)
    {
        eval.isMilestone = true;
        eval.partitionShift = 2;
        eval.protectFromDrop = true;
    }
    else if ((hasRareArmor || hasUncommonWeapon) && affinityRoll < 35)
    {
        eval.isMilestone = true;
        eval.partitionShift = 1;
        eval.protectFromDrop = true;
    }

    return eval;
}

bool NeedQuestRewardValue::Calculate()
{
    uint32 questId = stoi(getQualifier());
    Quest const* pQuest = sObjectMgr.GetQuestTemplate(questId);
    if (!pQuest)
        return false;

    if (ShouldAutonomousBotSkipQuest(bot, pQuest))
        return false;

    if (pQuest->GetRequiredClasses()) //Always try to do class quests.
        return true;

    if (sPlayerbotAIConfig.smartQuestMilestones)
        return EvaluateQuestMilestone(bot, pQuest).isMilestone;

    for (uint8 i = 0; i < pQuest->GetRewChoiceItemsCount(); ++i)
    {
        ItemUsage usage = AI_VALUE2_LAZY(ItemUsage, "item usage", pQuest->RewChoiceItemId[i]);
        if (usage == ItemUsage::ITEM_USAGE_EQUIP || usage == ItemUsage::ITEM_USAGE_BAD_EQUIP)
            return true;
    }

    return false;
}

bool NeedQuestRewardValue::ShouldAutonomousBotSkipQuest(Player const* bot, Quest const* quest)
{
    if ((!sPlayerbotAIConfig.safeTravelAndGraduation && !sPlayerbotAIConfig.avoidOppositeFactionHomeZones) || !bot || !quest)
        return false;

    PlayerbotAI* botAi = bot->GetPlayerbotAI();
    if (!botAi || bot->isRealPlayer() || botAi->HasRealPlayerMaster())
        return false;

    uint32 const qId = quest->GetQuestId();
    if (IsClassicRaidAttunementQuest(qId))
        return false;

    uint32 const botLvl = bot->GetLevel();

    // Skip quests targeting an opposite-faction overworld home zone below level 40 (e.g. Neutral Ratchet Goblin
    // quests sending Alliance lvl 14-26 bots across Crossroads / Camp Taurajo in The Barrens). Dungeon ZoneOrSort
    // IDs (RFK 1717, WC 718, SFK 209, Deadmines 1581, Stockade 717) are non-home-zone IDs and remain untouched.
    if (sPlayerbotAIConfig.avoidOppositeFactionHomeZones && botLvl < 40)
    {
        int32 const zoneOrSort = quest->GetZoneOrSort();
        if (zoneOrSort > 0 && TravelMgr::IsOppositeFactionHomeZone(static_cast<uint32>(zoneOrSort), bot->GetTeam()))
            return true;
    }

    if (!sPlayerbotAIConfig.safeTravelAndGraduation)
        return false;

    // 1. Defer deep-Orange / Red quests (QuestLevel >= botLevel + 4) until the bot levels up into range
    //    (e.g. Lvl-30 Brutal Armor offered at MinLevel 20 -> wait until Lvl 27+; Lvl-40 Whirlwind Weapon at Lvl 37+).
    int32 const qLvl = quest->GetQuestLevel();
    if (qLvl > 0 && botLvl < 57 && static_cast<uint32>(qLvl) >= botLvl + 4u)
        return true;

#ifdef MANGOSBOT_ZERO
    // 2. Uncompletable Classic scripted RP / Lockpicking / Pickpocketing / invisible-manifestation traps (0% bot completion).
    switch (qId)
    {
        // Mage: Mirror Lake water-elemental RP & invisible Rift Spawn / Manifestation scroll quests in Stormwind
        case 1860: case 1861:
        case 1919: case 1920: case 1921:
        case 1959: case 1960: case 1961:
        // Warlock: The Orb of Soran'ruk multi-continent BFD + Southern Barrens trap (0% autonomous completion)
        case 1738: case 1739: case 1740:
        // Rogue: Pickpocket / Lockpicking / /salute flare / Polly / Touch of Zanzil curse chains
        case 1885: case 1886: case 1898: case 1899:
        case 1998: case 1999:
        case 2281: case 2282:
        case 2359: case 2360: case 2607: case 2608: case 2609:
        case 2381: case 2382:
        case 2458: case 2460: case 2478: case 2479: case 2480:
        case 6701: case 8249:
            return true;
        default:
            break;
    }

    // 3. Pure class spell / totem / pet / stance / form unlock chains already granted automatically by AutoLearnQuestSpells.
    if (sPlayerbotAIConfig.autoLearnQuestSpells)
    {
        // Hunter: Taming the Beast / Training the Beast (1515 & pet skills auto-learned at lvl 10)
        if ((qId >= 6061 && qId <= 6089) || (qId >= 6101 && qId <= 6103))
            return true;

        // Shaman: Call of Earth / Fire / Water / Air (all 4 totem items & spells auto-granted)
        if ((qId >= 1516 && qId <= 1536) || qId == 63 || qId == 100 || qId == 220 || qId == 2983 || qId == 2984)
            return true;

        // Druid: Bear Form / Cure Poison / Aquatic Form (forms &Cure Poison auto-learned)
        if ((qId >= 5921 && qId <= 5932) || qId == 6001 || qId == 6002 ||
            (qId >= 6121 && qId <= 6130) || (qId >= 26 && qId <= 30) || qId == 272 || qId == 5061)
            return true;

        // Warrior: Defensive Stance (lvl 10) & Berserker Stance / The Affray (lvl 30) — keeps Brutal/Whirlwind gear chains!
        if (qId == 1498 || qId == 1502 || qId == 1503 ||
            (qId >= 1638 && qId <= 1640) || (qId >= 1665 && qId <= 1667) ||
            (qId >= 1678 && qId <= 1681) || qId == 1683 || qId == 1684 ||
            (qId >= 1818 && qId <= 1822) || qId == 1718 || qId == 1719)
            return true;

        // Warlock: Imp / Voidwalker / Succubus / Felhunter summoning chains — keeps Soran'ruk/Bloodrobe/Orahil gear chains!
        if (qId == 1598 || qId == 1599 || qId == 1470 || qId == 1471 || qId == 1472 || qId == 1473 ||
            qId == 1476 || qId == 1478 || qId == 1501 || qId == 1504 || qId == 1506 ||
            (qId >= 1507 && qId <= 1513) || qId == 1515 || qId == 1685 || qId == 1688 || qId == 1689 ||
            qId == 1715 || qId == 1717 || qId == 1758 || qId == 1795 || qId == 1796 || qId == 1798 ||
            (qId >= 1801 && qId <= 1806) || (qId >= 4736 && qId <= 4739))
            return true;

        // Paladin: Tome of Divinity (Redemption 7328 auto-learned) — keeps Verigan's Fist / Tome of Valor!
        if ((qId >= 1641 && qId <= 1648) || (qId >= 1780 && qId <= 1790) || (qId >= 2997 && qId <= 3000))
            return true;

        // Generic NextQuestInChain check (<= 8 hops) for class chains ending solely in an already-known spell
        if (quest->GetRequiredClasses() != 0)
        {
            auto knowsTaughtSpell = [bot](uint32 spellId) -> bool
            {
                if (!spellId)
                    return false;
                if (bot->HasSpell(spellId))
                    return true;
                if (SpellEntry const* sp = sServerFacade.LookupSpellInfo(spellId))
                {
                    for (int j = 0; j < MAX_EFFECT_INDEX; ++j)
                    {
                        if (sp->Effect[j] == SPELL_EFFECT_LEARN_SPELL && sp->EffectTriggerSpell[j] && bot->HasSpell(sp->EffectTriggerSpell[j]))
                            return true;
                    }
                }
                return false;
            };

            Quest const* cur = quest;
            for (uint8 hop = 0; hop < 8 && cur; ++hop)
            {
                bool hasEquippableReward = false;
                for (uint8 i = 0; i < cur->GetRewItemsCount(); ++i)
                {
                    if (ItemPrototype const* p = sObjectMgr.GetItemPrototype(cur->RewItemId[i]))
                        if (p->Class == ITEM_CLASS_WEAPON || p->Class == ITEM_CLASS_ARMOR)
                            hasEquippableReward = true;
                }
                for (uint8 i = 0; i < cur->GetRewChoiceItemsCount(); ++i)
                {
                    if (ItemPrototype const* p = sObjectMgr.GetItemPrototype(cur->RewChoiceItemId[i]))
                        if (p->Class == ITEM_CLASS_WEAPON || p->Class == ITEM_CLASS_ARMOR)
                            hasEquippableReward = true;
                }
                if (hasEquippableReward)
                    break;

                uint32 const rewSp = cur->GetRewSpell();
                uint32 const rewCast = cur->GetRewSpellCast();
                if ((rewSp && knowsTaughtSpell(rewSp)) || (rewCast && knowsTaughtSpell(rewCast)))
                    return true;

                uint32 const nextId = cur->GetNextQuestInChain();
                if (!nextId || nextId == cur->GetQuestId())
                    break;
                cur = sObjectMgr.GetQuestTemplate(nextId);
            }
        }
    }
#endif

    return false;
}

bool NeedQuestObjectiveValue::CanGetItemSomewhere(const uint32 itemId, const uint32 reqCount, Player* bot)
{
    if (!GAI_VALUE2(std::list<int32>, "item drop list", itemId).empty()) //Can get it from drop.
        return true;

    if (GAI_VALUE2(std::list<int32>, "item vendor list", itemId).empty()) //Can not get it from vendor.
        return true;

    ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);

    if (!proto)
        return true;

    if (bot->GetMoney() > proto->BuyPrice * reqCount) //Bot has money to buy item from vendor.
        return true;

	return false;
}

bool NeedQuestObjectiveValue::Calculate()
{
	uint32 questId = getMultiQualifierInt(getQualifier(),0,",");
	if (!bot->IsActiveQuest(questId))
		return false;

	QuestStatusData& questStatus = bot->getQuestStatusMap().at(questId);

	if (getQualifier().find("reward") != std::string::npos)
    {
        return !questStatus.m_rewarded; //Still need the reward
    }

	if (questStatus.m_status != QUEST_STATUS_INCOMPLETE)
		return false;

	if (getQualifier().find(",") == std::string::npos) //Status of entire quest.
		return true;

#ifdef MANGOSBOT_TWO        
		switch (questId) {
		case 12687: //Into the Realm of Shadows
			return true; //No objectives for this quest.
		}
#endif

	Quest const* pQuest = sObjectMgr.GetQuestTemplate(questId);

	uint32 objective = getMultiQualifierInt(getQualifier(), 1, ",");

	uint32  reqCount = pQuest->ReqItemCount[objective];
	uint32  hasCount = questStatus.m_itemcount[objective];

	bool needItems = false;
    bool needCreatures = false;

	if (reqCount && hasCount < reqCount)
	{
		uint32 itemId = pQuest->ReqItemId[objective];

        if (CanGetItemSomewhere(itemId, reqCount, bot))
            needItems = true;
	}

	reqCount = pQuest->ReqCreatureOrGOCount[objective];
	hasCount = questStatus.m_creatureOrGOcount[objective];

	if (reqCount && hasCount < reqCount)
        needCreatures = true;

	return needItems || needCreatures;
}

bool CanUseItemOn::CanUse(PlayerbotAI* ai, uint32 itemId, GuidPosition const& guidP)
{
	Player* bot = ai ? ai->GetBot() : nullptr;
	if (!bot || !guidP)
		return false;

	Unit* unit = nullptr;
	GameObject* gameObject = nullptr;

	switch (itemId)
    {
        case 17117:                                                                                                                 //Rat Catcher's Flute
            return guidP.IsCreature() && guidP.GetEntry() == 13016;                                                                 //Deeprun Rat
        case 52566:                                                                                                                 //Motivate-a-Tron (currently broken?)
            return guidP.IsCreature() && guidP.GetEntry() == 39623;                                                                 //Gnome Citizen
        case 38607:                                                                                                                 //Battle-worn Sword
            return guidP.IsGameObject() && (std::find(RUNEFORGES.begin(), RUNEFORGES.end(), guidP.GetEntry()) != RUNEFORGES.end()); //Runeforge
        case 39253:                                                                                                                 //Gift of the Harester
            return guidP.IsCreature() && guidP.GetEntry() == 28819;                                                                 //Scarlet Miner
        case 39645:                                                                                                                 //Makeshift Cover
            return guidP.IsCreature() && guidP.GetEntry() == 28936;                                                                 //Scarlet Commander
            /*        case 39700:                                                                                                                 //Horn of the Frostbrood
        
			switch (AI_VALUE(TravelTarget*, "travel target")->GetEntry())
            case 29102: //HearthglenCrusader
            case 29103: //Tirisfal Crusader
            case 29104: //Scarlet Ballista
		
            return !AI_VALUE2(bool, "trigger active", "in vehicle") && AI_VALUE2(bool, "need quest objective", "12779"); //Mount up!
		*/
    }

	if (guidP.IsUnit())
		unit = guidP.GetUnit(bot->GetInstanceId());
	else if (guidP.IsGameObject())
		gameObject = guidP.GetGameObject(bot->GetInstanceId());

	ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);

	if (!proto)
		return false;

	bool tryRandomCast = !urand(0, 20);

	uint32 spellId = proto->Spells[0].SpellId;
	if (spellId)
	{
		SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellId);

		if (unit)
		{
			if (spellInfo->Effect[0] == SPELL_EFFECT_DUMMY && spellInfo->Id == 19938)  // Awaken Lazy Peon (hardcoded in core!)
			{
				// 17743 = Lazy Peon Sleep | 10556 = Lazy Peon
				if (!unit->HasAura(17743) || unit->GetEntry() != 10556)
					return false;

				return true;
			}

			if (ai->CanCastSpell(spellId, unit, 0, false, nullptr, true))
			{
				if (CanUseItemOn::IsQuestItemForEntry(ai, itemId, (int32)guidP.GetEntry()))
					return true;

				return tryRandomCast;
			}
		}
		else if (gameObject)
		{
			if (ai->CanCastSpell(spellId, gameObject, 0, false, true))
				return tryRandomCast;
		}
	}

	return false;
}

bool CanUseItemOn::Calculate()
{
	uint32 itemId = getMultiQualifierInt(getQualifier(), 0, ",");
	std::string guidPString = getMultiQualifierStr(getQualifier(), 1, ",");
	GuidPosition guidP(guidPString);

	return CanUse(ai, itemId, guidP);
};

bool HasNearbyQuestTakerValue::Calculate()
{
	std::list<ObjectGuid> possibleTargets = AI_VALUE(std::list<ObjectGuid>, "possible rpg targets");

	int32 travelEntry = AI_VALUE(TravelTarget*, "travel target")->GetEntry();
	
	for (auto& target : possibleTargets)
	{
		if (target.GetEntry() == travelEntry)
			continue;

		if(AI_VALUE2(bool, "can turn in quest npc", target.GetEntry()))
			return true;
	}

	std::list<ObjectGuid> possibleObjects = bot->GetMap()->IsDungeon() ? AI_VALUE(std::list<ObjectGuid>, "nearest game objects") : AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los");

	for (auto& target : possibleObjects)
	{
		if (target.GetEntry() == (travelEntry * -1))
			continue;

		if (AI_VALUE2(bool, "can turn in quest npc", target.GetEntry()))
			return true;
	}

	return false;
};