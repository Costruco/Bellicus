#pragma once

#include <string>

#define TILE_SIZE 100

class Map {		
	public:
		Map();
		~Map();
		
		static void loadMap(const std::string& path, int &mapSizeX, int &mapSizeY);
		static void generateRandom(const std::string& path, int &mapSizeX, int &mapSizeY);
};