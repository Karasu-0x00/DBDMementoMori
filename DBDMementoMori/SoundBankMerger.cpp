#include "SoundBankMerger.h"






uint32_t SoundBankMerger::ReadNumber(const Bytes& data, size_t offset)
{
	uint32_t value = 0;
	if (offset + sizeof(value) <= data.size())
		std::memcpy(&value, data.data() + offset, sizeof(value));

	return value;
}

void SoundBankMerger::WriteNumber(Bytes& data, size_t offset, uint32_t value)
{
	std::memcpy(data.data() + offset, &value, sizeof(value));
}

void SoundBankMerger::AddNumber(Bytes& data, uint32_t value)
{
	const size_t offset = data.size();
	data.resize(offset + sizeof(value));
	WriteNumber(data, offset, value);
}

uint32_t SoundBankMerger::GetId(const Object& object)
{
	return ReadNumber(object.data, 0);
}

void SoundBankMerger::Keep(uint32_t id, Report& report)
{
	report.keptObjects++;
	report.keptId = id;
}




SoundBankMerger::Chunk* SoundBankMerger::FindChunk(Bank& bank, const char* tag)
{
	for (Chunk& chunk : bank.chunks)
	{
		if (chunk.tag == tag)
			return &chunk;
	}

	return nullptr;
}

const SoundBankMerger::Chunk* SoundBankMerger::FindChunk(const Bank& bank, const char* tag)
{
	return FindChunk(const_cast<Bank&>(bank), tag);
}

bool SoundBankMerger::ReadObjects(const Bytes& data, std::vector<Object>& outObjects)
{
	if (data.size() < 4)
		return false;

	const uint32_t count = ReadNumber(data, 0);
	size_t offset = 4;
	for (uint32_t index = 0; index < count; index++)
	{
		if (offset + 9 > data.size())
			return false;

		const size_t size = ReadNumber(data, offset + 1);
		if (size < 4 || offset + 5 + size > data.size())
			return false;

		Object object;
		object.type = data[offset];
		object.data.assign(data.begin() + offset + 5, data.begin() + offset + 5 + size);
		outObjects.push_back(std::move(object));
		offset += 5 + size;
	}

	return offset == data.size();
}

SoundBankMerger::Bytes SoundBankMerger::WriteObjects(const std::vector<Object>& objects)
{
	size_t size = 4;
	for (const Object& object : objects)
		size += 5 + object.data.size();

	Bytes data;
	data.reserve(size);
	AddNumber(data, static_cast<uint32_t>(objects.size()));
	for (const Object& object : objects)
	{
		data.push_back(object.type);
		AddNumber(data, static_cast<uint32_t>(object.data.size()));
		data.insert(data.end(), object.data.begin(), object.data.end());
	}

	return data;
}




/* An event: its ID, the number of actions (7 bits per byte, the highest bit says that another byte follows), the actions' IDs. */
bool SoundBankMerger::ReadActions(const Object& event, std::vector<uint32_t>& outActions)
{
	size_t offset = 4;
	uint32_t count = 0;
	uint8_t part = 0x80;
	while ((part & 0x80) != 0)
	{
		if (offset >= event.data.size())
			return false;

		part = event.data[offset++];
		count = (count << 7) | (part & 0x7F);
	}

	if (offset + 4 * static_cast<size_t>(count) != event.data.size())
		return false;

	for (uint32_t index = 0; index < count; index++)
		outActions.push_back(ReadNumber(event.data, offset + 4 * static_cast<size_t>(index)));

	return true;
}

void SoundBankMerger::WriteActions(Object& event, const std::vector<uint32_t>& actions)
{
	Bytes parts;
	uint32_t count = static_cast<uint32_t>(actions.size());
	do
	{
		parts.push_back(static_cast<uint8_t>((count & 0x7F) | (parts.empty() ? 0 : 0x80)));
		count >>= 7;
	}
	while (count != 0);

	event.data.resize(4);
	event.data.insert(event.data.end(), parts.rbegin(), parts.rend());
	for (uint32_t action : actions)
		AddNumber(event.data, action);
}

/*
	Every sound, container and mixer starts with its effects and metadata, and right after them come two IDs: the bus it
	plays on and the object it belongs to. This is where they are, 0 for an object that has none.
*/
size_t SoundBankMerger::FindParents(const Object& object)
{
	size_t offset = 4;
	if (object.type == TypeSound)
	{
		/* The plug-in, how it streams, the recording, its size, flags. A plug-in that makes its own sound has settings of its own. */
		const uint32_t plugin = ReadNumber(object.data, offset);
		offset += 14;
		if ((plugin & 0x0F) == 2)
			offset += 4 + static_cast<size_t>(ReadNumber(object.data, offset));
	}
	else if (object.type != TypeRandomContainer && object.type != TypeSwitchContainer && object.type != TypeMixer && object.type != TypeBlendContainer)
	{
		return 0;
	}

	if (offset + 2 > object.data.size())
		return 0;

	const size_t effectCount = object.data[offset + 1];
	offset += 2 + (effectCount == 0 ? 0 : 1 + 7 * effectCount);
	if (offset + 2 > object.data.size())
		return 0;

	offset += 2 + 6 * static_cast<size_t>(object.data[offset + 1]) + 1;
	return offset + 8 > object.data.size() ? 0 : offset;
}

uint32_t SoundBankMerger::GetParent(const Object& object)
{
	const size_t offset = FindParents(object);
	return offset == 0 ? 0 : ReadNumber(object.data, offset + 4);
}

void SoundBankMerger::SetParent(Object& object, uint32_t parentId)
{
	const size_t offset = FindParents(object);
	if (offset != 0)
		WriteNumber(object.data, offset + 4, parentId);
}

/* A container names a child in up to four lists. IDs are hashes, so nothing else in it looks like one. */
void SoundBankMerger::ReplaceId(Object& object, uint32_t id, uint32_t newId)
{
	for (size_t offset = 4; offset + 4 <= object.data.size(); offset++)
	{
		if (ReadNumber(object.data, offset) == id)
			WriteNumber(object.data, offset, newId);
	}
}

/* A mixer ends with its children: how many, then their IDs. What comes before has no fixed size, so this looks from the end. */
bool SoundBankMerger::ReadChildren(const Object& mixer, const ObjectMap& objects, size_t& outOffset, std::vector<uint32_t>& outChildren)
{
	const size_t size = mixer.data.size();
	for (size_t count = 0; 4 * count + 8 <= size; count++)
	{
		const size_t offset = size - 4 * count - 4;
		if (ReadNumber(mixer.data, offset) == count)
		{
			outOffset = offset;
			std::reverse(outChildren.begin(), outChildren.end());
			return true;
		}

		const uint32_t childId = ReadNumber(mixer.data, offset);
		if (objects.find(childId) == objects.end())
			break;

		outChildren.push_back(childId);
	}

	return false;
}

/* Only the ones that say themselves that they belong to this mixer: a mod may have put a sound of the game into a container. */
void SoundBankMerger::AddChildren(Object& mixer, const Object& otherMixer, const ObjectMap& objects)
{
	size_t offset = 0;
	size_t otherOffset = 0;
	std::vector<uint32_t> candidates;
	std::vector<uint32_t> otherCandidates;
	if (ReadChildren(mixer, objects, offset, candidates) == false || ReadChildren(otherMixer, objects, otherOffset, otherCandidates) == false)
		return;

	std::vector<uint32_t> children;
	candidates.insert(candidates.end(), otherCandidates.begin(), otherCandidates.end());
	for (uint32_t candidate : candidates)
	{
		if (GetParent(*objects.at(candidate)) == GetId(mixer) && std::find(children.begin(), children.end(), candidate) == children.end())
			children.push_back(candidate);
	}

	mixer.data.resize(offset);
	AddNumber(mixer.data, static_cast<uint32_t>(children.size()));
	for (uint32_t child : children)
		AddNumber(mixer.data, child);
}

/* While the game reads an object it looks for its children, so they have to come first. Everything else keeps its place. */
void SoundBankMerger::SortObjects(std::vector<Object>& objects)
{
	std::map<uint32_t, std::vector<size_t>> children;
	for (size_t index = 0; index < objects.size(); index++)
	{
		const uint32_t parentId = GetParent(objects[index]);
		if (parentId != 0)
			children[parentId].push_back(index);
	}

	std::vector<size_t> order;
	std::vector<bool> isPlaced(objects.size(), false);
	std::vector<std::pair<size_t, bool>> open;  /* An object, and whether its children are placed already. */
	for (size_t index = 0; index < objects.size(); index++)
	{
		open.emplace_back(index, false);
		while (open.empty() == false)
		{
			const std::pair<size_t, bool> next = open.back();
			open.pop_back();
			if (next.second)
			{
				order.push_back(next.first);
				continue;
			}

			if (isPlaced[next.first])
				continue;

			isPlaced[next.first] = true;
			open.emplace_back(next.first, true);
			const auto ownChildren = children.find(GetId(objects[next.first]));
			if (ownChildren == children.end())
				continue;

			for (auto child = ownChildren->second.rbegin(); child != ownChildren->second.rend(); ++child)
				open.emplace_back(*child, false);
		}
	}

	std::vector<Object> sortedObjects;
	sortedObjects.reserve(objects.size());
	for (size_t index : order)
		sortedObjects.push_back(std::move(objects[index]));

	objects = std::move(sortedObjects);
}




/* Goes from an object up to the one that belongs to parentId. 0: there is none. */
uint32_t SoundBankMerger::FindOutermost(const ObjectMap& objects, uint32_t id, uint32_t parentId)
{
	for (size_t step = 0; step <= objects.size(); step++)
	{
		const auto object = objects.find(id);
		if (object == objects.end())
			return 0;

		const uint32_t nextId = GetParent(*object->second);
		if (nextId == parentId)
			return id;

		id = nextId;
	}

	return 0;
}

/*
	An earlier mod:  mixer > container A > the game's sound
	This mod:        mixer > container B > the game's sound
	Together:        mixer > container B > container A > the game's sound
	The game's action that played the sound plays container B then.
*/
bool SoundBankMerger::NestContainers(Bank& bank, std::vector<Object>& addonObjects, Report& report)
{
	ObjectMap objects;
	for (Object& object : bank.objects)
		objects[GetId(object)] = &object;

	ObjectMap newObjects;
	for (Object& addonObject : addonObjects)
	{
		if (objects.count(GetId(addonObject)) == 0)
			newObjects[GetId(addonObject)] = &addonObject;
	}

	std::set<uint32_t> nestedIds;
	std::set<uint32_t> sounds;
	for (Object& addonObject : addonObjects)
	{
		const uint32_t id = GetId(addonObject);
		const uint32_t containerId = GetParent(addonObject);
		const auto gameObject = bank.gameObjects.find(id);
		if (gameObject == bank.gameObjects.end() || newObjects.count(containerId) == 0)
			continue;

		const uint32_t gameParentId = GetParent(gameObject->second);
		const uint32_t otherContainerId = FindOutermost(objects, id, gameParentId);
		const uint32_t outermostId = FindOutermost(newObjects, containerId, gameParentId);
		if (otherContainerId == 0 || outermostId == 0 || nestedIds.insert(otherContainerId).second == false)
		{
			report.error = "it changes object " + std::to_string(id) + " in a way that doesn't go together with a mod before it";
			return false;
		}

		ReplaceId(*newObjects[containerId], id, otherContainerId);
		SetParent(*objects[otherContainerId], containerId);
		SetParent(addonObject, GetParent(*objects[id]));
		sounds.insert(id);

		/* A mixer's list is made anew later on. */
		const auto gameParent = objects.find(gameParentId);
		if (gameParent != objects.end() && gameParent->second->type != TypeMixer)
			ReplaceId(*gameParent->second, otherContainerId, outermostId);
	}

	for (const Object& addonObject : addonObjects)
	{
		const auto gameObject = bank.gameObjects.find(GetId(addonObject));
		if (addonObject.type == TypeAction && gameObject != bank.gameObjects.end() && sounds.count(ReadNumber(gameObject->second.data, ActionTargetOffset)) != 0)
			objects[GetId(addonObject)]->data = addonObject.data;
	}

	return true;
}




/* A list of the Init bank: how many entries, then the entries. The last number of an entry's header says how many lines of 12 bytes follow. */
bool SoundBankMerger::ReadGroups(const Bytes& data, size_t& offset, size_t headerSize, size_t entrySize, std::vector<Group>& outGroups)
{
	if (offset + 4 > data.size())
		return false;

	const uint32_t count = ReadNumber(data, offset);
	offset += 4;
	for (uint32_t index = 0; index < count; index++)
	{
		if (offset + headerSize > data.size())
			return false;

		const size_t size = headerSize + (entrySize == 0 ? 0 : entrySize * static_cast<size_t>(ReadNumber(data, offset + headerSize - 4)));
		if (offset + size > data.size())
			return false;

		outGroups.emplace_back(ReadNumber(data, offset), Bytes(data.begin() + offset, data.begin() + offset + size));
		offset += size;
	}

	return true;
}

bool SoundBankMerger::ReadSettings(const Bytes& data, Settings& outSettings)
{
	if (data.size() < 8)
		return false;

	size_t offset = 8;
	outSettings.header.assign(data.begin(), data.begin() + offset);
	if (ReadGroups(data, offset, 12, 12, outSettings.stateGroups) == false ||
		ReadGroups(data, offset, 13, 12, outSettings.switchGroups) == false ||
		ReadGroups(data, offset, 21, 0, outSettings.parameters) == false)
		return false;

	outSettings.rest.assign(data.begin() + offset, data.end());
	return true;
}

SoundBankMerger::Bytes SoundBankMerger::WriteSettings(const Settings& settings)
{
	Bytes data = settings.header;
	for (const std::vector<Group>* groups : { &settings.stateGroups, &settings.switchGroups, &settings.parameters })
	{
		AddNumber(data, static_cast<uint32_t>(groups->size()));
		for (const Group& group : *groups)
			data.insert(data.end(), group.second.begin(), group.second.end());
	}

	data.insert(data.end(), settings.rest.begin(), settings.rest.end());
	return data;
}

void SoundBankMerger::AddGroups(Bank& bank, std::vector<Group>& groups, const std::vector<Group>& newGroups, Report& report)
{
	for (const Group& newGroup : newGroups)
	{
		const auto group = std::find_if(groups.begin(), groups.end(), [&](const Group& other) { return other.first == newGroup.first; });
		if (group != groups.end() && group->second == newGroup.second)
			continue;

		if (group == groups.end())
		{
			groups.push_back(newGroup);
			report.addedObjects++;
		}
		else if (bank.modIds.count(newGroup.first) != 0)
		{
			Keep(newGroup.first, report);
			continue;
		}
		else
		{
			group->second = newGroup.second;
			report.changedObjects++;
		}

		bank.modIds.insert(newGroup.first);
	}
}




bool SoundBankMerger::AddSettings(Bank& bank, const Bank& addon, Report& report)
{
	const Chunk* addonChunk = FindChunk(addon, "STMG");
	if (addonChunk == nullptr)
		return true;

	/* Wwise puts this chunk into Init.bnk only, so somebody has named the wrong file or the wrong section. */
	Chunk* chunk = FindChunk(bank, "STMG");
	if (chunk == nullptr)
	{
		report.error = "it is an Init bank, and the game's bank isn't";
		return false;
	}

	Settings settings;
	Settings addonSettings;
	if (ReadSettings(chunk->data, settings) == false || ReadSettings(addonChunk->data, addonSettings) == false)
	{
		report.error = "its groups and parameters can't be read";
		return false;
	}

	AddGroups(bank, settings.stateGroups, addonSettings.stateGroups, report);
	AddGroups(bank, settings.switchGroups, addonSettings.switchGroups, report);
	AddGroups(bank, settings.parameters, addonSettings.parameters, report);
	chunk->data = WriteSettings(settings);
	return true;
}

/* The bus of a new Wwise project is called "Master Audio Bus". The game has none with that name. */
void SoundBankMerger::ReplaceBuses(std::vector<Object>& addonObjects, const std::set<uint32_t>& busIds, Report& report)
{
	for (Object& addonObject : addonObjects)
	{
		const size_t offset = FindParents(addonObject);
		const uint32_t busId = offset == 0 ? 0 : ReadNumber(addonObject.data, offset);
		if (busId == 0 || busIds.count(busId) != 0 || busIds.count(SfxBusId) == 0)
			continue;

		WriteNumber(addonObject.data, offset, SfxBusId);
		report.movedObjects++;
	}
}

/* A changed object keeps its place. The new ones that the addon has before it go right before it, the last ones before the first event, new events to the end. */
bool SoundBankMerger::AddObjects(Bank& bank, const Bank& addon, const std::set<uint32_t>& busIds, Report& report)
{
	std::vector<Object> addonObjects = addon.objects;
	ReplaceBuses(addonObjects, busIds, report);
	if (NestContainers(bank, addonObjects, report) == false)
		return false;

	std::map<uint32_t, size_t> indexes;
	for (size_t index = 0; index < bank.objects.size(); index++)
		indexes[GetId(bank.objects[index])] = index;

	std::map<size_t, std::vector<Object>> newObjectsBefore;   /* By the place of the object they go before. */
	std::vector<Object> newObjects;
	std::vector<Object> newEvents;
	std::vector<Object> otherMixers;                          /* The version of each mixer that lost, its children still count. */

	for (const Object& addonObject : addonObjects)
	{
		const uint32_t id = GetId(addonObject);
		const auto found = indexes.find(id);
		if (found == indexes.end())
		{
			(addonObject.type == TypeEvent ? newEvents : newObjects).push_back(addonObject);
			report.addedObjects++;
			continue;
		}

		if (newObjects.empty() == false)
		{
			std::vector<Object>& objectsBefore = newObjectsBefore[found->second];
			objectsBefore.insert(objectsBefore.end(), newObjects.begin(), newObjects.end());
			newObjects.clear();
		}

		Object& object = bank.objects[found->second];
		if (object.type != addonObject.type)
		{
			report.error = "object " + std::to_string(id) + " is something else in the game's bank";
			return false;
		}

		const auto gameObject = bank.gameObjects.find(id);
		const bool isChangedByMod = gameObject != bank.gameObjects.end();
		if (object.data == addonObject.data || (isChangedByMod && gameObject->second.data == addonObject.data))
			continue;

		if (isChangedByMod == false)
			bank.gameObjects[id] = object;

		if (object.type == TypeEvent)
		{
			std::vector<uint32_t> actions;
			std::vector<uint32_t> otherActions;
			if (ReadActions(isChangedByMod ? object : addonObject, actions) == false || ReadActions(isChangedByMod ? addonObject : object, otherActions) == false)
			{
				report.error = "event " + std::to_string(id) + " can't be read";
				return false;
			}

			for (uint32_t action : otherActions)
			{
				if (std::find(actions.begin(), actions.end(), action) == actions.end())
					actions.push_back(action);
			}

			WriteActions(object, actions);
		}
		else if (object.type == TypeMixer)
		{
			otherMixers.push_back(isChangedByMod ? addonObject : object);
			if (isChangedByMod == false)
				object = addonObject;
		}
		else if (isChangedByMod)
		{
			Keep(id, report);
			continue;
		}
		else
		{
			object = addonObject;
		}

		report.changedObjects++;
	}

	size_t firstEvent = 0;
	while (firstEvent < bank.objects.size() && bank.objects[firstEvent].type != TypeEvent)
		firstEvent++;

	std::vector<Object>& lastObjects = newObjectsBefore[firstEvent];
	lastObjects.insert(lastObjects.begin(), newObjects.begin(), newObjects.end());

	std::vector<Object> objects;
	objects.reserve(bank.objects.size() + addonObjects.size());
	for (size_t index = 0; index <= bank.objects.size(); index++)
	{
		const auto objectsBefore = newObjectsBefore.find(index);
		if (objectsBefore != newObjectsBefore.end())
			objects.insert(objects.end(), objectsBefore->second.begin(), objectsBefore->second.end());

		if (index < bank.objects.size())
			objects.push_back(std::move(bank.objects[index]));
	}

	objects.insert(objects.end(), newEvents.begin(), newEvents.end());

	ObjectMap objectsById;
	for (Object& object : objects)
		objectsById[GetId(object)] = &object;

	for (const Object& otherMixer : otherMixers)
		AddChildren(*objectsById[GetId(otherMixer)], otherMixer, objectsById);

	SortObjects(objects);
	bank.objects = std::move(objects);
	return true;
}

bool SoundBankMerger::AddRecordings(Bank& bank, const Bank& addon, Report& report)
{
	const Chunk* addonIndex = FindChunk(addon, "DIDX");
	const Chunk* addonData = FindChunk(addon, "DATA");
	if (addonIndex == nullptr && addonData == nullptr)
		return true;

	if (addonIndex == nullptr || addonData == nullptr || addonIndex->data.size() % RecordingEntrySize != 0)
	{
		report.error = "its recordings can't be read";
		return false;
	}

	if (FindChunk(bank, "DIDX") == nullptr)
	{
		bank.chunks.insert(bank.chunks.begin() + 1, Chunk{ "DATA", {} });
		bank.chunks.insert(bank.chunks.begin() + 1, Chunk{ "DIDX", {} });
	}

	Bytes& index = FindChunk(bank, "DIDX")->data;
	Bytes& data = FindChunk(bank, "DATA")->data;
	for (size_t addonOffset = 0; addonOffset < addonIndex->data.size(); addonOffset += RecordingEntrySize)
	{
		const uint32_t id = ReadNumber(addonIndex->data, addonOffset);
		const size_t start = ReadNumber(addonIndex->data, addonOffset + 4);
		const size_t size = ReadNumber(addonIndex->data, addonOffset + 8);
		if (start + size > addonData->data.size())
		{
			report.error = "recording " + std::to_string(id) + " is cut off";
			return false;
		}

		size_t offset = 0;                     /* The list is sorted by ID. */
		while (offset < index.size() && ReadNumber(index, offset) < id)
			offset += RecordingEntrySize;

		const bool isKnown = offset < index.size() && ReadNumber(index, offset) == id;
		if (isKnown && ReadNumber(index, offset + 8) == size &&
			std::equal(addonData->data.begin() + start, addonData->data.begin() + start + size, data.begin() + ReadNumber(index, offset + 4)))
			continue;

		if (isKnown && bank.modIds.count(id) != 0)
		{
			Keep(id, report);
			continue;
		}

		while (data.size() % 16 != 0)
			data.push_back(0);

		if (isKnown == false)
			index.insert(index.begin() + offset, RecordingEntrySize, 0);

		WriteNumber(index, offset, id);
		WriteNumber(index, offset + 4, static_cast<uint32_t>(data.size()));
		WriteNumber(index, offset + 8, static_cast<uint32_t>(size));
		data.insert(data.end(), addonData->data.begin() + start, addonData->data.begin() + start + size);
		bank.modIds.insert(id);
		report.addedSounds++;
	}

	/* The recordings have to start at a multiple of 16 in the file. The game's own banks fill up the first chunk for that. */
	size_t dataOffset = 0;
	for (const Chunk& chunk : bank.chunks)
	{
		dataOffset += 8;
		if (chunk.tag == "DATA")
			break;

		dataOffset += chunk.data.size();
	}

	while (dataOffset % 16 != 0)
	{
		bank.chunks[0].data.push_back(0);
		dataOffset++;
	}

	return true;
}

/* One broken object, and the game plays nothing of the bank anymore. These are the mistakes that are easy to make. */
bool SoundBankMerger::CheckObjects(const Bank& bank, const Bank& addon, const std::set<uint32_t>& busIds, Report& report)
{
	std::map<uint32_t, const Object*> objects;
	for (const Object& object : bank.objects)
		objects[GetId(object)] = &object;

	for (const Object& addonObject : addon.objects)
	{
		const Object& object = *objects.at(GetId(addonObject));
		const std::string id = std::to_string(GetId(object));
		if (object.type == TypeEvent)
		{
			std::vector<uint32_t> actions;
			if (ReadActions(object, actions) == false)
			{
				report.error = "event " + id + " can't be read";
				return false;
			}

			for (uint32_t action : actions)
			{
				if (objects.count(action) == 0)
				{
					report.error = "event " + id + " has an action that is missing: " + std::to_string(action);
					return false;
				}
			}

			continue;
		}

		const size_t offset = FindParents(object);
		if (offset == 0)
			continue;

		const uint32_t busId = ReadNumber(object.data, offset);
		const uint32_t parentId = ReadNumber(object.data, offset + 4);

		if (busId != 0 && busIds.empty() == false && busIds.count(busId) == 0)
		{
			report.error = "object " + id + " plays on a bus that the game doesn't have: " + std::to_string(busId);
			return false;
		}

		if (parentId != 0 && objects.count(parentId) == 0)
		{
			report.error = "object " + id + " belongs to one that is missing: " + std::to_string(parentId);
			return false;
		}
	}

	return true;
}




bool SoundBankMerger::Read(const Bytes& data, Bank& outBank, std::string& outError)
{
	outBank = Bank();

	size_t offset = 0;
	while (offset + 8 <= data.size())
	{
		const size_t size = ReadNumber(data, offset + 4);
		if (offset + 8 + size > data.size())
			break;

		Chunk chunk;
		chunk.tag.assign(data.begin() + offset, data.begin() + offset + 4);
		chunk.data.assign(data.begin() + offset + 8, data.begin() + offset + 8 + size);
		outBank.chunks.push_back(std::move(chunk));
		offset += 8 + size;
	}

	if (outBank.chunks.empty() || outBank.chunks[0].tag != "BKHD" || outBank.chunks[0].data.size() < 8)
	{
		outError = "it isn't a sound bank";
		return false;
	}

	if (offset != data.size())
	{
		outError = "it is cut off or broken";
		return false;
	}

	outBank.version = ReadNumber(outBank.chunks[0].data, 0);
	outBank.id = ReadNumber(outBank.chunks[0].data, 4);

	Chunk* objectChunk = FindChunk(outBank, "HIRC");
	if (objectChunk != nullptr)
	{
		if (ReadObjects(objectChunk->data, outBank.objects) == false)
		{
			outError = "its objects can't be read";
			return false;
		}

		objectChunk->data.clear();
	}

	return true;
}

SoundBankMerger::Bytes SoundBankMerger::Write(const Bank& bank)
{
	const Bytes objects = WriteObjects(bank.objects);

	size_t size = objects.size();
	for (const Chunk& chunk : bank.chunks)
		size += 8 + chunk.data.size();

	Bytes data;
	data.reserve(size);
	for (const Chunk& chunk : bank.chunks)
	{
		const Bytes& chunkData = chunk.tag == "HIRC" ? objects : chunk.data;
		data.insert(data.end(), chunk.tag.begin(), chunk.tag.end());
		AddNumber(data, static_cast<uint32_t>(chunkData.size()));
		data.insert(data.end(), chunkData.begin(), chunkData.end());
	}

	return data;
}

std::set<uint32_t> SoundBankMerger::GetBusIds(const Bank& initBank)
{
	std::set<uint32_t> busIds;
	for (const Object& object : initBank.objects)
	{
		if (object.type == TypeBus || object.type == TypeAuxiliaryBus)
			busIds.insert(GetId(object));
	}

	return busIds;
}

std::set<uint32_t> SoundBankMerger::GetEventIds(const Bank& bank)
{
	std::set<uint32_t> eventIds;
	for (const Object& object : bank.objects)
	{
		if (object.type == TypeEvent)
			eventIds.insert(GetId(object));
	}

	return eventIds;
}

bool SoundBankMerger::IsInSwitch(const Bank& bank, const Object& object, int depth)
{
	if (object.type == TypeSwitchContainer)
		return true;

	if (object.type == TypeSound || depth >= DeepestContainer)
		return false;

	bool hasChildren = false;
	for (const Object& child : bank.objects)
	{
		if (GetParent(child) != GetId(object))
			continue;

		hasChildren = true;
		if (IsInSwitch(bank, child, depth + 1) == false)
			return false;
	}

	return hasChildren;
}

std::set<uint32_t> SoundBankMerger::GetUnconditionalEventIds(const Bank& bank)
{
	std::map<uint32_t, const Object*> objects;
	for (const Object& object : bank.objects)
		objects[GetId(object)] = &object;

	std::set<uint32_t> eventIds;
	for (const Object& object : bank.objects)
	{
		std::vector<uint32_t> actions;
		if (object.type != TypeEvent || ReadActions(object, actions) == false)
			continue;

		for (uint32_t actionId : actions)
		{
			/* Actions and sounds that aren't in this bank are the game's own. */
			const auto action = objects.find(actionId);
			if (action == objects.end() || action->second->type != TypeAction || action->second->data.size() < ActionTargetOffset + 4)
				continue;

			const auto target = objects.find(ReadNumber(action->second->data, ActionTargetOffset));
			if (target != objects.end() && IsInSwitch(bank, *target->second, 0) == false)
				eventIds.insert(GetId(object));
		}
	}

	return eventIds;
}

std::set<uint32_t> SoundBankMerger::GetStreamedIds(const Bank& bank)
{
	std::set<uint32_t> streamedIds;
	for (const Object& object : bank.objects)
	{
		if (object.type != TypeSound || object.data.size() < SoundPluginOffset + 9)
			continue;

		/* The lowest 4 bits of the plugin: 1 is a recording, anything else makes its sound by itself. */
		const bool isRecording = (ReadNumber(object.data, SoundPluginOffset) & 0xF) == 1;
		const bool isStreamed = object.data[SoundPluginOffset + 4] != 0;
		if (isRecording && isStreamed)
			streamedIds.insert(ReadNumber(object.data, SoundPluginOffset + 5));
	}

	return streamedIds;
}

bool SoundBankMerger::Add(Bank& bank, const Bank& addon, const std::set<uint32_t>& busIds, Report& outReport)
{
	outReport = Report();
	if (addon.version != bank.version)
	{
		outReport.error = "it has bank version " + std::to_string(addon.version) + ", the game needs " + std::to_string(bank.version) + " (Wwise 2021.1)";
		return false;
	}

	/* Everything is done on a copy, in case of a mistake. Not the recordings: they are most of the bank, and new ones only go to the end. */
	Bytes recordings;
	Chunk* recordingChunk = FindChunk(bank, "DATA");
	if (recordingChunk != nullptr)
		recordings.swap(recordingChunk->data);

	const size_t recordingSize = recordings.size();
	Bank result = bank;
	if (recordingChunk != nullptr)
		FindChunk(result, "DATA")->data.swap(recordings);

	if (addon.objects.empty() == false && FindChunk(result, "HIRC") == nullptr)
		result.chunks.push_back(Chunk{ "HIRC", {} });

	if (AddSettings(result, addon, outReport) && AddObjects(result, addon, busIds, outReport) && AddRecordings(result, addon, outReport) && CheckObjects(result, addon, busIds, outReport))
	{
		bank = std::move(result);
		return true;
	}

	if (recordingChunk != nullptr)
	{
		recordingChunk->data.swap(FindChunk(result, "DATA")->data);
		recordingChunk->data.resize(recordingSize);
	}

	return false;
}
