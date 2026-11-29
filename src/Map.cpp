#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "Game.hpp"
#include "Map.hpp"
#include "ResourceManager.hpp"
#include "Utils/String.hpp"

namespace {
	struct TileCoord {
		int col;
		int row;
	};

	struct TileVariant {
		int srcx;
		int srcy;
		double angle;
		SDL_RendererFlip flip;
	};

	constexpr int kSetGridSize = 4;

	constexpr std::array<TileCoord, 16> kCornerMaskToTile = {{
		{0, 0},
		{3, 1},
		{2, 1},
		{0, 3},
		{3, 0},
		{1, 2},
		{0, 1},
		{3, 3},
		{2, 0},
		{1, 0},
		{1, 3},
		{2, 3},
		{0, 2},
		{3, 2},
		{2, 2},
		{1, 1}
	}};

	unsigned int rotateMaskCCW(unsigned int mask) {
		const unsigned int tl = (mask >> 3) & 1u;
		const unsigned int tr = (mask >> 2) & 1u;
		const unsigned int bl = (mask >> 1) & 1u;
		const unsigned int br = mask & 1u;
		return (tr << 3) | (br << 2) | (tl << 1) | bl;
	}

	unsigned int flipMaskHorizontal(unsigned int mask) {
		const unsigned int tl = (mask >> 3) & 1u;
		const unsigned int tr = (mask >> 2) & 1u;
		const unsigned int bl = (mask >> 1) & 1u;
		const unsigned int br = mask & 1u;
		return (tr << 3) | (tl << 2) | (br << 1) | bl;
	}

	unsigned int toSourceMask(unsigned int targetMask, int rotStepsCW, bool flipH) {
		unsigned int mask = targetMask;
		for (int i = 0; i < (rotStepsCW & 3); ++i) {
			mask = rotateMaskCCW(mask);
		}
		if (flipH) {
			mask = flipMaskHorizontal(mask);
		}
		return mask;
	}

	bool isTilePopulated(const SDL_Surface* rgbaSurface, int srcx, int srcy, int tileSize) {
		if (!rgbaSurface || tileSize <= 0 ||
			srcx < 0 || srcy < 0 ||
			srcx + tileSize > rgbaSurface->w || srcy + tileSize > rgbaSurface->h) {
			return false;
		}
		const auto* base = static_cast<const Uint8*>(rgbaSurface->pixels);
		const std::size_t totalPixels = static_cast<std::size_t>(tileSize) * tileSize;
		std::size_t opaquePixels = 0;
		for (int y = 0; y < tileSize; ++y) {
			const Uint8* row = base + static_cast<std::size_t>(srcy + y) * rgbaSurface->pitch;
			for (int x = 0; x < tileSize; ++x) {
				if (row[static_cast<std::size_t>(srcx + x) * 4 + 3] > 0) {
					++opaquePixels;
				}
			}
		}
		return opaquePixels * 2 >= totalPixels;
	}

	std::vector<float> generateValueNoise(int width, int height, float scale, std::mt19937& rng) {
		std::uniform_real_distribution<float> dist(0.0f, 1.0f);
		const float offsetX = dist(rng);
		const float offsetY = dist(rng);

		const int gridW = static_cast<int>(width / scale) + 4;
		const int gridH = static_cast<int>(height / scale) + 4;
		std::vector<float> lattice(static_cast<std::size_t>(gridW) * gridH);
		for (float& value : lattice) {
			value = dist(rng);
		}

		std::vector<float> out(static_cast<std::size_t>(width) * height);
		for (int y = 0; y < height; ++y) {
			const float gy = static_cast<float>(y) / scale + offsetY;
			const int y0 = static_cast<int>(gy);
			const float ty = gy - static_cast<float>(y0);
			const float fy = ty * ty * (3.0f - 2.0f * ty);

			const std::size_t row0 = static_cast<std::size_t>(y0) * gridW;
			const std::size_t row1 = static_cast<std::size_t>(y0 + 1) * gridW;

			for (int x = 0; x < width; ++x) {
				const float gx = static_cast<float>(x) / scale + offsetX;
				const int x0 = static_cast<int>(gx);
				const float tx = gx - static_cast<float>(x0);
				const float fx = tx * tx * (3.0f - 2.0f * tx);

				const float top = lattice[row0 + x0] * (1.0f - fx) + lattice[row0 + x0 + 1] * fx;
				const float bottom = lattice[row1 + x0] * (1.0f - fx) + lattice[row1 + x0 + 1] * fx;
				out[static_cast<std::size_t>(y) * width + x] = top * (1.0f - fy) + bottom * fy;
			}
		}

		return out;
	}
}

Map::Map() {
}

Map::~Map() {
}

void Map::loadMap(const std::string& path, int &mapSizeX, int &mapSizeY) {
	char tile;
	std::fstream mapFile;
	mapFile.open(path);
	
	int srcx,srcy;
	getNumber(mapFile,mapSizeX);
	getNumber(mapFile,mapSizeY);
	mapFile.ignore(2,'\n');
	for(int y = -mapSizeX/2; y < mapSizeY-mapSizeY/2; y++) {
		for (int x = -mapSizeX/2; x < mapSizeX-mapSizeY/2; x++) {
			mapFile.get(tile);
			srcx = (tile-'0')*TILE_SIZE;
			mapFile.get(tile);
			srcy = (tile-'0')*TILE_SIZE;
			Game::addTile(srcx,srcy,x*TILE_SIZE,y*TILE_SIZE);
			mapFile.ignore();
		}
		mapFile.ignore(2,'\n');
	}
	
	mapFile.close();
}

void Map::generateRandom(const std::string& path, int &mapSizeX, int &mapSizeY,
	bool allowRotation, bool allowFlip, int tilePixelSize) {
	constexpr int kDefaultMapSize = 200;
	if (mapSizeX <= 0)
		mapSizeX = kDefaultMapSize;
	if (mapSizeY <= 0)
		mapSizeY = kDefaultMapSize;

	const std::string tileMapPath = path.empty()
		? "../assets/textures/tiles/tile_map_exp.png"
		: path;

	int srcTileSize = (tilePixelSize > 0) ? tilePixelSize : TILE_SIZE;
	int setCols = 1;
	int setRows = 1;
	int texW = 0;
	int texH = 0;
	const ResourceManager::TexturePtr tileTexture = ResourceManager::loadTexture(tileMapPath);
	if (tileTexture) {
		if (SDL_QueryTexture(tileTexture.get(), nullptr, nullptr, &texW, &texH) == 0 && texW > 0 && texH > 0) {
			if (tilePixelSize <= 0) {
				const int defaultSetSpan = TILE_SIZE * kSetGridSize;
				if (texW >= defaultSetSpan && texH >= defaultSetSpan &&
					texW % defaultSetSpan == 0 && texH % defaultSetSpan == 0) {
					srcTileSize = TILE_SIZE;
				} else {
					const int setPixelSize = std::min(texW, texH);
					if (setPixelSize >= kSetGridSize) {
						srcTileSize = setPixelSize / kSetGridSize;
					}
				}
			}
			const int setSpanPx = srcTileSize * kSetGridSize;
			if (setSpanPx > 0) {
				setCols = std::max(1, texW / setSpanPx);
				setRows = std::max(1, texH / setSpanPx);
			}
		}
	}

	const int totalTileCols = setCols * kSetGridSize;
	const int totalTileRows = setRows * kSetGridSize;
	std::vector<std::uint8_t> populatedTiles(static_cast<std::size_t>(totalTileCols) * totalTileRows, 1u);
	std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> rawSurface(
		IMG_Load(tileMapPath.c_str()), SDL_FreeSurface);
	if (rawSurface) {
		std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> rgbaSurface(
			SDL_ConvertSurfaceFormat(rawSurface.get(), SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface);
		if (rgbaSurface) {
			const bool locked = SDL_MUSTLOCK(rgbaSurface.get()) && (SDL_LockSurface(rgbaSurface.get()) == 0);
			if (!SDL_MUSTLOCK(rgbaSurface.get()) || locked) {
				for (int tr = 0; tr < totalTileRows; ++tr) {
					for (int tc = 0; tc < totalTileCols; ++tc) {
						const bool populated = isTilePopulated(
							rgbaSurface.get(), tc * srcTileSize, tr * srcTileSize, srcTileSize);
						populatedTiles[static_cast<std::size_t>(tr) * totalTileCols + tc] = populated ? 1u : 0u;
					}
				}
				if (locked) {
					SDL_UnlockSurface(rgbaSurface.get());
				}
			}
		}
	}

	std::array<std::vector<TileVariant>, 16> variantsByMask;
	for (unsigned int targetMask = 0; targetMask < 16u; ++targetMask) {
		auto& variants = variantsByMask[targetMask];
		const bool hasWater = (targetMask != 0b1111u);
		const int rotStepInc = hasWater ? 2 : 1;
		const int maxRotSteps = allowRotation ? 4 : 1;
		const int maxFlip = allowFlip ? 2 : 1;

		for (int setRow = 0; setRow < setRows; ++setRow) {
			for (int setCol = 0; setCol < setCols; ++setCol) {
				for (int rotSteps = 0; rotSteps < maxRotSteps; rotSteps += rotStepInc) {
					for (int f = 0; f < maxFlip; ++f) {
						const bool flipH = (f == 1);
						const unsigned int sourceMask = toSourceMask(targetMask, rotSteps, flipH);
						const TileCoord tile = kCornerMaskToTile[sourceMask];
						const int tc = setCol * kSetGridSize + tile.col;
						const int tr = setRow * kSetGridSize + tile.row;
						if (populatedTiles[static_cast<std::size_t>(tr) * totalTileCols + tc] == 0u) {
							continue;
						}
						variants.push_back({
							tc * srcTileSize,
							tr * srcTileSize,
							static_cast<double>(rotSteps * 90),
							flipH ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE
						});
					}
				}
			}
		}

		if (variants.empty()) {
			const TileCoord tile = kCornerMaskToTile[targetMask];
			variants.push_back({
				tile.col * srcTileSize,
				tile.row * srcTileSize,
				0.0,
				SDL_FLIP_NONE
			});
		}
	}

	static std::uint64_t callCounter = 0;
	std::random_device rd;
	const auto now = static_cast<std::uint64_t>(
		std::chrono::high_resolution_clock::now().time_since_epoch().count());
	std::seed_seq seed{
		rd(), rd(), rd(), rd(),
		static_cast<unsigned int>(now & 0xFFFFFFFFu),
		static_cast<unsigned int>((now >> 32) & 0xFFFFFFFFu),
		static_cast<unsigned int>(++callCounter)
	};
	std::mt19937 rng(seed);

	const int vertW = mapSizeX + 1;
	const int vertH = mapSizeY + 1;

	const std::vector<float> octave1 = generateValueNoise(vertW, vertH, 12.0f, rng);
	const std::vector<float> octave2 = generateValueNoise(vertW, vertH, 6.0f, rng);
	const std::vector<float> octave3 = generateValueNoise(vertW, vertH, 3.0f, rng);

	constexpr float kGrassThreshold = 0.47f;
	std::vector<std::uint8_t> corners(static_cast<std::size_t>(vertW) * vertH);
	for (std::size_t i = 0; i < corners.size(); ++i) {
		const float height = 0.55f * octave1[i] + 0.30f * octave2[i] + 0.15f * octave3[i];
		corners[i] = (height > kGrassThreshold) ? 1u : 0u;
	}

	const int startX = -mapSizeX / 2;
	const int startY = -mapSizeY / 2;
	for (int gy = 0; gy < mapSizeY; ++gy) {
		const std::size_t topRow = static_cast<std::size_t>(gy) * vertW;
		const std::size_t bottomRow = static_cast<std::size_t>(gy + 1) * vertW;
		const int worldY = (startY + gy) * TILE_SIZE;

		for (int gx = 0; gx < mapSizeX; ++gx) {
			const unsigned int targetMask =
				(static_cast<unsigned int>(corners[topRow + gx]) << 3) |
				(static_cast<unsigned int>(corners[topRow + gx + 1]) << 2) |
				(static_cast<unsigned int>(corners[bottomRow + gx]) << 1) |
				static_cast<unsigned int>(corners[bottomRow + gx + 1]);

			const auto& variants = variantsByMask[targetMask];
			const std::size_t variantIndex = (variants.size() > 1)
				? std::uniform_int_distribution<std::size_t>(0, variants.size() - 1)(rng)
				: 0;
			const TileVariant& chosen = variants[variantIndex];
			const int worldX = (startX + gx) * TILE_SIZE;
			Game::addTile(chosen.srcx, chosen.srcy, worldX, worldY, tileMapPath,
				srcTileSize, chosen.angle, chosen.flip);
		}
	}
}