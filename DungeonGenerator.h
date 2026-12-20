#ifndef DUNGEON_GENERATOR_H
#define DUNGEON_GENERATOR_H

#include "RandomGenerator.hpp"

#include <cstdint>
#include <cstddef>

namespace DungeonGenerator {
    namespace Options {
        struct Partitioning {
            uint8_t minRegionWidth;
            uint8_t minRegionHeight;

            float minSplitRatio;
            float maxSplitRatio;

            float maxStopSplitChance;
        };

        struct Region {
            float emptyChance;
            float maxEmptyAreaRatio;

            float dummyChance;
            float maxDummyAreaRatio;
        };

        struct Dungeon {
            uint8_t width;
            uint8_t height;
        };

        struct Generation {
            Partitioning partitioningOptions;
            Region regionOptions;
            Dungeon dungeonOptions;
        };
    }

    enum class TileType : uint8_t {
        Wall,
        HardWall,
        RoomFloor,
        TunnelFloor,
        Obstacle,
        Terrain
    };

    void generateDungeon(
        const Options::Generation& generationOptions,
        RandomGenerator& randomGenerator
    );
}

#endif // DUNGEON_GENERATOR_H