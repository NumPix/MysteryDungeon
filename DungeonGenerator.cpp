#include "DungeonGenerator.h"
#include "RandomGenerator.hpp"

#include <algorithm>
#include <memory>
#include <bitset>
#include <cstdint>
#include <cstddef>
#include <cmath>

namespace DungeonGenerator {
    inline constexpr std::size_t MaxRegionCount = 256;

    namespace {
        bool areOptionsValid(const Options::Dungeon& dungeonOptions) {
            return 
                (
                    dungeonOptions.outerWallThickness >= 1 &&
                    dungeonOptions.interRegionPadding >= 1 &&
                    dungeonOptions.height > 2 * dungeonOptions.outerWallThickness &&
                    dungeonOptions.width > 2 * dungeonOptions.outerWallThickness
                );
        }

        bool areOptionsValid(const Options::Partitioning& partitioningOptions, const Options::Dungeon& dungeonOptions) {
            return 
                (
                    partitioningOptions.minRegionWidth > dungeonOptions.interRegionPadding &&
                    partitioningOptions.minRegionHeight > dungeonOptions.interRegionPadding &&
                    (partitioningOptions.maxStopSplitChance >= 0.f && partitioningOptions.maxStopSplitChance <= 1.f) && 
                    (partitioningOptions.maxSplitRatio >= 0.f && partitioningOptions.maxSplitRatio <= 1.f) && 
                    (partitioningOptions.minSplitRatio >= 0.f && partitioningOptions.minSplitRatio <= 1.f) && 
                    partitioningOptions.minSplitRatio <= partitioningOptions.maxSplitRatio
                ); 
        }

        bool areOptionsValid(const Options::Region& regionOptions) {
            return 
                (
                    (regionOptions.emptyChance >= 0.f && regionOptions.emptyChance <= 1.f) && 
                    (regionOptions.maxEmptyAreaRatio >= 0.f && regionOptions.maxEmptyAreaRatio <= 1.f) && 
                    (regionOptions.dummyChance >= 0.f && regionOptions.dummyChance <= 1.f) && 
                    (regionOptions.maxDummyAreaRatio >= 0.f && regionOptions.maxDummyAreaRatio <= 1.f) 
                );
        }

        bool areOptionsValid(const Options::Room& roomOptions, const Options::Partitioning& partitioningOptions, const Options::Dungeon& dungeonOptions) {
            const int availableWidth = partitioningOptions.minRegionWidth - dungeonOptions.interRegionPadding;
            const int availableHeight = partitioningOptions.minRegionHeight - dungeonOptions.interRegionPadding;

            return
                (
                    (availableWidth >= 3 && availableHeight >= 3) &&
                    roomOptions.minRoomArea > 0 && 
                    roomOptions.minRoomArea <= availableWidth * availableHeight && 
                    roomOptions.minRectangleWidth > 0 && 
                    roomOptions.minRectangleHeight > 0 && 
                    roomOptions.minRectangleHeight <= availableHeight &&
                    roomOptions.minRectangleWidth <= availableWidth &&
                    (roomOptions.organicFactor >= 0.f && roomOptions.organicFactor <= 1.f) &&
                    (roomOptions.minRectangleCount > 0) &&
                    (roomOptions.minRectangleSizeRatio > 0.f) &&
                    (roomOptions.maxRectangleSizeRatio > 0.f) &&
                    (roomOptions.minRectangleCount <= roomOptions.maxRectangleCount) &&
                    (roomOptions.minRectangleSizeRatio <= roomOptions.maxRectangleSizeRatio)
                );
        }

        bool areOptionsValid(const Options::Obstacle& obstacleOptions) {
            return
                (
                    (obstacleOptions.obstacleChance >= 0.f && obstacleOptions.obstacleChance <= 1.f) &&
                    (obstacleOptions.obstacleAreaRatio >= 0.f && obstacleOptions.obstacleAreaRatio <= 1.f) &&
                    obstacleOptions.minObstacleArea > 0 &&
                    (obstacleOptions.minObstacleAllocationRatio >= 0.f && obstacleOptions.minObstacleAllocationRatio <= 1.f) &&
                    (obstacleOptions.maxObstacleAllocationRatio >= 0.f && obstacleOptions.maxObstacleAllocationRatio <= 1.f) &&
                    obstacleOptions.minObstacleAllocationRatio <= obstacleOptions.maxObstacleAllocationRatio &&
                    (obstacleOptions.organicFactor >= 0.f && obstacleOptions.organicFactor <= 1.f) &&
                    (obstacleOptions.terrainObstacleChance >= 0.f && obstacleOptions.terrainObstacleChance <= 1.f)
                );
        }

        bool areOptionsValid(const Options::Generation& generationOptions) {
            return 
                (
                    areOptionsValid(generationOptions.dungeonOptions) &&
                    areOptionsValid(generationOptions.partitioningOptions, generationOptions.dungeonOptions) &&
                    generationOptions.dungeonOptions.width - 2 * generationOptions.dungeonOptions.outerWallThickness >= generationOptions.partitioningOptions.minRegionWidth &&
                    generationOptions.dungeonOptions.height - 2 * generationOptions.dungeonOptions.outerWallThickness >= generationOptions.partitioningOptions.minRegionHeight &&
                    areOptionsValid(generationOptions.regionOptions) &&
                    areOptionsValid(generationOptions.roomOptions, generationOptions.partitioningOptions, generationOptions.dungeonOptions) &&
                    areOptionsValid(generationOptions.obstacleOptions)
                );
        }

        struct MapView {
            TileType* tiles;
            int width; 
            int height; 

            TileType& at(int x, int y) const {
                return tiles[y * width + x];
            }
        };

        struct Rectangle {
            std::uint8_t top;
            std::uint8_t left;
            std::uint8_t bottom;
            std::uint8_t right;
        };

        using RoomRegion = Rectangle;

        RoomRegion getUsableRegion(const RoomRegion& region, const Options::Dungeon& dungeonOptions) { 
            const int offset = dungeonOptions.outerWallThickness; 
            const int padding = dungeonOptions.interRegionPadding; 

            return RoomRegion{ 
                static_cast<std::uint8_t>(region.top + offset),
                static_cast<std::uint8_t>(region.left + offset), 
                static_cast<std::uint8_t>(region.bottom + offset - padding), 
                static_cast<std::uint8_t>(region.right + offset - padding) 
            }; 
        } 

        std::size_t generateRoomRegions(
            const Options::Dungeon& dungeonOptions,
            const Options::Partitioning& partitioningOptions,
            RoomRegion* outRegions,
            RandomGenerator& randomGenerator
        ) {
            constexpr std::size_t RegionStackCapacity = 256; 

            RoomRegion regionStack[RegionStackCapacity]; 
            RoomRegion* regionStackTop = regionStack;
            std::size_t regionCount = 0;

            const int rootWidth = dungeonOptions.width - 2 * dungeonOptions.outerWallThickness;
            const int rootHeight = dungeonOptions.height - 2 * dungeonOptions.outerWallThickness;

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

                const float areaRatio = static_cast<float>(regionWidth * regionHeight) / static_cast<float>(rootWidth * rootHeight); 
                const float stopSplitChance = partitioningOptions.maxStopSplitChance * (1.f - (1.f - partitioningOptions.maxStopSplitChance) * areaRatio);

                if (
                    (!canSplitX && !canSplitY) ||
                    (regionStackTop >= regionStack + RegionStackCapacity - 1) ||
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
                    const int rawSplit = static_cast<int>(static_cast<float>(regionWidth) * splitRatio + .5f);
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
                    const int rawSplit = static_cast<int>(static_cast<float>(regionHeight) * splitRatio + .5f);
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
                    const std::size_t neighbour = adjacencyList[i]; 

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
            const int mapWidth = dungeonOptions.width - 2 * dungeonOptions.outerWallThickness;
            const int mapHeight = dungeonOptions.height - 2 * dungeonOptions.outerWallThickness;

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
                const float areaRatio = static_cast<float>(regionWidth * regionHeight) / static_cast<float>(mapWidth * mapHeight);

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

            const int mapWidth = dungeonOptions.width - 2 * dungeonOptions.outerWallThickness;
            const int mapHeight = dungeonOptions.height - 2 * dungeonOptions.outerWallThickness;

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
                const float areaRatio = static_cast<float>(regionArea) / static_cast<float>(mapWidth * mapHeight);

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

        void generateRoomRectangles(
            const Options::Room& roomOptions,
            const RoomRegion& region,
            MapView dungeonMap,
            RandomGenerator& randomGenerator
        ) {
            const int availableWidth = region.right - region.left + 1;
            const int availableHeight = region.bottom - region.top + 1;

            const std::size_t rectangleCount = randomGenerator.next<std::size_t>(
                roomOptions.minRectangleCount,
                roomOptions.maxRectangleCount
            );

            constexpr std::size_t RectangleArraySize = 256; 
            constexpr std::size_t MaxRectanglePlacementIterations = 16; 

            Rectangle rectangleArray[RectangleArraySize]; 
            std::size_t generatedRectangleCount = 0;

            auto checkIntersection = [](
                Rectangle rectangleA,
                Rectangle rectangleB
            ) -> bool {
                return (
                    rectangleA.left <= rectangleB.right &&
                    rectangleA.right >= rectangleB.left &&
                    rectangleA.top <= rectangleB.bottom &&
                    rectangleA.bottom >= rectangleB.top
                );
            };

            auto checkInclusion = [](
                Rectangle rectangleA,
                Rectangle rectangleB
            ) -> bool {
                return (
                    rectangleA.left >= rectangleB.left &&
                    rectangleA.right <= rectangleB.right &&
                    rectangleA.top >= rectangleB.top &&
                    rectangleA.bottom <= rectangleB.bottom
                );
            };

            auto isRectangleValid = [&](Rectangle candidateRect) -> bool {
                if (generatedRectangleCount == 0) {
                    return true;
                }

                bool intersectionFound = false;

                for (std::size_t i = 0; i < generatedRectangleCount; ++i) {
                    if (checkInclusion(candidateRect, rectangleArray[i])) {
                        return false;
                    }

                    if (
                        !intersectionFound && 
                        checkIntersection(candidateRect, rectangleArray[i])
                    ) { 
                        intersectionFound = true;
                    }
                }

                return intersectionFound;
            };

            auto makeRectangle = [](
                int x,
                int y,
                int width,
                int height
            ) -> Rectangle {
                return Rectangle{
                    static_cast<std::uint8_t>(y),
                    static_cast<std::uint8_t>(x),
                    static_cast<std::uint8_t>(y + height - 1),
                    static_cast<std::uint8_t>(x + width - 1)
                };
            };

            for (std::size_t i = 0; i < rectangleCount; ++i) {
                const float rectangleWidthRatio = randomGenerator.next<float>(
                    roomOptions.minRectangleSizeRatio,
                    roomOptions.maxRectangleSizeRatio
                );

                const float rectangleHeightRatio = randomGenerator.next<float>(
                    roomOptions.minRectangleSizeRatio,
                    roomOptions.maxRectangleSizeRatio
                );

                const int rectangleWidth = std::clamp(
                    static_cast<int>(static_cast<float>(availableWidth) * rectangleWidthRatio + .5f), 
                    static_cast<int>(roomOptions.minRectangleWidth),
                    availableWidth
                );

                const int rectangleHeight = std::clamp(
                    static_cast<int>(static_cast<float>(availableHeight) * rectangleHeightRatio + .5f), 
                    static_cast<int>(roomOptions.minRectangleHeight),
                    availableHeight
                );

                const int maxPositionX = region.right - rectangleWidth + 1;
                const int maxPositionY = region.bottom - rectangleHeight + 1;

                bool successfullyPlaced = false;

                for (std::size_t _ = 0; _ < MaxRectanglePlacementIterations; ++_) { 
                    const int positionX = randomGenerator.next<int>(
                        region.left,
                        maxPositionX
                    );

                    const int positionY = randomGenerator.next<int>(
                        region.top,
                        maxPositionY
                    );

                    const Rectangle candidateRect = makeRectangle(
                        positionX,
                        positionY,
                        rectangleWidth,
                        rectangleHeight
                    );

                    if (isRectangleValid(candidateRect)) {
                        rectangleArray[generatedRectangleCount++] = candidateRect;
                        successfullyPlaced = true;
                        break;
                    }
                }

                if (successfullyPlaced) {
                    continue;
                }

                for (int x = region.left; x <= maxPositionX; ++x) {
                    for (int y = region.top; y <= maxPositionY; ++y) {
                        const Rectangle candidateRect = makeRectangle(
                            x,
                            y,
                            rectangleWidth,
                            rectangleHeight
                        );

                        if (isRectangleValid(candidateRect)) {
                            rectangleArray[generatedRectangleCount++] = candidateRect;
                            successfullyPlaced = true;
                            break;
                        }
                    }

                    if (successfullyPlaced) {
                        break;
                    }
                }
            }

            for (std::size_t i = 0; i < generatedRectangleCount; ++i) {
                const Rectangle rect = rectangleArray[i]; 

                for (int y = rect.top; y <= rect.bottom; ++y) { 
                    for (int x = rect.left; x <= rect.right; ++x) { 
                        dungeonMap.at(x, y) = TileType::RoomFloor;
                    }
                }
            }
        }

        void applyRoomOrganicFactor(
            const Options::Room& roomOptions,
            const RoomRegion& region,
            MapView dungeonMap,
            RandomGenerator& randomGenerator
        ) {
            if (roomOptions.organicFactor == 0.f) {
                return;
            }

            const int regionWidth = region.right - region.left + 1;
            const int regionHeight = region.bottom - region.top + 1;
            const std::size_t regionSize = static_cast<std::size_t>(regionWidth * regionHeight); 
            auto tileBufferData = std::make_unique_for_overwrite<TileType[]>(regionSize); 
            MapView tileBuffer = {
                tileBufferData.get(),
                regionWidth, 
                regionHeight
            };

            auto smoothingStep = [&]() {
                for (int y = 0; y < regionHeight; ++y) {
                    for (int x = 0; x < regionWidth; ++x) {
                        int neighbourFloorCount = 0;

                        for (int dy = -1; dy <= 1; ++dy) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                if (dx == 0 && dy == 0) {
                                    continue;
                                }

                                const int neighbourX = x + dx; 
                                const int neighbourY = y + dy; 

                                if (
                                    neighbourX < 0 || 
                                    neighbourY < 0 ||
                                    neighbourX >= regionWidth || 
                                    neighbourY >= regionHeight
                                ) {
                                    continue;
                                }

                                if (dungeonMap.at(region.left + neighbourX, region.top + neighbourY) == TileType::RoomFloor) { 
                                    ++neighbourFloorCount;
                                } 
                            }
                        }

                        if (neighbourFloorCount <= 3) {
                            tileBuffer.at(x, y) = TileType::Wall; 
                        } else if (neighbourFloorCount >= 5) {
                            tileBuffer.at(x, y) = TileType::RoomFloor; 
                        } else {
                            tileBuffer.at(x, y) = dungeonMap.at(region.left + x, region.top + y); 
                        }
                    }
                }

                for (int y = 0; y < regionHeight; ++y) {
                    for (int x = 0; x < regionWidth; ++x) {
                        dungeonMap.at(region.left + x, region.top + y) = tileBuffer.at(x, y); 
                    }
                }
            };

            const float floorTileProbability = .65f + .07f * (roomOptions.organicFactor * roomOptions.organicFactor);

            for (int y = region.top; y < region.top + regionHeight; ++y) { 
                for (int x = region.left; x < region.left + regionWidth; ++x) { 
                    if (randomGenerator.next<float>() < roomOptions.organicFactor) {
                        if (randomGenerator.next<float>() < floorTileProbability) {
                            dungeonMap.at(x, y) = TileType::RoomFloor;
                        } else {
                            dungeonMap.at(x, y) = TileType::Wall;
                        }
                    }
                }
            }

            for (int _ = 0; _ < static_cast<int>(std::ceil(3.f * roomOptions.organicFactor)); ++_) {
                smoothingStep();
            }

            int currentComponent = 1;
            int maxComponentSize = 0;
            int maxComponent = -1;

            auto componentBuffer = std::make_unique<std::uint16_t[]>(regionSize); 
            auto fillStack = std::make_unique_for_overwrite<std::uint16_t[]>(regionSize);
            auto floodFill = [&](int x, int y, TileType targetType) -> int { 
                std::uint16_t* fillStackTop = fillStack.get();

                int componentSize = 1;

                componentBuffer[y * regionWidth + x] = static_cast<std::uint16_t>(currentComponent); 
                *fillStackTop++ = static_cast<std::uint16_t>(y * regionWidth + x);

                constexpr int dx[] = {1, 0, -1, 0};
                constexpr int dy[] = {0, 1, 0, -1};

                while (fillStackTop != fillStack.get()) {
                    const int current = *--fillStackTop; 

                    const int currentX = current % regionWidth; 
                    const int currentY = current / regionWidth; 

                    for (int i = 0; i < 4; ++i) {
                        const int neighbourX = currentX + dx[i];
                        const int neighbourY = currentY + dy[i];

                        if (
                            neighbourX < 0 ||
                            neighbourY < 0 ||
                            neighbourX >= regionWidth ||
                            neighbourY >= regionHeight
                        ) {
                            continue;
                        }

                        if (dungeonMap.at(region.left + neighbourX, region.top + neighbourY) != targetType) { 
                            continue;
                        }

                        const std::size_t neighbourIndex = neighbourY * regionWidth + neighbourX;

                        if (componentBuffer[neighbourIndex] != 0) {
                            continue;
                        }

                        componentBuffer[neighbourIndex] = static_cast<std::uint16_t>(currentComponent);
                        *fillStackTop++ = static_cast<std::uint16_t>(neighbourIndex);

                        ++componentSize;
                    }
                }

                return componentSize;
            };

            for (int y = 0; y < regionHeight; ++y) { 
                for (int x = 0; x < regionWidth; ++x) { 
                    if (dungeonMap.at(x + region.left, y + region.top) == TileType::RoomFloor) {
                        if (componentBuffer[y * regionWidth + x] > 0) {
                            continue;
                        }

                        const int componentSize = floodFill(x, y, TileType::RoomFloor);

                        if (componentSize > maxComponentSize) {
                            maxComponentSize = componentSize;
                            maxComponent = currentComponent;
                        }

                        ++currentComponent;
                    }
                }
            }

            const bool useFallback = maxComponentSize < roomOptions.minRoomArea; 
            const bool clipCorners = regionWidth * regionHeight - 4 >= roomOptions.minRoomArea; 

            for (int y = 0; y < regionHeight; ++y) { 
                for (int x = 0; x < regionWidth; ++x) { 
                    if (useFallback) {
                        const bool isCorner = (x == 0 || x == regionWidth - 1) && (y == 0 || y == regionHeight - 1);
                        dungeonMap.at(x + region.left, y + region.top) = isCorner && clipCorners ? TileType::Wall : TileType::RoomFloor;
                    } else if (componentBuffer[y * regionWidth + x] != maxComponent) {
                        dungeonMap.at(x + region.left, y + region.top) = TileType::Wall;
                    }
                }
            }

            for (std::size_t i = 0; i < regionSize; ++i) { 
                componentBuffer[i] = 0;
            }

            for (int y = 0; y < regionHeight; ++y) { 
                for (int x = 0; x <= regionWidth - 1; x += regionWidth - 1) { 
                    if (dungeonMap.at(x + region.left, y + region.top) == TileType::Wall) {
                        if (componentBuffer[y * regionWidth + x] > 0) { 
                            continue;
                        }

                        floodFill(x, y, TileType::Wall);
                    }
                }
            }

            for (int x = 0; x < regionWidth; ++x) { 
                for (int y = 0; y <= regionHeight - 1; y += regionHeight - 1) { 
                    if (dungeonMap.at(x + region.left, y + region.top) == TileType::Wall) {
                        if (componentBuffer[y * regionWidth + x] > 0) {
                            continue;
                        }

                        floodFill(x, y, TileType::Wall);
                    }
                }
            }

            for (int y = 0; y < regionHeight; ++y) {
                for (int x = 0; x < regionWidth; ++x) {
                    if (componentBuffer[y * regionWidth + x] == 0) { 
                        dungeonMap.at(x + region.left, y + region.top) = TileType::RoomFloor;
                    }
                }
            }
        }

        void generateRoom(
            const Options::Room& roomOptions,
            const RoomRegion& region,
            MapView dungeonMap,
            RandomGenerator& randomGenerator
        ) {
            generateRoomRectangles(
                roomOptions,
                region,
                dungeonMap,
                randomGenerator
            );

            applyRoomOrganicFactor(
                roomOptions,
                region,
                dungeonMap,
                randomGenerator
            );
        }

        void placeRooms(
            const Options::Dungeon& dungeonOptions,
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

                const RoomRegion currentRegion = getUsableRegion(partitioning[i], dungeonOptions);

                if (dummyRegions[i]) {
                    const int dummyX = randomGenerator.next<int>(currentRegion.left, currentRegion.right); 
                    const int dummyY = randomGenerator.next<int>(currentRegion.top, currentRegion.bottom); 

                    dungeonMap.at(dummyX, dummyY) = TileType::RoomFloor;

                    continue;
                }

                generateRoom(
                    roomOptions,
                    currentRegion,
                    dungeonMap,
                    randomGenerator
                );
            }
        }

        enum class ObstacleGrowthState : std::uint8_t {
            Unvisited,
            Frontier,
            Occupied
        };

        int generateObstacle(
            const Options::Obstacle& obstacleOptions,
            const RoomRegion& region,
            MapView dungeonMap,
            int allocatedArea,
            ObstacleGrowthState* growthState,
            std::uint16_t* frontier,
            float* weights,
            const float (&growthWeights)[5],
            RandomGenerator& randomGenerator
        ) {
            const int regionWidth = region.right - region.left + 1;
            const int regionHeight = region.bottom - region.top + 1;

            for (int i = 0; i < regionWidth * regionHeight; ++i) { 
                growthState[i] = ObstacleGrowthState::Unvisited;
            }

            auto isEligibleForObstacle = [&](
                int x,
                int y
            ) -> bool {
                if (
                    x <= 0 ||
                    y <= 0 ||
                    x >= regionWidth - 1 ||
                    y >= regionHeight - 1
                ) {
                    return false;
                }

                if (dungeonMap.at(region.left + x, region.top + y) != TileType::RoomFloor) { 
                    return false;
                }

                for (int dx = -1; dx <= 1; ++dx) {
                    for (int dy = -1; dy <= 1; ++dy) {
                        if (
                            dungeonMap.at(region.left + x + dx, region.top + y + dy) == TileType::Wall) {
                            return false;
                        }
                    }
                }

                return true;
            };

            constexpr std::size_t MaxSeedPlacementIterations = 16;

            int seedX;
            int seedY;

            bool successfullyPlaced = false;

            for (std::size_t _ = 0; _ < MaxSeedPlacementIterations; ++_) {
                seedX = randomGenerator.next<int>(1, regionWidth - 2);
                seedY = randomGenerator.next<int>(1, regionHeight - 2);

                if (!isEligibleForObstacle(seedX, seedY)) {
                    continue;
                } else {
                    successfullyPlaced = true;
                    break;
                }
            }

            if (!successfullyPlaced) {
                return -1;
            }

            std::uint16_t* frontierTop = frontier;

            auto addToFrontier = [&](
                int x,
                int y
            ) -> void  {
                if (!isEligibleForObstacle(x, y)) {
                    return;
                }

                const std::uint16_t position = static_cast<std::uint16_t>(y * regionWidth + x);

                if (growthState[position] != ObstacleGrowthState::Unvisited) {
                    return;
                }

                *frontierTop++ = position;
                growthState[position] = ObstacleGrowthState::Frontier;
            };

            int occupiedCount = 0;

            auto occupyFrontier = [&](
                std::size_t frontierIndex
            ) -> void {
                const std::uint16_t position = frontier[frontierIndex];

                const int frontierX = position % regionWidth; 
                const int frontierY = position / regionWidth; 

                frontier[frontierIndex] = *--frontierTop;

                growthState[position] = ObstacleGrowthState::Occupied;
                ++occupiedCount;

                constexpr int dx[] = {1, 0, -1, 0};
                constexpr int dy[] = {0, 1, 0, -1};

                for (int i = 0; i < 4; ++i) {
                    addToFrontier(frontierX + dx[i], frontierY + dy[i]);
                }
            };

            const int neighbourOffsets[] = {
                1, regionWidth, -1, -regionWidth
            };

            auto selectFrontier = [&]() -> std::size_t {
                float totalWeight = 0;

                const std::size_t frontierSize = static_cast<std::size_t>(frontierTop - frontier); 
                for (std::size_t i = 0; i < frontierSize; ++i) { 
                    const std::uint16_t position = frontier[i];

                    int occupiedNeighbourCount = 0;

                    for (int offset : neighbourOffsets) {
                        if (growthState[position + offset] == ObstacleGrowthState::Occupied) {
                            ++occupiedNeighbourCount;
                        }
                    }

                    const float weight = growthWeights[occupiedNeighbourCount] * randomGenerator.next<float>(.75f, 1.25f);

                    totalWeight += weight;
                    weights[i] = totalWeight;
                }

                const float selectedWeight = randomGenerator.next<float>(0.f, totalWeight); 

                std::size_t l = 0;
                std::size_t r = frontierSize; 

                while (l < r) {
                    const std::size_t m = (l + r) / 2; 

                    if (weights[m] > selectedWeight) {
                        r = m;
                    } else {
                        l = m + 1;
                    }
                }

                return l;
            };

            addToFrontier(seedX, seedY);
            occupyFrontier(0);

            while (
                frontierTop != frontier &&
                occupiedCount < allocatedArea
            ) {
                const std::size_t frontierIndex = selectFrontier(); 
                occupyFrontier(frontierIndex);
            }

            if (occupiedCount < obstacleOptions.minObstacleArea) {
                return 0;
            } 

            const TileType obstacleType = 
                (randomGenerator.next<float>() < obstacleOptions.terrainObstacleChance) ? 
                TileType::TerrainObstacle :
                TileType::WallObstacle;

            for (int y = 0; y < regionHeight; ++y) { 
                for (int x = 0; x < regionWidth; ++x) { 
                    if (growthState[y * regionWidth + x] == ObstacleGrowthState::Occupied) {
                        dungeonMap.at(region.left + x, region.top + y) = obstacleType;
                    }
                }
            }

            return occupiedCount;
        }

        void generateRoomObstacles(
            const Options::Obstacle& obstacleOptions,
            const RoomRegion& region,
            MapView dungeonMap,
            const float (&growthWeights)[5],
            RandomGenerator& randomGenerator
        ) {
            const int regionWidth = region.right - region.left + 1;
            const int regionHeight = region.bottom - region.top + 1;

            int roomArea = 0;

            for (int y = region.top; y <= region.bottom; ++y) { 
                for (int x = region.left; x <= region.right; ++x) { 
                    if (dungeonMap.at(x, y) == TileType::RoomFloor) {
                        ++roomArea;
                    }
                }
            }

            int obstacleAreaBudget = static_cast<int>(static_cast<float>(roomArea) * obstacleOptions.obstacleAreaRatio); 

            if (obstacleAreaBudget < obstacleOptions.minObstacleArea) {
                return;
            }
            const std::size_t regionSize = static_cast<std::size_t>(regionWidth * regionHeight); 
            auto growthState = std::make_unique_for_overwrite<ObstacleGrowthState[]>(regionSize); 
            auto frontier = std::make_unique_for_overwrite<std::uint16_t[]>(regionSize); 
            auto weights = std::make_unique_for_overwrite<float[]>(regionSize); 

            int currentObstacleCount = 0;
            bool obstaclePlaced = false; 

            while (
                obstacleAreaBudget >= obstacleOptions.minObstacleArea && 
                currentObstacleCount < obstacleOptions.maxObstacleCount
            ) {
                ++currentObstacleCount;

                int allocatedArea;

                if (
                    obstacleAreaBudget <= obstacleOptions.minObstacleArea || 
                    currentObstacleCount == obstacleOptions.maxObstacleCount
                ) {
                    allocatedArea = obstacleAreaBudget;
                } else {
                    const float allocatedBudgetRatio = randomGenerator.next<float>( 
                        obstacleOptions.minObstacleAllocationRatio,
                        obstacleOptions.maxObstacleAllocationRatio
                    );

                    allocatedArea = std::clamp(
                        static_cast<int>(static_cast<float>(obstacleAreaBudget) * allocatedBudgetRatio), 
                        static_cast<int>(obstacleOptions.minObstacleArea),
                        obstacleAreaBudget
                    );

                    if (obstacleAreaBudget - allocatedArea < obstacleOptions.minObstacleArea) {
                        allocatedArea = obstacleAreaBudget;
                    }
                }

                const int generatedArea = generateObstacle(
                    obstacleOptions,
                    region,
                    dungeonMap,
                    allocatedArea,
                    growthState.get(),
                    frontier.get(),
                    weights.get(),
                    growthWeights,
                    randomGenerator
                );

                if (generatedArea < 0) {
                    break;
                }

                obstaclePlaced = obstaclePlaced || generatedArea > 0;
                obstacleAreaBudget -= generatedArea;
            }

            if (!obstaclePlaced) { 
                return; 
            } 

            const TileType obstacleType = 
                randomGenerator.next<float>() < obstacleOptions.terrainObstacleChance 
                    ? TileType::TerrainObstacle 
                    : TileType::WallObstacle; 

            for (std::size_t i = 0; i < regionSize; ++i) { 
                growthState[i] = ObstacleGrowthState::Unvisited;
            }

            auto floodFill = [&](int startX, int startY) { 
                std::uint16_t* stackTop = frontier.get();

                growthState[startY * regionWidth + startX] = ObstacleGrowthState::Occupied; 
                *stackTop++ = static_cast<std::uint16_t>(startY * regionWidth + startX); 

                constexpr int dx[] = {1, 0, -1, 0};
                constexpr int dy[] = {0, 1, 0, -1};

                while (stackTop != frontier.get()) {
                    const std::uint16_t position = *--stackTop;

                    const int x = position % regionWidth;
                    const int y = position / regionWidth;

                    for (int i = 0; i < 4; ++i) {
                        const int neighbourX = x + dx[i]; 
                        const int neighbourY = y + dy[i]; 

                        if (
                            neighbourX < 0 ||
                            neighbourY < 0 ||
                            neighbourX >= regionWidth ||
                            neighbourY >= regionHeight
                        ) {
                            continue;
                        }

                        const std::size_t neighbourPosition = neighbourY * regionWidth + neighbourX; 

                        if (
                            growthState[neighbourPosition] != ObstacleGrowthState::Unvisited || 
                            dungeonMap.at(region.left + neighbourX, region.top + neighbourY) != TileType::RoomFloor) { 
                            continue;
                        }

                        growthState[neighbourPosition] = ObstacleGrowthState::Occupied;

                        *stackTop++ = static_cast<std::uint16_t>(neighbourPosition);
                    }
                }
            };

            bool mainComponentFound = false;

            for (int y = 0; y < regionHeight; ++y) {
                for (int x = 0; x < regionWidth; ++x) {
                    if (
                        dungeonMap.at(region.left + x, region.top + y) == TileType::RoomFloor) { 
                        floodFill(x, y);

                        mainComponentFound = true;
                        break;
                    }
                }

                if (mainComponentFound) {
                    break;
                }
            }


            for (int y = 0; y < regionHeight; ++y) {
                for (int x = 0; x < regionWidth; ++x) {
                    if (
                        growthState[y * regionWidth + x] == ObstacleGrowthState::Unvisited && 
                        dungeonMap.at(region.left + x, region.top + y) == TileType::RoomFloor) { 
                        dungeonMap.at(region.left + x, region.top + y) = obstacleType;
                    }
                }
            }
        }

        void placeObstacles(
            const Options::Dungeon& dungeonOptions, 
            const Options::Obstacle& obstacleOptions, 
            const RoomRegion* partitioning,
            std::size_t regionCount,
            const std::bitset<MaxRegionCount>& activeRegions,
            const std::bitset<MaxRegionCount>& dummyRegions,
            MapView dungeonMap,
            RandomGenerator& randomGenerator
        ) {
            const float obstacleGrowthBaseWeight[5] = {
                0.f,
                1.f,
                std::pow(2.f, 8.f - 5.f * obstacleOptions.organicFactor), 
                std::pow(3.f, 8.f - 5.f * obstacleOptions.organicFactor), 
                std::pow(4.f, 8.f - 5.f * obstacleOptions.organicFactor), 
            };

            for (std::size_t i = 0; i < regionCount; ++i) {
                if (!activeRegions[i] || dummyRegions[i]) {
                    continue;
                }

                const RoomRegion currentRegion = getUsableRegion(partitioning[i], dungeonOptions); 

                if (randomGenerator.next<float>() < obstacleOptions.obstacleChance) {
                    generateRoomObstacles(
                        obstacleOptions,
                        currentRegion,
                        dungeonMap,
                        obstacleGrowthBaseWeight,
                        randomGenerator
                    );
                }
            }
        }
    }

    void generateDungeon(
        const Options::Generation& generationOptions,
        RandomGenerator& randomGenerator
    ) {
        const Options::Dungeon& dungeonOptions = generationOptions.dungeonOptions; 
        const Options::Partitioning& partitioningOptions = generationOptions.partitioningOptions; 
        const Options::Region& regionOptions = generationOptions.regionOptions; 
        const Options::Room& roomOptions = generationOptions.roomOptions; 
        const Options::Obstacle& obstacleOptions = generationOptions.obstacleOptions; 

        const int width = dungeonOptions.width; 
        const int height = dungeonOptions.height; 

        if (!areOptionsValid(generationOptions)) {
            // add error handling;
            return;
        }

        const std::size_t tileCount = static_cast<std::size_t>(width * height); 
        std::unique_ptr<TileType[]> dungeonMapData = std::make_unique<TileType[]>(tileCount); 

        MapView dungeonMap = {
            dungeonMapData.get(),
            width,
            height
        };

        for (int x = 0; x < width; ++x) { 
            dungeonMap.at(x, 0) = TileType::HardWall;
            dungeonMap.at(x, height - 1) = TileType::HardWall;
        }

        for (int y = 0; y < height; ++y) { 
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
            adjacencyListOffsets[i] = static_cast<std::uint16_t>(adjacencyListTop - adjacencyList); 

            for (std::size_t j = 0; j < regionCount; ++j) {
                const RoomRegion& regionA = partitioning[i];
                const RoomRegion& regionB = partitioning[j];

                const bool verticallyAdjacent = (
                    std::max(regionA.left, regionB.left) <= std::min(regionA.right, regionB.right)) && 
                    (regionA.bottom + 1 == regionB.top || regionB.bottom + 1 == regionA.top
                );

                const bool horizontallyAdjacent = (
                    std::max(regionA.top, regionB.top) <= std::min(regionA.bottom, regionB.bottom)) && 
                    (regionA.right + 1 == regionB.left || regionB.right + 1 == regionA.left
                );

                if (verticallyAdjacent || horizontallyAdjacent) {
                    *adjacencyListTop++ = static_cast<std::uint8_t>(j); 
                }
            }
        }

        adjacencyListOffsets[regionCount] = static_cast<std::uint16_t>(adjacencyListTop - adjacencyList); 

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

        placeRooms(
            dungeonOptions,
            roomOptions,
            partitioning,
            regionCount,
            activeRegions,
            dummyRegions,
            dungeonMap,
            randomGenerator
        );

        placeObstacles(
            dungeonOptions,
            obstacleOptions,
            partitioning,
            regionCount,
            activeRegions,
            dummyRegions,
            dungeonMap,
            randomGenerator
        );
    }
}
