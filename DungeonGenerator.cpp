#include "DungeonGenerator.h"

#include <algorithm>
#include <bitset>

namespace DungeonGenerator {
    std::size_t generateRoomRegions(
        const Options::Dungeon& dungeonOptions,
        const Options::Partitioning& partitioningOptions,
        RoomRegion* outRegions,
        std::size_t maxRegions,
        RandomGenerator& randomGenerator
    ) {
        if (
            dungeonOptions.width <= 4 ||
            dungeonOptions.height <= 4 ||
            partitioningOptions.minRegionWidth == 0 ||
            partitioningOptions.minRegionHeight == 0 ||
            maxRegions == 0
        ) {
            return 0;
        }

        constexpr std::size_t regionStackCapacity = 256;

        RoomRegion regionStack[regionStackCapacity];
        RoomRegion* regionStackTop = regionStack;
        std::size_t regionCount = 0;

        uint8_t rootWidth = dungeonOptions.width - 4;
        uint8_t rootHeight = dungeonOptions.height - 4;

        *regionStackTop++ = RoomRegion{
            0,
            0,
            static_cast<uint8_t>(rootHeight - 1),
            static_cast<uint8_t>(rootWidth - 1)
        };

        while (regionStackTop - regionStack > 0) {
            RoomRegion region = *--regionStackTop;

            uint8_t regionWidth = static_cast<uint8_t>(region.right - region.left + 1);
            uint8_t regionHeight = static_cast<uint8_t>(region.bottom - region.top + 1);

            bool canSplitX = regionWidth >= partitioningOptions.minRegionWidth * 2;
            bool canSplitY = regionHeight >= partitioningOptions.minRegionHeight * 2;

            float areaRatio = static_cast<float>(regionWidth * regionHeight) / (rootWidth * rootHeight);
            float stopSplitChance = partitioningOptions.maxStopSplitChance * (1.f - (1.f - partitioningOptions.maxStopSplitChance) * areaRatio);

            if (
                (!canSplitX && !canSplitY) ||
                (regionStackTop - regionStack >= regionStackCapacity - 1) ||
                (stopSplitChance > 0.f && randomGenerator.next<float>() < stopSplitChance)
            ) {
                if (regionCount >= maxRegions) {
                    // maybe throw an error idk;
                    return 0;
                }

                outRegions[regionCount++] = region;

                continue;
            }

            float splitRatio = randomGenerator.next<float>(partitioningOptions.minSplitRatio, partitioningOptions.maxSplitRatio);

            if (canSplitX && (!canSplitY || regionWidth > regionHeight)) {
                uint8_t rawSplit = static_cast<uint8_t>(regionWidth * splitRatio + 0.5f);
                uint8_t minSplit = partitioningOptions.minRegionWidth;
                uint8_t maxSplit = regionWidth - partitioningOptions.minRegionWidth;

                uint8_t leftWidth = std::clamp(rawSplit, minSplit, maxSplit);
                uint8_t split = static_cast<uint8_t>(region.left + leftWidth - 1);

                *regionStackTop++ = RoomRegion{
                    region.top,
                    region.left,
                    region.bottom,
                    split
                };

                *regionStackTop++ = RoomRegion{
                    region.top,
                    static_cast<uint8_t>(split + 1),
                    region.bottom,
                    region.right
                };

            } else {
                uint8_t rawSplit = static_cast<uint8_t>(regionHeight * splitRatio + 0.5f);
                uint8_t minSplit = partitioningOptions.minRegionHeight;
                uint8_t maxSplit = regionHeight - partitioningOptions.minRegionHeight;

                uint8_t topHeight = std::clamp(rawSplit, minSplit, maxSplit);
                uint8_t split = static_cast<uint8_t>(region.top + topHeight - 1);

                *regionStackTop++ = RoomRegion{
                    region.top,
                    region.left,
                    split,
                    region.right
                };

                *regionStackTop++ = RoomRegion{
                    static_cast<uint8_t>(split + 1),
                    region.left,
                    region.bottom,
                    region.right
                };
            }
        }

        return regionCount;
    }

    void generateDungeon(
        const Options::Dungeon& dungeonOptions,
        const Options::Partitioning& partitioningOptions,
        RandomGenerator& randomGenerator
    ) {
        const std::size_t width = dungeonOptions.width;
        const std::size_t height = dungeonOptions.height;

        if (width == 0 || height == 0) {
            // add error handling;
            return;
        }

        std::size_t tileCount = width * height;
        auto dungeonMap = std::make_unique<TileType[]>(tileCount);

        auto tileAt = [map = dungeonMap.get(), width](std::size_t x, std::size_t y) -> TileType& {
            return map[y * width + x];
        };

        for (std::size_t x = 0; x < width; ++x) {
            tileAt(x, 0) = TileType::HardWall;
            tileAt(x, height - 1) = TileType::HardWall;
        }

        for (std::size_t y = 0; y < height; ++y) {
            tileAt(0, y) = TileType::HardWall;
            tileAt(width - 1, y) = TileType::HardWall;
        }

        constexpr std::size_t MaxRegionCount = 256;

        RoomRegion partitioning[MaxRegionCount];
        
        std::size_t regionCount = generateRoomRegions(
            dungeonOptions,
            partitioningOptions,
            partitioning,
            MaxRegionCount,
            randomGenerator
        );

        if (regionCount == 0) {
            // yet another error handling;
            return;
        }

        std::bitset<MaxRegionCount> adjacencyMatrix[MaxRegionCount];

        for (std::size_t i = 0; i < regionCount; ++i) {
            for (std::size_t j = 0; j < i; ++j) {
                const RoomRegion& regionA = partitioning[i];
                const RoomRegion& regionB = partitioning[j];

                bool verticallyAdjacent = (std::max(regionA.left, regionB.left) <= std::min(regionA.right, regionB.right)) && (regionA.bottom + 1 == regionB.top || regionB.bottom + 1 == regionA.top);
                bool horizontallyAdjacent = (std::max(regionA.top, regionB.top) <= std::min(regionA.bottom, regionB.bottom)) && (regionA.right + 1 == regionB.left || regionB.right + 1 == regionA.left);

                if (verticallyAdjacent || horizontallyAdjacent) {
                    adjacencyMatrix[i].set(j);
                    adjacencyMatrix[j].set(i);
                }
            }
        }
    }
}