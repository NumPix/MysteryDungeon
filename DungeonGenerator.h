#ifndef DUNGEON_GENERATOR_H
#define DUNGEON_GENERATOR_H

#include "RandomGenerator.hpp"

#include <cstdint>
#include <cstddef>
#include <memory>

namespace DungeonGenerator {
    namespace Options {
        struct Partitioning {
            uint8_t minRegionWidth;
            uint8_t minRegionHeight;

            float minSplitRatio;
            float maxSplitRatio;

            float maxStopSplitChance;
        };

        struct Dungeon {
            uint8_t width;
            uint8_t height;
        };
    }

    struct RoomRegion {
        uint8_t top;
        uint8_t left;
        uint8_t bottom;
        uint8_t right;
    };

    std::size_t generateRoomRegions(
        const Options::Dungeon& dungeonOptions,
        const Options::Partitioning& partitioningOptions,
        RoomRegion* outRegions,
        std::size_t maxRegions,
        RandomGenerator& randomGenerator
    );

    enum class TileType : uint8_t {
        Wall,
        HardWall,
        RoomFloor,
        TunnelFloor,
        Obstacle,
        Terrain
    };

    void generateDungeon(
        const Options::Dungeon& dungeonOptions,
        const Options::Partitioning& partitioningOptions,
        RandomGenerator& randomGenerator
    );
}

#endif // DUNGEON_GENERATOR_H