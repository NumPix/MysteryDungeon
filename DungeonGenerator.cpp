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

        bool areOptionsValid(const Options::Room& roomOptions, const Options::Partitioning& partitioningOptions, const Options::Dungeon& dungeonOptions) {
            const int availableWidth = partitioningOptions.minRegionWidth - dungeonOptions.interRegionPadding;
            const int availableHeight = partitioningOptions.minRegionHeight - dungeonOptions.interRegionPadding;

            return
                (
                    roomOptions.minRoomHeight <= availableHeight &&
                    roomOptions.minRoomWidth <= availableWidth &&
                    roomOptions.minRectangleHeight <= availableHeight &&
                    roomOptions.minRectangleWidth <= availableWidth &&
                    // The organic perimeter scans advance by dimension - 1.
                    (roomOptions.organicFactor == 0.f || (availableWidth >= 2 && availableHeight >= 2)) &&
                    (roomOptions.organicFactor >= 0 && roomOptions.organicFactor <= 1) &&
                    (roomOptions.minRectangleCount > 0) &&
                    (roomOptions.minRectangleSizeRatio > 0.f) &&
                    (roomOptions.maxRectangleSizeRatio > 0.f) &&
                    (roomOptions.minRectangleCount <= roomOptions.maxRectangleCount) &&
                    (roomOptions.minRectangleSizeRatio <= roomOptions.maxRectangleSizeRatio)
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
                    areOptionsValid(generationOptions.roomOptions, generationOptions.partitioningOptions, generationOptions.dungeonOptions)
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
        
            constexpr std::size_t rectangleArraySize = 256;
            constexpr std::size_t maxRectanglePlacementIterations = 16;
        
            Rectangle rectangleArray[rectangleArraySize];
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
        
                    if (checkIntersection(candidateRect, rectangleArray[i])) {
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
                    static_cast<int>(availableWidth * rectangleWidthRatio + 0.5f),
                    static_cast<int>(roomOptions.minRectangleWidth),
                    availableWidth
                );
        
                const int rectangleHeight = std::clamp(
                    static_cast<int>(availableHeight * rectangleHeightRatio + 0.5f),
                    static_cast<int>(roomOptions.minRectangleHeight),
                    availableHeight
                );
        
                const int maxPositionX = region.right - rectangleWidth + 1;
                const int maxPositionY = region.bottom - rectangleHeight + 1;
        
                bool successfullyPlaced = false;
        
                for (
                    std::size_t attempt = 0;
                    attempt < maxRectanglePlacementIterations;
                    ++attempt
                ) {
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
                Rectangle rect = rectangleArray[i];

                for (std::size_t y = rect.top; y <= rect.bottom; ++y) {
                    for (std::size_t x = rect.left; x <= rect.right; ++x) {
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

            const int availableWidth = region.right - region.left + 1;
            const int availableHeight = region.bottom - region.top + 1;

            auto tileBufferData = std::make_unique<TileType[]>(availableWidth * availableHeight);
            MapView tileBuffer = {
                tileBufferData.get(),
                static_cast<std::size_t>(availableWidth),
                static_cast<std::size_t>(availableHeight)
            };

            auto smoothingStep = [&]() {
                for (int y = 0; y < availableHeight; ++y) {
                    for (int x = 0; x < availableWidth; ++x) {
                        int neighbourFloorCount = 0;

                        for (int dy = -1; dy <= 1; ++dy) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                if (dx == 0 && dy == 0) {
                                    continue;
                                }

                                int neighbourX = x + dx;
                                int neighbourY = y + dy;

                                if (
                                    neighbourX < 0 || 
                                    neighbourY < 0 || 
                                    neighbourX >= availableWidth || 
                                    neighbourY >= availableHeight
                                ) {
                                    continue;
                                }

                                if (dungeonMap.at(
                                        region.left + static_cast<std::size_t>(neighbourX),
                                        region.top + static_cast<std::size_t>(neighbourY)
                                    ) == TileType::RoomFloor
                                ) {
                                    ++neighbourFloorCount;
                                }   
                            }
                        }

                        if (neighbourFloorCount <= 3) {
                            tileBuffer.at(
                                static_cast<std::size_t>(x),
                                static_cast<std::size_t>(y)
                            ) = TileType::Wall;
                        } else if (neighbourFloorCount >= 5) {
                            tileBuffer.at(
                                static_cast<std::size_t>(x),
                                static_cast<std::size_t>(y)
                            ) = TileType::RoomFloor;
                        } else {
                            tileBuffer.at(
                                static_cast<std::size_t>(x),
                                static_cast<std::size_t>(y)
                            ) = dungeonMap.at(
                                static_cast<std::size_t>(region.left + x),
                                static_cast<std::size_t>(region.top + y)
                            );
                        }
                    }
                }

                for (int y = 0; y < availableHeight; ++y) {
                    for (int x = 0; x < availableWidth; ++x) {
                        dungeonMap.at(
                            static_cast<std::size_t>(region.left + x),
                            static_cast<std::size_t>(region.top + y)
                        ) = tileBuffer.at(
                            static_cast<std::size_t>(x),
                            static_cast<std::size_t>(y)
                        );
                    }
                }
            };

            const float floorTileProbability = .65f + .07f * (roomOptions.organicFactor * roomOptions.organicFactor);

            for (std::size_t y = region.top; y < region.top + availableHeight; ++y) {
                for (std::size_t x = region.left; x < region.left + availableWidth; ++x) {
                    if (randomGenerator.next<float>() < roomOptions.organicFactor) {
                        if (randomGenerator.next<float>() < floorTileProbability) {
                            dungeonMap.at(x, y) = TileType::RoomFloor;
                        } else {
                            dungeonMap.at(x, y) = TileType::Wall;
                        }
                    }
                }
            }

            for (int _ = 0; _ < static_cast<int>(std::ceil(3 * roomOptions.organicFactor)); ++_) {
                smoothingStep();
            }


            int currentComponent = 1;
            int maxComponentSize = 0;
            int maxComponent = -1;
            
            auto componentBuffer = std::make_unique<std::uint16_t[]>(availableWidth * availableHeight);
            auto fillStack = std::make_unique<std::uint16_t[]>(availableWidth * availableHeight);
            
            auto floodFill = [&](std::size_t x, std::size_t y, TileType targetType) -> int {
                std::uint16_t* fillStackTop = fillStack.get();
            
                int componentSize = 1;
            
                componentBuffer[y * availableWidth + x] = static_cast<std::uint16_t>(currentComponent);
                *fillStackTop++ = static_cast<std::uint16_t>(y * availableWidth + x);
            
                constexpr int dx[] = {1, 0, -1, 0};
                constexpr int dy[] = {0, 1, 0, -1};
            
                while (fillStackTop != fillStack.get()) {
                    const std::size_t current = *--fillStackTop;
            
                    const int currentX = static_cast<int>(current % availableWidth);
                    const int currentY = static_cast<int>(current / availableWidth);
            
                    for (int i = 0; i < 4; ++i) {
                        const int neighbourX = currentX + dx[i];
                        const int neighbourY = currentY + dy[i];
            
                        if (
                            neighbourX < 0 ||
                            neighbourY < 0 ||
                            neighbourX >= availableWidth ||
                            neighbourY >= availableHeight
                        ) {
                            continue;
                        }
            
                        if (dungeonMap.at(
                            region.left + neighbourX,
                            region.top + neighbourY
                        ) != targetType) {
                            continue;
                        }
            
                        const std::size_t neighbourIndex = neighbourY * availableWidth + neighbourX;
            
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

            for (std::size_t y = 0; y < availableHeight; ++y) {
                for (std::size_t x = 0; x < availableWidth; ++x) {
                    if (dungeonMap.at(x + region.left, y + region.top) == TileType::RoomFloor) {
                        if (componentBuffer[y * availableWidth + x] > 0) {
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

            const bool useFallback = maxComponentSize < roomOptions.minRoomWidth * roomOptions.minRoomHeight;
            const bool clipCorners = availableWidth * availableHeight - 4 >= roomOptions.minRoomWidth * roomOptions.minRoomHeight;

            for (std::size_t y = 0; y < availableHeight; ++y) {
                for (std::size_t x = 0; x < availableWidth; ++x) {
                    if (useFallback) {
                        const bool isCorner = (x == 0 || x == availableWidth - 1) && (y == 0 || y == availableHeight - 1);
                        dungeonMap.at(x + region.left, y + region.top) = isCorner && clipCorners ? TileType::Wall : TileType::RoomFloor;
                    } else if (componentBuffer[y * availableWidth + x] != maxComponent) {
                        dungeonMap.at(x + region.left, y + region.top) = TileType::Wall;
                    }
                }
            }

            for (std::size_t i = 0; i < availableWidth * availableHeight; ++i) {
                componentBuffer[i] = 0;
            }

            for (std::size_t y = 0; y < availableHeight; ++y) {
                for (std::size_t x = 0; x <= availableWidth - 1; x += availableWidth - 1) {
                    if (dungeonMap.at(x + region.left, y + region.top) == TileType::Wall) {
                        if (componentBuffer[y * availableWidth + x] > 0) {
                            continue;
                        }

                        floodFill(x, y, TileType::Wall);
                    }
                }
            }

            for (std::size_t x = 0; x < availableWidth; ++x) {
                for (std::size_t y = 0; y <= availableHeight - 1; y += availableHeight - 1) {
                    if (dungeonMap.at(x + region.left, y + region.top) == TileType::Wall) {
                        if (componentBuffer[y * availableWidth + x] > 0) {
                            continue;
                        }

                        floodFill(x, y, TileType::Wall);
                    }
                }
            }

            for (std::size_t y = 0; y < availableHeight; ++y) {
                for (std::size_t x = 0; x < availableWidth; ++x) {
                    if (componentBuffer[y * availableWidth + x] == 0) {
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

                const RoomRegion& region = partitioning[i];
                const RoomRegion currentRegion{
                    static_cast<std::uint8_t>(region.top + dungeonOptions.outerWallThickness),
                    static_cast<std::uint8_t>(region.left + dungeonOptions.outerWallThickness),
                    static_cast<std::uint8_t>(region.bottom + dungeonOptions.outerWallThickness - dungeonOptions.interRegionPadding),
                    static_cast<std::uint8_t>(region.right + dungeonOptions.outerWallThickness - dungeonOptions.interRegionPadding)
                };

                if (dummyRegions[i]) {
                    std::size_t dummyX = randomGenerator.next<std::size_t>(currentRegion.left, currentRegion.right);
                    std::size_t dummyY = randomGenerator.next<std::size_t>(currentRegion.top, currentRegion.bottom);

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
    }

    void generateDungeon(
        const Options::Generation& generationOptions,
        RandomGenerator& randomGenerator
    ) {
        const Options::Dungeon dungeonOptions = generationOptions.dungeonOptions;
        const Options::Partitioning partitioningOptions = generationOptions.partitioningOptions;
        const Options::Region regionOptions = generationOptions.regionOptions;
        const Options::Room roomOptions = generationOptions.roomOptions;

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

                const bool verticallyAdjacent = (
                    std::max(regionA.left, regionB.left) <= std::min(regionA.right, regionB.right)) && 
                    (regionA.bottom + 1 == regionB.top || regionB.bottom + 1 == regionA.top
                );

                const bool horizontallyAdjacent = (
                    std::max(regionA.top, regionB.top) <= std::min(regionA.bottom, regionB.bottom)) && 
                    (regionA.right + 1 == regionB.left || regionB.right + 1 == regionA.left
                );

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
    }
}