#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "Game.hpp"
#include "Map.hpp"
#include "Utils/String.hpp"

namespace {
	struct TileCoord {
		int col;
		int row;
	};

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

void Map::generateRandom(const std::string& path, int &mapSizeX, int &mapSizeY) {
	constexpr int kDefaultMapSize = 200;
	if (mapSizeX <= 0)
		mapSizeX = kDefaultMapSize;
	if (mapSizeY <= 0)
		mapSizeY = kDefaultMapSize;

	const std::string tileMapPath = path.empty()
		? "../assets/textures/tiles/tile_map_exp.png"
		: path;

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
			const unsigned int mask =
				(static_cast<unsigned int>(corners[topRow + gx]) << 3) |
				(static_cast<unsigned int>(corners[topRow + gx + 1]) << 2) |
				(static_cast<unsigned int>(corners[bottomRow + gx]) << 1) |
				static_cast<unsigned int>(corners[bottomRow + gx + 1]);

			const TileCoord tile = kCornerMaskToTile[mask];
			const int srcx = tile.col * TILE_SIZE;
			const int srcy = tile.row * TILE_SIZE;
			const int worldX = (startX + gx) * TILE_SIZE;
			Game::addTile(srcx, srcy, worldX, worldY, tileMapPath);
		}
	}
}