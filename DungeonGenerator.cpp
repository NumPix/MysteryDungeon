#include "DungeonGenerator.h"

#include <algorithm>
#include <memory>
#include <bitset>
#include <cstdint>
#include <cstddef>

namespace DungeonGenerator {
    inline constexpr std::size_t MaxRegionCount = 256;

    namespace {
        bool areOptionsValid(const Options::Dungeon& dungeonOptions) {
            return 
                (
                    dungeonOptions.height > 4 &&
                    dungeonOptions.width > 4
                );
        }

        bool areOptionsValid(const Options::Partitioning& partitioningOptions) {
            return 
                (
                    partitioningOptions.minRegionWidth > 0 &&
                    partitioningOptions.minRegionHeight > 0 &&
                    (partitioningOptions.maxStopSplitChance >= 0 && partitioningOptions.maxStopSplitChance <= 1) &&
                    (partitioningOptions.maxSplitRatio >= 0 && partitioningOptions.maxSplitRatio <= 1) &&
                    (partitioningOptions.minSplitRatio >= 0 && partitioningOptions.minSplitRatio <= 1) &&
                    partitioningOptions.minSplitRatio <= partitioningOptions.maxSplitRatio
                );  
        }

        bool areOptionsValid(const Options::Region& regionOptions) {
            return 
                (
                    (regionOptions.emptyChance >= 0 && regionOptions.emptyChance <= 1) &&
                    (regionOptions.maxEmptyAreaRatio >= 0 && regionOptions.maxEmptyAreaRatio <= 1)
                );
        }

        bool areOptionsValid(const Options::Generation& generationOptions) {
            return 
                (
                    areOptionsValid(generationOptions.dungeonOptions) &&
                    areOptionsValid(generationOptions.partitioningOptions) &&
                    areOptionsValid(generationOptions.regionOptions) 
                );
        }

        struct Rectangle {
            std::uint8_t top;
            std::uint8_t left;
            std::uint8_t bottom;
            std::uint8_t right;
        };

        using RoomRegion = Rectangle;

        std::size_t generateRoomRegions(
            const Options::Dungeon& dungeonOptions,
            const Options::Partitioning& partitioningOptions,
            RoomRegion* outRegions,
            RandomGenerator& randomGenerator
        ) {
            constexpr std::size_t regionStackCapacity = 256;

            RoomRegion regionStack[regionStackCapacity];
            RoomRegion* regionStackTop = regionStack;
            std::size_t regionCount = 0;

            const int rootWidth = dungeonOptions.width - 4;
            const int rootHeight = dungeonOptions.height - 4;

            *regionStackTop++ = RoomRegion{
                0,
                0,
                static_cast<std::uint8_t>(rootHeight - 1),
                static_cast<std::uint8_t>(rootWidth - 1)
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
                    if (regionCount >= MaxRegionCount) {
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
                    const std::uint8_t split = static_cast<std::uint8_t>(region.left + leftWidth - 1);

                    *regionStackTop++ = RoomRegion{
                        region.top,
                        region.left,
                        region.bottom,
                        split
                    };

                    *regionStackTop++ = RoomRegion{
                        region.top,
                        static_cast<std::uint8_t>(split + 1),
                        region.bottom,
                        region.right
                    };

                } else {
                    const int rawSplit = static_cast<int>(regionHeight * splitRatio + 0.5f);
                    const int minSplit = partitioningOptions.minRegionHeight;
                    const int maxSplit = regionHeight - partitioningOptions.minRegionHeight;

                    const int topHeight = std::clamp(rawSplit, minSplit, maxSplit);
                    const std::uint8_t split = static_cast<std::uint8_t>(region.top + topHeight - 1);

                    *regionStackTop++ = RoomRegion{
                        region.top,
                        region.left,
                        split,
                        region.right
                    };

                    *regionStackTop++ = RoomRegion{
                        static_cast<std::uint8_t>(split + 1),
                        region.left,
                        region.bottom,
                        region.right
                    };
                }
            }

            return regionCount;
        }

        std::bitset<MaxRegionCount> findArticulationRegions(
            const std::bitset<MaxRegionCount>& activeRegions, 
            std::size_t regionCount, 
            const std::uint8_t* adjacencyList,
            const std::uint16_t* adjacencyListOffsets
        ) {
            std::bitset<MaxRegionCount> articulationRegions;

            int discovery[MaxRegionCount];
            int low[MaxRegionCount];

            for (std::size_t i = 0; i < regionCount; ++i) {
                discovery[i] = -1;
            }

            int timer = 0;

            auto dfs = [&] (
                auto&& self,
                std::size_t current, 
                std::size_t parent
            ) -> void {
                discovery[current] = timer;
                low[current] = timer;

                int children = 0;

                ++timer;

                for (std::size_t i = adjacencyListOffsets[current]; i < adjacencyListOffsets[current + 1]; ++i) {
                    std::size_t neighbour = adjacencyList[i];

                    if (!activeRegions[neighbour] || neighbour == parent) {
                        continue;
                    }

                    if (discovery[neighbour] != -1) {
                        low[current] = std::min(low[current], discovery[neighbour]);
                    } else {
                        self(self, neighbour, current);

                        low[current] = std::min(low[current], low[neighbour]);

                        if (low[neighbour] >= discovery[current] && parent != MaxRegionCount) {
                            articulationRegions.set(current);
                        }

                        ++children;
                    }
                }

                if (parent == MaxRegionCount && children > 1) {
                    articulationRegions.set(current);
                }
            };

            for (std::size_t i = 0; i < regionCount; ++i) {
                if (activeRegions[i]) {
                    dfs(dfs, i, MaxRegionCount);
                    break;
                }
            }

            return articulationRegions;
        }

        std::bitset<MaxRegionCount> removeRegions(
            const Options::Dungeon& dungeonOptions,
            const Options::Region& regionOptions, 
            const RoomRegion* partitioning, 
            std::size_t regionCount, 
            const std::uint8_t* adjacencyList,
            const std::uint16_t* adjacencyListOffsets,
            RandomGenerator& randomGenerator
        ) {
            const int mapWidth = dungeonOptions.width - 4;
            const int mapHeight = dungeonOptions.height - 4;

            std::bitset<MaxRegionCount> activeRegions;
            for (std::size_t i = 0; i < regionCount; ++i) {
                activeRegions.set(i, true);
            }

            if (regionOptions.emptyChance == 0.f || regionCount == 1) {
                return activeRegions;
            }

            std::bitset<MaxRegionCount> articulationRegions = findArticulationRegions(activeRegions, regionCount, adjacencyList, adjacencyListOffsets);

            const std::size_t startingIndex = randomGenerator.next<std::size_t>(0, regionCount - 1);
            const bool forwardDirection = randomGenerator.next<bool>();

            std::size_t currentIndex = startingIndex;
            do {
                const RoomRegion& region = partitioning[currentIndex];

                const int regionWidth = region.right - region.left + 1;
                const int regionHeight = region.bottom - region.top + 1;
                const float areaRatio = static_cast<float>(regionWidth * regionHeight) / (mapWidth * mapHeight);

                if (articulationRegions[currentIndex] || areaRatio > regionOptions.maxEmptyAreaRatio) {
                    currentIndex = forwardDirection ? (currentIndex + 1) % regionCount : (currentIndex + regionCount - 1) % regionCount;
                    continue;
                }

                if (randomGenerator.next<float>() < regionOptions.emptyChance) {
                    activeRegions.set(currentIndex, false);
                    
                    articulationRegions = findArticulationRegions(activeRegions, regionCount, adjacencyList, adjacencyListOffsets);
                }

                currentIndex = forwardDirection ? (currentIndex + 1) % regionCount : (currentIndex + regionCount - 1) % regionCount;
            } while (currentIndex != startingIndex && activeRegions.count() > 1);

            return activeRegions;
        }
    
        std::bitset<MaxRegionCount> selectDummyRegions(
            const Options::Dungeon& dungeonOptions,
            const Options::Region& regionOptions, 
            const RoomRegion* partitioning, 
            std::size_t regionCount,
            const std::bitset<MaxRegionCount>& activeRegions,
            RandomGenerator& randomGenerator
        ) {
            std::bitset<MaxRegionCount> dummyRegions;

            if (regionOptions.dummyChance == 0.f || activeRegions.count() == 1) {
                return dummyRegions;
            }

            const int mapWidth = dungeonOptions.width - 4;
            const int mapHeight = dungeonOptions.height - 4;

            int maxArea = 0;
            std::size_t maxAreaRegion;

            for (std::size_t i = 0; i < regionCount; ++i) {
                const RoomRegion& region = partitioning[i];

                if (!activeRegions[i]) {
                    continue;
                }

                const int regionWidth = region.right - region.left + 1;
                const int regionHeight = region.bottom - region.top + 1;
                const int regionArea = regionWidth * regionHeight;
                const float areaRatio = static_cast<float>(regionArea) / (mapWidth * mapHeight);

                if (areaRatio > regionOptions.maxDummyAreaRatio) {
                    continue;
                }

                if (regionArea > maxArea) {
                    maxArea = regionArea;
                    maxAreaRegion = i;
                }

                if (randomGenerator.next<float>() < regionOptions.dummyChance) {
                    dummyRegions.set(i, true);
                }
            }

            if (dummyRegions == activeRegions) {
                dummyRegions.set(maxAreaRegion, false);
            }

            return dummyRegions;
        }
    
        struct MapView {
            TileType* tiles;
            std::size_t width;
            std::size_t height;

            TileType& at(std::size_t x, std::size_t y) const {
                return tiles[y * width + x];
            }
        };

        void placeRooms(
            const Options::Room& roomOptions,
            const RoomRegion* partitioning,
            std::size_t regionCount,
            const std::bitset<MaxRegionCount>& activeRegions,
            const std::bitset<MaxRegionCount>& dummyRegions,
            MapView dungeonMap,
            RandomGenerator& randomGenerator
        ) {
            for (std::size_t i = 0; i < regionCount; ++i) {
                if (!activeRegions[i]) {
                    continue;
                }

                const RoomRegion currentRegion = partitioning[i];

                if (dummyRegions[i]) {
                    std::size_t dummyX = randomGenerator.next<std::size_t>(currentRegion.left, currentRegion.right - 1) + 2;
                    std::size_t dummyY = randomGenerator.next<std::size_t>(currentRegion.top, currentRegion.bottom - 1) + 2;

                    dungeonMap.at(dummyX, dummyY) = TileType::RoomFloor;

                    continue;
                }

                // generate actual room
            }
        }
    }

    void generateDungeon(
        const Options::Generation& generationOptions,
        RandomGenerator& randomGenerator
    ) {
        const Options::Dungeon dungeonOptions = generationOptions.dungeonOptions;
        const Options::Partitioning partitioningOptions = generationOptions.partitioningOptions;
        const Options::Region regionOptions = generationOptions.regionOptions;

        const std::size_t width = dungeonOptions.width;
        const std::size_t height = dungeonOptions.height;

        if (!areOptionsValid(generationOptions)) {
            // add error handling;
            return;
        }

        const std::size_t tileCount = width * height;
        auto dungeonMapData = std::make_unique<TileType[]>(tileCount);

        MapView dungeonMap = {
            dungeonMapData.get(),
            width,
            height
        };

        for (std::size_t x = 0; x < width; ++x) {
            dungeonMap.at(x, 0) = TileType::HardWall;
            dungeonMap.at(x, height - 1) = TileType::HardWall;
        }

        for (std::size_t y = 0; y < height; ++y) {
            dungeonMap.at(0, y) = TileType::HardWall;
            dungeonMap.at(width - 1, y) = TileType::HardWall;
        }

        RoomRegion partitioning[MaxRegionCount];
        
        const std::size_t regionCount = generateRoomRegions(
            dungeonOptions,
            partitioningOptions,
            partitioning,
            randomGenerator
        );

        if (regionCount == 0) {
            // yet another error handling;
            return;
        }

        std::uint8_t adjacencyList[6 * MaxRegionCount - 12];
        std::uint16_t adjacencyListOffsets[MaxRegionCount + 1];

        std::uint8_t* adjacencyListTop = adjacencyList;

        for (std::size_t i = 0; i < regionCount; ++i) {
            adjacencyListOffsets[i] = adjacencyListTop - adjacencyList;

            for (std::size_t j = 0; j < regionCount; ++j) {
                const RoomRegion& regionA = partitioning[i];
                const RoomRegion& regionB = partitioning[j];

                const bool verticallyAdjacent = (std::max(regionA.left, regionB.left) <= std::min(regionA.right, regionB.right)) && (regionA.bottom + 1 == regionB.top || regionB.bottom + 1 == regionA.top);
                const bool horizontallyAdjacent = (std::max(regionA.top, regionB.top) <= std::min(regionA.bottom, regionB.bottom)) && (regionA.right + 1 == regionB.left || regionB.right + 1 == regionA.left);

                if (verticallyAdjacent || horizontallyAdjacent) {
                    *adjacencyListTop++ = j;
                }
            }
        }

        adjacencyListOffsets[regionCount] = adjacencyListTop - adjacencyList;

        std::bitset<MaxRegionCount> activeRegions = removeRegions(
            dungeonOptions,
            regionOptions,
            partitioning,
            regionCount,
            adjacencyList,
            adjacencyListOffsets,
            randomGenerator
        );

        std::bitset<MaxRegionCount> dummyRegions = selectDummyRegions(
            dungeonOptions,
            regionOptions,
            partitioning,
            regionCount,
            activeRegions,
            randomGenerator
        );
    }
}