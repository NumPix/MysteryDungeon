#include "DungeonGenerator.h"

#include <algorithm>
#include <memory>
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
            maxRegions == 0 ||
            !(partitioningOptions.maxStopSplitChance >= 0 && partitioningOptions.maxStopSplitChance <= 1) ||
            !(partitioningOptions.maxSplitRatio >= 0 && partitioningOptions.maxSplitRatio <= 1) ||
            !(partitioningOptions.minSplitRatio >= 0 && partitioningOptions.minSplitRatio <= 1) ||
            partitioningOptions.minSplitRatio > partitioningOptions.maxSplitRatio
        ) {
            // idk maybe throw invalid options error
            return 0;
        }

        if (outRegions == nullptr) {
            // and throw invalid output array error too 
            return 0;
        }

        constexpr std::size_t regionStackCapacity = 256;

        RoomRegion regionStack[regionStackCapacity];
        RoomRegion* regionStackTop = regionStack;
        std::size_t regionCount = 0;

        const int rootWidth = dungeonOptions.width - 4;
        const int rootHeight = dungeonOptions.height - 4;

        *regionStackTop++ = RoomRegion{
            0,
            0,
            static_cast<uint8_t>(rootHeight - 1),
            static_cast<uint8_t>(rootWidth - 1)
        };

        while (regionStackTop != regionStack) {
            const RoomRegion region = *--regionStackTop;

            const int regionWidth = region.right - region.left + 1;
            const int regionHeight = region.bottom - region.top + 1;

            const bool canSplitX = regionWidth >= partitioningOptions.minRegionWidth * 2;
            const bool canSplitY = regionHeight >= partitioningOptions.minRegionHeight * 2;

            const float areaRatio = static_cast<float>(regionWidth * regionHeight) / (rootWidth * rootHeight);
            const float stopSplitChance = partitioningOptions.maxStopSplitChance * (1.f - (1.f - partitioningOptions.maxStopSplitChance) * areaRatio);

            if (
                (!canSplitX && !canSplitY) ||
                (regionStackTop >= regionStack + regionStackCapacity - 1) ||
                (stopSplitChance > 0.f && randomGenerator.next<float>() < stopSplitChance)
            ) {
                if (regionCount >= maxRegions) {
                    // maybe throw an error idk;
                    return 0;
                }

                outRegions[regionCount++] = region;

                continue;
            }

            const float splitRatio = randomGenerator.next<float>(partitioningOptions.minSplitRatio, partitioningOptions.maxSplitRatio);

            if (canSplitX && (!canSplitY || regionWidth > regionHeight)) {
                const int rawSplit = static_cast<int>(regionWidth * splitRatio + 0.5f);
                const int minSplit = partitioningOptions.minRegionWidth;
                const int maxSplit = regionWidth - partitioningOptions.minRegionWidth;

                const int leftWidth = std::clamp(rawSplit, minSplit, maxSplit);
                const uint8_t split = static_cast<uint8_t>(region.left + leftWidth - 1);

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
                const int rawSplit = static_cast<int>(regionHeight * splitRatio + 0.5f);
                const int minSplit = partitioningOptions.minRegionHeight;
                const int maxSplit = regionHeight - partitioningOptions.minRegionHeight;

                const int topHeight = std::clamp(rawSplit, minSplit, maxSplit);
                const uint8_t split = static_cast<uint8_t>(region.top + topHeight - 1);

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

        if (width <= 4 || height <= 4) {
            // add error handling;
            return;
        }

        const std::size_t tileCount = width * height;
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
        
        const std::size_t regionCount = generateRoomRegions(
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

                const bool verticallyAdjacent = (std::max(regionA.left, regionB.left) <= std::min(regionA.right, regionB.right)) && (regionA.bottom + 1 == regionB.top || regionB.bottom + 1 == regionA.top);
                const bool horizontallyAdjacent = (std::max(regionA.top, regionB.top) <= std::min(regionA.bottom, regionB.bottom)) && (regionA.right + 1 == regionB.left || regionB.right + 1 == regionA.left);

                if (verticallyAdjacent || horizontallyAdjacent) {
                    adjacencyMatrix[i].set(j);
                    adjacencyMatrix[j].set(i);
                }
            }
        }
    }
}