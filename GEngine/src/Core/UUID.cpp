#include"gepch.h"
#include"Core/UUID.h"
#include<random>
#include <unordered_map>

static std::unordered_map<GEngine::UUID, std::string> m_Map;

namespace GEngine
{

	// Asset preparation and ordinary scene authoring can allocate identities concurrently.
	static thread_local std::mt19937_64 s_Engine([] {
		std::random_device random;
		std::seed_seq seed{random(),random(),random(),random()};
		return std::mt19937_64(seed);
	}());
	static thread_local std::uniform_int_distribution<uint64_t> s_UniformDistribution;

	UUID::UUID(): m_UUID(s_UniformDistribution(s_Engine))
	{

	}

	UUID::UUID(uint64_t id): m_UUID(id)
	{

	}
}

