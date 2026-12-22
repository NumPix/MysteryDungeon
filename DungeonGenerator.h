#ifndef DUNGEON_GENERATOR_H
#define DUNGEON_GENERATOR_H

#include "RandomGenerator.hpp"

#include <cstdint>

namespace DungeonGenerator {
    namespace Options {
        struct Dungeon {
            std::uint8_t width;
            std::uint8_t height;

            std::uint8_t outerWallThickness = 2; 
            std::uint8_t interRegionPadding = 1;
        };

        struct Partitioning {
            std::uint8_t minRegionWidth;
            std::uint8_t minRegionHeight;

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

        struct Room {
            std::uint16_t minRoomArea;

            std::uint8_t minRectangleCount;
            std::uint8_t maxRectangleCount;

            float minRectangleSizeRatio;
            float maxRectangleSizeRatio;

            std::uint8_t minRectangleWidth;
            std::uint8_t minRectangleHeight;

            float organicFactor;
        };

        struct Obstacle {
            float obstacleChance = 0.f;
            float obstacleAreaRatio = 0.f;

            std::uint16_t minObstacleArea = 4;
            std::uint8_t maxObstacleCount = 4;

            float minObstacleAllocationRatio = 0.f;
            float maxObstacleAllocationRatio = 1.f;

            float organicFactor = 1.f;
            float terrainObstacleChance = 0.f;
        };

        struct Generation {
            Dungeon dungeonOptions;
            Partitioning partitioningOptions;
            Region regionOptions;
            Room roomOptions;
            Obstacle obstacleOptions;
        };
    }

    enum class TileType : std::uint8_t {
        Wall,
        HardWall,
        RoomFloor,
        TunnelFloor,
        WallObstacle,
        TerrainObstacle,
        Terrain
    };

    void generateDungeon(
        const Options::Generation& generationOptions,
        RandomGenerator& randomGenerator
    );
}

#endif // DUNGEON_GENERATOR_H
